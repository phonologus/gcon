/*
 * Subscripts, sections, !x, ?x, to-by, string invocation's operators,
 * co-expression keywords (gcon's ops.go, invoke.go, random.go,
 * coexpr.go, substr.go, record.go).
 */
#include "vm.h"

#include <string.h>

#define FN(f) static bool f(Builtin *b, Value *a, int n, Value *out)
#define GENFN(f) static Gen *f(Builtin *b, Value *a, int n)

/* strvar reports whether x, passed as a variable, is a variable holding
 * a string: only then do subscripts make substring variables. */
static bool strvar(Value x) {
	return isvar(x) && VKIND(deref(x)) == KString;
}

static Value newsubstr(Value v, int64_t pos, int64_t len) {
	Substr *s = gcnew(sizeof *s, T_SUBSTR);
	if (VKIND(v) == KSubstr) {
		Substr *o = v.w.p;
		s->v = o->v;
		s->pos = o->pos + pos - 1;
	} else {
		s->v = v;
		s->pos = pos;
	}
	s->n = len;
	return ptrval(KSubstr, s);
}

static bool recordindex(Record *r, Value x, Value *out) {
	if (VKIND(x) == KString) {
		String s = vstr(x);
		Value num;
		if (!str2num(s, &num)) {
			int i = recfield(r->t, (Str){s.s, (size_t)s.n});
			*out = idxval(KField, r, i < 0 ? 0 : i);
			return i >= 0;
		}
	}
	int64_t i = mustint(x), k = r->t->nfields;
	if (i <= 0)
		i += k + 1;
	if (i < 1 || i > k)
		return false;
	*out = idxval(KField, r, i - 1);
	return true;
}

FN(o_index) {
	(void)b;
	(void)n;
	Value r = a[0], x = deref(r);
	switch (VKIND(x)) {
	case KRecord:
		return recordindex(x.w.p, a[1], out);
	case KTable:
		*out = tableelem(x.w.p, a[1]);
		return true;
	case KList: {
		List *l = x.w.p;
		int64_t i = mustint(a[1]);
		if (i <= 0)
			i += l->n + 1;
		if (i < 1 || i > l->n)
			return false;
		*out = idxval(KListElem, l, i - 1);
		return true;
	}
	}
	String s;
	if (!cvstr(x, &s))
		runerrv(114, x);
	int64_t i, w = 1;
	int k = VKIND(x) == KCset ? StepBytes : curstep(); /* a cset's members are bytes */
	if (k != StepBytes) { /* the i-th element, under a `with`'s step (step.c) */
		Bounds bd = step_bounds(s, k);
		int64_t e;
		if (!cvpos(mustint(a[1]), bd.n, &e) || e > bd.n)
			return false;
		i = bd.off[e - 1] + 1, w = bd.off[e] - bd.off[e - 1];
	} else if (!cvpos(mustint(a[1]), s.n, &i) || i > s.n)
		return false;
	if (strvar(r))
		*out = newsubstr(r, i, w);
	else
		*out = strval(slice(s, i, i + w));
	return true;
}

FN(o_section);

/* derefsargs reports whether a call of f is sure to dereference its
 * arguments: a procedure, a record constructor, or a builtin that takes
 * no variable (OpCall: reffirst's first argument, and string
 * invocation's noderef). */
static bool derefsargs(Value f) {
	switch (VKIND(f)) {
	case KProc: case KRecordType:
		return true;
	case KBuiltin: {
		Builtin *g = f.w.p;
		return !g->reffirst && !g->noderef;
	}
	}
	return false;
}

/* valuesub reports whether [] and [:] compiled as "[]." and "[:]." are
 * to produce a value, not a variable, with a[0] dereferenced. The
 * compiler makes them where a subscript's one use, straight after it,
 * dereferences it (compile.c, valuesubs): then a substring of a string
 * variable, or a table's element, is not made only to be read. Where
 * that use is a call, the callee comes as an extra argument (a[k]): a
 * value only if it dereferences its arguments, else a variable, as []
 * and [:] make (name(s[i]), or a global as callee reassigned so). */
static bool valuesub(Value *a, int n, int k) {
	if (n > k && !derefsargs(a[k]))
		return false;
	a[0] = deref(a[0]);
	return true;
}

FN(o_indexv) {
	if (!valuesub(a, n, 2))
		return o_index(b, a, 2, out);
	if (VKIND(a[0]) == KTable) { /* the element's value: no variable */
		Table *t = a[0].w.p;
		if (!omap_get(&t->m, a[1], out))
			*out = t->dflt;
		return true;
	}
	return o_index(b, a, 2, out);
}

FN(o_sectionv) {
	valuesub(a, n, 3);
	return o_section(b, a, 3, out);
}

FN(o_section) {
	(void)b;
	(void)n;
	Value r = a[0], x = deref(r);
	int64_t len;
	String s;
	bool islist = VKIND(x) == KList;
	int k = StepBytes;
	Bounds bd = {0};
	if (islist)
		len = ((List *)x.w.p)->n;
	else {
		if (!cvstr(x, &s))
			runerrv(110, x);
		len = s.n;
		if (VKIND(x) != KCset && (k = curstep()) != StepBytes) /* elements, under a `with`'s step */
			bd = step_bounds(s, k), len = bd.n;
	}
	int64_t i, j;
	bool ok1 = cvpos(mustint(a[1]), len, &i);
	bool ok2 = cvpos(mustint(a[2]), len, &j);
	if (!ok1 || !ok2)
		return false;
	if (i > j) {
		int64_t t = i;
		i = j;
		j = t;
	}
	if (k != StepBytes) /* positions in bytes */
		i = bd.off[i - 1] + 1, j = bd.off[j - 1] + 1;
	if (islist) {
		List *l = x.w.p, *c = newlist(j - i);
		memcpy(c->e, list_at(l, i - 1), (size_t)(j - i) * sizeof(Value));
		*out = ptrval(KList, c);
		return true;
	}
	if (strvar(r))
		*out = newsubstr(r, i, j - i);
	else
		*out = strval(slice(s, i, j));
	return true;
}

/* offset gives the end of x[i+:j] (sign 1) or x[i-:j] (sign -1) as a
 * position, for the section [:] that follows it: i is converted to a
 * position of x first, and j counted from there, so the section is the
 * book's (Chapter 4: "a substring starting at i of length j"; and "the j
 * characters to the left of i"). It fails if i is out of range, or the
 * end is past either end of x (design/book.md, R1). gicon's compiler
 * emits icont's + or - instead, whose sum a section past an end counts
 * from the other end. Positions are elements under a `with`'s step, as
 * for [:]. */
static bool offset(Value *a, int sign, Value *out) {
	Value x = deref(a[0]);
	int64_t len;
	String s;
	if (VKIND(x) == KList)
		len = ((List *)x.w.p)->n;
	else {
		if (!cvstr(x, &s))
			runerrv(110, x);
		len = s.n;
		int k;
		if (VKIND(x) != KCset && (k = curstep()) != StepBytes)
			len = step_bounds(s, k).n;
	}
	int64_t i, j = mustint(a[2]), end;
	if (!cvpos(mustint(a[1]), len, &i))
		return false;
	if (sign < 0 ? __builtin_sub_overflow(i, j, &end) : __builtin_add_overflow(i, j, &end))
		return false;
	if (end < 1 || end > len + 1)
		return false;
	*out = intval(end);
	return true;
}

FN(o_plusoffset) {
	(void)b;
	(void)n;
	return offset(a, 1, out);
}

FN(o_minusoffset) {
	(void)b;
	(void)n;
	return offset(a, -1, out);
}


bool tonext(Gen *gg, Value *out) {
	ToGen *g = (ToGen *)gg;
	if (g->started) {
		int64_t k;
		if (!addint(g->i, g->by, &k))
			return false;
		g->i = k;
	}
	g->started = true;
	if ((g->by > 0 && g->i > g->j) || (g->by < 0 && g->i < g->j))
		return false;
	*out = intval(g->i);
	return true;
}

GENFN(o_to) {
	(void)b;
	ToGen *g = gcnew(sizeof *g, T_GEN);
	g->g.next = tonext;
	g->i = mustint(a[0]);
	g->j = mustint(a[1]);
	g->by = 1;
	if (n > 2)
		g->by = mustint(a[2]);
	if (g->by == 0)
		runerrv(211, intval(g->by));
	return &g->g;
}

/* !x */
typedef struct IdxGen {
	Gen g;
	void *p;
	Value v;
	int64_t i;
	int step; /* a string's: the step it was made under (step.c) */
} IdxGen;

/* elemwidth is the width of the element of s at byte offset i under step
 * k: a generator walks, keeping no boundary array across resumptions. */
static int64_t elemwidth(String s, int64_t i, int k) {
	return k == StepBytes ? 1 : step_width(s, i, k);
}

static bool listnext(Gen *gg, Value *out) {
	IdxGen *g = (IdxGen *)gg;
	List *l = g->p;
	if (g->i >= l->n)
		return false;
	*out = idxval(KListElem, l, g->i++);
	return true;
}

static bool recnext(Gen *gg, Value *out) {
	IdxGen *g = (IdxGen *)gg;
	Record *r = g->p;
	if (g->i >= r->t->nfields)
		return false;
	*out = idxval(KField, r, g->i++);
	return true;
}

static bool strnext(Gen *gg, Value *out) {
	IdxGen *g = (IdxGen *)gg;
	String s = vstr(g->v);
	if (g->i >= s.n)
		return false;
	int64_t w = elemwidth(s, g->i, g->step);
	*out = strval(slice(s, g->i + 1, g->i + 1 + w));
	g->i += w;
	return true;
}

static bool strvarnext(Gen *gg, Value *out) {
	IdxGen *g = (IdxGen *)gg;
	Value d = deref(g->v);
	if (VKIND(d) != KString)
		runerrv(103, d);
	String s = vstr(d);
	if (g->step != StepBytes) {
		/* the i-th element of the variable's value now, as 9.5 takes
		 * its i-th byte: the value may have been assigned to */
		Bounds bd = step_bounds(s, g->step);
		if (g->i >= bd.n)
			return false;
		*out = newsubstr(g->v, bd.off[g->i] + 1, bd.off[g->i + 1] - bd.off[g->i]);
		g->i++;
		return true;
	}
	if (g->i >= s.n)
		return false;
	g->i++;
	*out = newsubstr(g->v, g->i, 1);
	return true;
}

static bool linenext(Gen *gg, Value *out) {
	IdxGen *g = (IdxGen *)gg;
	String s;
	if (!readline_(g->p, &s))
		return false;
	*out = strval(s);
	return true;
}

static void idxmark(Gen *gg) {
	IdxGen *g = (IdxGen *)gg;
	markptr(g->p);
	markvalue(g->v);
}

static Gen *idxgen(bool (*next)(Gen *, Value *), void *p, Value v) {
	IdxGen *g = gcnew(sizeof *g, T_GEN);
	g->g.next = next;
	g->g.mark = idxmark;
	g->p = p;
	g->v = v;
	g->step = curstep();
	return &g->g;
}

/* !u generates a uset's members, in canonical order. */
typedef struct UsetGen {
	Gen g;
	Uset *u;
	UsetIter it;
} UsetGen;

static bool usetnext(Gen *gg, Value *out) {
	UsetGen *g = (UsetGen *)gg;
	String s;
	if (!uset_next(g->u, &g->it, &s))
		return false;
	*out = strval(s);
	return true;
}

static void usetmark(Gen *gg) { markvalue(ptrval(KUset, ((UsetGen *)gg)->u)); }

/* !k generates a finite kset's members, in byte order; an infinite
 * one is error 116, as Icon's ! of a value with no members to list. */
typedef struct KsetGen {
	Gen g;
	Kset *k;
	KsetIter it;
} KsetGen;

static bool ksetnext(Gen *gg, Value *out) {
	KsetGen *g = (KsetGen *)gg;
	String s;
	if (!kset_next(g->k, &g->it, &s))
		return false;
	*out = strval(s);
	return true;
}

static void ksetmark(Gen *gg) { markvalue(ptrval(KKset, ((KsetGen *)gg)->k)); }

GENFN(o_bang) {
	(void)b;
	(void)n;
	if (strvar(a[0]))
		return idxgen(strvarnext, NULL, a[0]);
	Value x = deref(a[0]);
	switch (VKIND(x)) {
	case KList: return idxgen(listnext, x.w.p, NONE);
	case KRecord: return idxgen(recnext, x.w.p, NONE);
	case KFile: return idxgen(linenext, x.w.p, NONE);
	case KTable: return omapgen(&((Table *)x.w.p)->m, x.w.p, 0);
	case KSet: return omapgen(&((Set *)x.w.p)->m, NULL, 1);
	case KUset: {
		UsetGen *g = gcnew(sizeof *g, T_GEN);
		g->g.next = usetnext;
		g->g.mark = usetmark;
		g->u = x.w.p;
		return &g->g;
	}
	case KKset: {
		if (kset_size(x.w.p) < 0)
			runerrv(116, x);
		KsetGen *g = gcnew(sizeof *g, T_GEN);
		g->g.next = ksetnext;
		g->g.mark = ksetmark;
		g->k = x.w.p;
		return &g->g;
	}
	}
	String s;
	if (!cvstr(x, &s))
		runerrv(116, x);
	Gen *g = idxgen(strnext, NULL, strval(s));
	if (VKIND(x) == KCset) /* a cset's members are bytes, whatever the step */
		((IdxGen *)g)->step = StepBytes;
	return g;
}

/* ---- ?x and &random, as iconx's ---- */

double randval(void) {
	vm.random = (int64_t)((1103515245 * (uint64_t)vm.random + 453816694) & 0x7fffffff);
	return 4.65661286e-10 * (double)vm.random;
}

static int64_t randindex(int64_t k) { return (int64_t)(randval() * (double)k); }

static bool randomchar(String s, Value *out, int st) {
	if (st != StepBytes) { /* an element, under a `with`'s step (step.c) */
		Bounds bd = step_bounds(s, st);
		if (bd.n == 0)
			return false;
		int64_t r = randindex(bd.n);
		vm.lastcharpos = bd.off[r] + 1;
		*out = strval(slice(s, bd.off[r] + 1, bd.off[r + 1] + 1));
		return true;
	}
	int64_t k = s.n;
	if (k == 0)
		return false;
	int64_t r = randindex(k);
	vm.lastcharpos = r + 1;
	*out = strval(slice(s, r + 1, r + 2));
	return true;
}

static bool randomentry(OMap *m, Value *out) {
	if (m->live == 0)
		return false;
	int64_t k = randindex(m->live);
	for (int64_t i = 0; i < m->n; i++) {
		if (VKIND(m->keys[i]) == KNone)
			continue;
		if (k == 0) {
			*out = m->keys[i];
			return true;
		}
		k--;
	}
	return false;
}

FN(o_random) {
	(void)b;
	(void)n;
	if (strvar(a[0])) {
		Value c;
		if (!randomchar(vstr(deref(a[0])), &c, curstep()))
			return false;
		*out = newsubstr(a[0], vm.lastcharpos, vstr(c).n);
		return true;
	}
	Value x = deref(a[0]);
	switch (VKIND(x)) {
	case KString:
		return randomchar(vstr(x), out, curstep());
	case KCset:
		return randomchar(cset_string(x.w.p), out, StepBytes);
	case KUset: {
		int64_t k = uset_size(x.w.p);
		if (k == 0)
			return false;
		*out = strval(uset_nth(x.w.p, randindex(k)));
		return true;
	}
	case KKset: {
		int64_t k = kset_size(x.w.p);
		if (k < 0)
			runerrv(113, x);
		if (k == 0)
			return false;
		*out = strval(kset_nth(x.w.p, randindex(k)));
		return true;
	}
	case KList: {
		List *l = x.w.p;
		if (l->n == 0)
			return false;
		*out = idxval(KListElem, l, randindex(l->n));
		return true;
	}
	case KRecord: {
		Record *r = x.w.p;
		if (r->t->nfields == 0)
			return false;
		*out = idxval(KField, r, randindex(r->t->nfields));
		return true;
	}
	case KTable: {
		Value k;
		if (!randomentry(&((Table *)x.w.p)->m, &k))
			return false;
		*out = tableelem(x.w.p, k);
		return true;
	}
	case KSet:
		return randomentry(&((Set *)x.w.p)->m, out);
	}
	Value k;
	if (!cvinteger(x, &k))
		runerrv(113, x);
	if (VKIND(k) == KBig) {
		*out = bigrand(k);
		return true;
	}
	if (k.w.i < 0)
		runerrv(205, x);
	if (k.w.i == 0) {
		*out = realval(randval());
		return true;
	}
	*out = intval((int64_t)(randval() * (double)k.w.i) + 1);
	return true;
}

static Var randomvar = {VRandom, 0, 0, {0, {0}}, 0};
FN(k_random) { (void)b; (void)a; (void)n; *out = ptrval(KVar, &randomvar); return true; }

/* ---- Operators for string invocation ---- */

FN(o_nassign) {
	(void)b;
	(void)n;
	*out = a[0];
	return setvar(a[0], deref(a[1]));
}

FN(o_nswap) {
	(void)b;
	(void)n;
	Value x = deref(a[0]), y = deref(a[1]);
	*out = a[0];
	return setvar(a[0], y) && setvar(a[1], x);
}

typedef struct RevGen {
	Gen g;
	Value vars[2], olds[2], news[2];
	int k;
	bool done;
} RevGen;

static void revmark(Gen *gg) {
	RevGen *g = (RevGen *)gg;
	for (int i = 0; i < 2; i++) {
		markvalue(g->vars[i]);
		markvalue(g->olds[i]);
		markvalue(g->news[i]);
	}
}

static bool revnext(Gen *gg, Value *out) {
	RevGen *g = (RevGen *)gg;
	if (g->done) {
		for (int i = 0; i < g->k; i++)
			setvar(g->vars[i], g->olds[i]);
		return false;
	}
	g->done = true;
	for (int i = 0; i < g->k; i++)
		if (!setvar(g->vars[i], g->news[i]))
			return false;
	*out = g->vars[0];
	return true;
}

GENFN(o_nrevassign) {
	(void)b;
	(void)n;
	RevGen *g = gcnew(sizeof *g, T_GEN);
	g->g.next = revnext;
	g->g.mark = revmark;
	g->k = 1;
	g->vars[0] = a[0];
	g->olds[0] = deref(a[0]);
	g->news[0] = deref(a[1]);
	return &g->g;
}

GENFN(o_nrevswap) {
	(void)b;
	(void)n;
	RevGen *g = gcnew(sizeof *g, T_GEN);
	g->g.next = revnext;
	g->g.mark = revmark;
	g->k = 2;
	Value x = deref(a[0]), y = deref(a[1]);
	g->vars[0] = a[0];
	g->vars[1] = a[1];
	g->olds[0] = x, g->olds[1] = y;
	g->news[0] = y, g->news[1] = x;
	return &g->g;
}

/* /x and \x as values (proc("/", 1), "/"(x)) produce the variable they are
 * given, as iconx's: reffirst. The compiler makes OpIsNull of them. */
FN(o_null) { (void)b; (void)n; *out = a[0]; return ISNULL(deref(a[0])); }
FN(o_nonnull) { (void)b; (void)n; *out = a[0]; return !ISNULL(deref(a[0])); }
FN(o_dot) { (void)b; (void)n; *out = a[0]; return true; }

/* ---- Co-expressions ---- */

FN(o_refresh) {
	(void)b;
	(void)n;
	if (VKIND(a[0]) != KCoexp)
		runerrv(118, a[0]);
	Coexp *c = a[0].w.p;
	if (c == vm.main)
		runerrv(215, a[0]);
	Coexp *r = newcoexp(c->proc, c->entry, c->init);
	r->from = c->from;
	*out = ptrval(KCoexp, r);
	return true;
}

FN(k_current) { (void)b; (void)a; (void)n; *out = ptrval(KCoexp, vm.co); return true; }
FN(k_source) { (void)b; (void)a; (void)n; *out = ptrval(KCoexp, vm.co->activator ? vm.co->activator : vm.co); return true; }
FN(k_main) { (void)b; (void)a; (void)n; *out = ptrval(KCoexp, vm.main); return true; }

static Builtin ops[] = {
	{.name = "[]", .key = "[]", .fn = o_index, .reffirst = true, .intop = OpIndex},
	{.name = "[:]", .key = "[:]", .fn = o_section, .reffirst = true},
	{.name = "[]", .key = "[].", .fn = o_indexv, .reffirst = true, .intop = OpIndex},
	{.name = "[:]", .key = "[:].", .fn = o_sectionv, .reffirst = true},
	{.name = "+:", .key = "+:", .fn = o_plusoffset}, /* x[i+:j]'s end, the book's (offset) */
	{.name = "-:", .key = "-:", .fn = o_minusoffset},
	{.name = "...", .key = "to", .gen = o_to}, /* iconx names it "..." */
	{.name = "!", .key = "u!", .gen = o_bang, .reffirst = true},
	{.name = "?", .key = "u?", .fn = o_random, .reffirst = true},
	{.name = "&random", .key = "&random", .fn = k_random},
	{.name = ":=", .key = "n:=", .fn = o_nassign, .noderef = true},
	{.name = ":=:", .key = "n:=:", .fn = o_nswap, .noderef = true},
	{.name = "<-", .key = "n<-", .gen = o_nrevassign, .noderef = true},
	{.name = "<->", .key = "n<->", .gen = o_nrevswap, .noderef = true},
	{.name = "/", .key = "u/", .fn = o_null, .reffirst = true},
	{.name = "\\", .key = "u\\", .fn = o_nonnull, .reffirst = true},
	{.name = ".", .key = "u.", .fn = o_dot},
	{.name = "^", .key = "u^", .fn = o_refresh},
	{.name = "&current", .key = "&current", .fn = k_current},
	{.name = "&source", .key = "&source", .fn = k_source},
	{.name = "&main", .key = "&main", .fn = k_main},
};

void ops_init(void) {
	for (size_t i = 0; i < sizeof ops / sizeof ops[0]; i++)
		reg(&ops[i], BuiltinOp);
}
