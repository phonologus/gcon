/*
 * The step (Gcon, link gcon): what an element of a string is, given by
 * with p do e (design.md, "with"). An operator or a call written inside
 * e names the with's hidden local as its step (compile.c, F_WITH); the
 * interpreter puts that local's value in vm.step before it runs the
 * built-in, and &null (bytes, Icon 9.5's) otherwise. A built-in that
 * reads a string by element asks curstep(), and under any step but bytes
 * reads its string through a boundary array: the byte offsets of the
 * string's elements, made once per string and step and cached here.
 *
 * The steps: &bytes (&null) and &codepoints (the function uend: a code
 * point of valid UTF-8, or else a single byte, as uend steps).
 */
#include "vm.h"

#include <stdlib.h>
#include <string.h>

static Builtin *uendb; /* the function uend: &codepoints */

int step_kind(Value v) {
	if (ISNULL(v))
		return StepBytes;
	if (VKIND(v) == KBuiltin && v.w.p == uendb)
		return StepCodepoints;
	return -1;
}

/* with(x) produces x if it is a step, else run-time error 156: the
 * check at a with's entry (compile.c), before its hidden local takes it. */
static bool o_with(Builtin *b, Value *a, int n, Value *out) {
	(void)b;
	(void)n;
	Value v = deref(a[0]);
	if (step_kind(v) < 0)
		runerrv(156, v);
	*out = v;
	return true;
}

/* cpwidth is the width of the element at off under &codepoints: a valid
 * UTF-8 sequence, or one byte (uend's step). */
int64_t step_cpwidth(String s, int64_t off) {
	if ((uint8_t)s.s[off] < 0x80)
		return 1;
	int w;
	utf8decode((const uint8_t *)s.s + off, (size_t)(s.n - off), &w);
	return w;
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
	for (int64_t i = 0; i < s.n; i += step_cpwidth(s, i))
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

static Builtin ops[] = {
	{.name = "with", .key = "with", .fn = o_with},
};

void step_init(void) {
	uendb = findfn("uend", 4);
	for (size_t i = 0; i < sizeof ops / sizeof ops[0]; i++)
		reg(&ops[i], BuiltinOp);
}
