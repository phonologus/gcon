/*
 * inferprog: infer's verdicts over the built program (infer.h), for
 * gcon build -infer. Step 2: each instruction with the verdicts of the
 * expression it was compiled from (infer.c's, by Instr.src). Step 3a:
 * calls, over the VM code of the whole program. design/design.md,
 * "Proposed (Sean, 2026-12-10): `infer`".
 */
#include "infer.h"

#include "driver.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Step 2: the verdicts on the built program's instructions */

static const char *const opnames[NumOps] = {
	"goto", "igoto", "setlabel", "move", "movevar", "assign", "oper", "call", "resume", "return",
	"fail", "suspend", "once", "isnull", "create", "activate", "coret", "cofail", "scanenter", "scanswap",
};

typedef struct Where {
	IProc *ip;
	int i;
} Where;

static void put(StrMap *m, const Node *n, IProc *ip, int i) {
	if (strmap_get(m, (const char *)&n, sizeof n))
		return; /* the first, the outermost (x[i][j], +(+x)) */
	Where *w = xmalloc(sizeof *w);
	w->ip = ip, w->i = i;
	strmap_put(m, (const char *)&n, sizeof n, w);
}

static void escnames(Buf *b, int e) {
	static const char *const names[] = {"break", "fail", "next", "return", "suspend"};
	bool any = false;
	for (int i = 0; i < 5; i++)
		if (e & 1 << i)
			bufprintf(b, "%s%s", any ? "," : "", names[i]), any = true;
	if (!any)
		bufputs(b, "-");
}

/* ------------------------------------------------------------------ */
/* Step 3a: calls, over the VM code of the whole program (design.md,
 * "Proposed (Sean, 2026-12-10): `infer`", measures 2 and 3): which
 * callees are known before running, how many results each can give,
 * and which procedures could run as C calls. */

/* A call's callee. */
enum { CK_UNKNOWN, CK_PROC, CK_FUNC, CK_RECORD, CK_OP, CK_HOLE, CK_NKINDS };
static const char *const ckname[CK_NKINDS] = {"unknown", "proc", "func", "record", "op", "hole"};

/* What resuming a call can do: CR_AT_MOST_ONE only fail; CR_RESTORE fail
 * once it has restored &pos (tab, move); CR_ANY produce another result. */
enum { CR_UNKNOWN, CR_AT_MOST_ONE, CR_RESTORE, CR_ANY };
static const char *const crname[] = {"unknown", "at_most_one", "restore", "any_number"};

typedef struct Callee {
	int kind, results;
	bool bystring; /* "name"(...): string invocation of a constant */
	const char *name;
	int proc; /* CK_PROC: the procedure's index, as Calls.procs */
} Callee;

typedef struct Calls {
	const Prog *prog;
	bool *written; /* by global: may be assigned while the program runs */
	bool *hole;    /* by global: may be assigned only through variable(s), s not constant */
	StrMap byname; /* global name -> its index + 1 */
	const Proc **procs;
	size_t nprocs;
	StrMap procidx;                    /* Proc * -> its index + 1 */
	bool *suspends, *activates, *unknown; /* by procedure; unknown: calls a callee not known */
	bool *switches, *reachunknown;     /* the same, transitively, over the known calls */
} Calls;

/* gens: the built-ins that are generators (gcon-vm's .gen), by name or
 * key; restores: those that, resumed, restore &pos and fail (.restore). */
static const char *const gens[] = {"&features", "&collections", "&regions", "&storage", "&allocated",
	"function", "find", "upto", "bal", "key", "seq", "Pixel", "QueryPointer", "WAttrib", "...", "to", "u!",
	"n<-", "n<->", "<-", "<->", NULL};
static const char *const restores[] = {"tab", "move", "u=", NULL};
/* revs: the reversible assignments, whose operands are variables */
static const char *const revs[] = {"n<-", "n<->", "<-", "<->", NULL};

static bool named(const char *const *l, const char *s) {
	for (; *l; l++)
		if (!strcmp(*l, s))
			return true;
	return false;
}

static const Value *opvalue(const Calls *c, Operand o) {
	if (o.kind == GlobalOp)
		return &c->prog->globals.v[o.index];
	if (o.kind == ConstOp)
		return &c->prog->consts.v[o.index];
	return NULL;
}

static void callof(const Calls *c, const Value *v, Callee *ce) {
	switch (v ? v->kind : V_NULL) {
	case V_PROC: {
		uintptr_t k = (uintptr_t)strmap_get(&c->procidx, (const char *)&v->proc, sizeof v->proc);
		ce->kind = CK_PROC, ce->proc = (int)k - 1, ce->name = v->proc->name;
		ce->results = c->suspends[ce->proc] ? CR_ANY : CR_AT_MOST_ONE;
		break;
	}
	case V_RECORD:
		ce->kind = CK_RECORD, ce->name = v->record->name, ce->results = CR_AT_MOST_ONE;
		break;
	case V_BUILTIN: {
		const Builtin *b = v->builtin;
		ce->name = b->name;
		if (b->kind == BuiltinApply) /* x ! L: calls x */
			break;
		/* Unsupported: not in gen_functions (the graphics ones): gcon-vm links them by name */
		ce->kind = b->kind == BuiltinFunction || b->kind == BuiltinUnsupported ? CK_FUNC : CK_OP;
		ce->results = named(gens, b->name) ? CR_ANY : named(restores, b->name) ? CR_RESTORE : CR_AT_MOST_ONE;
		break;
	}
	default:
		break;
	}
}

/* callee classifies the callee of call instruction in; with nohole,
 * as if variable(s) never named a global by a string not constant. */
static Callee callee(const Calls *c, const Instr *in, bool nohole) {
	Callee ce = {CK_UNKNOWN, CR_UNKNOWN, false, NULL, -1};
	const Value *v = opvalue(c, in->x);
	if (!v)
		return ce;
	if (in->x.kind == GlobalOp) {
		if (c->written[in->x.index])
			return ce;
		if (c->hole[in->x.index] && !nohole) {
			callof(c, v, &ce);
			ce.kind = CK_HOLE, ce.results = CR_UNKNOWN;
			return ce;
		}
		callof(c, v, &ce);
		return ce;
	}
	if (v->kind == V_STRING) { /* "name"(...): the global so named, if string invocation finds it */
		uintptr_t g = (uintptr_t)strmap_get(&c->byname, v->s, v->n);
		if (!g || (c->prog->invocable && !c->prog->invocable[g - 1]))
			return ce;
		Operand o = {GlobalOp, (int32_t)(g - 1)};
		Instr j = *in;
		j.x = o;
		ce = callee(c, &j, nohole);
		ce.bystring = true;
		return ce;
	}
	callof(c, v, &ce);
	return ce;
}

static void markw(Calls *c, Operand o) {
	if (o.kind == GlobalOp)
		c->written[o.index] = true;
}

static bool isbuiltin(const Value *v, int kind, const char *name) {
	return v && v->kind == V_BUILTIN && (kind < 0 || v->builtin->kind == kind) && !strcmp(v->builtin->name, name);
}

static Calls *calls_new(const Prog *prog) {
	Calls *c = xcalloc(1, sizeof *c);
	c->prog = prog;
	size_t ng = prog->globals.n;
	c->written = xcalloc(ng + 1, 1), c->hole = xcalloc(ng + 1, 1);
	for (size_t g = 0; g < ng; g++)
		strmap_put(&c->byname, prog->globalnames.v[g], strlen(prog->globalnames.v[g]), (void *)(uintptr_t)(g + 1));
	c->procs = xcalloc(ng + 1, sizeof *c->procs);
	for (size_t g = 0; g < ng; g++)
		if (prog->globals.v[g].kind == V_PROC) {
			const Proc *p = prog->globals.v[g].proc;
			c->procs[c->nprocs++] = p;
			strmap_put(&c->procidx, (const char *)&p, sizeof p, (void *)(uintptr_t)c->nprocs);
		}
	size_t np = c->nprocs;
	c->suspends = xcalloc(np + 1, 1), c->activates = xcalloc(np + 1, 1), c->unknown = xcalloc(np + 1, 1);
	c->switches = xcalloc(np + 1, 1), c->reachunknown = xcalloc(np + 1, 1);

	/* Which globals may change: assigned, a variable made of one (it
	 * may be assigned through), returned or suspended (a variable),
	 * swapped; named to variable(s). */
	bool anyhole = false;
	for (size_t k = 0; k < np; k++) {
		const InstrVec *code = &c->procs[k]->code;
		for (size_t i = 0; i < code->n; i++) {
			const Instr *in = &code->v[i];
			markw(c, in->dst);
			switch (in->op) {
			case OpAssign:
				for (int a = 0; a < in->nargs; a++)
					markw(c, in->args[a]);
				if (in->fn)
					markw(c, in->x);
				break;
			case OpMoveVar: case OpReturn: case OpSuspend: case OpCoRet:
				markw(c, in->x);
				break;
			case OpOper: case OpCall: {
				const Value *f = in->op == OpCall ? opvalue(c, in->x) : NULL;
				if ((in->fn && in->fn->kind == BuiltinAsgn) || (f && f->kind == V_BUILTIN &&
					(f->builtin->kind == BuiltinAsgn || named(revs, f->builtin->name)))) {
					markw(c, in->x);
					for (int a = 0; a < in->nargs; a++)
						markw(c, in->args[a]);
				}
				if (f && isbuiltin(f, BuiltinFunction, "variable")) {
					const Value *s = in->nargs ? opvalue(c, in->args[0]) : NULL;
					uintptr_t g = s && in->args[0].kind == ConstOp && s->kind == V_STRING ?
						(uintptr_t)strmap_get(&c->byname, s->s, s->n) : 0;
					if (s && in->args[0].kind == ConstOp && s->kind == V_STRING) {
						if (g)
							c->written[g - 1] = true;
					} else
						anyhole = true;
				}
				break;
			}
			default:
				break;
			}
		}
	}
	if (anyhole)
		for (size_t g = 0; g < ng; g++)
			c->hole[g] = !c->written[g] && (!prog->invocable || prog->invocable[g]);

	/* Each procedure: suspends, activates, calls a callee not known. */
	for (size_t k = 0; k < np; k++) {
		const InstrVec *code = &c->procs[k]->code;
		for (size_t i = 0; i < code->n; i++) {
			const Instr *in = &code->v[i];
			if (in->op == OpSuspend)
				c->suspends[k] = true;
			if (in->op == OpActivate)
				c->activates[k] = true;
			if ((in->op == OpOper || in->op == OpCall) && in->step.kind != NoOperand)
				c->unknown[k] = true; /* under `with`, a user step: a procedure */
		}
	}
	for (size_t k = 0; k < np; k++) {
		const InstrVec *code = &c->procs[k]->code;
		for (size_t i = 0; i < code->n; i++)
			if (code->v[i].op == OpCall) {
				Callee ce = callee(c, &code->v[i], false);
				if (ce.kind == CK_UNKNOWN || ce.kind == CK_HOLE)
					c->unknown[k] = true;
			}
		c->switches[k] = c->activates[k], c->reachunknown[k] = c->unknown[k];
	}
	/* Transitively, over the known calls, to a fixed point. */
	for (bool changed = true; changed;) {
		changed = false;
		for (size_t k = 0; k < np; k++) {
			const InstrVec *code = &c->procs[k]->code;
			for (size_t i = 0; i < code->n; i++) {
				if (code->v[i].op != OpCall)
					continue;
				Callee ce = callee(c, &code->v[i], false);
				if (ce.kind != CK_PROC)
					continue;
				if (c->switches[ce.proc] && !c->switches[k])
					c->switches[k] = changed = true;
				if (c->reachunknown[ce.proc] && !c->reachunknown[k])
					c->reachunknown[k] = changed = true;
			}
		}
	}
	return c;
}

/* ccall: a procedure that could run as a C call on the C stack: it
 * never suspends, and nothing it calls, transitively, activates a
 * co-expression or is not known. */
static bool ccall(const Calls *c, int k) { return !c->suspends[k] && !c->switches[k] && !c->reachunknown[k]; }

/* resumed: the call instruction at i has a resume (one the compiler
 * kept: reachable). */
static bool resumed(const InstrVec *code, size_t i) {
	const Instr *in = &code->v[i];
	for (size_t j = i + 1; j < code->n; j++) {
		const Instr *r = &code->v[j];
		if (r->op == OpCall && r->h == in->h)
			return false;
		if (r->op == OpResume && r->h == in->h)
			return true;
	}
	return false;
}

/* simulate counts a procedure's instructions, resumes, igotos and
 * setlabels, before (n[0..3]) and after (n[4..7]) each resume of a call
 * that can give at most one result is made a jump to its failure, and
 * the code optimised again. */
static void simulate(const Calls *c, const Proc *p, long n[8]) {
	InstrVec code = {0};
	VEC(Operand *) copies = {0}; /* optimise may move or replace them */
	for (size_t i = 0; i < p->code.n; i++) {
		Instr in = p->code.v[i];
		if (in.nargs) {
			Operand *a = xmalloc((size_t)in.nargs * sizeof *a);
			memcpy(a, in.args, (size_t)in.nargs * sizeof *a);
			in.args = a;
			VPUSH(copies, a);
		}
		VPUSH(code, in);
	}
	for (int pass = 0; pass < 2; pass++) {
		for (size_t i = 0; i < code.n; i++) {
			const Instr *in = &code.v[i];
			n[4 * pass] += 1;
			n[4 * pass + 1] += in->op == OpResume;
			n[4 * pass + 2] += in->op == OpIGoto;
			n[4 * pass + 3] += in->op == OpSetLabel;
		}
		if (pass)
			break;
		/* resume of a call: the nearest call before it with its handle */
		for (size_t i = 0; i < code.n; i++) {
			Instr *r = &code.v[i];
			if (r->op != OpResume)
				continue;
			for (size_t j = i; j-- > 0;) {
				const Instr *in = &code.v[j];
				if (in->op != OpCall || in->h != r->h)
					continue;
				if (callee(c, in, false).results == CR_AT_MOST_ONE) {
					Instr g = {0};
					g.op = OpGoto, g.l1 = r->l2, g.line = r->line, g.file = r->file, g.src = r->src;
					*r = g;
				}
				break;
			}
		}
		compile_optimise(&code);
	}
	for (size_t i = 0; i < copies.n; i++)
		free(copies.v[i]);
	free(copies.v);
	free(code.v);
}

/* calls_note notes a call's callee and verdict, and a resume's: its
 * call's, the nearest call before it with its handle. */
static void calls_note(const Calls *c, const InstrVec *code, size_t k, Buf *out) {
	const Instr *in = &code->v[k];
	if (in->op == OpResume) {
		size_t j = k;
		while (j-- > 0 && !(code->v[j].op == OpCall && code->v[j].h == in->h))
			;
		if (j == (size_t)-1)
			return;
		in = &code->v[j];
	} else if (in->op != OpCall)
		return;
	Callee ce = callee(c, in, false);
	bufprintf(out, " | %s%s%s%s %s", ckname[ce.kind], ce.name ? ":" : "", ce.name ? ce.name : "",
		ce.bystring ? " bystring" : "", crname[ce.results]);
	if (ce.kind == CK_PROC && ccall(c, ce.proc))
		bufputs(out, " ccall");
}

static void calls_summary(const Calls *c, Buf *out) {
	long n[2][CK_NKINDS] = {{0}}, res[2][4] = {{0}}, nresumed = 0, rres[2][4] = {{0}}, bystring = 0, ncall = 0;
	long tocproc = 0, tocproccc = 0, sim[8] = {0};
	for (size_t k = 0; k < c->nprocs; k++) {
		const InstrVec *code = &c->procs[k]->code;
		for (size_t i = 0; i < code->n; i++) {
			if (code->v[i].op != OpCall)
				continue;
			ncall++;
			bool r = resumed(code, i);
			nresumed += r;
			for (int h = 0; h < 2; h++) {
				Callee ce = callee(c, &code->v[i], h);
				n[h][ce.kind]++, res[h][ce.results]++;
				if (r)
					rres[h][ce.results]++;
				if (!h) {
					bystring += ce.bystring;
					if (ce.kind == CK_PROC) {
						tocproc++;
						tocproccc += ccall(c, ce.proc);
					}
				}
			}
		}
		simulate(c, c->procs[k], sim);
	}
	long ns = 0, ncc = 0, nsw = 0, nun = 0;
	for (size_t k = 0; k < c->nprocs; k++)
		ns += c->suspends[k], ncc += ccall(c, (int)k), nsw += c->switches[k], nun += c->reachunknown[k];
	const char *mode[2] = {"as Icon", "no variable() hole"};
	bufprintf(out, "# step 3a, calls (static): %ld call instructions; procedures %zu, suspending %ld, "
		       "reaching @ %ld, reaching a callee not known %ld, C-callable %ld\n",
		ncall, c->nprocs, ns, nsw, nun, ncc);
	for (int h = 0; h < 2; h++) {
		bufprintf(out, "# callees, %s:", mode[h]);
		for (int k = 0; k < CK_NKINDS; k++)
			bufprintf(out, " %s %ld", ckname[k], n[h][k]);
		bufprintf(out, "; results:");
		for (int r = 0; r < 4; r++)
			bufprintf(out, " %s %ld", crname[r], res[h][r]);
		bufprintf(out, "; of the %ld resumed:", nresumed);
		for (int r = 0; r < 4; r++)
			bufprintf(out, " %s %ld", crname[r], rres[h][r]);
		bufputc(out, '\n');
	}
	bufprintf(out, "# by string, constant: %ld; calls of procedures %ld, of C-callable ones %ld\n", bystring, tocproc,
		tocproccc);
	bufprintf(out, "# resumes made jumps where at most one result, optimised again: instructions %ld -> %ld, "
		       "resume %ld -> %ld, igoto %ld -> %ld, setlabel %ld -> %ld\n",
		sim[0], sim[4], sim[1], sim[5], sim[2], sim[6], sim[3], sim[7]);
}

/* ------------------------------------------------------------------ */
/* Step 3c: types (design.md, "Proposed (Sean, 2026-12-10): `infer`",
 * measure 1), over the VM code of the whole program, as iconc infers
 * them in kind if not in detail: a type is a set of kinds (integers,
 * small and large, one kind), records told apart by their type; every
 * variable has one type for the whole run, but for locals, which are
 * &null on entry unless a definite-assignment analysis over the code
 * finds them assigned on every path to a use; structures' elements
 * one type for each sort (all lists' elements, all tables' keys and
 * values, all sets' members, each field name), globals and procedures'
 * results one each, iterated to a fixed point. */

enum {
	TY_NULL = 1 << 0, TY_INT = 1 << 1, TY_REAL = 1 << 2, TY_STR = 1 << 3, TY_CSET = 1 << 4,
	TY_USET = 1 << 5, TY_KSET = 1 << 6, TY_LIST = 1 << 7, TY_TABLE = 1 << 8, TY_SET = 1 << 9,
	TY_REC = 1 << 10, TY_PROC = 1 << 11, TY_FN = 1 << 12, TY_RECTYPE = 1 << 13, TY_COEXP = 1 << 14,
	TY_FILE = 1 << 15, TY_EXT = 1 << 16, TY_NKINDS = 17, TY_ALL = (1 << 17) - 1,
	TY_CHARS = TY_STR | TY_CSET | TY_USET, /* what converts to a string, with numbers */
	TY_NUM = TY_INT | TY_REAL,
};
/* one letter per kind, as the report and censusjoin.awk write them */
static const char tyletter[TY_NKINDS + 1] = "nirscuklt$RpfTCFx";

/* Lists, tables and sets are told apart by where they are made (iconc's
 * way): the instruction that makes one is its site, each site with its
 * own pools (a list's elements; a table's keys and values; a set's
 * members). NSITES - 1 is every site past the others, and where a
 * structure is made unseen (a function called by string). */
enum { SITEW = 8, NSITES = SITEW * 64, STRUCTS = TY_LIST | TY_TABLE | TY_SET };
/* Record types likewise, by index: NRECS - 1 is every one past the others. */
enum { RECW = 4, NRECS = RECW * 64 };
enum { MAXARGS = 64 }; /* a call's arguments, as the analysis follows them */

typedef struct Ty {
	uint32_t k;
	uint64_t rec[RECW];   /* TY_REC: the record types, by index */
	uint64_t site[SITEW]; /* TY_LIST, TY_TABLE, TY_SET: the sites, by index */
} Ty;

#define ALLW {~(uint64_t)0, ~(uint64_t)0, ~(uint64_t)0, ~(uint64_t)0, ~(uint64_t)0, ~(uint64_t)0, ~(uint64_t)0, ~(uint64_t)0}
#define ALLR {~(uint64_t)0, ~(uint64_t)0, ~(uint64_t)0, ~(uint64_t)0}
static const Ty tynone = {0, {0}, {0}}, tyany = {TY_ALL, ALLR, ALLW};

/* ty: a type of kinds k, any record type and any site */
static Ty ty(uint32_t k) {
	Ty v = {k, {0}, {0}};
	if (k & TY_REC)
		memset(v.rec, 0xff, sizeof v.rec);
	if (k & STRUCTS)
		memset(v.site, 0xff, sizeof v.site);
	return v;
}

/* tysite: a structure of kind k made at site s */
static Ty tysite(uint32_t k, int s) {
	Ty v = {k, {0}, {0}};
	v.site[s / 64] = (uint64_t)1 << (s % 64);
	return v;
}

static bool tyor(Ty *d, Ty s) {
	bool changed = (d->k | s.k) != d->k;
	d->k |= s.k;
	for (int w = 0; w < RECW; w++) {
		changed |= (d->rec[w] | s.rec[w]) != d->rec[w];
		d->rec[w] |= s.rec[w];
	}
	for (int w = 0; w < SITEW; w++) {
		changed |= (d->site[w] | s.site[w]) != d->site[w];
		d->site[w] |= s.site[w];
	}
	return changed;
}
static Ty tyu(Ty a, Ty b) {
	tyor(&a, b);
	return a;
}

/* nextsite: the first site of v from s on, or -1 */
static int nextsite(const Ty *v, int s) {
	for (int w = s / 64; w < SITEW; w++) {
		uint64_t b = v->site[w] & (s > w * 64 ? ~(uint64_t)0 << (s % 64) : ~(uint64_t)0);
		if (b)
			return w * 64 + __builtin_ctzll(b);
	}
	return -1;
}
#define EACHSITE(v, s) for (int s = nextsite(&(v), 0); s >= 0; s = s + 1 < NSITES ? nextsite(&(v), s + 1) : -1)

/* Where an assignment through a variable can go. */
enum { RF_KW = 8, RF_ANY = 16 };
typedef struct Refs {
	uint32_t f;
	Ty cont;           /* lists' elements and tables' values, by the structures' type */
	VEC(int) fields;   /* field names, by index */
	VEC(Operand) vars; /* locals and globals */
} Refs;

typedef struct PTypes {
	Ty *loc, *tmp;
	Refs *refs; /* by temporary */
	Ty ret;
	Refs retref;    /* a result that is a variable: a global's, or an element's */
	uint64_t **da;  /* by instruction: the locals definitely assigned before it, then the globals that start null */
	int words;
} PTypes;

typedef struct Types {
	const Prog *prog;
	const Calls *calls;
	Ty *glob;
	PTypes *p; /* as calls->procs */
	Ty *elist, *tkey, *tval, *setm; /* by site */
	StrMap siteidx;                 /* SiteKey -> site + 1 */
	int nsites;
	Ty coval, trans;
	VEC(Ty) field;  /* by slot: each record type's fields, in order */
	StrMap recidx;  /* RecordType * -> index + 1 */
	int nrec;
	const RecordType **rts; /* by index */
	int *fbase;     /* by index: its first field's slot */
	bool *escaped; /* by global: a procedure, function or record constructor that is a value */
	int *trk;        /* by global: its index + 1 among those that start null (0: not one) */
	int ntrk;
	bool noerrconv;  /* no &error in the program: errors are not failures */
	bool iconc;      /* string invocation reaches only what is declared invocable, as iconc has it */
	bool changed;
} Types;

static Ty tyrec(Types *t, const RecordType *r) {
	uintptr_t i = (uintptr_t)strmap_get(&t->recidx, (const char *)&r, sizeof r);
	int b = i && i - 1 < NRECS - 1 ? (int)(i - 1) : NRECS - 1;
	Ty v = {TY_REC, {0}, {0}};
	v.rec[b / 64] = (uint64_t)1 << (b % 64);
	return v;
}

static Ty tyval(Types *t, const Value *v) {
	switch (v->kind) {
	case V_NULL: return ty(TY_NULL);
	case V_INT: case V_BIG: return ty(TY_INT);
	case V_REAL: return ty(TY_REAL);
	case V_STRING: return ty(TY_STR);
	case V_CSET: return ty(TY_CSET);
	case V_USET: return ty(TY_USET);
	case V_BUILTIN: return ty(TY_FN);
	case V_PROC: return ty(TY_PROC);
	case V_RECORD: (void)t; return ty(TY_RECTYPE);
	}
	return tyany;
}

static bool hasrec(Ty x, int r) {
	int b = r < NRECS - 1 ? r : NRECS - 1;
	return x.rec[b / 64] >> (b % 64) & 1;
}

/* fieldsof: what field name (NULL: any field) of a record of x holds,
 * its slots added to r if r */
static Ty fieldsof(Types *t, Ty x, const char *name, Refs *r) {
	Ty v = tynone;
	if (!(x.k & TY_REC))
		return v;
	for (int q = 0; q < t->nrec; q++) {
		if (!hasrec(x, q))
			continue;
		const RecordType *rt = t->rts[q];
		for (size_t j = 0; j < rt->fields.n; j++) {
			if (name && strcmp(rt->fields.v[j], name))
				continue;
			int s = t->fbase[q] + (int)j;
			tyor(&v, t->field.v[s]);
			if (r) {
				size_t m = 0;
				while (m < r->fields.n && r->fields.v[m] != s)
					m++;
				if (m == r->fields.n)
					VPUSH(r->fields, s);
			}
		}
	}
	return v;
}

static void grow(Types *t, Ty *d, Ty s) {
	if (tyor(d, s))
		t->changed = true;
}

/* siteof: the site of the structure made at instruction i of procedure
 * k (sub tells apart two made there; i SIZE_MAX: a procedure's list of
 * extra arguments); k -1: not known */
static int siteof(Types *t, int k, size_t i, int sub) {
	if (k < 0)
		return NSITES - 1;
	struct { int k, sub; size_t i; } key = {k, sub, i};
	uintptr_t s = (uintptr_t)strmap_get(&t->siteidx, (const char *)&key, sizeof key);
	if (!s) {
		s = t->nsites < NSITES - 1 ? (uintptr_t)++t->nsites : NSITES;
		strmap_put(&t->siteidx, (const char *)&key, sizeof key, (void *)s);
	}
	return (int)s - 1;
}

/* pooled: the union of pool p over the sites of x */
static Ty pooled(const Ty *p, Ty x) {
	Ty v = tynone;
	EACHSITE(x, s)
		tyor(&v, p[s]);
	return v;
}

/* fill: grows pool p at the sites of x by v */
static void fill(Types *t, Ty *p, Ty x, Ty v) {
	EACHSITE(x, s)
		grow(t, &p[s], v);
}

/* sitesof: x's sites, as a structure of kind k */
static Ty sitesof(uint32_t k, Ty x) {
	Ty v = tynone;
	if (x.k & STRUCTS) {
		v.k = k;
		memcpy(v.site, x.site, sizeof v.site);
	}
	return v;
}

/* mergeref adds s to r, and says whether r changed */
static bool mergeref(Refs *r, const Refs *s) {
	bool changed = false;
	if ((r->f | s->f) != r->f)
		r->f |= s->f, changed = true;
	changed |= tyor(&r->cont, s->cont);
	for (size_t i = 0; i < s->fields.n; i++) {
		size_t j = 0;
		while (j < r->fields.n && r->fields.v[j] != s->fields.v[i])
			j++;
		if (j == r->fields.n) {
			VPUSH(r->fields, s->fields.v[i]);
			changed = true;
		}
	}
	for (size_t i = 0; i < s->vars.n; i++) {
		size_t j = 0;
		while (j < r->vars.n && (r->vars.v[j].kind != s->vars.v[i].kind || r->vars.v[j].index != s->vars.v[i].index))
			j++;
		if (j == r->vars.n) {
			VPUSH(r->vars, s->vars.v[i]);
			changed = true;
		}
	}
	return changed;
}

/* addref adds s to r, part of the analysis's state */
static void addref(Types *t, Refs *r, const Refs *s) {
	if (mergeref(r, s))
		t->changed = true;
}

/* defined: local l is definitely assigned before instruction i of k */
static bool defined(const Types *t, int k, size_t i, int l) {
	const PTypes *pt = &t->p[k];
	return pt->da[i] && (pt->da[i][l / 64] >> (l % 64) & 1);
}

/* val: the type of operand o's value at instruction i of procedure k */
static Ty val(Types *t, int k, size_t i, Operand o) {
	switch (o.kind) {
	case ConstOp: return tyval(t, &t->prog->consts.v[o.index]);
	case GlobalOp: {
		Ty v = t->glob[o.index];
		if (t->trk[o.index] && !defined(t, k, i, t->calls->procs[k]->nlocals + t->trk[o.index] - 1))
			v.k |= TY_NULL; /* the null it starts with */
		return v;
	}
	case TempOp: return t->p[k].tmp[o.index];
	case LocalOp: {
		Ty v = t->p[k].loc[o.index];
		if (!defined(t, k, i, o.index))
			v.k |= TY_NULL;
		return v;
	}
	}
	return tynone;
}

static void set(Types *t, int k, Operand d, Ty v) {
	switch (d.kind) {
	case TempOp: grow(t, &t->p[k].tmp[d.index], v); break;
	case LocalOp: grow(t, &t->p[k].loc[d.index], v); break;
	case GlobalOp: grow(t, &t->glob[d.index], v); break;
	}
}

/* refof: the variables operand o may be */
static Refs refof(Types *t, int k, Operand o) {
	Refs r = {0};
	if (o.kind == LocalOp || o.kind == GlobalOp)
		VPUSH(r.vars, o);
	else if (o.kind == TempOp)
		r = t->p[k].refs[o.index]; /* shared: read only */
	return r;
}

static void setref(Types *t, int k, Operand d, Refs r) {
	if (d.kind == TempOp)
		addref(t, &t->p[k].refs[d.index], &r);
}

/* store: assign a value of type v through the variables r */
static void store(Types *t, int k, const Refs *r, Ty v) {
	for (size_t i = 0; i < r->vars.n; i++)
		set(t, k, r->vars.v[i], v);
	Ty c = r->f & RF_ANY ? tyany : r->cont;
	if (c.k & TY_LIST)
		fill(t, t->elist, c, v);
	if (c.k & TY_TABLE)
		fill(t, t->tval, c, v);
	for (size_t i = 0; i < r->fields.n; i++)
		grow(t, &t->field.v[r->fields.v[i]], v);
	if (r->f & RF_ANY)
		for (size_t i = 0; i < t->field.n; i++)
			grow(t, &t->field.v[i], v);
	if (r->f & RF_ANY)
		for (size_t g = 0; g < t->prog->globals.n; g++)
			grow(t, &t->glob[g], v);
}

static void assignto(Types *t, int k, Operand d, Ty v) {
	if (d.kind == TempOp)
		store(t, k, &t->p[k].refs[d.index], v);
	else
		set(t, k, d, v);
}

/* arith: + - * / % ^ of a and b */
static Ty arith(Ty a, Ty b) {
	bool ai = a.k & (TY_INT | TY_CHARS), bi = b.k & (TY_INT | TY_CHARS);
	bool ar = a.k & (TY_REAL | TY_CHARS), br = b.k & (TY_REAL | TY_CHARS);
	return ty((ai && bi ? TY_INT : 0) | (ar || br ? TY_REAL : 0));
}

static Ty numeric(Ty a) { return ty((a.k & TY_INT ? TY_INT : 0) | (a.k & TY_REAL ? TY_REAL : 0) | (a.k & TY_CHARS ? TY_NUM : 0)); }

static Ty setop(Ty a, Ty b) {
	uint32_t u = a.k | b.k, r = 0;
	if (u & TY_SET)
		r |= TY_SET;
	if (u & ~TY_SET)
		r |= (u & (TY_USET | TY_KSET)) | TY_CSET;
	return ty(r);
}

/* elems: what !x or ?x produces from x; refs where they are variables */
static Ty elems(Types *t, int k, Ty x, Operand xo, Refs *r) {
	Ty v = tynone;
	if (x.k & TY_LIST) {
		v = tyu(v, pooled(t->elist, x));
		tyor(&r->cont, sitesof(TY_LIST, x));
	}
	if (x.k & TY_TABLE) {
		v = tyu(v, pooled(t->tval, x));
		tyor(&r->cont, sitesof(TY_TABLE, x));
	}
	if (x.k & TY_SET)
		v = tyu(v, pooled(t->setm, x));
	if (x.k & TY_REC)
		v = tyu(v, fieldsof(t, x, NULL, r));
	if (x.k & (TY_CHARS | TY_NUM | TY_KSET | TY_FILE)) {
		v.k |= TY_STR;
		Refs s = refof(t, k, xo); /* a substring: assigned, the variable stays a string */
		for (size_t i = 0; i < s.vars.n; i++)
			VPUSH(r->vars, s.vars.v[i]);
	}
	if (x.k & TY_COEXP)
		v = tyu(v, tyu(t->coval, t->trans));
	return v;
}

static Ty keyword(const char *name) {
	static const struct { const char *name; uint32_t k; } kws[] = {
		{"&pos", TY_INT}, {"&subject", TY_STR}, {"&random", TY_INT}, {"&time", TY_INT}, {"&clock", TY_STR},
		{"&date", TY_STR}, {"&dateline", TY_STR}, {"&host", TY_STR}, {"&version", TY_STR}, {"&progname", TY_STR},
		{"&file", TY_STR}, {"&errortext", TY_STR}, {"&features", TY_STR}, {"&input", TY_FILE},
		{"&output", TY_FILE}, {"&errout", TY_FILE}, {"&error", TY_INT}, {"&errornumber", TY_INT},
		{"&trace", TY_INT}, {"&level", TY_INT}, {"&line", TY_INT}, {"&pid", TY_INT}, {"&dump", TY_INT},
		{"&collections", TY_INT}, {"&regions", TY_INT}, {"&storage", TY_INT}, {"&allocated", TY_INT},
		{"&x", TY_INT}, {"&y", TY_INT}, {"&row", TY_INT}, {"&col", TY_INT}, {"&interval", TY_INT},
		{"&current", TY_COEXP}, {"&source", TY_COEXP}, {"&main", TY_COEXP}, {"&kset", TY_KSET},
		{"&control", TY_NULL}, {"&shift", TY_NULL}, {"&meta", TY_NULL}, {"&window", TY_FILE | TY_NULL},
	};
	for (size_t i = 0; i < sizeof kws / sizeof kws[0]; i++)
		if (!strcmp(kws[i].name, name))
			return ty(kws[i].k);
	return tyany; /* &errorvalue, &event*, ... */
}

/* oper: the result of operator name applied to operands of types a (args,
 * where known: the operands, at instruction i of procedure k, for the
 * variables a result may be); r, where it is a variable */
static Ty oper(Types *t, int k, size_t i, const char *name, const Operand *args, const Ty *a, int n, Refs *r) {
	const Operand none = {NoOperand, 0}, *arg0 = args && n > 0 ? &args[0] : &none;
	Ty a0 = n > 0 ? a[0] : tynone, a1 = n > 1 ? a[1] : tynone;
	if (name[0] == '&') {
		r->f |= RF_KW;
		return keyword(name);
	}
#define IS(s) (!strcmp(name, s))
	if (IS("+") || IS("-") || IS("*") || IS("/") || IS("%") || IS("^"))
		return arith(a0, a1);
	if (IS("u-") || IS("u+"))
		return numeric(a0);
	if (IS("u*"))
		return ty(TY_INT);
	if (IS("<") || IS("<=") || IS(">") || IS(">=") || IS("=") || IS("~="))
		return numeric(a1);
	if (IS("<<") || IS("<<=") || IS(">>") || IS(">>=") || IS("==") || IS("~==") || IS("||") || IS("u="))
		return ty(TY_STR);
	if (IS("===") || IS("~==="))
		return a1;
	if (IS("|||")) /* a new list, sharing the operands' pools: sound, as copy */
		return tyu(sitesof(TY_LIST, a0), sitesof(TY_LIST, a1));
	if (IS("++") || IS("--") || IS("**")) {
		Ty v = setop(a0, a1);
		if (v.k & TY_SET) /* members of either */
			memset(v.site, 0, sizeof v.site), tyor(&v, tyu(sitesof(TY_SET, a0), sitesof(TY_SET, a1)));
		return v;
	}
	if (IS("u~"))
		return setop(a0, tynone);
	if (IS("u!"))
		return elems(t, k, a0, *arg0, r);
	if (IS("u?")) {
		Ty v = elems(t, k, a0, *arg0, r);
		if (a0.k & TY_NUM)
			v.k |= TY_NUM, v.k &= a0.k & TY_CHARS ? ~0u : ~(uint32_t)TY_STR;
		return v;
	}
	if (IS("u/") || IS("u\\")) {
		Refs s = refof(t, k, *arg0);
		mergeref(r, &s);
		return a0;
	}
	if (IS("u."))
		return a0;
	if (IS("u^"))
		return ty(TY_COEXP);
	if (IS("[]") || IS("[].")) {
		Ty v = elems(t, k, a0, *arg0, r);
		if (a0.k & TY_TABLE)
			fill(t, t->tkey, sitesof(TY_TABLE, a0), a1);
		if (IS("[]."))
			r->f = 0, r->vars.n = 0, r->cont = tynone;
		return v;
	}
	if (IS("[:]") || IS("[:]."))
		return tyu(a0.k & TY_LIST ? sitesof(TY_LIST, a0) : tynone, ty(a0.k & (TY_CHARS | TY_NUM) ? TY_STR : 0));
	if (IS("[...]")) {
		int s = siteof(t, k, i, 0);
		for (int j = 0; j < n; j++)
			grow(t, &t->elist[s], a[j]);
		return tysite(TY_LIST, s);
	}
	if (IS("limit")) /* a limitation's limit, checked */
		return ty(TY_INT);
	if (IS("to"))
		return ty(TY_INT | ((a0.k | a1.k | (n > 2 ? a[2].k : 0)) & (TY_REAL | TY_CHARS) ? TY_REAL : 0));
#undef IS
	return tyany; /* with, stepenter, the assignments */
}

/* func: the result of built-in function name applied to arguments of
 * types a, and what it stores in structures */
static Ty func(Types *t, int k, size_t i, const char *name, const Ty *args, int n, Refs *r) {
	Ty a[MAXARGS] = {{0, {0}, {0}}};
	n = n < MAXARGS ? n : MAXARGS;
	for (int j = 0; j < n; j++)
		a[j] = args[j];
#define IS(s) (!strcmp(name, s))
	static const char *const strs[] = {"image", "type", "string", "char", "map", "repl", "left", "right", "center",
		"trim", "detab", "entab", "getenv", "read", "reads", "name", "function", "uchar", "sha256", "uimage", "tab",
		"move", NULL};
	static const char *const ints[] = {"integer", "ord", "iand", "ior", "ixor", "ishift", "icom", "args", "system",
		"seq", "find", "upto", "many", "match", "any", "bal", "pos", "where", "uord", "uwidth", "gnext", "gprev",
		"unext", "uprev", "serial", NULL};
	static const char *const reals[] = {"real", "sqrt", "exp", "log", "sin", "cos", "tan", "asin", "acos", "atan",
		"dtor", "rtod", NULL};
	static const char *const nulls[] = {"display", "collect", "delay", "errorclear", "remove", "rename", "chdir",
		NULL};
	static const char *const none[] = {"runerr", "stop", "exit", "WinButton", "WinColorDialog", "WinEditRegion",
		"WinFontDialog", "WinMenuBar", "WinOpenDialog", "WinPlayMedia", "WinSaveDialog", "WinScrollBar",
		"WinSelectDialog", NULL}; /* they never return (the Win ones: unsupported, an error) */
	static const char *const windows[] = {"Active", "Alert", "Clip", "Clone", "CopyArea", "Couple", "DrawArc",
		"DrawCircle", "DrawCurve", "DrawLine", "DrawPoint", "DrawPolygon", "DrawRectangle", "DrawSegment",
		"DrawString", "EraseArea", "FillArc", "FillCircle", "FillPolygon", "FillRectangle", "FreeColor", "GotoRC",
		"GotoXY", "Lower", "Raise", "Uncouple", "WFlush", "WSync", "Pattern", NULL};
	static const char *const attrs[] = {"Fg", "Bg", "Font", "ColorValue", "PaletteChars", "PaletteColor",
		"PaletteKey", "WDefault", "Color", "WAttrib", "fattrib", NULL};
	if (named(none, name))
		return tynone;
	if (named(windows, name))
		return ty(TY_FILE);
	if (named(attrs, name))
		return ty(TY_STR | TY_INT | TY_REAL | TY_NULL);
	if (IS("ReadImage") || IS("DrawImage") || IS("WriteImage"))
		return ty(TY_FILE | TY_INT | TY_NULL);
	if (IS("TextWidth") || IS("NewColor") || IS("QueryPointer") || IS("ufull"))
		return ty(TY_INT);
	if (IS("Pixel") || IS("Event"))
		return ty(TY_INT | TY_STR);
	if (IS("Pending")) {
		int s = siteof(t, k, i, 0);
		grow(t, &t->elist[s], ty(TY_INT | TY_STR));
		return tysite(TY_LIST, s);
	}
	if (IS("getch") || IS("getche") || IS("umember") || IS("uvalid"))
		return ty(TY_STR);
	if (IS("kbhit"))
		return ty(TY_NULL);
	if (named(strs, name))
		return ty(TY_STR);
	if (named(ints, name))
		return ty(TY_INT);
	if (named(reals, name))
		return ty(TY_REAL);
	if (named(nulls, name))
		return ty(TY_NULL);
	if (IS("abs") || IS("numeric"))
		return numeric(a[0]);
	if (IS("cset"))
		return ty(TY_CSET);
	if (IS("uset"))
		return ty(TY_USET);
	if (IS("kset") || IS("prefix"))
		return ty(TY_KSET);
	if (IS("open") || IS("flush") || IS("seek"))
		return ty(TY_FILE);
	if (IS("close"))
		return ty(TY_FILE | TY_INT);
	if (IS("write") || IS("writes"))
		return ty((n ? a[n - 1].k : 0) | TY_STR | TY_NULL | TY_FILE);
	if (IS("copy"))
		return a[0];
	if (IS("delete"))
		return a[0];
	if (IS("member"))
		return n > 1 ? a[1] : tynone; /* member(X): an error */
	if (IS("get") || IS("pop") || IS("pull"))
		return pooled(t->elist, sitesof(TY_LIST, a[0]));
	if (IS("put") || IS("push")) {
		Ty l = sitesof(TY_LIST, a[0]);
		for (int j = 1; j < n; j++)
			fill(t, t->elist, l, a[j]);
		if (n < 2)
			fill(t, t->elist, l, ty(TY_NULL));
		return a[0];
	}
	if (IS("insert")) {
		Ty x1 = n > 1 ? a[1] : ty(TY_NULL), x2 = n > 2 ? a[2] : ty(TY_NULL);
		fill(t, t->tkey, sitesof(TY_TABLE, a[0]), x1);
		fill(t, t->tval, sitesof(TY_TABLE, a[0]), x2);
		fill(t, t->setm, sitesof(TY_SET, a[0]), x1);
		fill(t, t->elist, sitesof(TY_LIST, a[0]), x2); /* insert(L, i, x), as Unicon's */
		return a[0];
	}
	if (IS("list")) {
		int s = siteof(t, k, i, 0);
		grow(t, &t->elist[s], n > 1 ? a[1] : ty(TY_NULL));
		return tysite(TY_LIST, s);
	}
	if (IS("table")) {
		int s = siteof(t, k, i, 0);
		grow(t, &t->tval[s], n > 0 ? a[0] : ty(TY_NULL));
		return tysite(TY_TABLE, s);
	}
	if (IS("set")) {
		int s = siteof(t, k, i, 0);
		for (int j = 0; j < n; j++) {
			Ty m = a[j];
			if (m.k & TY_LIST) /* set(L): L's elements */
				m.k &= ~(uint32_t)TY_LIST, m = tyu(m, pooled(t->elist, sitesof(TY_LIST, a[j])));
			grow(t, &t->setm[s], m);
		}
		return tysite(TY_SET, s);
	}
	if (IS("sort") || IS("sortf")) {
		int s = siteof(t, k, i, 0);
		Ty e = pooled(t->elist, sitesof(TY_LIST, a[0]));
		e = tyu(e, pooled(t->setm, sitesof(TY_SET, a[0])));
		if (a[0].k & TY_TABLE) { /* [key, value] lists (modes 1 and 2); keys and values (3 and 4) */
			Ty tab = sitesof(TY_TABLE, a[0]), kv = tyu(pooled(t->tkey, tab), pooled(t->tval, tab));
			int p = siteof(t, k, i, 1);
			grow(t, &t->elist[p], kv);
			e = tyu(e, tyu(kv, tysite(TY_LIST, p)));
		}
		e = tyu(e, fieldsof(t, a[0], NULL, NULL));
		grow(t, &t->elist[s], e);
		return tysite(TY_LIST, s);
	}
	if (IS("key")) /* a table's keys; a list's indices, as Unicon's */
		return tyu(pooled(t->tkey, sitesof(TY_TABLE, a[0])), ty(TY_INT));
	if (IS("proc"))
		return ty(TY_PROC | TY_FN | TY_RECTYPE);
	if (IS("loadfunc"))
		return ty(TY_FN);
	if (IS("reverse"))
		return tyu(ty(a[0].k & ~(uint32_t)STRUCTS ? TY_STR : 0), sitesof(TY_LIST, a[0]));
	if (IS("variable")) {
		r->f |= RF_ANY;
		return tyany;
	}
#undef IS
	return tyany;
}

/* callproc: a call of procedure q with arguments of types a */
static Ty callproc(Types *t, int q, const Ty *a, int n, Refs *r) {
	int s = siteof(t, q, SIZE_MAX, 0); /* its list of extra arguments */
	const Proc *p = t->calls->procs[q];
	PTypes *pt = &t->p[q];
	int fixed = p->variadic ? p->nparams - 1 : p->nparams;
	for (int j = 0; j < fixed; j++)
		grow(t, &pt->loc[j], j < n ? a[j] : ty(TY_NULL));
	if (p->variadic) {
		grow(t, &pt->loc[fixed], tysite(TY_LIST, s));
		for (int j = fixed; j < n; j++)
			grow(t, &t->elist[s], a[j]);
	}
	mergeref(r, &pt->retref);
	return pt->ret;
}

static Ty record(Types *t, const RecordType *rt, const Ty *a, int n) {
	uintptr_t q = (uintptr_t)strmap_get(&t->recidx, (const char *)&rt, sizeof rt);
	for (size_t j = 0; q && j < rt->fields.n; j++)
		grow(t, &t->field.v[t->fbase[q - 1] + (int)j], (int)j < n ? a[j] : ty(TY_NULL));
	return tyrec(t, rt);
}

/* callvalue: a call of v with arguments of types a (args: the operands,
 * where known) */
static Ty callvalue(Types *t, int k, size_t i, const Value *v, const Operand *args, const Ty *a, int n, Refs *r) {
	switch (v->kind) {
	case V_PROC: {
		uintptr_t q = (uintptr_t)strmap_get(&t->calls->procidx, (const char *)&v->proc, sizeof v->proc);
		return q ? callproc(t, (int)q - 1, a, n, r) : tyany;
	}
	case V_RECORD:
		return record(t, v->record, a, n);
	case V_BUILTIN:
		if (v->builtin->kind == BuiltinFunction || v->builtin->kind == BuiltinUnsupported)
			return func(t, k, i, v->builtin->name, a, n, r);
		if (v->builtin->kind == BuiltinOp)
			return oper(t, k, i, v->builtin->name, args, a, n, r);
		return tyany;
	default:
		return tyany;
	}
}

static Ty call(Types *t, int k, size_t i, const Instr *in, Refs *r) {
	Ty a[MAXARGS];
	int n = in->nargs < MAXARGS ? in->nargs : MAXARGS;
	const Operand *args = in->args;
	bool apply = in->fn && in->fn->kind == BuiltinApply;
	if (apply) { /* x ! L: L's elements (a record's fields), as many as may be */
		Ty l = in->nargs > 0 ? val(t, k, i, in->args[0]) : tynone, e = pooled(t->elist, sitesof(TY_LIST, l));
		e = tyu(e, fieldsof(t, l, NULL, NULL));
		n = MAXARGS, args = NULL;
		for (int j = 0; j < n; j++)
			a[j] = tyu(e, ty(TY_NULL));
	} else
		for (int j = 0; j < n; j++)
			a[j] = val(t, k, i, in->args[j]);
	Callee ce = callee(t->calls, in, false);
	if (ce.kind != CK_UNKNOWN && ce.kind != CK_HOLE) {
		const Value *v = opvalue(t->calls, in->x);
		if (ce.bystring) {
			uintptr_t g = (uintptr_t)strmap_get(&t->calls->byname, v->s, v->n);
			v = &t->prog->globals.v[g - 1];
		}
		return callvalue(t, k, i, v, args, a, n, r);
	}
	/* Not known: any procedure, function or record constructor that is
	 * a value, by the callee's type; an integer selects an argument; a
	 * string invokes anything. */
	Ty c = val(t, k, i, in->x), res = tynone;
	for (size_t g = 0; g < t->prog->globals.n; g++) {
		const Value *v = &t->prog->globals.v[g];
		bool may = (v->kind == V_PROC && (c.k & TY_PROC)) || (v->kind == V_BUILTIN && (c.k & TY_FN)) ||
			(v->kind == V_RECORD && (c.k & TY_RECTYPE));
		if (may && t->escaped[g])
			res = tyu(res, callvalue(t, k, i, v, args, a, n, r));
	}
	if (c.k & TY_INT)
		for (int j = 0; j < n; j++)
			res = tyu(res, a[j]);
	if ((c.k & TY_CHARS) && (!t->iconc || !t->prog->invocable)) {
		/* string invocation: of anything, operators and variable too */
		res = tyany;
		r->f |= RF_ANY;
	} else if (c.k & TY_CHARS) { /* as iconc: only what is declared invocable */
		for (size_t j = 0; j < t->prog->invocnames.n; j++) {
			const char *nm = t->prog->invocnames.v[j];
			uintptr_t g = (uintptr_t)strmap_get(&t->calls->byname, nm, strlen(nm));
			if (g)
				res = tyu(res, callvalue(t, k, i, &t->prog->globals.v[g - 1], args, a, n, r));
			else
				res = tyu(res, func(t, k, i, nm, a, n, r));
		}
	}
	/* other kinds: error 106, no result */
	return res;
}

static void step(Types *t, int k, size_t i) {
	const Instr *in = &t->calls->procs[k]->code.v[i];
	PTypes *pt = &t->p[k];
	Refs r = {0};
	switch (in->op) {
	case OpMove:
		set(t, k, in->dst, val(t, k, i, in->x));
		break;
	case OpMoveVar:
		set(t, k, in->dst, val(t, k, i, in->x));
		if (in->x.kind != TempOp || in->x.index != in->dst.index) /* refs shared: not with itself */
			setref(t, k, in->dst, refof(t, k, in->x));
		break;
	case OpAssign: {
		Ty v = val(t, k, i, in->x), d = val(t, k, i, in->dst);
		assignto(t, k, in->dst, v);
		if (in->fn && (!strcmp(in->fn->name, ":=:") || !strcmp(in->fn->name, "<->")))
			assignto(t, k, in->x, d);
		break;
	}
	case OpOper: {
		Ty v = tyany;
		if (in->fn && in->fn->kind == BuiltinField) {
			v = fieldsof(t, in->nargs > 0 ? val(t, k, i, in->args[0]) : tynone, in->fn->name, &r);
		} else if (in->fn)
		{
			Ty a[MAXARGS];
			int n = in->nargs < MAXARGS ? in->nargs : MAXARGS;
			for (int j = 0; j < n; j++)
				a[j] = val(t, k, i, in->args[j]);
			v = oper(t, k, i, in->fn->name, in->args, a, n, &r);
		}
		set(t, k, in->dst, v);
		setref(t, k, in->dst, r);
		break;
	}
	case OpCall: {
		Ty v = call(t, k, i, in, &r);
		set(t, k, in->dst, v);
		setref(t, k, in->dst, r);
		break;
	}
	case OpReturn: case OpSuspend:
		grow(t, &pt->ret, val(t, k, i, in->x));
		if (in->x.kind == GlobalOp || in->x.kind == TempOp) {
			Refs s = refof(t, k, in->x);
			Refs g = {0};
			g.f = s.f, g.cont = s.cont;
			for (size_t j = 0; j < s.vars.n; j++)
				if (s.vars.v[j].kind == GlobalOp)
					VPUSH(g.vars, s.vars.v[j]);
			for (size_t j = 0; j < s.fields.n; j++)
				VPUSH(g.fields, s.fields.v[j]);
			addref(t, &pt->retref, &g);
			free(g.vars.v), free(g.fields.v);
		}
		break;
	case OpCoRet:
		grow(t, &t->coval, val(t, k, i, in->x));
		break;
	case OpActivate:
		grow(t, &t->trans, in->nargs > 0 ? val(t, k, i, in->args[0]) : ty(TY_NULL));
		set(t, k, in->dst, tyu(t->coval, t->trans));
		break;
	case OpCreate:
		set(t, k, in->dst, ty(TY_COEXP));
		break;
	default:
		break;
	}
	free(r.vars.v), free(r.fields.v);
}

/* infallible: instruction in cannot fail, so its failure label is never
 * taken: operators that only produce a value or stop with an error,
 * fields, and an assignment straight to a local or global. Only where
 * errors are not converted to failure (noerrconv: the program never
 * names &error). */
static bool infallible(const Types *t, const Instr *in) {
	static const char *const ops[] = {"+", "-", "*", "/", "%", "^", "u-", "u+", "u*", "u.", "u^", "u~", "||",
		"|||", "++", "--", "**", "[...]", NULL};
	/* record constructors, and functions that succeed or stop with an
	 * error: never fail */
	static const char *const fns[] = {"list", "table", "set", "copy", "sort", "sortf", "put", "push", "insert",
		"delete", "image", "type", "write", "writes", "left", "right", "center", "repl", "reverse", "trim", "map",
		"detab", "entab", "char", "ord", "sqrt", "exp", "log", "sin", "cos", "tan", "asin", "acos", "atan", "dtor",
		"rtod", "abs", NULL};
	if (in->op == OpCall && !(in->fn && in->fn->kind == BuiltinApply)) {
		Callee ce = callee(t->calls, in, false);
		return ce.kind == CK_RECORD || (ce.kind == CK_FUNC && ce.name && named(fns, ce.name));
	}
	if (in->op == OpAssign)
		return !in->fn && (in->dst.kind == LocalOp || in->dst.kind == GlobalOp);
	if (in->op != OpOper || !in->fn)
		return false;
	return in->fn->kind == BuiltinField || (in->fn->kind == BuiltinOp && named(ops, in->fn->name));
}

/* definite: the definite-assignment analysis, over the whole program: by
 * instruction, the locals assigned on every path from the procedure's
 * entry (parameters from the start), and the globals that start null
 * (statics too) assigned at least once before, on every path from the
 * program's start. A global once assigned stays so, whatever runs
 * between: so a procedure starts with what every call that may reach it
 * had (main with none), a call of a known procedure goes on with what
 * that procedure has at every return and suspend (failing, at every
 * fail, where errors are not failures), and an initial
 * block's skip goes on with what the block assigns, unless it may call
 * a procedure (gcon-vm sets the flag first: a call back into the
 * procedure skips a block not yet run). */

static bool bitof(const uint64_t *v, int b) { return v[b / 64] >> (b % 64) & 1; }
static void setbit(uint64_t *v, int b) { v[b / 64] |= (uint64_t)1 << (b % 64); }

/* transfers: instruction i of procedure k may run a procedure (a resume:
 * if its call, the nearest before it with its handle, may) */
static bool transfers(const Types *t, int k, size_t i) {
	const InstrVec *code = &t->calls->procs[k]->code;
	const Instr *in = &code->v[i];
	if (in->op == OpResume) {
		size_t j = i;
		while (j > 0 && !(code->v[j - 1].op == OpCall && code->v[j - 1].h == in->h))
			j--;
		if (j == 0)
			return true;
		in = &code->v[j - 1];
	}
	if (in->op == OpActivate)
		return true;
	if (in->op != OpCall)
		return false;
	Callee ce = callee(t->calls, in, false);
	return ce.kind != CK_FUNC && ce.kind != CK_OP && ce.kind != CK_RECORD;
}

/* oncecalls: for the once at instruction o of procedure k, whether its block
 * (what it reaches before its label) may run a procedure */
static bool oncecalls(const Types *t, int k, size_t o) {
	const Proc *p = t->calls->procs[k];
	size_t n = p->code.n, after = (size_t)p->code.v[o].l1;
	bool *seen = xcalloc(n + 1, 1), found = false;
	VEC(size_t) work = {0};
	if (o + 1 < n && o + 1 != after) {
		VPUSH(work, o + 1);
		seen[o + 1] = true;
	}
	while (work.n && !found) {
		size_t i = work.v[--work.n];
		const Instr *in = &p->code.v[i];
		if (transfers(t, k, i))
			found = true;
		size_t succ[3 + 64];
		int ns = 0;
		int32_t to[3];
		int nj = compile_jumps(in, to);
		if (nj == 2 && t->noerrconv && infallible(t, in))
			nj = 1;
		for (int j = 0; j < nj; j++)
			succ[ns++] = (size_t)to[j];
		if (compile_falls(in))
			succ[ns++] = i + 1;
		if (in->op == OpIGoto)
			for (size_t s = 0; s < n && ns < 3 + 64; s++)
				if (p->code.v[s].op == OpSetLabel && p->code.v[s].dst.index == in->x.index)
					succ[ns++] = (size_t)p->code.v[s].l1;
		if (in->op == OpIGoto && ns >= 3 + 64)
			found = true; /* too many to follow: say it may */
		for (int j = 0; j < ns; j++)
			if (succ[j] < n && succ[j] != after && !seen[succ[j]]) {
				seen[succ[j]] = true;
				VPUSH(work, succ[j]);
			}
	}
	free(work.v), free(seen);
	return found;
}

/* definite1: procedure k's analysis, from entry (globals, by tracked
 * index), with skip[o] what each once's skip adds (NULL: its skip not
 * taken), and sum the known procedures' summaries */
static void definite1(Types *t, int k, const uint64_t *entry, uint64_t **skip, uint64_t **sum, uint64_t **fsum) {
	const Proc *p = t->calls->procs[k];
	PTypes *pt = &t->p[k];
	size_t n = p->code.n;
	int nl = p->nlocals, w = pt->words = (nl + t->ntrk + 63) / 64 + 1;
	if (pt->da) {
		for (size_t i = 0; i <= n; i++)
			free(pt->da[i]);
		free(pt->da);
	}
	pt->da = xcalloc(n + 1, sizeof *pt->da);
	if (!n)
		return;
	uint64_t *out = xmalloc((size_t)w * sizeof *out);
	pt->da[0] = xcalloc((size_t)w, sizeof **pt->da);
	for (int l = 0; l < p->nparams; l++)
		setbit(pt->da[0], l);
	for (int g = 0; g < t->ntrk; g++)
		if (bitof(entry, g))
			setbit(pt->da[0], nl + g);
	for (bool changed = true; changed;) {
		changed = false;
		for (size_t i = 0; i < n; i++) {
			if (!pt->da[i])
				continue;
			const Instr *in = &p->code.v[i];
			int32_t to[2 + 1];
			int nj = compile_jumps(in, to);
			size_t succs[64];
			int ns = 0;
			bool gen[64] = {0};
			if (nj == 2 && t->noerrconv && infallible(t, in))
				nj = 1; /* the failure label: never */
			if (in->op == OpOnce && !skip[i])
				nj = 0; /* its skip: not taken, here */
			for (int j = 0; j < nj; j++)
				succs[ns] = (size_t)to[j], gen[ns++] = j == 0 && in->op != OpScanEnter;
			if (compile_falls(in) && i + 1 < n)
				succs[ns] = i + 1, gen[ns++] = true;
			Callee ce = {0};
			if (in->op == OpCall)
				ce = callee(t->calls, in, false);
			for (int s = 0; s < ns; s++) {
				memcpy(out, pt->da[i], (size_t)w * sizeof *out);
				if (gen[s]) {
					Operand d[2] = {in->dst, in->op == OpAssign && in->fn ? in->x : (Operand){NoOperand, 0}};
					for (int x = 0; x < 2; x++) {
						if (d[x].kind == LocalOp)
							setbit(out, d[x].index);
						else if (d[x].kind == GlobalOp && t->trk[d[x].index])
							setbit(out, nl + t->trk[d[x].index] - 1);
					}
					if (in->op == OpOnce && s < nj) /* its skip */
						for (int g = 0; g < t->ntrk; g++)
							if (bitof(skip[i], g))
								setbit(out, nl + g);
					if (in->op == OpCall && ce.kind == CK_PROC)
						for (int g = 0; g < t->ntrk; g++)
							if (bitof(sum[ce.proc], g))
								setbit(out, nl + g);
				} else if (s == 1 && in->op == OpCall && ce.kind == CK_PROC && t->noerrconv)
					for (int g = 0; g < t->ntrk; g++) /* its failure: the callee's at every fail */
						if (bitof(fsum[ce.proc], g))
							setbit(out, nl + g);
				size_t d = succs[s];
				if (!pt->da[d]) {
					pt->da[d] = xmalloc((size_t)w * sizeof **pt->da);
					memcpy(pt->da[d], out, (size_t)w * sizeof *out);
					changed = true;
					continue;
				}
				for (int x = 0; x < w; x++)
					if ((pt->da[d][x] & out[x]) != pt->da[d][x])
						pt->da[d][x] &= out[x], changed = true;
			}
			if (in->op == OpIGoto) /* to the label of any setlabel of its temporary */
				for (size_t s = 0; s < n; s++) {
					const Instr *sl = &p->code.v[s];
					if (sl->op != OpSetLabel || sl->dst.index != in->x.index)
						continue;
					size_t d = (size_t)sl->l1;
					if (!pt->da[d]) {
						pt->da[d] = xmalloc((size_t)w * sizeof **pt->da);
						memcpy(pt->da[d], pt->da[i], (size_t)w * sizeof *out);
						changed = true;
						continue;
					}
					for (int x = 0; x < w; x++)
						if ((pt->da[d][x] & pt->da[i][x]) != pt->da[d][x])
							pt->da[d][x] &= pt->da[i][x], changed = true;
				}
		}
	}
	free(out);
}

/* andglobals: ands into g the tracked globals of da (procedure k's
 * layout); says whether g changed */
static bool andglobals(const Types *t, int k, uint64_t *g, const uint64_t *da) {
	int nl = t->calls->procs[k]->nlocals;
	bool changed = false;
	for (int j = 0; j < t->ntrk; j++)
		if (bitof(g, j) && !bitof(da, nl + j))
			g[j / 64] &= ~((uint64_t)1 << (j % 64)), changed = true;
	return changed;
}

static void definite(Types *t) {
	const Calls *c = t->calls;
	size_t np = c->nprocs;
	int gw = (t->ntrk + 63) / 64 + 1;
	uint64_t **entry = xcalloc(np + 1, sizeof *entry), **sum = xcalloc(np + 1, sizeof *sum);
	uint64_t **fsum = xcalloc(np + 1, sizeof *fsum); /* at every fail */
	uint64_t ***skip = xcalloc(np + 1, sizeof *skip);
	bool *reached = xcalloc(np + 1, 1); /* by unknown calls: escaped, or invocable by string */
	int mainq = -1;
	for (size_t k = 0; k < np; k++) {
		entry[k] = xmalloc((size_t)gw * sizeof **entry), sum[k] = xmalloc((size_t)gw * sizeof **sum);
		memset(entry[k], 0xff, (size_t)gw * sizeof **entry), memset(sum[k], 0xff, (size_t)gw * sizeof **sum);
		fsum[k] = xmalloc((size_t)gw * sizeof **fsum);
		memset(fsum[k], 0xff, (size_t)gw * sizeof **fsum);
		skip[k] = xcalloc(c->procs[k]->code.n + 1, sizeof **skip);
	}
	for (size_t g = 0; g < t->prog->globals.n; g++) {
		const Value *v = &t->prog->globals.v[g];
		if (v->kind != V_PROC)
			continue;
		uintptr_t q = (uintptr_t)strmap_get(&c->procidx, (const char *)&v->proc, sizeof v->proc);
		if (!q)
			continue;
		if (t->escaped[g] || !t->prog->invocable || t->prog->invocable[g])
			reached[q - 1] = true;
		if ((int)g == t->prog->main)
			mainq = (int)q - 1;
	}
	if (mainq >= 0)
		memset(entry[mainq], 0, (size_t)gw * sizeof **entry);
	uint64_t *ne = xmalloc((size_t)np * (size_t)gw * sizeof *ne + 8);
	for (bool changed = true; changed;) {
		changed = false;
		for (size_t k = 0; k < np; k++) {
			const Proc *p = c->procs[k];
			/* first, each once's block alone, for what its skip adds */
			bool any = false;
			for (size_t i = 0; i < p->code.n; i++) {
				free(skip[k][i]), skip[k][i] = NULL;
				any |= p->code.v[i].op == OpOnce;
			}
			if (any) {
				definite1(t, (int)k, entry[k], skip[k], sum, fsum);
				for (size_t i = 0; i < p->code.n; i++) {
					if (p->code.v[i].op != OpOnce)
						continue;
					skip[k][i] = xcalloc((size_t)gw, sizeof ***skip);
					const uint64_t *at = t->p[k].da[p->code.v[i].l1];
					if (at && !oncecalls(t, (int)k, i))
						for (int g = 0; g < t->ntrk; g++)
							if (bitof(at, p->nlocals + g))
								setbit(skip[k][i], g);
				}
			}
			definite1(t, (int)k, entry[k], skip[k], sum, fsum);
		}
		/* summaries: at every return and suspend */
		for (size_t k = 0; k < np; k++) {
			const Proc *p = c->procs[k];
			for (size_t i = 0; i < p->code.n; i++) {
				int op = p->code.v[i].op;
				if ((op == OpReturn || op == OpSuspend) && t->p[k].da[i])
					changed |= andglobals(t, (int)k, sum[k], t->p[k].da[i]);
				if (op == OpFail && t->p[k].da[i])
					changed |= andglobals(t, (int)k, fsum[k], t->p[k].da[i]);
			}
		}
		/* entries: what every call that may reach a procedure had */
		memset(ne, 0xff, (size_t)np * (size_t)gw * sizeof *ne);
		for (size_t k = 0; k < np; k++) {
			const Proc *p = c->procs[k];
			for (size_t i = 0; i < p->code.n; i++) {
				const Instr *in = &p->code.v[i];
				if (in->op != OpCall || !t->p[k].da[i])
					continue;
				Callee ce = callee(c, in, false);
				if (ce.kind == CK_PROC)
					andglobals(t, (int)k, ne + (size_t)ce.proc * gw, t->p[k].da[i]);
				else if (ce.kind == CK_UNKNOWN || ce.kind == CK_HOLE)
					for (size_t q = 0; q < np; q++)
						if (reached[q])
							andglobals(t, (int)k, ne + q * gw, t->p[k].da[i]);
			}
		}
		for (size_t q = 0; q < np; q++)
			for (int x = 0; x < gw; x++) {
				uint64_t v = entry[q][x] & ne[q * gw + x];
				if (v != entry[q][x])
					entry[q][x] = v, changed = true;
			}
	}
	for (size_t k = 0; k < np; k++) {
		for (size_t i = 0; i < c->procs[k]->code.n; i++)
			free(skip[k][i]);
		free(skip[k]), free(entry[k]), free(sum[k]), free(fsum[k]);
	}
	free(skip), free(entry), free(sum), free(fsum), free(reached), free(ne);
}

/* escapes: the procedures, functions and record constructors whose
 * globals are read as values (not only called) */
static void escapes(Types *t) {
	const Prog *prog = t->prog;
	t->escaped = xcalloc(prog->globals.n + 1, 1);
	for (size_t k = 0; k < t->calls->nprocs; k++) {
		const InstrVec *code = &t->calls->procs[k]->code;
		for (size_t i = 0; i < code->n; i++) {
			const Instr *in = &code->v[i];
			if (in->op != OpCall && in->x.kind == GlobalOp)
				t->escaped[in->x.index] = true;
			for (int a = 0; a < in->nargs; a++)
				if (in->args[a].kind == GlobalOp)
					t->escaped[in->args[a].index] = true;
			/* proc(s): the procedure, function or record constructor named */
			const Value *f = in->op == OpCall ? opvalue(t->calls, in->x) : NULL;
			if (f && isbuiltin(f, BuiltinFunction, "proc")) {
				const Value *s = in->nargs ? opvalue(t->calls, in->args[0]) : NULL;
				uintptr_t g = s && in->args[0].kind == ConstOp && s->kind == V_STRING ?
					(uintptr_t)strmap_get(&t->calls->byname, s->s, s->n) : 0;
				if (g)
					t->escaped[g - 1] = true;
				else
					for (size_t h = 0; h < prog->globals.n; h++)
						if (!prog->invocable || prog->invocable[h])
							t->escaped[h] = true;
			}
		}
	}
}

static Types *types_new(const Prog *prog, const Calls *c, bool iconc) {
	Types *t = xcalloc(1, sizeof *t);
	t->prog = prog, t->calls = c, t->iconc = iconc;
	size_t ng = prog->globals.n;
	t->glob = xcalloc(ng + 1, sizeof *t->glob);
	t->elist = xcalloc(NSITES, sizeof(Ty)), t->tkey = xcalloc(NSITES, sizeof(Ty));
	t->tval = xcalloc(NSITES, sizeof(Ty)), t->setm = xcalloc(NSITES, sizeof(Ty));
	for (size_t g = 0; g < ng; g++) {
		const Value *v = &prog->globals.v[g];
		if (v->kind == V_RECORD && !strmap_get(&t->recidx, (const char *)&v->record, sizeof v->record)) {
			t->nrec++;
			strmap_put(&t->recidx, (const char *)&v->record, sizeof v->record, (void *)(uintptr_t)t->nrec);
			t->rts = xrealloc(t->rts, (size_t)t->nrec * sizeof *t->rts);
			t->fbase = xrealloc(t->fbase, (size_t)t->nrec * sizeof *t->fbase);
			t->rts[t->nrec - 1] = v->record, t->fbase[t->nrec - 1] = (int)t->field.n;
			for (size_t j = 0; j < v->record->fields.n; j++)
				VPUSH(t->field, tynone);
		}
	}
	t->trk = xcalloc(ng + 1, sizeof *t->trk);
	for (size_t g = 0; g < ng; g++) {
		if (prog->globals.v[g].kind == V_NULL)
			t->trk[g] = ++t->ntrk; /* its null, by val, where it may be unassigned */
		else
			t->glob[g] = tyval(t, &prog->globals.v[g]);
	}
	t->noerrconv = true;
	for (size_t k = 0; k < c->nprocs; k++)
		for (size_t i = 0; i < c->procs[k]->code.n; i++) {
			const Instr *in = &c->procs[k]->code.v[i];
			if (in->fn && !strcmp(in->fn->name, "&error"))
				t->noerrconv = false;
		}
	t->p = xcalloc(c->nprocs + 1, sizeof *t->p);
	for (size_t k = 0; k < c->nprocs; k++) {
		const Proc *p = c->procs[k];
		t->p[k].loc = xcalloc((size_t)p->nlocals + 1, sizeof(Ty));
		t->p[k].tmp = xcalloc((size_t)p->ntemps + 1, sizeof(Ty));
		t->p[k].refs = xcalloc((size_t)p->ntemps + 1, sizeof(Refs));
	}
	escapes(t);
	definite(t);
	/* main(args): a list of strings */
	if (prog->main >= 0 && prog->globals.v[prog->main].kind == V_PROC) {
		const Proc *mp = prog->globals.v[prog->main].proc;
		uintptr_t q = (uintptr_t)strmap_get(&c->procidx, (const char *)&mp, sizeof mp);
		if (q && mp->nparams > 0) {
			int s = siteof(t, (int)q - 1, SIZE_MAX, 0);
			tyor(&t->p[q - 1].loc[0], tysite(TY_LIST, s));
			tyor(&t->elist[s], ty(TY_STR));
		}
	}
	/* Escaped procedures may be called from anywhere unknown, with
	 * anything: parameters of any type. */
	for (int pass = 0; t->changed || pass == 0; pass++) {
		t->changed = false;
		for (size_t k = 0; k < c->nprocs; k++)
			for (size_t i = 0; i < c->procs[k]->code.n; i++)
				if (t->p[k].da[i] || i == 0)
					step(t, (int)k, i);
	}
	return t;
}

/* tyname: a type as the report writes it: kinds by letter, records as
 * R:name (R:* where not told apart) */
static void tyname(const Types *t, Ty v, Buf *out) {
	if (!v.k) {
		bufputc(out, '0');
		return;
	}
	bool any = false;
	for (int b = 0; b < TY_NKINDS; b++) {
		if (!(v.k >> b & 1))
			continue;
		if (any)
			bufputc(out, '|');
		any = true;
		if ((1u << b) != TY_REC) {
			bufputc(out, tyletter[b]);
			continue;
		}
		if (hasrec(v, NRECS - 1)) {
			bufputs(out, "R:*");
			continue;
		}
		bool first = true;
		for (int q = 0; q < t->nrec; q++)
			if (hasrec(v, q)) {
				bufprintf(out, "%sR:%s", first ? "" : "|", t->rts[q]->name);
				first = false;
			}
	}
}

static bool tymono(Ty v) {
	if (!v.k || (v.k & (v.k - 1)))
		return false;
	if (v.k != TY_REC)
		return true;
	int n = 0;
	for (int w = 0; w < RECW; w++)
		n += __builtin_popcountll(v.rec[w]);
	return n == 1 && !hasrec(v, NRECS - 1);
}

/* tymononull: one kind, or one kind or null (a check, not a dispatch) */
static bool tymononull(Ty v) {
	if (v.k != TY_NULL)
		v.k &= ~(uint32_t)TY_NULL;
	return tymono(v);
}

/* types_note: the types of the operands the census records of a
 * site, after " :: ": an oper's arguments, a call's, an assign's value;
 * "mono" if each is one kind */
static void types_note(Types *t, Types *iconc, int k, size_t i, Buf *out) {
	const Instr *in = &t->calls->procs[k]->code.v[i];
	if (in->op != OpOper && in->op != OpCall && in->op != OpAssign)
		return;
	bufputs(out, " ::");
	bool mono = true;
	if (in->op == OpAssign) {
		Ty v = val(t, k, i, in->x);
		bufputc(out, ' ');
		tyname(t, v, out);
		mono = tymono(v);
	} else
		for (int a = 0; a < in->nargs; a++) {
			Ty v = val(t, k, i, in->args[a]);
			bufputc(out, ' ');
			tyname(t, v, out);
			mono &= tymono(v);
		}
	bufputs(out, mono ? " mono" : " poly");
	if (in->dst.kind != NoOperand && in->op != OpAssign) {
		bufputs(out, " => ");
		tyname(t, val(t, k, i, in->dst), out);
	}
	bool im = true; /* as iconc reads string invocation: every operand one kind */
	if (in->op == OpAssign)
		im = tymono(val(iconc, k, i, in->x));
	else
		for (int a = 0; a < in->nargs; a++)
			im &= tymono(val(iconc, k, i, in->args[a]));
	bufputs(out, im ? " iconc:mono" : " iconc:poly");
	bool nm = true; /* every operand one kind, or one kind or null */
	if (in->op == OpAssign)
		nm = tymononull(val(t, k, i, in->x));
	else
		for (int a = 0; a < in->nargs; a++)
			nm &= tymononull(val(t, k, i, in->args[a]));
	bufputs(out, nm ? " null:mono" : " null:poly");
}

/* types_summary: of the sites the census types (oper, call, assign),
 * how many have every operand of one kind, statically */
static void types_summary(Types *t, const char *how, Buf *out) {
	long n[3] = {0}, mono[3] = {0};
	for (size_t k = 0; k < t->calls->nprocs; k++) {
		const InstrVec *code = &t->calls->procs[k]->code;
		for (size_t i = 0; i < code->n; i++) {
			const Instr *in = &code->v[i];
			int s = in->op == OpOper ? 0 : in->op == OpCall ? 1 : in->op == OpAssign ? 2 : -1;
			if (s < 0 || !t->p[k].da[i])
				continue;
			bool m = true;
			if (in->op == OpAssign)
				m = tymono(val(t, (int)k, i, in->x));
			else
				for (int a = 0; a < in->nargs; a++)
					m &= tymono(val(t, (int)k, i, in->args[a]));
			n[s]++, mono[s] += m;
		}
	}
	bufprintf(out, "# step 3c, types (static, %s): sites with every operand one kind: oper %ld of %ld, "
		       "call %ld of %ld, assign %ld of %ld\n", how, mono[0], n[0], mono[1], n[1], mono[2], n[2]);
	const char *pools[] = {"list elements", "table keys", "table values", "set members", "co-expression results"};
	Ty pv[] = {pooled(t->elist, tyany), pooled(t->tkey, tyany), pooled(t->tval, tyany), pooled(t->setm, tyany), t->coval};
	for (int i = 0; i < 5; i++) {
		bufprintf(out, "# type of %s: ", pools[i]);
		tyname(t, pv[i], out);
		bufputc(out, '\n');
	}
	for (size_t g = 0; g < t->prog->globals.n; g++) {
		bufprintf(out, "# type of global %s: ", t->prog->globalnames.v[g]);
		tyname(t, t->glob[g], out);
		bufputc(out, '\n');
	}
	for (int q = 0; q < t->nrec; q++)
		for (size_t j = 0; j < t->rts[q]->fields.n; j++) {
			bufprintf(out, "# type of field %s.%s: ", t->rts[q]->name, t->rts[q]->fields.v[j]);
			tyname(t, t->field.v[t->fbase[q] + (int)j], out);
			bufputc(out, '\n');
		}
}

void infer_report(const Front *fr, const Prog *prog, Buf *out) {
	StrMap where = {0};
	for (size_t f = 0; f < fr->n; f++) {
		File *syn = fr->files[f].info->file->syn;
		for (size_t d = 0; d < syn->decls.n; d++) {
			Node *p = syn->decls.v[d];
			if (p->kind != N_PROC)
				continue;
			IProc *ip = infer_proc(p, syn->src);
			for (int i = 0; i < ip->n; i++)
				put(&where, ip->v[i].src, ip, i);
			for (size_t a = 0; a < ip->alias.n; a++)
				put(&where, ip->alias.v[a].n, ip, ip->alias.v[a].i);
		}
	}
	long ninstr = 0, nsrc = 0, ncall = 0, ncallsrc = 0, ncallnotcall = 0, ncallbounded = 0;
	long callres[5] = {0};
	Calls *calls = calls_new(prog);
	Types *types = types_new(prog, calls, false), *iconc = types_new(prog, calls, true);
	bufputs(out, "# gcon build -infer: each instruction, with the verdicts of the expression\n"
		     "# it was compiled from (src/infer.c): kind, used_as, boundedness, needs,\n"
		     "# results, yields, reachable, escapes; - where it has none.\n");
	for (size_t g = 0; g < prog->globals.n; g++) {
		const Value *v = &prog->globals.v[g];
		if (v->kind != V_PROC)
			continue;
		const Proc *pr = v->proc;
		bufprintf(out, "\nproc %s %s", pr->name, pr->file);
		uintptr_t pk = (uintptr_t)strmap_get(&calls->procidx, (const char *)&pr, sizeof pr);
		int pi = pk ? (int)pk - 1 : -1;
		if (pk) {
			int k = (int)pk - 1;
			bufprintf(out, " |%s%s%s%s", calls->suspends[k] ? " suspends" : "", calls->switches[k] ? " reaches@" : "",
				calls->reachunknown[k] ? " reachesunknown" : "", ccall(calls, k) ? " ccall" : "");
		}
		bufputc(out, '\n');
		for (size_t k = 0; k < pr->code.n; k++) {
			const Instr *in = &pr->code.v[k];
			ninstr++;
			bufprintf(out, "%5zu %s", k, opnames[in->op]);
			if (in->fn)
				bufprintf(out, " %s", in->fn->name);
			bufprintf(out, " :%d ", in->line);
			Where *w = in->src ? strmap_get(&where, (const char *)&in->src, sizeof in->src) : NULL;
			if (in->op == OpCall)
				ncall++;
			if (!w) {
				bufputc(out, '-');
				calls_note(calls, &pr->code, k, out);
				if (pi >= 0)
					types_note(types, iconc, pi, k, out);
				bufputc(out, '\n');
				continue;
			}
			nsrc++;
			const INode *x = &w->ip->v[w->i];
			if (x->kind == IK_PROC) { /* the procedure's own: jumps, once, fail */
				bufputs(out, "Proc\n"); /* never a call */
				continue;
			}
			bufprintf(out, "%s %s %s %s %s %s %s ", infer_kind_name(x->kind),
				x->variable ? "variable" : "value", x->bounded ? "bounded" : "unbounded",
				x->needs == 'n' ? "nothing" : x->needs == 's' ? "success" : "value",
				infer_results_name(x->results), x->yields ? "variable" : "value",
				x->reachable ? "yes" : "no");
			escnames(out, x->escapes);
			calls_note(calls, &pr->code, k, out);
			if (pi >= 0)
				types_note(types, iconc, pi, k, out);
			bufputc(out, '\n');
			if (in->op == OpCall) {
				ncallsrc++;
				if (x->kind != IK_CALL)
					ncallnotcall++;
				if (x->bounded)
					ncallbounded++;
				callres[x->results == 3 ? 2 : x->results == IR_NONE ? 3 : x->results]++;
			}
		}
	}
	bufprintf(out, "\n# instructions %ld, with an expression %ld (%.1f%%)\n", ninstr, nsrc,
		ninstr ? 100.0 * nsrc / ninstr : 0);
	bufprintf(out, "# calls %ld, with an expression %ld, of which not a Call %ld; bounded %ld (%.1f%%);\n",
		ncall, ncallsrc, ncallnotcall, ncallbounded, ncallsrc ? 100.0 * ncallbounded / ncallsrc : 0);
	bufprintf(out, "# results: one %ld, at_most_one %ld, any_number %ld, none %ld\n", callres[0], callres[1],
		callres[2], callres[3]);
	calls_summary(calls, out);
	types_summary(types, "as Icon", out);
	types_summary(iconc, "as iconc", out);
}
