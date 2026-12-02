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

/* ---- Graphemes: extended grapheme clusters (UAX #29), &graphemes's
 * step, gend, and its mirror gstart. A grapheme ends where the rules
 * GB3 to GB13 allow a break; GB9c, GB11 and GB12/13 read further back
 * than the pair either side, which gend carries forward as state and
 * gstart settles by first stepping back to a boundary no earlier text
 * can undo. A byte that is not valid UTF-8 is a character of class Other
 * (as U+FFFD), as uend steps over it. */

/* gbclass is the class of the character at off in s[0..n), its width in *w. */
static int gbclass(const char *s, int64_t n, int64_t off, int *w) {
	uint8_t c = (uint8_t)s[off];
	if (c < 0x80) {
		*w = 1;
		return c == '\r' ? GbCR : c == '\n' ? GbLF : c < ' ' || c == 0x7F ? GbControl : GbOther;
	}
	int32_t r = utf8decode((const uint8_t *)s + off, (size_t)(n - off), w);
	if (r == RuneError && *w == 1)
		return GbOther;
	int lo = 0, hi = gen_ngbclass - 1;
	while (lo <= hi) {
		int m = lo + (hi - lo) / 2;
		if ((uint32_t)r < gen_gbclass[m][0])
			hi = m - 1;
		else if ((uint32_t)r > gen_gbclass[m][1])
			lo = m + 1;
		else
			return (int)gen_gbclass[m][2];
	}
	return GbOther;
}

/* gbbreak reports a boundary between a character of class p and one of
 * class c, given the state before c: pict (2: ExtPict Extend* ZWJ just
 * read; 1: ExtPict Extend*), conj (2: a consonant and a linker, with
 * extends, just read; 1: a consonant, extends), ri (the run of regional
 * indicators ending at p). */
static bool gbbreak(int p, int c, int pict, int conj, int64_t ri) {
	if (p == GbCR && c == GbLF)
		return false; /* GB3 */
	if (p == GbCR || p == GbLF || p == GbControl)
		return true; /* GB4 */
	if (c == GbCR || c == GbLF || c == GbControl)
		return true; /* GB5 */
	if (p == GbL && (c == GbL || c == GbV || c == GbLV || c == GbLVT))
		return false; /* GB6 */
	if ((p == GbLV || p == GbV) && (c == GbV || c == GbT))
		return false; /* GB7 */
	if ((p == GbLVT || p == GbT) && c == GbT)
		return false; /* GB8 */
	if (c == GbExtend || c == GbLinker || c == GbExtendOther || c == GbZWJ)
		return false; /* GB9 */
	if (c == GbSpacing)
		return false; /* GB9a */
	if (p == GbPrepend)
		return false; /* GB9b */
	if (conj == 2 && c == GbConsonant)
		return false; /* GB9c */
	if (pict == 2 && c == GbPict)
		return false; /* GB11 */
	if (p == GbRI && c == GbRI && ri % 2 == 1)
		return false; /* GB12, GB13 */
	return true; /* GB999 */
}

/* gbsure reports a boundary between classes p and c whatever came before p. */
static bool gbsure(int p, int c) {
	if (c == GbConsonant && (p == GbExtend || p == GbLinker || p == GbZWJ))
		return false;
	if (p == GbZWJ && c == GbPict)
		return false;
	if (p == GbRI && c == GbRI)
		return false;
	return gbbreak(p, c, 0, 0, 0);
}

/* step_gend is the offset where the grapheme beginning at off (< n) in
 * s[0..n) ends. */
int64_t step_gend(const char *s, int64_t n, int64_t off) {
	int w;
	int p = gbclass(s, n, off, &w);
	int64_t j = off + w, ri = 0;
	int pict = 0, conj = 0;
	for (;;) {
		/* ASCII follows: a break, but after CR (GB3) or Prepend (GB9b) */
		if (j >= n || ((uint8_t)s[j] < 0x80 && p != GbCR && p != GbPrepend))
			return j;
		/* the state after the character of class p */
		if (p == GbPict)
			pict = 1;
		else if (p == GbZWJ && pict == 1)
			pict = 2;
		else if (!(pict == 1 && (p == GbExtend || p == GbLinker || p == GbExtendOther)))
			pict = 0;
		if (p == GbConsonant)
			conj = 1;
		else if (conj > 0 && p == GbLinker)
			conj = 2;
		else if (!(conj > 0 && (p == GbExtend || p == GbZWJ)))
			conj = 0;
		ri = p == GbRI ? ri + 1 : 0;
		int c = gbclass(s, n, j, &w);
		if (gbbreak(p, c, pict, conj, ri))
			return j;
		p = c;
		j += w;
	}
}

/* step_gstart is the offset where the grapheme ending at off (> 0) in
 * s[0..off) begins: back to a sure boundary, then forward. */
int64_t step_gstart(const char *s, int64_t n, int64_t off) {
	(void)n;
	const uint8_t *u = (const uint8_t *)s;
	/* ASCII after ASCII: always a boundary, but CR LF (GB3) */
	if (u[off - 1] < 0x80 && (off == 1 || (u[off - 2] < 0x80 && !(u[off - 2] == '\r' && u[off - 1] == '\n'))))
		return off - 1;
	int64_t j = off, b = 0;
	for (;;) {
		int w, pw;
		utf8decodelast(u, (size_t)j, &w);
		int64_t k = j - w;
		if (k == 0)
			break;
		utf8decodelast(u, (size_t)k, &pw);
		int p = gbclass(s, k, k - pw, &pw), c = gbclass(s, j, k, &w);
		if (gbsure(p, c)) {
			b = k;
			break;
		}
		j = k;
	}
	int64_t q;
	while ((q = step_gend(s, off, b)) < off)
		b = q;
	return b;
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
