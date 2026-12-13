/*
 * The step (Gcon, link gcon): what an element of a string is, given by
 * `with p do e` (design.md, "with"). An operator or a call written inside
 * e names the `with`'s hidden local as its step (compile.c, F_WITH); the
 * interpreter puts that local's value in vm.step before it runs the
 * built-in, and &null (bytes, Icon 9.5's) otherwise. A built-in that
 * reads a string by element asks curstep(), and under any step but bytes
 * reads its string through a boundary array: the byte offsets of the
 * string's elements, made once per string and step and cached here.
 *
 * The steps: &bytes (&null), &codepoints (the function unext: a code
 * point of valid UTF-8, or else a single byte, as unext steps) and
 * &graphemes (the function gnext: an extended grapheme cluster, UAX #29).
 */
#include "vm.h"
#include "wcwidth.h"

#include <stdlib.h>
#include <string.h>

static Builtin *unextb, *gnextb; /* the functions unext (&codepoints) and gnext (&graphemes) */

/* The procedures used as steps, a user's (StepUser + index): a few, kept
 * for the life of the program, so that a kind is a small integer. */
static Value *usersteps;
static int nusersteps, capusersteps;

void step_mark(void) {
	for (int i = 0; i < nusersteps; i++)
		markvalue(usersteps[i]);
}

int step_kind(Value v) {
	if (ISNULL(v))
		return StepBytes;
	if (VKIND(v) == KBuiltin && v.w.p == unextb)
		return StepCodepoints;
	if (VKIND(v) == KBuiltin && v.w.p == gnextb)
		return StepGraphemes;
	if (VKIND(v) != KProc)
		return -1;
	for (int i = 0; i < nusersteps; i++)
		if (usersteps[i].w.p == v.w.p)
			return StepUser + i;
	if (nusersteps == capusersteps) {
		capusersteps = capusersteps ? 2 * capusersteps : 8;
		usersteps = xrealloc(usersteps, (size_t)capusersteps * sizeof *usersteps);
	}
	usersteps[nusersteps] = v;
	return StepUser + nusersteps++;
}

/* `with`(x) produces x if it is a step, else run-time error 156: the
 * check at a `with`'s entry (compile.c), before its hidden local takes it. */
static bool o_with(Builtin *b, Value *a, int n, Value *out) {
	(void)b;
	(void)n;
	Value v = deref(a[0]);
	if (step_kind(v) < 0)
		runerrv(156, v);
	*out = v;
	return true;
}

/* step_cpwidth is the width of the element at off under &codepoints: a
 * valid UTF-8 sequence, or one byte (unext's step). */
static int64_t step_cpwidth(String s, int64_t off) {
	if ((uint8_t)s.s[off] < 0x80)
		return 1;
	int w;
	utf8decode((const uint8_t *)s.s + off, (size_t)(s.n - off), &w);
	return w;
}

/* ---- Graphemes: &graphemes's step, gnext, and its mirror gprev, are
 * wcwidth.c's (extended grapheme clusters, UAX #29). */

int64_t step_gnext(const char *s, int64_t n, int64_t off) {
	return (int64_t)u8gnext(s, (size_t)n, (size_t)off);
}

int64_t step_gprev(const char *s, int64_t n, int64_t off) {
	(void)n;
	return (int64_t)u8gprev(s, (size_t)off);
}

/* step_width is the width of the element at off under the step kind
 * (one byte where off is not a boundary of a user's step). */
int64_t step_width(String s, int64_t off, int kind) {
	switch (kind) {
	case StepBytes:
		return 1;
	case StepCodepoints:
		return step_cpwidth(s, off);
	case StepGraphemes:
		return step_gnext(s.s, s.n, off) - off;
	default: {
		Bounds b = step_bounds(s, kind);
		int64_t e = step_at(b, off + 1);
		return e && e <= b.n ? b.off[e] - off : 1;
	}
	}
}

/* ---- Boundary arrays ----
 *
 * A small cache, by the string's bytes (address and length) and the
 * step: strings do not change, but the collector may free one and
 * another take its place, so a collection forgets the addresses of the
 * strings it frees (step_forget, after marking: the cache holds them
 * weakly; a string that survives keeps its address, since the collector
 * moves nothing). An array is freed only when its slot is reused, never
 * by a collection, and the slot reused is the least recently used, so
 * that a built-in may hold the arrays of the few strings it reads (map's
 * three; fewer than NCACHE) across later calls and allocations.
 *
 * A user's step (a procedure) fills its arrays in Gcon: where one is
 * missing, step_bounds leaves the built-in (longjmp, before it has
 * changed anything) for run() (interp.c), which calls gcon._stepfill
 * (lib/gcon/gcon.gcn) on the step and the string, and once that returns
 * the boundaries (step_install) runs the interrupted instruction again;
 * this time the array is here. Its entry keeps a copy of the string, so
 * that a collection does not lose it, and a string made afresh by each
 * try (a conversion) finds it again. */

enum { NCACHE = 8 };

static struct {
	const char *s; /* the string's address, until a collection */
	int64_t n;
	int kind;
	char *key;     /* a user's step's: a copy of the string */
	int64_t *off, nel, cap; /* cap: off's room, for reuse */
	uint64_t used; /* when last returned, kept across step_forget */
} cache[NCACHE];
static uint64_t tick;

void step_forget(void) {
	for (int i = 0; i < NCACHE; i++) {
		if (!cache[i].s || gc_survives(cache[i].s))
			continue; /* the string lives on, where it was: the collector moves nothing */
		cache[i].s = NULL;
		if (!cache[i].key)
			cache[i].n = -1;
	}
}

/* lookup is the slot holding s's array under kind, or -1; *lru then the
 * slot least recently used. The slot last found is tried first: a
 * scan's built-ins and generators ask for their subject's, again and
 * again. */
static int mru;

static int lookup(String s, int kind, int *lru) {
	if (cache[mru].off && cache[mru].s == s.s && cache[mru].n == s.n && cache[mru].kind == kind) {
		cache[mru].used = ++tick;
		return mru;
	}
	*lru = 0;
	for (int i = 0; i < NCACHE; i++) {
		if (cache[i].off && cache[i].n == s.n && cache[i].kind == kind &&
		    (cache[i].s == s.s || (cache[i].key && !memcmp(cache[i].key, s.s, (size_t)s.n)))) {
			cache[i].s = s.s;
			cache[i].used = ++tick;
			mru = i;
			return i;
		}
		if (cache[i].used < cache[*lru].used)
			*lru = i;
	}
	return -1;
}

static void store(int slot, String s, int kind, char *key, int64_t *off, int64_t nel, int64_t cap) {
	free(cache[slot].off);
	free(cache[slot].key);
	cache[slot].s = s.s, cache[slot].n = s.n, cache[slot].kind = kind, cache[slot].key = key;
	cache[slot].off = off, cache[slot].nel = nel, cache[slot].cap = cap, cache[slot].used = ++tick;
	mru = slot;
}

Bounds step_bounds(String s, int kind) {
	static const int64_t none[1] = {0};
	int slot, i = lookup(s, kind, &slot);
	if (i >= 0)
		return (Bounds){cache[i].off, cache[i].nel};
	if (kind >= StepUser) {
		if (s.n == 0)
			return (Bounds){none, 0};
		Value p = usersteps[kind - StepUser];
		if (!vm.fillproc) {
			Program *pg = vm.prog;
			for (int g = 0; g < pg->nglobals; g++)
				if (pg->globalnames[g].n == 14 && !memcmp(pg->globalnames[g].s, "gcon._stepfill", 14) &&
				    VKIND(vm.globals[g]) == KProc)
					vm.fillproc = vm.globals[g].w.p;
			if (!vm.fillproc) /* the program does not hold lib/gcon/gcon.gcn's */
				runerrv(156, p);
		}
		vm.needstep = p;
		vm.needstr = strval(s);
		longjmp(vm.jmp, 2);
	}
	/* The evicted slot's array, if it has room and is not much larger (a
	 * slot is not to keep a long string's array for short ones): it is
	 * no longer valid either way, step_bounds's arrays lasting until 8
	 * more are made. */
	int64_t *off, k = 0, cap = s.n + 1;
	if (cache[slot].off && cache[slot].cap >= cap && cache[slot].cap <= 4 * cap + 64) {
		off = cache[slot].off, cap = cache[slot].cap;
		cache[slot].off = NULL;
	} else
		off = xmalloc((size_t)cap * sizeof *off);
	for (int64_t j = 0; j < s.n; j += kind == StepCodepoints ? step_cpwidth(s, j) : step_width(s, j, kind))
		off[k++] = j;
	off[k] = s.n;
	store(slot, s, kind, NULL, off, k, cap);
	return (Bounds){off, k};
}

/* step_count is the number of s's elements under kind: *s. A short
 * string's code points are counted, eight ASCII bytes at a time, not
 * found by making its array: a word is sized once, as a formatter does,
 * and an array made for it would be a cache miss's malloc and fill. A
 * longer one's are step_bounds's, cached for the next time. */
int64_t step_count(String s, int kind) {
	if (kind != StepCodepoints || s.n > 256)
		return step_bounds(s, kind).n;
	int64_t k = 0, j = 0;
	while (j < s.n) {
		uint64_t w;
		if (j + 8 <= s.n && (memcpy(&w, s.s + j, 8), (w & 0x8080808080808080ULL) == 0)) {
			j += 8, k += 8;
			continue;
		}
		j += step_cpwidth(s, j);
		k++;
	}
	return k;
}

/* step_install takes the boundaries of the string sv under the user's
 * step, the list gcon._stepfill made of the positions where its
 * elements end: integers, increasing, the last the end of the string,
 * else run-time error 221 (the step does not segment it). Its offending
 * value is the string, not the value or position at fault: the string
 * is what the operation's traceback may not show, and what a step that
 * stops short (the usual mistake: it fails on a character it does not
 * expect) is understood from. */
void step_install(Value step, Value sv, Value lv) {
	String s = vstr(sv);
	int kind = step_kind(step), slot;
	if (VKIND(lv) != KList)
		runerrv(221, sv);
	List *l = lv.w.p;
	int64_t *off = xmalloc((size_t)(l->n + 1) * sizeof *off), prev = 1;
	off[0] = 0;
	for (int64_t k = 0; k < l->n; k++) {
		Value v = *list_at(l, k);
		if (VKIND(v) != KInt || v.w.i <= prev || v.w.i > s.n + 1) {
			free(off);
			runerrv(221, sv);
		}
		off[k + 1] = (prev = v.w.i) - 1;
	}
	if (prev != s.n + 1) {
		free(off);
		runerrv(221, sv);
	}
	if (lookup(s, kind, &slot) >= 0) { /* already (a step that fills a string under itself) */
		free(off);
		return;
	}
	char *key = xmalloc((size_t)s.n + 1);
	memcpy(key, s.s, (size_t)s.n);
	store(slot, s, kind, key, off, l->n, l->n + 1);
}
/* step_slice is s's elements i to j (positions, i <= j) under b. */
String step_slice(String s, Bounds b, int64_t i, int64_t j) {
	return slice(s, b.off[i - 1] + 1, b.off[j - 1] + 1);
}


/* step_at is the element position of the byte position p (1 to the
 * end) in b, or 0 if p is not a boundary. */
int64_t step_at(Bounds b, int64_t p) {
	int64_t lo = 0, hi = b.n; /* off[lo..hi] */
	while (lo <= hi) {
		int64_t m = lo + (hi - lo) / 2;
		if (b.off[m] == p - 1)
			return m + 1;
		if (b.off[m] < p - 1)
			lo = m + 1;
		else
			hi = m - 1;
	}
	return 0;
}

/* step_member reports whether the element p[0..n) is a member of the
 * cset c, the uset u or the kset k (one is given): of a cset, a single
 * byte in it; of a uset, a character in it, a code point or a byte that
 * is not valid UTF-8 (as the uset functions read them); of a kset, the
 * string. Only an alphabet's steps, &bytes and &codepoints, test
 * elements against a cset or uset (step_alphabet); a kset, any step's. */
bool step_member(const char *p, int64_t n, const Cset *c, const Uset *u, const Kset *k) {
	if (k)
		return kset_has(k, p, n);
	if (!u)
		return n == 1 && cset_has(c, (uint8_t)p[0]);
	int w;
	int32_t r = utf8decode((const uint8_t *)p, (size_t)n, &w);
	if (w != n)
		return false;
	if (n == 1)
		return uset_hasbyte(u, (uint8_t)p[0]);
	return r != RuneError && uset_hasrune(u, r);
}

/* step_alphabet is run-time error 157 unless the step kind st has an
 * alphabet: &bytes and &codepoints cut a string into the letters of
 * one, bytes or characters, which a cset or uset may hold; &graphemes
 * and a user's step only segment it, into strings, and to ask whether
 * a segment is in a set of letters is a category error (Sean,
 * 2026-12-03; design.md, "Decision (Sean, 2026-12-03): steps that
 * segment"): a set of strings, a kset, is what tests one. The
 * offending value is the step. */
void step_alphabet(int st, Value step) {
	if (st >= StepGraphemes)
		runerrv(157, step);
}

/* step_check is run-time error 220 unless &pos lies on a boundary of
 * step in &subject: where a `with` makes step the scan's, and where it
 * gives the scan back its outer step. The offending value is &pos, in
 * bytes. */
void step_check(Value step) {
	int k = step_kind(step);
	if (k == StepBytes || vm.pos == 1 || vm.pos == vm.subject.n + 1)
		return;
	if (!step_at(step_bounds(vm.subject, k), vm.pos))
		runerrv(220, intval(vm.pos));
}

/* stepenter(p), at a `with`'s entry after `with`(p): p becomes the step of
 * the scan in progress (rule 2), &pos checked; its result, an
 * environment holding the scan's outer step, goes in a temporary that
 * the `with`'s scanswaps exchange (scan.c), on leaving and resuming. */
static bool o_stepenter(Builtin *b, Value *a, int n, Value *out) {
	(void)b;
	(void)n;
	Value p = deref(a[0]);
	step_check(p);
	ScanEnv *e = gcnew(sizeof *e, T_SCANENV);
	e->steponly = true;
	e->step = vm.scanstep;
	vm.scanstep = p;
	*out = ptrval(KScanEnv, e);
	return true;
}

static Builtin ops[] = {
	{.name = "with", .key = "with", .fn = o_with},
	{.name = "stepenter", .key = "stepenter", .fn = o_stepenter},
};

void step_init(void) {
	unextb = findfn("unext", 5);
	gnextb = findfn("gnext", 5);
	for (size_t i = 0; i < sizeof ops / sizeof ops[0]; i++)
		reg(&ops[i], BuiltinOp);
}
