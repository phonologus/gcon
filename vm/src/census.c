/* The census (gcon-jit's stage 0, ../gcon-jit/jit/design.md; brought to
 * the branch infer for step 3b, design/design.md): built only with
 * -DGCON_CENSUS. At each instruction the loop dispatches, it records,
 * per site (the Instr), how often it ran, the types of the operands the
 * instruction is about to use (with the record type of a record and the
 * identity of a procedure or builtin called), and, for an instruction
 * with success and failure labels, which it took. At exit the sites are
 * written to the file $GCONCENSUS, one per line, tab-separated
 * (src/tests/census.sh reads them, joined with gcon build -infer's
 * report by procedure, its file and the instruction's index). */
#ifdef GCON_CENSUS

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vm.h"

enum { MAXSIG = 8, DESCLEN = 64 };

typedef struct Site {
	Instr *in;
	Proc *p;
	uint64_t n, succ, fail, other;
	int nsig;
	uint64_t sig[MAXSIG], sigc[MAXSIG];
	char desc[MAXSIG][DESCLEN];
} Site;

static Site *sites;
static size_t cap, used;
static Site *last; /* the site dispatched before this one */
static Frame *lastf;
int census_on = -1;

static const char *const kindnames[] = {
	"none", "null", "int", "real", "big", "string", "cset", "list", "table", "set",
	"record", "proc", "builtin", "rectype", "coexp", "file",
	"ref", "listelem", "field", "substr", "var",
	"frame", "gen", "scanenv", "scanenvbox", "external", "uset", "kset",
};

static const char *kname(int k) {
	return k >= 0 && k < (int)(sizeof kindnames / sizeof kindnames[0]) ? kindnames[k] : "?";
}

static void dump(void);

static Site *site(Instr *in, Proc *p) {
	if (used * 2 >= cap) {
		size_t ncap = cap ? cap * 2 : 4096;
		Site *ns = calloc(ncap, sizeof *ns);
		if (!ns)
			abort();
		for (size_t i = 0; i < cap; i++)
			if (sites[i].in) {
				size_t h = ((uintptr_t)sites[i].in >> 3) * 0x9E3779B97F4A7C15u & (ncap - 1);
				while (ns[h].in)
					h = (h + 1) & (ncap - 1);
				ns[h] = sites[i];
			}
		free(sites);
		sites = ns;
		cap = ncap;
		last = NULL;
	}
	size_t h = ((uintptr_t)in >> 3) * 0x9E3779B97F4A7C15u & (cap - 1);
	while (sites[h].in && sites[h].in != in)
		h = (h + 1) & (cap - 1);
	if (!sites[h].in) {
		sites[h].in = in;
		sites[h].p = p;
		used++;
	}
	return &sites[h];
}

/* An operand's type, as a word and as text: its kind, refined by a
 * record's type, a procedure's or builtin's identity. */
static uint64_t typeof_(Value v, char *buf, size_t n) {
	int k = VKIND(v);
	switch (k) {
	case KRecord: {
		RecordType *t = ((Record *)v.w.p)->t;
		snprintf(buf, n, "record %.*s", (int)t->name.n, t->name.s);
		return (uint64_t)(uintptr_t)t ^ k;
	}
	case KProc: {
		Proc *p = v.w.p;
		snprintf(buf, n, "proc %.*s", (int)p->name.n, p->name.s);
		return (uint64_t)(uintptr_t)p ^ k;
	}
	case KBuiltin:
		snprintf(buf, n, "fn %s", ((Builtin *)v.w.p)->name);
		return (uint64_t)(uintptr_t)v.w.p ^ k;
	case KRecordType:
		snprintf(buf, n, "rectype");
		return (uint64_t)(uintptr_t)v.w.p ^ k;
	default:
		snprintf(buf, n, "%s", kname(k));
		return k;
	}
}

void census(Frame *f, Instr *in) {
	if (census_on < 0) {
		census_on = getenv("GCONCENSUS") != NULL;
		if (census_on)
			atexit(dump);
	}
	if (!census_on)
		return;
	/* The previous instruction's outcome, if it stayed in this frame. */
	if (last && lastf == f) {
		Instr *li = last->in;
		if (f->pc == li->l1)
			last->succ++;
		else if (f->pc == li->l2)
			last->fail++;
		else
			last->other++;
	}
	last = NULL;
	Value ops[8];
	int nops = 0;
	switch (in->op) {
	case OpOper:
		for (int i = 0; i < in->nargs && nops < 8; i++)
			ops[nops++] = deref(get(f, in->args[i]));
		break;
	case OpCall:
		ops[nops++] = deref(get(f, in->x));
		for (int i = 0; i < in->nargs && nops < 8; i++)
			ops[nops++] = deref(get(f, in->args[i]));
		break;
	case OpAssign:
		ops[nops++] = ref(f, in->dst); /* the variable's kind */
		ops[nops++] = deref(get(f, in->x));
		break;
	case OpIsNull:
	case OpScanEnter:
		ops[nops++] = deref(get(f, in->x));
		break;
	case OpIGoto:
		ops[nops++] = intval(f->temps[in->x.index].w.i); /* the target */
		break;
	default:
		break;
	}
	Site *s = site(in, f->proc);
	s->n++;
	uint64_t sig = 0xcbf29ce484222325u;
	char desc[DESCLEN] = "", one[DESCLEN];
	for (int i = 0; i < nops; i++) {
		uint64_t t;
		if (in->op == OpIGoto) {
			t = (uint64_t)ops[i].w.i;
			snprintf(one, sizeof one, "pc %lld", (long long)ops[i].w.i);
		} else
			t = typeof_(ops[i], one, sizeof one);
		sig = (sig ^ t) * 0x100000001b3u;
		size_t dl = strlen(desc);
		snprintf(desc + dl, sizeof desc - dl, "%s%s", i ? ", " : "", one);
	}
	int j;
	for (j = 0; j < s->nsig && s->sig[j] != sig; j++)
		;
	if (j < s->nsig)
		s->sigc[j]++;
	else if (s->nsig < MAXSIG) {
		s->sig[j] = sig;
		s->sigc[j] = 1;
		memcpy(s->desc[j], desc, DESCLEN);
		s->nsig++;
	}
	/* else: more than MAXSIG signatures, counted as n less the rest */
	if (in->op == OpOper || in->op == OpCall || in->op == OpAssign || in->op == OpIsNull ||
		in->op == OpResume) { /* a resume: did it succeed, in this frame (a built-in) */
		last = s;
		lastf = f;
	}
}

static const char *opname(int op) {
	return op >= 0 && op < NumOps ? opnames[op] : "?";
}

/* One line per site: proc, the procedure's file, the instruction's
 * index, its file, line, op, builtin, n, succ, fail,
 * other, the number of signatures (MAXSIG+1: more), then each
 * signature's count and text, most frequent first. */
static void dump(void) {
	const char *path = getenv("GCONCENSUS");
	FILE *fp = path && *path ? fopen(path, "a") : NULL;
	if (!fp)
		return;
	for (size_t i = 0; i < cap; i++) {
		Site *s = &sites[i];
		if (!s->in)
			continue;
		uint64_t seen = 0;
		for (int j = 0; j < s->nsig; j++)
			seen += s->sigc[j];
		for (int a = 1; a < s->nsig; a++) /* sort by count, descending */
			for (int b = a; b > 0 && s->sigc[b] > s->sigc[b - 1]; b--) {
				uint64_t t = s->sigc[b]; s->sigc[b] = s->sigc[b - 1]; s->sigc[b - 1] = t;
				t = s->sig[b]; s->sig[b] = s->sig[b - 1]; s->sig[b - 1] = t;
				char d[DESCLEN];
				memcpy(d, s->desc[b], DESCLEN);
				memcpy(s->desc[b], s->desc[b - 1], DESCLEN);
				memcpy(s->desc[b - 1], d, DESCLEN);
			}
		Builtin *b = (s->in->op == OpOper || s->in->op == OpAssign) ? s->in->fnp : NULL;
		Str file = s->in->file > 0 && s->in->file <= s->p->nfiles ? s->p->files[s->in->file - 1] : s->p->file;
		fprintf(fp, "%.*s\t%.*s\t%d\t%.*s\t%d\t%s\t%s\t%llu\t%llu\t%llu\t%llu\t%d",
			(int)s->p->name.n, s->p->name.s, (int)s->p->file.n, s->p->file.s, (int)(s->in - s->p->code),
			(int)file.n, file.s, (int)s->in->line,
			opname(s->in->op), b ? b->name : "-", (unsigned long long)s->n,
			(unsigned long long)s->succ, (unsigned long long)s->fail,
			(unsigned long long)s->other, s->n > seen ? MAXSIG + 1 : s->nsig);
		for (int j = 0; j < s->nsig; j++)
			fprintf(fp, "\t%llu\t%s", (unsigned long long)s->sigc[j], s->desc[j]);
		fputc('\n', fp);
	}
	fclose(fp);
}

#endif
