/*
 * String functions, as iconx's fstr.r: on bytes. gcon's UTF-8 helpers
 * (uvalid, uchar) read or write UTF-8 where asked.
 */
#include "vm.h"
#include "sha256.h"

#include <stdlib.h>
#include <string.h>

#define FN(f) static bool f(Builtin *b, Value *a, int n, Value *out)

static inline __attribute__((always_inline)) void padargs(Value *a, int n, String *s1, int64_t *w, String *s2) {
	*s1 = muststr(ARG(0));
	*w = 1;
	if (!ISNULL(ARG(1)))
		*w = mustint(a[1]);
	if (*w < 0)
		runerrv(205, intval(*w));
	static const String blank = {" ", 1};
	*s2 = blank;
	if (!ISNULL(ARG(2))) {
		String s = muststr(a[2]);
		if (s.n > 0)
			*s2 = s;
	}
}

/* fillfwd fills r[0..n) with copies of t from the left (r[p] is
 * t[p % m]) and fillback with copies from the right (r[n-1] is
 * t[m-1]): one copy of t, then the filled part copied onto the rest,
 * doubling, at a shift that is a multiple of m, so alignment holds. */
static void fillfwd(char *r, int64_t n, String t) {
	if (t.n == 1) { /* the usual pad, a blank: one memset, not log n copies */
		memset(r, t.s[0], (size_t)n);
		return;
	}
	int64_t f = t.n < n ? t.n : n;
	memcpy(r, t.s, (size_t)f);
	while (f < n) {
		int64_t c = f < n - f ? f : n - f;
		memcpy(r + f, r, (size_t)c);
		f += c;
	}
}

static void fillback(char *r, int64_t n, String t) {
	if (t.n == 1) {
		memset(r, t.s[0], (size_t)n);
		return;
	}
	int64_t f = t.n < n ? t.n : n;
	memcpy(r + n - f, t.s + t.n - f, (size_t)f);
	while (f < n) {
		int64_t c = f < n - f ? f : n - f;
		memcpy(r + n - f - c, r + n - c, (size_t)c);
		f += c;
	}
}

/* pad lays out a result of w bytes, as iconx's left, right and center
 * do: s1 (l bytes) at position start, and in the other positions bytes
 * of the pad s2, counted in copies of s2 from the left end before
 * position h and from the right end after it. */
static String pad(String s1, int64_t l, String s2, int64_t w, int64_t start, int64_t h) {
	char *r = gcraw((size_t)w);
	if (h > 0)
		fillfwd(r, h, s2);
	if (h < w)
		fillback(r + h, w - h, s2);
	if (l > 0)
		memcpy(r + start, s1.s, (size_t)l);
	return mkstr(r, w);
}


/* strhash is FNV-1a, for mapel's table. */
static size_t strhash(const char *p, size_t n) {
	uint64_t h = 0xcbf29ce484222325ULL;
	for (size_t i = 0; i < n; i++)
		h = (h ^ (uint8_t)p[i]) * 0x100000001b3ULL;
	return (size_t)h;
}

/* ---- By element, under a `with`'s step (step.c) ----
 *
 * Under any step but bytes, left, right, center, reverse, map and trim
 * work on a string's elements: the layout is iconx's, the unit an
 * element. */

/* Piece: an element's bytes. */
typedef struct Piece {
	const char *p;
	int64_t n;
} Piece;

static Piece elem(String s, Bounds b, int64_t k) { /* the k-th, from 0 */
	return (Piece){s.s + b.off[k], b.off[k + 1] - b.off[k]};
}

/* joinpieces makes the string of v's n pieces. */
static String joinpieces(const Piece *v, int64_t n) {
	int64_t t = 0;
	for (int64_t i = 0; i < n; i++)
		t += v[i].n;
	char *r = gcraw((size_t)t + 1), *q = r;
	for (int64_t i = 0; i < n; i++) {
		memcpy(q, v[i].p, (size_t)v[i].n);
		q += v[i].n;
	}
	return mkstr(r, t);
}

/* padel is pad by element: s1's l elements at position start of w, the
 * rest elements of s2, counted from the left before position h and from
 * the right after it. */
static String padel(String s1, Bounds b1, String s2, Bounds b2, int64_t w, int64_t start, int64_t h) {
	Piece *v = xmalloc((size_t)(w ? w : 1) * sizeof *v);
	int64_t m = b2.n;
	for (int64_t k = 0; k < w; k++)
		v[k] = elem(s2, b2, k < h ? k % m : m - 1 - (w - 1 - k) % m);
	for (int64_t k = 0; k < b1.n; k++)
		v[start + k] = elem(s1, b1, k);
	String r = joinpieces(v, w);
	free(v);
	return r;
}

/* layout is left (0), right (1) or center (2) by element. */
static String layout(String s1, int64_t w, String s2, int st, int which) {
	Bounds b1 = step_bounds(s1, st), b2 = step_bounds(s2, st);
	int64_t l = b1.n, from;
	if (w <= l) {
		from = which == 0 ? 0 : which == 1 ? l - w : (l - w + 1) >> 1;
		return slice(s1, b1.off[from] + 1, b1.off[from + w] + 1);
	}
	if (which == 0)
		return padel(s1, b1, s2, b2, w, 0, 0);
	if (which == 1)
		return padel(s1, b1, s2, b2, w, w - l, w);
	int64_t h = w / 2, start = h - l / 2;
	if (w % 2 == 0 && l % 2 == 1)
		start--;
	return padel(s1, b1, s2, b2, w, start, h);
}

/* reverseel is reverse by element. */
static String reverseel(String s, int st) {
	Bounds b = step_bounds(s, st);
	char *r = gcraw((size_t)s.n + 1), *q = r;
	for (int64_t k = b.n; k-- > 0;) {
		Piece e = elem(s, b, k);
		memcpy(q, e.p, (size_t)e.n);
		q += e.n;
	}
	return mkstr(r, s.n);
}

/* mapel is map by element: each element of s1 that is an element of s2
 * becomes the element of s3 at the same place (the last, if it is there
 * more than once), by a small hash table of s2's elements. */
static String mapel(String s1, String s2, String s3, int st) {
	Bounds b1 = step_bounds(s1, st), b2 = step_bounds(s2, st), b3 = step_bounds(s3, st);
	if (b2.n != b3.n)
		runerr(208);
	size_t cap = 16;
	while (cap < 2 * (size_t)b2.n)
		cap *= 2;
	int64_t *slot = xmalloc(cap * sizeof *slot); /* element of s2, or -1 */
	for (size_t i = 0; i < cap; i++)
		slot[i] = -1;
	for (int64_t k = 0; k < b2.n; k++) {
		Piece e = elem(s2, b2, k);
		size_t h = strhash(e.p, (size_t)e.n) & (cap - 1);
		while (slot[h] >= 0) {
			Piece f = elem(s2, b2, slot[h]);
			if (f.n == e.n && !memcmp(f.p, e.p, (size_t)e.n))
				break;
			h = (h + 1) & (cap - 1);
		}
		slot[h] = k;
	}
	Piece *v = xmalloc((size_t)(b1.n ? b1.n : 1) * sizeof *v);
	for (int64_t k = 0; k < b1.n; k++) {
		Piece e = elem(s1, b1, k);
		v[k] = e;
		for (size_t h = strhash(e.p, (size_t)e.n) & (cap - 1); slot[h] >= 0; h = (h + 1) & (cap - 1)) {
			Piece f = elem(s2, b2, slot[h]);
			if (f.n == e.n && !memcmp(f.p, e.p, (size_t)e.n)) {
				v[k] = elem(s3, b3, slot[h]);
				break;
			}
		}
	}
	String r = joinpieces(v, b1.n);
	free(v);
	free(slot);
	return r;
}

FN(f_left) {
	(void)b;
	String s1, s2;
	int64_t w;
	padargs(a, n, &s1, &w, &s2);
	int st = curstep();
	if (st != StepBytes) {
		*out = strval(layout(s1, w, s2, st, 0));
		return true;
	}
	if (w <= s1.n) {
		*out = strval(mkstr(s1.s, w));
		return true;
	}
	*out = strval(pad(s1, s1.n, s2, w, 0, 0));
	return true;
}

FN(f_right) {
	(void)b;
	String s1, s2;
	int64_t w;
	padargs(a, n, &s1, &w, &s2);
	int st = curstep();
	if (st != StepBytes) {
		*out = strval(layout(s1, w, s2, st, 1));
		return true;
	}
	int64_t l = s1.n;
	if (w <= l) {
		*out = strval(mkstr(s1.s + l - w, w));
		return true;
	}
	*out = strval(pad(s1, l, s2, w, w - l, w));
	return true;
}

FN(f_center) {
	(void)b;
	String s1, s2;
	int64_t w;
	padargs(a, n, &s1, &w, &s2);
	int st = curstep();
	if (st != StepBytes) {
		*out = strval(layout(s1, w, s2, st, 2));
		return true;
	}
	int64_t l = s1.n;
	if (w <= l) {
		*out = strval(mkstr(s1.s + ((l - w + 1) >> 1), w));
		return true;
	}
	int64_t h = w / 2, start = h - l / 2;
	if (w % 2 == 0 && l % 2 == 1)
		start--;
	*out = strval(pad(s1, l, s2, w, start, h));
	return true;
}

FN(f_repl) {
	(void)b;
	String s = muststr(ARG(0));
	int64_t k = mustint(ARG(1));
	if (k < 0 || (s.n > 0 && k > ((int64_t)1 << 31) / s.n))
		runerrv(205, intval(k));
	if (s.n == 0 || k == 0) {
		*out = strval(mkstr("", 0));
		return true;
	}
	char *r = gcraw((size_t)(s.n * k));
	fillfwd(r, s.n * k, s);
	*out = strval(mkstr(r, s.n * k));
	return true;
}

FN(f_reverse) {
	(void)b;
	String s = muststr(ARG(0));
	int st = curstep();
	if (st != StepBytes) {
		*out = strval(reverseel(s, st));
		return true;
	}
	char *r = gcraw((size_t)s.n + 1);
	for (int64_t i = 0; i < s.n; i++)
		r[i] = s.s[s.n - 1 - i];
	*out = strval(mkstr(r, s.n));
	return true;
}

static Cset *trimspace;
static Kset *trimkspace; /* trim's default under a step that only segments */

/* lastchar reads the UTF-8 character ending at byte offset end of s, as
 * Go's utf8.DecodeLastRuneInString: its width, and the code point, or
 * the byte (*byte) if the bytes before end are not a whole sequence. */
static int32_t lastchar(String s, int64_t end, int *w, bool *byte) {
	int32_t r = utf8decodelast((const uint8_t *)s.s, (size_t)end, w);
	*byte = r < 0x80 || (r == RuneError && *w == 1);
	return *byte ? (uint8_t)s.s[end - 1] : r;
}

/* trim removes the trailing characters in c: bytes with a cset, UTF-8
 * characters with a uset (an ASCII byte tested with no decoding), and
 * elements, as strings, with a kset, under any step. Under a step that
 * only segments, c defaults to the kset of " ". */
FN(f_trim) {
	(void)b;
	String s = muststr(ARG(0));
	int64_t end = s.n;
	int st = curstep();
	Kset *ks = VKIND(ARG(1)) == KKset ? a[1].w.p : NULL;
	if (!ks && st >= StepGraphemes && ISNULL(ARG(1)))
		ks = trimkspace;
	if (!ks)
		step_alphabet(st, vm.step);
	if (st != StepBytes || ks) { /* trailing elements that are members of c */
		Cset *cs = ks || VKIND(ARG(1)) == KUset ? NULL : ISNULL(ARG(1)) ? trimspace : mustcset(a[1]);
		Uset *u = !ks && VKIND(ARG(1)) == KUset ? a[1].w.p : NULL;
		Bounds bd = step_bounds(s, st);
		int64_t k = bd.n;
		while (k > 0 && step_member(s.s + bd.off[k - 1], bd.off[k] - bd.off[k - 1], cs, u, ks))
			k--;
		*out = strval(slice(s, 1, bd.off[k] + 1));
		return true;
	}
	if (VKIND(ARG(1)) == KUset) {
		Uset *u = a[1].w.p;
		while (end > 0) {
			int w;
			bool byte;
			int32_t r = lastchar(s, end, &w, &byte);
			if (!(byte ? uset_hasbyte(u, r) : uset_hasrune(u, r)))
				break;
			end -= w;
		}
	} else {
		Cset *c = ISNULL(ARG(1)) ? trimspace : mustcset(a[1]);
		while (end > 0 && cset_has(c, (uint8_t)s.s[end - 1]))
			end--;
	}
	*out = strval(slice(s, 1, end + 1));
	return true;
}

/* map's translation table: the last one made is kept, as iconx does. */
typedef struct MapTab {
	Gen g; /* only its mark function: a map table is traced as a generator is */
	String s2, s3;
	uint8_t tab[256];
} MapTab;

static void mapmark(Gen *g) {
	MapTab *t = (MapTab *)g;
	markptr(t->s2.s);
	markptr(t->s3.s);
}

static MapTab *newmaptab(String s2, String s3) {
	if (s2.n != s3.n)
		runerr(208);
	MapTab *t = gcnew(sizeof *t, T_GEN);
	t->g.mark = mapmark;
	t->s2 = s2, t->s3 = s3;
	for (int i = 0; i < 256; i++)
		t->tab[i] = (uint8_t)i;
	for (int64_t i = 0; i < s2.n; i++)
		t->tab[(uint8_t)s2.s[i]] = (uint8_t)s3.s[i];
	return t;
}

static bool samestr(String a, String b) {
	return a.n == b.n && (a.s == b.s || memcmp(a.s, b.s, (size_t)a.n) == 0);
}

FN(f_map) {
	(void)b;
	static String ucase, lcase;
	if (!ucase.s) {
		ucase = cset_string(CsetUcase);
		lcase = cset_string(CsetLcase);
	}
	String s1 = muststr(ARG(0)), s2 = ucase, s3 = lcase;
	if (!ISNULL(ARG(1)))
		s2 = muststr(a[1]);
	if (!ISNULL(ARG(2)))
		s3 = muststr(a[2]);
	int st = curstep();
	if (st != StepBytes) {
		*out = strval(mapel(s1, s2, s3, st));
		return true;
	}
	MapTab *t = vm.maptab;
	if (!t || !samestr(t->s2, s2) || !samestr(t->s3, s3)) {
		t = newmaptab(s2, s3);
		vm.maptab = t;
	}
	char *r = gcraw((size_t)s1.n + 1);
	for (int64_t i = 0; i < s1.n; i++)
		r[i] = (char)t->tab[(uint8_t)s1.s[i]];
	*out = strval(mkstr(r, s1.n));
	return true;
}

/* Tab stops, as iconx's nxttab. */
typedef struct Tabs {
	int64_t *stops;
	int nstops, next;
	int64_t last, interval;
} Tabs;

static void tabreset(Tabs *t) { t->next = 0, t->last = 1; }

static int64_t tabafter(Tabs *t, int64_t col) {
	while (t->next < t->nstops && col >= t->stops[t->next]) {
		t->next++;
		if (t->next == t->nstops)
			t->interval = t->stops[t->next - 1] - t->last;
		else
			t->last = t->stops[t->next - 1];
	}
	if (t->next >= t->nstops)
		return col + t->interval - (col - t->last) % t->interval;
	return t->stops[t->next];
}

static String tabs(Value *a, int n, bool entab) {
	String s = muststr(ARG(0));
	int st = curstep();
	if (st >= StepUser) /* its boundaries now, not halfway (step.c) */
		step_bounds(s, st);
	Tabs t = {0};
	int64_t local[16];
	t.stops = n + 1 <= 16 ? local : gcnew((size_t)(n + 1) * sizeof(int64_t), T_RAW);
	for (int k = 1; k < n; k++) {
		int64_t i = mustint(a[k]);
		if ((k == 1 && i <= 1) || (k > 1 && i <= t.stops[k - 2]))
			runerrv(210, a[k]);
		t.stops[t.nstops++] = i;
	}
	t.last = 1, t.interval = 8;
	SB b = {0};
	sbgrow(&b, (size_t)s.n + 16);
	int64_t col = 1, w;
	for (int64_t k = 0; k < s.n;) {
		char ch = s.s[k++];
		if (ch == '\b') {
			sbputc(&b, ch);
			col--;
			tabreset(&t);
		} else if (ch == '\n' || ch == '\r') {
			sbputc(&b, ch);
			col = 1;
			tabreset(&t);
		} else if (ch == '\t' && !entab) {
			int64_t target = tabafter(&t, col);
			for (; col < target; col++)
				sbputc(&b, ' ');
		} else if (ch == '\t') {
			sbputc(&b, ch);
			col = tabafter(&t, col);
		} else if (ch == ' ' && entab) {
			int64_t target = col + 1;
			while (k < s.n && s.s[k] == ' ')
				target++, k++;
			if (target - col <= 1) {
				sbputc(&b, ' ');
				col = target;
				continue;
			}
			int64_t nt = tabafter(&t, col);
			if (nt == col + 1) {
				int64_t nt1 = tabafter(&t, nt);
				if (nt1 > target) {
					sbputc(&b, ' ');
					col++;
					nt = nt1;
				}
			}
			while (nt <= target) {
				sbputc(&b, '\t');
				col = nt;
				nt = tabafter(&t, nt);
			}
			for (; col < target; col++)
				sbputc(&b, ' ');
			col = target;
		} else if (st != StepBytes && ((uint8_t)ch >= 0x80 || (st >= StepGraphemes && (w = step_width(s, k - 1, st)) > 1))) {
			/* under a `with`'s step, an element past ASCII, or joined to it, is a column */
			if ((uint8_t)ch >= 0x80)
				w = step_width(s, k - 1, st);
			sbadd(&b, s.s + k - 1, (size_t)w);
			k += w - 1;
			col++;
		} else {
			sbputc(&b, ch);
			if ((uint8_t)ch >= ' ' && (uint8_t)ch < 0x7F) /* isprint, as iconx */
				col++;
		}
	}
	return sbstring(&b);
}

FN(f_detab) { (void)b; *out = strval(tabs(a, n, false)); return true; }
FN(f_entab) { (void)b; *out = strval(tabs(a, n, true)); return true; }

FN(f_char) {
	(void)b;
	int64_t i = mustint(ARG(0));
	if (i < 0 || i > 255)
		runerrv(205, intval(i));
	char c = (char)i;
	*out = strval(strcopy(&c, 1));
	return true;
}

FN(f_ord) {
	(void)b;
	String s = muststr(ARG(0));
	if (s.n != 1)
		runerrv(205, strval(s));
	*out = intval((uint8_t)s.s[0]);
	return true;
}

/* ---- UTF-8 ---- */

FN(f_uvalid) {
	(void)b;
	String s = muststr(ARG(0));
	*out = strval(s);
	for (int64_t i = 0; i < s.n;) {
		if ((uint8_t)s.s[i] < 0x80) {
			i++;
			continue;
		}
		int w;
		int32_t r = utf8decode((const uint8_t *)s.s + i, (size_t)(s.n - i), &w);
		if (r == RuneError && w == 1)
			return false;
		i += w;
	}
	return true;
}

FN(f_uchar) {
	(void)b;
	int64_t i = mustint(ARG(0));
	int32_t r = RuneError;
	if (i >= 0 && i <= MaxRune)
		r = (int32_t)i;
	uint8_t e[4];
	int k = utf8encode(e, r);
	*out = strval(strcopy((char *)e, k));
	return true;
}

/* uord returns the code point of the one UTF-8 character s (error 205
 * otherwise, as ord); U+FFFD for a byte that is not valid UTF-8, as Go. */
FN(f_uord) {
	(void)b;
	String s = muststr(ARG(0));
	if (s.n == 0)
		runerrv(205, strval(s));
	int w;
	int32_t r = utf8decode((const uint8_t *)s.s, (size_t)s.n, &w);
	if (w != s.n)
		runerrv(205, strval(s));
	*out = intval(r);
	return true;
}

/* uimage(x) is image(x), but for a string a printable UTF-8 character
 * is written as itself, not as \x escapes of its bytes (quoteutf8). */
FN(f_uimage) {
	(void)b;
	Value v = deref(ARG(0));
	Buf r = {0};
	if (VKIND(v) == KString) {
		String s = vstr(v);
		quoteutf8(&r, s.s, (size_t)s.n);
	} else
		image(&r, v);
	*out = strval(bufstring(&r));
	return true;
}

/* sha256(s) is the SHA-256 digest of s's bytes, as 64 lower-case hex
 * digits (sha256.c), as shasum -a 256 writes it. */
FN(f_sha256) {
	(void)b;
	String s = muststr(ARG(0));
	char hex[65];
	sha256_hex(s.s, (size_t)s.n, hex);
	*out = strval(strcopy(hex, 64));
	return true;
}

static Builtin fns[] = {
	{.name = "left", .fn = f_left}, {.name = "right", .fn = f_right},
	{.name = "center", .fn = f_center}, {.name = "repl", .fn = f_repl},
	{.name = "reverse", .fn = f_reverse}, {.name = "trim", .fn = f_trim},
	{.name = "map", .fn = f_map}, {.name = "detab", .fn = f_detab},
	{.name = "entab", .fn = f_entab},
	{.name = "uvalid", .fn = f_uvalid}, {.name = "uchar", .fn = f_uchar},
	{.name = "char", .fn = f_char}, {.name = "ord", .fn = f_ord}, {.name = "uord", .fn = f_uord},
	{.name = "uimage", .fn = f_uimage}, {.name = "sha256", .fn = f_sha256},
};

void strfn_init(void) {
	trimspace = csetfrom(" ", 1);
	gcroot((void **)&trimspace);
	trimkspace = ksetofstrings(&(String){" ", 1}, 1, false);
	gcroot((void **)&trimkspace);
	for (size_t i = 0; i < sizeof fns / sizeof fns[0]; i++)
		reg(&fns[i], BuiltinFunction);
}
