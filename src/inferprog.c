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
		ce->kind = b->kind == BuiltinFunction ? CK_FUNC : CK_OP;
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
}
