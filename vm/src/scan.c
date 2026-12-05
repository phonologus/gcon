/*
 * String scanning and the string analysis functions, as iconx's.
 * &subject and &pos are global, as in iconx. Positions are bytes, but
 * under a step (Gcon's `with`, step.c), where they count elements.
 */
#include "vm.h"
#include "wcwidth.h"

#include <string.h>

#define FN(f) static bool f(Builtin *b, Value *a, int n, Value *out)
#define GENFN(f) static Gen *f(Builtin *b, Value *a, int n)
#define RESTFN(f) static bool f(Builtin *b, Value *a, int n, Value *out, int64_t *old)

/* A saved environment is held only in its scan's temporary, slot (it is
 * never copied: co-expressions copy locals, not temporaries), so it is
 * exchanged in place, and entering a scan reuses the environment the
 * scan's last run left there, which ended with it. A scan starts with
 * step, the step written where its ? is (rule 3, design.md "with"). */
void scanenter(Value v, Value *slot, Value step) {
	String s;
	if (VKIND(v) == KString) /* the usual subject: no call of cvstr */
		s = vstr(v);
	else if (!cvstr(v, &s))
		runerrv(103, v);
	ScanEnv *e = VKIND(*slot) == KScanEnv ? slot->w.p : gcnew(sizeof *e, T_SCANENV);
	e->subject = vm.subject;
	e->pos = vm.pos;
	e->step = vm.scanstep;
	e->steponly = false;
	vm.subject = s;
	vm.pos = 1;
	vm.scanstep = step;
	*slot = ptrval(KScanEnv, e);
}

/* scanswap exchanges the scanning environment with the one saved in
 * ev; a `with`'s (steponly, step.c's stepenter) holds only a step, which
 * &pos must lie on a boundary of (error 220). */
void scanswap(Value *ev) {
	ScanEnv *e = ev->w.p, t = *e;
	if (e->steponly) {
		step_check(t.step);
		e->step = vm.scanstep;
		vm.scanstep = t.step;
		return;
	}
	e->subject = vm.subject;
	e->pos = vm.pos;
	e->step = vm.scanstep;
	vm.subject = t.subject;
	vm.pos = t.pos;
	vm.scanstep = t.step;
}

/* ---- Generators used here and elsewhere ---- */

static bool failnext(Gen *g, Value *out) {
	(void)g;
	(void)out;
	return false;
}

Gen failgen = {failnext, NULL};

typedef struct Restorer {
	Gen g;
	Value v;
	int64_t old;
	bool done;
} Restorer;

static bool restnext(Gen *gg, Value *out) {
	Restorer *g = (Restorer *)gg;
	if (g->done) {
		vm.pos = g->old;
		return false;
	}
	g->done = true;
	*out = g->v;
	return true;
}

static void restmark(Gen *g) { markvalue(((Restorer *)g)->v); }

Gen *newrestorer(Value v, int64_t old) {
	Restorer *g = gcnew(sizeof *g, T_GEN);
	g->g.next = restnext;
	g->g.mark = restmark;
	g->v = v;
	g->old = old;
	return &g->g;
}

/* tabto sets &pos to p, giving the substring passed over and the old
 * &pos, which resumption restores. */
bool tabto(int64_t p, Value *out, int64_t *old) {
	*old = vm.pos;
	int64_t i = vm.pos, j = p;
	if (i > j) {
		int64_t t = i;
		i = j;
		j = t;
	}
	*out = strval(slice(vm.subject, i, j));
	vm.pos = p;
	return true;
}

/* scanargs converts the subject and range arguments a[k..k+2] as iconx's
 * str_anal: s defaults to &subject, and then i to &pos, else to 1; j to
 * the end. It fails if a position is out of range. */
static inline __attribute__((always_inline)) bool scanargs(Value *a, int n, int k, String *s, int64_t *i, int64_t *j) {
	Value sv = ARG(k), iv = ARG(k + 1), jv = ARG(k + 2);
	bool inull = ISNULL(iv);
	if (ISNULL(sv)) {
		*s = vm.subject;
		if (inull)
			*i = vm.pos;
	} else {
		*s = muststr(sv);
		if (inull)
			*i = 1;
	}
	int64_t len = s->n;
	if (!inull && !cvpos(mustint(iv), len, i))
		return false;
	if (ISNULL(jv))
		*j = len + 1;
	else {
		if (!cvpos(mustint(jv), len, j))
			return false;
		if (*i > *j) {
			int64_t t = *i;
			*i = *j;
			*j = t;
		}
	}
	return true;
}

static Cset *csetarg(Value *a, int n, int i, Cset *d) {
	if (ISNULL(ARG(i)))
		return d;
	return mustcset(a[i]);
}

static bool matches(String s, int64_t off, int64_t end, String t) {
	return off + t.n <= end && memcmp(s.s + off, t.s, (size_t)t.n) == 0;
}

/* ---- By element, under a step (Gcon's `with`, step.c) ----
 *
 * The scanning functions read the subject by the scan's step (rule 2,
 * vm.scanstep), and a string argument by the step where the call is
 * written (vm.step): positions then count elements, and are mapped to
 * &pos's bytes through the string's boundary array. Under bytes, they
 * are Icon 9.5's, by the code below each. */

/* argstep is the step a string analysis function reads its string by:
 * the scan's where s (a[k]) defaults to &subject, else the lexical. */
static inline int argstep(Value *a, int n, int k) {
	return ISNULL(ARG(k)) ? scanstep() : curstep();
}

/* setstep is argstep for a function that tests elements against a set:
 * a kset (kset: it is given one) under any step; a cset or uset is
 * error 157 under a step that only segments (step_alphabet). */
static inline int setstep(Value *a, int n, int k, bool kset) {
	int st = argstep(a, n, k);
	if (st >= StepGraphemes && !kset)
		step_alphabet(st, ISNULL(ARG(k)) ? vm.scanstep : vm.step);
	return st;
}

/* curelem is &pos as an element position of bd, &subject's. */
static int64_t curelem(Bounds bd) {
	int64_t e = step_at(bd, vm.pos);
	if (!e)
		runerrv(220, intval(vm.pos));
	return e;
}

/* elargs is scanargs by element under step st: i and j element
 * positions of s, whose boundaries are bd. */
static bool elargs(Value *a, int n, int k, int st, String *s, Bounds *bd, int64_t *i, int64_t *j) {
	Value sv = ARG(k), iv = ARG(k + 1), jv = ARG(k + 2);
	*s = ISNULL(sv) ? vm.subject : muststr(sv);
	int64_t ii = ISNULL(iv) ? 0 : mustint(iv), jj = ISNULL(jv) ? 0 : mustint(jv);
	*bd = step_bounds(*s, st);
	if (ISNULL(iv))
		*i = ISNULL(sv) ? curelem(*bd) : 1;
	else if (!cvpos(ii, bd->n, i))
		return false;
	if (ISNULL(jv))
		*j = bd->n + 1;
	else {
		if (!cvpos(jj, bd->n, j))
			return false;
		if (*i > *j) {
			int64_t t = *i;
			*i = *j;
			*j = t;
		}
	}
	return true;
}

/* elin reports whether s's element e (from 0) is in the cset c, uset u
 * or kset k (one is given). */
static inline bool elin(String s, Bounds bd, int64_t e, const Cset *c, const Uset *u, const Kset *k) {
	return step_member(s.s + bd.off[e], bd.off[e + 1] - bd.off[e], c, u, k);
}

/* ---- Keywords and operators ---- */

static Var subjectvar = {VSubject, 0, 0, {0, {0}}, 0};
static Var posvar = {VPos, 0, 0, {0, {0}}, 0};

FN(k_subject) { (void)b; (void)a; (void)n; *out = ptrval(KVar, &subjectvar); return true; }
FN(k_pos) { (void)b; (void)a; (void)n; *out = ptrval(KVar, &posvar); return true; }

/* =s is tab(match(s)). */
RESTFN(o_tabmatch) {
	(void)b;
	(void)n;
	String t = muststr(a[0]);
	if (scanstep() != StepBytes) { /* and ending on a boundary */
		if (!matches(vm.subject, vm.pos - 1, vm.subject.n, t) ||
		    !step_at(step_bounds(vm.subject, scanstep()), vm.pos + t.n))
			return false;
		return tabto(vm.pos + t.n, out, old);
	}
	if (!matches(vm.subject, vm.pos - 1, vm.subject.n, t))
		return false;
	return tabto(vm.pos + t.n, out, old);
}

FN(o_compl) {
	(void)b;
	(void)n;
	if (VKIND(a[0]) == KUset) {
		*out = ptrval(KUset, ucomplement(a[0].w.p));
		return true;
	}
	if (VKIND(a[0]) == KKset) {
		*out = ptrval(KKset, kcomplement(a[0].w.p));
		return true;
	}
	*out = ptrval(KCset, complement(mustcset(a[0])));
	return true;
}

/* ---- Functions ---- */

/* cset(x) converts x to a cset, failing if it cannot; a uset is never
 * made a cset (error 128); of a kset, its one-byte members. */
FN(f_cset) {
	(void)b;
	if (VKIND(ARG(0)) == KUset)
		runerrv(128, a[0]);
	if (VKIND(ARG(0)) == KKset) {
		*out = ptrval(KCset, kset_cset(a[0].w.p));
		return true;
	}
	Cset *c;
	if (!cvcset(ARG(0), &c))
		return false;
	*out = ptrval(KCset, c);
	return true;
}

/* uset(x) converts x to a uset, failing if it cannot: a string's
 * characters read as UTF-8, and a cset's members exactly, the one
 * conversion from a cset to a uset, which is never made silently; of a
 * kset, its one-character members. */
FN(f_uset) {
	(void)b;
	if (VKIND(ARG(0)) == KKset) {
		*out = ptrval(KUset, kset_uset(a[0].w.p));
		return true;
	}
	if (VKIND(ARG(0)) == KCset) {
		*out = ptrval(KUset, usetofcset(a[0].w.p));
		return true;
	}
	Uset *u;
	if (!cvuset(ARG(0), &u))
		return false;
	*out = ptrval(KUset, u);
	return true;
}

RESTFN(f_tab) {
	(void)b;
	int64_t p;
	if (scanstep() != StepBytes) {
		Bounds bd = step_bounds(vm.subject, scanstep());
		if (!cvpos(mustint(ARG(0)), bd.n, &p))
			return false;
		return tabto(bd.off[p - 1] + 1, out, old);
	}
	if (!cvpos(mustint(ARG(0)), vm.subject.n, &p))
		return false;
	return tabto(p, out, old);
}

RESTFN(f_move) {
	(void)b;
	int64_t k = mustint(ARG(0));
	if (scanstep() != StepBytes) {
		Bounds bd = step_bounds(vm.subject, scanstep());
		int64_t e = curelem(bd);
		if (k < 1 - e || k > bd.n + 1 - e)
			return false;
		return tabto(bd.off[e + k - 1] + 1, out, old);
	}
	if (k < 1 - vm.pos || k > vm.subject.n + 1 - vm.pos)
		return false;
	return tabto(vm.pos + k, out, old);
}

FN(f_pos) {
	(void)b;
	int64_t p;
	if (scanstep() != StepBytes) {
		Bounds bd = step_bounds(vm.subject, scanstep());
		if (!cvpos(mustint(ARG(0)), bd.n, &p) || p != curelem(bd))
			return false;
		*out = intval(p);
		return true;
	}
	if (!cvpos(mustint(ARG(0)), vm.subject.n, &p) || p != vm.pos)
		return false;
	*out = intval(p);
	return true;
}

FN(f_match) {
	(void)b;
	String s;
	int64_t i, j;
	int st = argstep(a, n, 1);
	if (st != StepBytes) { /* a match that ends on a boundary (Q4) */
		Bounds bd;
		if (!elargs(a, n, 1, st, &s, &bd, &i, &j))
			return false;
		String t = muststr(ARG(0));
		int64_t from = bd.off[i - 1], e;
		if (!matches(s, from, bd.off[j - 1], t) || !(e = step_at(bd, from + t.n + 1)))
			return false;
		*out = intval(e);
		return true;
	}
	if (!scanargs(a, n, 1, &s, &i, &j))
		return false;
	String t = muststr(ARG(0));
	*out = intval(i + t.n);
	return matches(s, i - 1, j - 1, t);
}

typedef struct FindGen {
	Gen g;
	String s, t;
	int64_t off, end;
	int st; /* the step, if not bytes: findelnext */
} FindGen;

/* search finds t in s[off, end), or returns NULL: a loop for a short t,
 * where memmem's set-up (and its call of memcmp) was a fifth of
 * "abcde" ? find("de"); memmem for a long one. */
static inline const char *search(String s, int64_t off, int64_t end, String t) {
	if (t.n > 16)
		return memmem(s.s + off, (size_t)(end - off), t.s, (size_t)t.n);
	const char *p = s.s + off, *q = t.s;
	char c = q[0];
	for (int64_t k = end - off - t.n; k >= 0; k--, p++) {
		if (*p != c)
			continue;
		int64_t i = 1;
		while (i < t.n && p[i] == q[i])
			i++;
		if (i == t.n)
			return p;
	}
	return NULL;
}

static bool findnext(Gen *gg, Value *out) {
	FindGen *g = (FindGen *)gg;
	if (g->off > g->end)
		return false;
	const char *p = g->t.n == 0 ? g->s.s + g->off
				    : search(g->s, g->off, g->end, g->t);
	if (p) {
		int64_t k = p - g->s.s;
		*out = intval(k + 1);
		g->off = k + 1;
		return true;
	}
	g->off = g->end + 1;
	return false;
}

/* findelnext is findnext under a step (FindGen.st): only a match that
 * begins and ends on boundaries counts (Q4), produced as an element
 * position; off and end stay byte offsets. */
static bool findelnext(Gen *gg, Value *out) {
	FindGen *g = (FindGen *)gg;
	Bounds bd = step_bounds(g->s, g->st);
	while (g->off <= g->end) {
		const char *p = g->t.n == 0 ? g->s.s + g->off
					    : search(g->s, g->off, g->end, g->t);
		if (!p)
			break;
		int64_t k = p - g->s.s, e = step_at(bd, k + 1);
		g->off = k + 1;
		if (e && step_at(bd, k + 1 + g->t.n)) {
			*out = intval(e);
			return true;
		}
	}
	g->off = g->end + 1;
	return false;
}

static void findmark(Gen *gg) {
	FindGen *g = (FindGen *)gg;
	markptr(g->s.s);
	markptr(g->t.s);
}

GENFN(f_find) {
	(void)b;
	String s;
	int64_t i, j;
	int st = argstep(a, n, 1);
	Bounds bd = {0};
	if (st != StepBytes ? !elargs(a, n, 1, st, &s, &bd, &i, &j) : !scanargs(a, n, 1, &s, &i, &j))
		return &failgen;
	if (st != StepBytes) /* byte offsets from here */
		i = bd.off[i - 1] + 1, j = bd.off[j - 1] + 1;
	bool (*next)(Gen *, Value *) = st != StepBytes ? findelnext : findnext;
	FindGen *g = newgen(sizeof *g, next);
	g->g.next = next;
	g->g.mark = findmark;
	g->t = muststr(ARG(0));
	g->s = s;
	g->off = i - 1;
	g->end = j - 1;
	g->st = st;
	return &g->g;
}

/* With a uset, characters are read as UTF-8 within the first end bytes
 * of s (a sequence the region's end splits is bytes). uat reads the
 * character at off: an ASCII byte with no decoding; from 0x80, a valid
 * sequence is a code point, and any other byte is that byte (*byte). */
static inline int32_t uat(String s, int64_t off, int64_t end, int *w, bool *byte) {
	uint8_t b = (uint8_t)s.s[off];
	*w = 1;
	*byte = true;
	if (b < 0x80)
		return b;
	int32_t r = utf8decode((const uint8_t *)s.s + off, (size_t)(end - off), w);
	if (r == RuneError && *w == 1)
		return b;
	*byte = false;
	return r;
}

static inline bool uhas(const Uset *u, int32_t r, bool byte) {
	return byte ? uset_hasbyte(u, r) : uset_hasrune(u, r);
}

static inline bool uin(const Uset *u, String s, int64_t off, int64_t end, int *w) {
	bool byte;
	int32_t r = uat(s, off, end, w, &byte);
	return uhas(u, r, byte);
}

typedef struct UptoGen {
	Gen g;
	Cset *c;
	Uset *u; /* if set, characters are read as UTF-8 */
	Kset *k; /* if set, elements are tested as strings, under any step */
	String s;
	int64_t off, end;
	int st;  /* the step */
	bool el; /* by element (a step other than bytes, or a kset): off and end are elements */
} UptoGen;

static bool uptonext(Gen *gg, Value *out) {
	UptoGen *g = (UptoGen *)gg;
	if (g->el) {
		Bounds bd = step_bounds(g->s, g->st);
		for (int64_t e = g->off; e < g->end; e++)
			if (elin(g->s, bd, e, g->c, g->u, g->k)) {
				g->off = e + 1;
				*out = intval(e + 1);
				return true;
			}
		g->off = g->end;
		return false;
	}
	const uint8_t *s = (const uint8_t *)g->s.s;
	if (g->u) {
		for (int64_t o = g->off; o < g->end;) {
			int w;
			if (uin(g->u, g->s, o, g->end, &w)) {
				g->off = o + w;
				*out = intval(o + 1);
				return true;
			}
			o += w;
		}
		g->off = g->end;
		return false;
	}
	const Cset *c = g->c;
	for (int64_t o = g->off; o < g->end; o++)
		if (cset_has(c, s[o])) {
			g->off = o + 1;
			*out = intval(o + 1);
			return true;
		}
	g->off = g->end;
	return false;
}

static void uptomark(Gen *gg) {
	UptoGen *g = (UptoGen *)gg;
	markptr(g->s.s);
	if (g->k)
		markvalue(ptrval(KKset, g->k));
	else if (g->u)
		markvalue(ptrval(KUset, g->u));
	else
		markvalue(ptrval(KCset, g->c));
}

/* setarg takes a scanning function's set argument: a kset, a uset, or a
 * cset (a string converted). */
static void setarg(Value v, Cset **c, Uset **u, Kset **k) {
	*c = NULL, *u = NULL, *k = NULL;
	if (VKIND(v) == KKset)
		*k = v.w.p;
	else if (VKIND(v) == KUset)
		*u = v.w.p;
	else
		*c = mustcset(v);
}

GENFN(f_upto) {
	(void)b;
	Cset *c;
	Uset *u;
	Kset *k;
	setarg(ARG(0), &c, &u, &k);
	String s;
	int64_t i, j;
	int st = setstep(a, n, 1, k);
	bool el = st != StepBytes || k;
	Bounds bd;
	if (el && !elargs(a, n, 1, st, &s, &bd, &i, &j))
		return &failgen;
	if (!el && !scanargs(a, n, 1, &s, &i, &j))
		return &failgen;
	UptoGen *g = newgen(sizeof *g, uptonext);
	g->g.next = uptonext;
	g->g.mark = uptomark;
	g->c = c;
	g->u = u;
	g->k = k;
	g->s = s;
	g->off = i - 1;
	g->end = j - 1;
	g->st = st;
	g->el = el;
	return &g->g;
}

FN(f_many) {
	(void)b;
	Cset *c;
	Uset *u;
	Kset *k;
	setarg(ARG(0), &c, &u, &k);
	String s;
	int64_t i, j;
	int st = setstep(a, n, 1, k);
	if (st != StepBytes || k) {
		Bounds bd;
		if (!elargs(a, n, 1, st, &s, &bd, &i, &j))
			return false;
		int64_t e = i - 1;
		while (e < j - 1 && elin(s, bd, e, c, u, k))
			e++;
		*out = intval(e + 1);
		return e > i - 1;
	}
	if (!scanargs(a, n, 1, &s, &i, &j))
		return false;
	const uint8_t *p = (const uint8_t *)s.s;
	int64_t off = i - 1, end = j - 1;
	if (u) {
		int w;
		while (off < end && uin(u, s, off, end, &w))
			off += w;
	} else
		while (off < end && cset_has(c, p[off]))
			off++;
	*out = intval(off + 1);
	return off > i - 1;
}

FN(f_any) {
	(void)b;
	Cset *c;
	Uset *u;
	Kset *k;
	setarg(ARG(0), &c, &u, &k);
	String s;
	int64_t i, j;
	int st = setstep(a, n, 1, k);
	if (st != StepBytes || k) {
		Bounds bd;
		if (!elargs(a, n, 1, st, &s, &bd, &i, &j) || i >= j)
			return false;
		*out = intval(i + 1);
		return elin(s, bd, i - 1, c, u, k);
	}
	if (!scanargs(a, n, 1, &s, &i, &j) || i >= j)
		return false;
	if (u) {
		int w;
		bool in = uin(u, s, i - 1, j - 1, &w);
		*out = intval(i + w);
		return in;
	}
	*out = intval(i + 1);
	return cset_has(c, (uint8_t)s.s[i - 1]);
}

/* bal reads bytes with csets, and UTF-8 characters if any of its cset
 * arguments is a uset: then all are usets (a cset converted exactly),
 * and c1 defaults to &uset; by element under a step, or if any is a
 * kset (balelnext). */
typedef struct BalGen {
	Gen g;
	Cset *c1, *c2, *c3;
	Uset *u1, *u2, *u3; /* if set, characters are read as UTF-8 */
	Kset *k1, *k2, *k3; /* by element: a set that is a kset */
	String s;
	int64_t off, end, cnt;
	int st;    /* the step (balelnext) */
	bool any1; /* under a step: c1 omitted, any element */
} BalGen;

static bool balnext(Gen *gg, Value *out) {
	BalGen *g = (BalGen *)gg;
	while (g->off < g->end) {
		int64_t o = g->off;
		bool in1, in2, in3;
		if (g->u1) {
			int w;
			bool byte;
			int32_t r = uat(g->s, o, g->end, &w, &byte);
			in1 = uhas(g->u1, r, byte);
			in2 = uhas(g->u2, r, byte);
			in3 = uhas(g->u3, r, byte);
			g->off += w;
		} else {
			uint8_t ch = (uint8_t)g->s.s[o];
			in1 = cset_has(g->c1, ch);
			in2 = cset_has(g->c2, ch);
			in3 = cset_has(g->c3, ch);
			g->off++;
		}
		bool suspend = g->cnt == 0 && in1;
		if (in2)
			g->cnt++;
		else if (in3)
			g->cnt--;
		if (suspend) {
			if (g->cnt < 0)
				g->end = g->off;
			*out = intval(o + 1);
			return true;
		}
		if (g->cnt < 0)
			return false;
	}
	return false;
}

/* balelnext is balnext by element (BalGen.st): elements, each tested
 * against its set (a cset, a uset or a kset), c1 any element if
 * omitted (any1); off and end are elements. */
static bool balelnext(Gen *gg, Value *out) {
	BalGen *g = (BalGen *)gg;
	Bounds bd = step_bounds(g->s, g->st);
	while (g->off < g->end) {
		int64_t e = g->off++;
		bool in1 = g->any1 || elin(g->s, bd, e, g->c1, g->u1, g->k1);
		bool in2 = elin(g->s, bd, e, g->c2, g->u2, g->k2), in3 = elin(g->s, bd, e, g->c3, g->u3, g->k3);
		bool suspend = g->cnt == 0 && in1;
		if (in2)
			g->cnt++;
		else if (in3)
			g->cnt--;
		if (suspend) {
			if (g->cnt < 0)
				g->end = g->off;
			*out = intval(e + 1);
			return true;
		}
		if (g->cnt < 0)
			return false;
	}
	return false;
}

static Cset *lparen, *rparen;
static Kset *klparen, *krparen; /* bal's defaults under a step that only segments */

static void balmark(Gen *gg) {
	BalGen *g = (BalGen *)gg;
	markptr(g->s.s);
	Cset *cs[3] = {g->c1, g->c2, g->c3};
	Uset *us[3] = {g->u1, g->u2, g->u3};
	Kset *ks[3] = {g->k1, g->k2, g->k3};
	for (int k = 0; k < 3; k++) { /* mixed under a step (balelnext) */
		if (ks[k])
			markvalue(ptrval(KKset, ks[k]));
		if (us[k])
			markvalue(ptrval(KUset, us[k]));
		if (cs[k])
			markvalue(ptrval(KCset, cs[k]));
	}
}

static Uset *usetarg(Value *a, int n, int i, Uset *d) {
	if (ISNULL(ARG(i)))
		return d;
	return mustuset(a[i]);
}

GENFN(f_bal) {
	(void)b;
	String s;
	int64_t i, j;
	bool kel = VKIND(ARG(0)) == KKset || VKIND(ARG(1)) == KKset || VKIND(ARG(2)) == KKset;
	int st = argstep(a, n, 3);
	bool segments = st >= StepGraphemes; /* only ksets test its elements */
	if (st != StepBytes || kel) { /* each set a cset, a uset or a kset, by element */
		if (segments) /* a cset or uset given is error 157 */
			for (int k = 0; k < 3; k++)
				if (!ISNULL(ARG(k)) && VKIND(ARG(k)) != KKset)
					step_alphabet(st, ISNULL(ARG(3)) ? vm.scanstep : vm.step);
		Bounds bd;
		bool ok = elargs(a, n, 3, st, &s, &bd, &i, &j);
		BalGen *g = gcnew(sizeof *g, T_GEN);
		g->g.next = balelnext;
		g->g.mark = balmark;
		g->any1 = ISNULL(ARG(0));
		Cset **cs[3] = {&g->c1, &g->c2, &g->c3}, *dflt[3] = {CsetAll, lparen, rparen};
		Uset **us[3] = {&g->u1, &g->u2, &g->u3};
		Kset **ks[3] = {&g->k1, &g->k2, &g->k3}, *kdflt[3] = {NULL, klparen, krparen};
		for (int k = 0; k < 3; k++) {
			*cs[k] = NULL, *us[k] = NULL, *ks[k] = NULL;
			if (VKIND(ARG(k)) == KKset)
				*ks[k] = a[k].w.p;
			else if (VKIND(ARG(k)) == KUset)
				*us[k] = a[k].w.p;
			else if (segments && k > 0) /* omitted: "(" and ")" as strings */
				*ks[k] = kdflt[k];
			else
				*cs[k] = csetarg(a, n, k, dflt[k]);
		}
		if (!ok)
			return &failgen;
		g->s = s;
		g->off = i - 1;
		g->end = j - 1;
		g->cnt = 0;
		g->st = st;
		return &g->g;
	}
	bool ok = scanargs(a, n, 3, &s, &i, &j);
	bool uni = VKIND(ARG(0)) == KUset || VKIND(ARG(1)) == KUset || VKIND(ARG(2)) == KUset;
	Cset *c1 = NULL, *c2 = NULL, *c3 = NULL;
	Uset *u1 = NULL, *u2 = NULL, *u3 = NULL;
	if (uni) {
		u1 = usetarg(a, n, 0, UsetUniv);
		u2 = usetarg(a, n, 1, usetofcset(lparen));
		u3 = usetarg(a, n, 2, usetofcset(rparen));
	} else {
		c1 = csetarg(a, n, 0, CsetAll);
		c2 = csetarg(a, n, 1, lparen);
		c3 = csetarg(a, n, 2, rparen);
	}
	if (!ok)
		return &failgen;
	BalGen *g = gcnew(sizeof *g, T_GEN);
	g->g.next = balnext;
	g->g.mark = balmark;
	g->c1 = c1, g->c2 = c2, g->c3 = c3;
	g->u1 = u1, g->u2 = u2, g->u3 = u3;
	g->s = s;
	g->off = i - 1;
	g->end = j - 1;
	return &g->g;
}

static Builtin ops[] = {
	{.name = "&subject", .key = "&subject", .fn = k_subject},
	{.name = "&pos", .key = "&pos", .fn = k_pos},
	{.name = "=", .key = "u=", .restore = o_tabmatch},
	{.name = "~", .key = "u~", .fn = o_compl},
};

/* ---- The step over one character (link gcon): unext and uprev, in
 * mirror image, as Go's utf8.DecodeRune and DecodeLastRune; ufull, as
 * its FullRune asked of the end; and umember, a character's membership
 * of a uset. The uset scanning functions are, by definition, a step and
 * a membership test (design.md, "utf8 and unicode"). */

/* unext(s, i) is the end of the character that begins at i: s defaults
 * to &subject and then i to &pos, else to 1. It fails at the end of s. */
FN(f_unext) {
	(void)b;
	String s;
	int64_t i, j;
	if (!scanargs(a, n, 0, &s, &i, &j) || i > s.n)
		return false;
	int w;
	utf8decode((const uint8_t *)s.s + i - 1, (size_t)(s.n - i + 1), &w);
	*out = intval(i + w);
	return true;
}

/* uprev(s, i) is the start of the character that ends at i: s defaults
 * to &subject and then i to &pos, else to 0 (the end). It fails at the
 * start of s. */
FN(f_uprev) {
	(void)b;
	Value sv = ARG(0), iv = ARG(1);
	String s;
	int64_t i;
	if (ISNULL(sv)) {
		s = vm.subject;
		i = vm.pos;
	} else {
		s = muststr(sv);
		i = s.n + 1;
	}
	if (!ISNULL(iv) && !cvpos(mustint(iv), s.n, &i))
		return false;
	if (i <= 1)
		return false;
	int w;
	utf8decodelast((const uint8_t *)s.s, (size_t)(i - 1), &w);
	*out = intval(i - w);
	return true;
}


/* gnext(s, i) is the end of the grapheme (an extended grapheme cluster,
 * UAX #29) that begins at i, and gprev(s, i) the start of the one that
 * ends at i, s cut off at i (step.c), as unext and uprev are of a
 * character, their defaults theirs: &graphemes is gnext. */
FN(f_gnext) {
	(void)b;
	String s;
	int64_t i, j;
	if (!scanargs(a, n, 0, &s, &i, &j) || i > s.n)
		return false;
	*out = intval(step_gnext(s.s, s.n, i - 1) + 1);
	return true;
}

FN(f_gprev) {
	(void)b;
	Value sv = ARG(0), iv = ARG(1);
	String s;
	int64_t i;
	if (ISNULL(sv)) {
		s = vm.subject;
		i = vm.pos;
	} else {
		s = muststr(sv);
		i = s.n + 1;
	}
	if (!ISNULL(iv) && !cvpos(mustint(iv), s.n, &i))
		return false;
	if (i <= 1)
		return false;
	*out = intval(step_gprev(s.s, s.n, i - 1) + 1);
	return true;
}


/* uwidth(s, i) is the width of s in terminal columns (wcwidth.c): a
 * grapheme at a time, East Asian Ambiguous characters i columns, 1 (the
 * default) or 2. It fails if s holds a control character. */
FN(f_uwidth) {
	(void)b;
	String s = muststr(ARG(0));
	int64_t ambig = ISNULL(ARG(1)) ? 1 : mustint(ARG(1));
	if (ambig != 1 && ambig != 2)
		runerrv(205, ARG(1));
	long w = u8width(s.s, (size_t)s.n, (int)ambig);
	if (w < 0)
		return false;
	*out = intval(w);
	return true;
}

/* ufull(s) is the position where a character cut off at the end of s
 * begins, or *s + 1 if none is: only the last lead byte, within the last
 * three, can begin one. s defaults to &subject. */
FN(f_ufull) {
	(void)b;
	String s = ISNULL(ARG(0)) ? vm.subject : muststr(ARG(0));
	const uint8_t *p = (const uint8_t *)s.s;
	int64_t lim = s.n >= 3 ? s.n - 3 : 0;
	for (int64_t k = s.n - 1; k >= lim; k--)
		if ((p[k] & 0xC0) != 0x80) {
			if (!utf8full(p + k, (size_t)(s.n - k))) {
				*out = intval(k + 1);
				return true;
			}
			break;
		}
	*out = intval(s.n + 1);
	return true;
}

/* umember(u, s) is s if s, one character (error 205 otherwise, as
 * uord), is a member of the uset u, and fails otherwise. */
FN(f_umember) {
	(void)b;
	Uset *u = mustuset(ARG(0));
	String s = muststr(ARG(1));
	if (s.n == 0)
		runerrv(205, strval(s));
	int w;
	bool byte;
	int32_t r = uat(s, 0, s.n, &w, &byte);
	if (w != s.n)
		runerrv(205, strval(s));
	if (!uhas(u, r, byte))
		return false;
	*out = strval(s);
	return true;
}

static Builtin fns[] = {
	{.name = "cset", .fn = f_cset},
	{.name = "uset", .fn = f_uset},
	{.name = "tab", .restore = f_tab},
	{.name = "move", .restore = f_move},
	{.name = "pos", .fn = f_pos},
	{.name = "match", .fn = f_match},
	{.name = "find", .gen = f_find},
	{.name = "upto", .gen = f_upto},
	{.name = "many", .fn = f_many},
	{.name = "any", .fn = f_any},
	{.name = "bal", .gen = f_bal},
	{.name = "gnext", .fn = f_gnext},
	{.name = "gprev", .fn = f_gprev},
	{.name = "unext", .fn = f_unext},
	{.name = "uwidth", .fn = f_uwidth},
	{.name = "uprev", .fn = f_uprev},
	{.name = "ufull", .fn = f_ufull},
	{.name = "umember", .fn = f_umember},
};

void scan_init(void) {
	lparen = csetfrom("(", 1);
	rparen = csetfrom(")", 1);
	gcroot((void **)&lparen);
	gcroot((void **)&rparen);
	klparen = ksetofstrings(&(String){"(", 1}, 1, false);
	krparen = ksetofstrings(&(String){")", 1}, 1, false);
	gcroot((void **)&klparen);
	gcroot((void **)&krparen);
	for (size_t i = 0; i < sizeof ops / sizeof ops[0]; i++)
		reg(&ops[i], BuiltinOp);
	for (size_t i = 0; i < sizeof fns / sizeof fns[0]; i++)
		reg(&fns[i], BuiltinFunction);
}
