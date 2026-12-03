/*
 * wcwidth.c: graphemes and display widths of UTF-8 text (wcwidth.h).
 * Plain C11 and libc; MIT licence, copyright Sean Jensen. The table,
 * wctab.h, is generated from the Unicode Character Database by gcon's
 * vm/tools/mkwcwidth.sh and carries Unicode's licence.
 *
 * Graphemes (UAX #29): a grapheme ends where the rules GB3 to GB13
 * allow a break. GB9c, GB11 and GB12/13 read further back than the
 * pair either side, which u8gnext carries forward as state and u8gprev
 * settles by first stepping back to a boundary no earlier text can
 * undo, then forward.
 */
#include "wcwidth.h"

#include <stdbool.h>

/* The grapheme classes: Grapheme_Cluster_Break, Extend split by
 * Indic_Conjunct_Break (Extend, Linker, neither), with
 * Extended_Pictographic and InCB=Consonant. */
enum { GbOther, GbCR, GbLF, GbControl, GbExtend, GbLinker, GbExtendOther, GbZWJ,
	GbRI, GbPrepend, GbSpacing, GbL, GbV, GbT, GbLV, GbLVT, GbPict, GbConsonant };

/* The width classes (mkwcwidth.sh says how each is made). */
enum { WcOne, WcZero, WcWide, WcAmbig, WcCtl };

struct WcRange {
	uint32_t lo, hi;
	uint8_t gb, w;
};

#include "wctab.h"

const char *u8unicode(void) {
	return WC_UNICODE;
}

enum { Bad = -1 }; /* a byte that is not part of valid UTF-8 */

/* decode is the code point at p[0..n) (n > 0), or Bad, its width in *w. */
static int32_t decode(const unsigned char *p, size_t n, size_t *w) {
	unsigned c = p[0], lo = 0x80, hi = 0xBF;
	size_t need;
	int32_t r;
	*w = 1;
	if (c < 0x80)
		return (int32_t)c;
	if (c >= 0xC2 && c <= 0xDF)
		need = 1, r = c & 0x1F;
	else if (c >= 0xE0 && c <= 0xEF) {
		need = 2, r = c & 0x0F;
		if (c == 0xE0)
			lo = 0xA0; /* not overlong */
		if (c == 0xED)
			hi = 0x9F; /* not a surrogate */
	} else if (c >= 0xF0 && c <= 0xF4) {
		need = 3, r = c & 0x07;
		if (c == 0xF0)
			lo = 0x90; /* not overlong */
		if (c == 0xF4)
			hi = 0x8F; /* not past U+10FFFF */
	} else
		return Bad;
	if (n <= need)
		return Bad;
	for (size_t k = 1; k <= need; k++) {
		unsigned b = p[k];
		if (b < lo || b > hi)
			return Bad;
		lo = 0x80, hi = 0xBF;
		r = r << 6 | (int32_t)(b & 0x3F);
	}
	*w = need + 1;
	return r;
}

/* decodelast is the code point ending at p[end] (end > 0), or Bad, its
 * width in *w: decode's mirror, as Go's utf8.DecodeLastRune. */
static int32_t decodelast(const unsigned char *p, size_t end, size_t *w) {
	size_t start = end - 1, lim = end >= 4 ? end - 4 : 0, ww;
	*w = 1;
	if (p[start] < 0x80)
		return p[start];
	while (start > lim && (p[start] & 0xC0) == 0x80)
		start--;
	int32_t r = decode(p + start, end - start, &ww);
	if (r == Bad || start + ww != end)
		return Bad;
	*w = ww;
	return r;
}

/* lookup is the range holding r, or NULL. */
static const struct WcRange *lookup(int32_t r) {
	size_t lo = 0, hi = sizeof wc_ranges / sizeof wc_ranges[0];
	while (lo < hi) {
		size_t m = lo + (hi - lo) / 2;
		if ((uint32_t)r < wc_ranges[m].lo)
			hi = m;
		else if ((uint32_t)r > wc_ranges[m].hi)
			lo = m + 1;
		else
			return &wc_ranges[m];
	}
	return NULL;
}

static int gbof(int32_t r) {
	if (r < 0x80 && r >= 0)
		return r == '\r' ? GbCR : r == '\n' ? GbLF : r < ' ' || r == 0x7F ? GbControl : GbOther;
	const struct WcRange *e = r == Bad ? NULL : lookup(r);
	return e ? e->gb : GbOther;
}

/* gbclass is the class of the character at off in s[0..n), its width in *w. */
static int gbclass(const char *s, size_t n, size_t off, size_t *w) {
	return gbof(decode((const unsigned char *)s + off, n - off, w));
}

/* gbbreak reports a boundary between a character of class p and one of
 * class c, given the state before c: pict (2: ExtPict Extend* ZWJ just
 * read; 1: ExtPict Extend*), conj (2: a consonant and a linker, with
 * extends, just read; 1: a consonant, extends), ri (the run of regional
 * indicators ending at p). */
static bool gbbreak(int p, int c, int pict, int conj, size_t ri) {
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

size_t u8gnext(const char *s, size_t n, size_t i) {
	size_t w, j, ri = 0;
	int p = gbclass(s, n, i, &w), pict = 0, conj = 0;
	for (j = i + w;; j += w) {
		/* ASCII follows: a break, but after CR (GB3) or Prepend (GB9b) */
		if (j >= n || ((unsigned char)s[j] < 0x80 && p != GbCR && p != GbPrepend))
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
	}
}

size_t u8gprev(const char *s, size_t i) {
	const unsigned char *u = (const unsigned char *)s;
	/* ASCII after ASCII: always a boundary, but CR LF (GB3) */
	if (u[i - 1] < 0x80 && (i == 1 || (u[i - 2] < 0x80 && !(u[i - 2] == '\r' && u[i - 1] == '\n'))))
		return i - 1;
	size_t j = i, b = 0, w, pw, q;
	for (;;) {
		int32_t c = decodelast(u, j, &w);
		size_t k = j - w;
		if (k == 0)
			break;
		int32_t p = decodelast(u, k, &pw);
		if (gbsure(gbof(p), gbof(c))) {
			b = k;
			break;
		}
		j = k;
	}
	while ((q = u8gnext(s, i, b)) < i)
		b = q;
	return b;
}

int u8cpwidth(uint32_t r, int ambig) {
	if (r < 0x20 || r == 0x7F)
		return -1;
	if (r < 0x7F)
		return 1;
	const struct WcRange *e = r > 0x10FFFF ? NULL : lookup((int32_t)r);
	switch (e ? e->w : WcOne) {
	case WcCtl:
		return -1;
	case WcZero:
		return 0;
	case WcWide:
		return 2;
	case WcAmbig:
		return ambig;
	default:
		return 1;
	}
}

int u8gwidth(const char *s, size_t n, int ambig) {
	const unsigned char *u = (const unsigned char *)s;
	size_t w, ri = 0;
	int width = 0;
	bool emoji = false;
	for (size_t i = 0; i < n; i += w) {
		int32_t r = decode(u + i, n - i, &w);
		int x = r == Bad ? 1 : u8cpwidth((uint32_t)r, ambig);
		if (x < 0)
			return -1;
		if (x > width)
			width = x;
		if (r == 0xFE0F) /* VARIATION SELECTOR-16: emoji presentation */
			emoji = true;
		if (r >= 0x1F1E6 && r <= 0x1F1FF) /* a regional indicator */
			ri++;
	}
	return emoji || ri >= 2 ? 2 : width;
}

long u8width(const char *s, size_t n, int ambig) {
	const unsigned char *u = (const unsigned char *)s;
	long width = 0;
	for (size_t i = 0, j; i < n; i = j) {
		/* ASCII followed by ASCII is a grapheme of its own */
		if (u[i] < 0x80 && (i + 1 == n || u[i + 1] < 0x80)) {
			if (u[i] < 0x20 || u[i] == 0x7F)
				return -1;
			width++;
			j = i + 1;
			continue;
		}
		j = u8gnext(s, n, i);
		int x = u8gwidth(s + i, j - i, ambig);
		if (x < 0)
			return -1;
		width += x;
	}
	return width;
}
