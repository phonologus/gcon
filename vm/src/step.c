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
 * The steps: &bytes (&null), &codepoints (the function uend: a code
 * point of valid UTF-8, or else a single byte, as uend steps) and
 * &graphemes (the function gend: an extended grapheme cluster, UAX #29).
 */
#include "vm.h"
#include "wcwidth.h"

#include <stdlib.h>
#include <string.h>

static Builtin *uendb, *gendb; /* the functions uend (&codepoints) and gend (&graphemes) */

int step_kind(Value v) {
	if (ISNULL(v))
		return StepBytes;
	if (VKIND(v) == KBuiltin && v.w.p == uendb)
		return StepCodepoints;
	if (VKIND(v) == KBuiltin && v.w.p == gendb)
		return StepGraphemes;
	return -1;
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
 * valid UTF-8 sequence, or one byte (uend's step). */
static int64_t step_cpwidth(String s, int64_t off) {
	if ((uint8_t)s.s[off] < 0x80)
		return 1;
	int w;
	utf8decode((const uint8_t *)s.s + off, (size_t)(s.n - off), &w);
	return w;
}

/* ---- Graphemes: &graphemes's step, gend, and its mirror gstart, are
 * wcwidth.c's (extended grapheme clusters, UAX #29). */

int64_t step_gend(const char *s, int64_t n, int64_t off) {
	return (int64_t)u8gend(s, (size_t)n, (size_t)off);
}

int64_t step_gstart(const char *s, int64_t n, int64_t off) {
	(void)n;
	return (int64_t)u8gstart(s, (size_t)off);
}

/* step_width is the width of the element at off under the step kind. */
int64_t step_width(String s, int64_t off, int kind) {
	switch (kind) {
	case StepCodepoints:
		return step_cpwidth(s, off);
	case StepGraphemes:
		return step_gend(s.s, s.n, off) - off;
	default:
		return 1;
	}
}

/* ---- Boundary arrays ----
 *
 * A small cache, by the string's bytes (address and length) and the
 * step: strings do not change, but the collector may free one and
 * another take its place, so a collection forgets the keys (step_forget).
 * An array is freed only when its slot is reused, never by a
 * collection, and the slot reused is the least recently used, so that a
 * built-in may hold the arrays of the few strings it reads (map's three;
 * fewer than NCACHE) across later calls and allocations. */

enum { NCACHE = 8 };

static struct {
	const char *s;
	int64_t n;
	int kind;
	int64_t *off, nel;
	uint64_t used; /* when last returned, kept across step_forget */
} cache[NCACHE];
static uint64_t tick;

void step_forget(void) {
	for (int i = 0; i < NCACHE; i++)
		cache[i].s = NULL, cache[i].n = -1;
}

Bounds step_bounds(String s, int kind) {
	int slot = 0;
	for (int i = 0; i < NCACHE; i++) {
		if (cache[i].off && cache[i].s == s.s && cache[i].n == s.n && cache[i].kind == kind) {
			cache[i].used = ++tick;
			return (Bounds){cache[i].off, cache[i].nel};
		}
		if (cache[i].used < cache[slot].used)
			slot = i;
	}
	int64_t *off = xmalloc((size_t)(s.n + 1) * sizeof *off), k = 0;
	for (int64_t i = 0; i < s.n; i += step_width(s, i, kind))
		off[k++] = i;
	off[k] = s.n;
	free(cache[slot].off);
	cache[slot].s = s.s, cache[slot].n = s.n, cache[slot].kind = kind;
	cache[slot].off = off, cache[slot].nel = k, cache[slot].used = ++tick;
	return (Bounds){off, k};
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
 * cset c or the uset u (one is given): of a cset, a single byte in it;
 * of a uset, a character in it, a code point or a byte that is not
 * valid UTF-8 (as the uset functions read them). */
bool step_member(const char *p, int64_t n, const Cset *c, const Uset *u) {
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
	uendb = findfn("uend", 4);
	gendb = findfn("gend", 4);
	for (size_t i = 0; i < sizeof ops / sizeof ops[0]; i++)
		reg(&ops[i], BuiltinOp);
}
