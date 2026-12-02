/*
 * Images of values, as gcon's (internal/vm: ops.go quote, cset.go
 * imageCset, real.go rtos, bigint.go bigImage, disasm.go constImage),
 * and Go's %q for messages that name a section.
 */
#include "gcon-vm.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const builtinkinds[NumBuiltinKinds] = {
	"op", "function", "asgn", "apply", "field", "unsupported"
};

void builtinref(Buf *b, const BuiltinRef *r) {
	if (r->kind == BuiltinApply) {
		bufputs(b, "apply");
		return;
	}
	if (r->kind < NumBuiltinKinds)
		bufputs(b, builtinkinds[r->kind]);
	else
		bufprintf(b, "kind%d", r->kind);
	bufputc(b, ' ');
	bufstr(b, r->name);
}

/* goquote writes s as Go's strconv.Quote does. */
void goquote(Buf *b, const char *s, size_t n) {
	const uint8_t *p = (const uint8_t *)s;
	bufputc(b, '"');
	for (size_t i = 0; i < n;) {
		int w;
		int32_t r = utf8decode(p + i, n - i, &w);
		if (w == 1 && r == RuneError) {
			bufprintf(b, "\\x%02x", p[i]);
			i++;
			continue;
		}
		if (r == '"' || r == '\\') {
			bufputc(b, '\\');
			bufputc(b, r);
		} else if (isprint_rune(r))
			bufadd(b, p + i, (size_t)w);
		else
			switch (r) {
			case '\a': bufputs(b, "\\a"); break;
			case '\b': bufputs(b, "\\b"); break;
			case '\f': bufputs(b, "\\f"); break;
			case '\n': bufputs(b, "\\n"); break;
			case '\r': bufputs(b, "\\r"); break;
			case '\t': bufputs(b, "\\t"); break;
			case '\v': bufputs(b, "\\v"); break;
			default:
				if (r < ' ' || r == 0x7F)
					bufprintf(b, "\\x%02x", r);
				else if (r < 0x10000)
					bufprintf(b, "\\u%04x", r);
				else
					bufprintf(b, "\\U%08x", r);
			}
		i += (size_t)w;
	}
	bufputc(b, '"');
}

/* quotebyte writes one byte of an Icon image, as iconx escapes it. */
static void quotebyte(Buf *b, uint8_t c, char q) {
	switch (c) {
	case '\b': bufputs(b, "\\b"); return;
	case '\t': bufputs(b, "\\t"); return;
	case '\n': bufputs(b, "\\n"); return;
	case '\v': bufputs(b, "\\v"); return;
	case '\f': bufputs(b, "\\f"); return;
	case '\r': bufputs(b, "\\r"); return;
	case 033: bufputs(b, "\\e"); return;
	case 0177: bufputs(b, "\\d"); return;
	}
	if (c == (uint8_t)q || c == '\\') {
		bufputc(b, '\\');
		bufputc(b, c);
	} else if (c < ' ' || c >= 0x80)
		bufprintf(b, "\\x%02x", c);
	else
		bufputc(b, c);
}

/* quote writes s between q quotes, its bytes as iconx escapes them: a
 * string's image (q '"') or a cset's members (q '\''), exactly 9.5's. */
void quote(Buf *b, const char *s, size_t n, char q) {
	bufputc(b, q);
	for (size_t i = 0; i < n; i++)
		quotebyte(b, (uint8_t)s[i], q);
	bufputc(b, q);
}

/* quoteutf8 writes s between double quotes as quote does, except that a
 * printable UTF-8 character from 0x80 (Go's strconv.IsPrint) is written
 * as itself: uimage's string. Any other, and any byte that is not part
 * of valid UTF-8, is written as quote writes its bytes, so that the
 * image is still a plain Icon 9.5 literal for the same string, and an
 * invisible or format character (a bidirectional override, a joiner) is
 * still seen. */
void quoteutf8(Buf *b, const char *s, size_t n) {
	const uint8_t *p = (const uint8_t *)s;
	bufputc(b, '"');
	for (size_t i = 0; i < n;) {
		if (p[i] < RuneSelf) {
			quotebyte(b, p[i], '"');
			i++;
			continue;
		}
		int w;
		int32_t r = utf8decode(p + i, n - i, &w);
		if (!(r == RuneError && w == 1) && isprint_rune(r))
			bufadd(b, p + i, (size_t)w);
		else
			for (int k = 0; k < w; k++)
				quotebyte(b, p[i + k], '"');
		i += (size_t)w;
	}
	bufputc(b, '"');
}

/* quoteuset writes the members of a uset, s their UTF-8, between q
 * quotes: bytes as iconx escapes them, except that (unless bytes is
 * set: s holds only byte members) a valid UTF-8 sequence is a code
 * point member, written as itself if printable and as a \[hex]
 * escape if not, as a uset literal reads it back. */
void quoteuset(Buf *b, const char *s, size_t n, bool bytes, char q) {
	const uint8_t *p = (const uint8_t *)s;
	bufputc(b, q);
	for (size_t i = 0; i < n;) {
		uint8_t c = p[i];
		if (c < RuneSelf || bytes) {
			quotebyte(b, c, q);
			i++;
			continue;
		}
		int w;
		int32_t r = utf8decode(p + i, n - i, &w);
		if (r == RuneError && w == 1)
			quotebyte(b, c, q);
		else if (isprint_rune(r))
			bufadd(b, p + i, (size_t)w);
		else
			bufprintf(b, "\\[%x]", r);
		i += (size_t)w;
	}
	bufputc(b, q);
}

static bool has(const Cset *c, int x) { return c->bits[x >> 6] >> (x & 63) & 1; }

static bool bitsare(const Cset *c, uint64_t b0, uint64_t b1, uint64_t b2, uint64_t b3) {
	return c->bits[0] == b0 && c->bits[1] == b1 && c->bits[2] == b2 && c->bits[3] == b3;
}

/* csetname returns the keyword naming a cset with c's members, or NULL,
 * as iconx's csname. */
static const char *csetname(const Cset *c) {
	const uint64_t all = ~(uint64_t)0;
	const uint64_t digits = (uint64_t)0x3FF << 48;
	const uint64_t ucase = (uint64_t)0x3FFFFFF << 1, lcase = (uint64_t)0x3FFFFFF << 33;
	if (bitsare(c, 0, ucase | lcase, 0, 0))
		return "&letters";
	if (bitsare(c, 0, lcase, 0, 0))
		return "&lcase";
	if (bitsare(c, 0, ucase, 0, 0))
		return "&ucase";
	if (bitsare(c, digits, 0, 0, 0))
		return "&digits";
	if (bitsare(c, all, all, 0, 0))
		return "&ascii";
	if (bitsare(c, all, all, all, all))
		return "&cset";
	return NULL;
}

/* imagecset writes image(c) as iconx: a predefined cset's name, else
 * every member, in order. */
void imagecset(Buf *b, const Cset *c) {
	const char *name = csetname(c);
	if (name) {
		bufputs(b, name);
		return;
	}
	char t[256];
	size_t n = 0;
	for (int x = 0; x < 256; x++)
		if (has(c, x))
			t[n++] = (char)x;
	quote(b, t, n, '\'');
}

/* ---- Usets ---- */

static bool uhasbyte(const Uset *c, int x) { return c->bits[x >> 6] >> (x & 63) & 1; }

static int64_t usetsize(const Uset *c) {
	int64_t n = 0;
	for (int i = 0; i < 4; i++)
		n += __builtin_popcountll(c->bits[i]);
	for (int i = 0; i < c->nranges; i++)
		n += c->ranges[i][1] - c->ranges[i][0] + 1;
	return n;
}

/* usetstring writes c's members in canonical order, and reports whether
 * they are all bytes. */
static bool usetstring(Buf *b, const Uset *c) {
	if (c->nranges == 0) {
		for (int x = 0; x < 256; x++)
			if (uhasbyte(c, x))
				bufputc(b, x);
		return true;
	}
	for (int x = 0; x < RuneSelf; x++)
		if (uhasbyte(c, x))
			bufputc(b, x);
	/* Lone bytes and code points, merged in byte-string order: a lone
	 * byte precedes the code points whose encodings it starts. */
	int next = 0x80;
	for (int i = 0; i < c->nranges; i++)
		for (uint32_t x = c->ranges[i][0]; x <= c->ranges[i][1]; x++) {
			uint8_t e[4];
			int n = utf8encode(e, (int32_t)x);
			for (; next <= e[0]; next++)
				if (uhasbyte(c, next))
					bufputc(b, next);
			bufadd(b, e, (size_t)n);
		}
	for (; next < 256; next++)
		if (uhasbyte(c, next))
			bufputc(b, next);
	return false;
}

static bool isuniv(const Uset *c) {
	const uint64_t all = ~(uint64_t)0;
	return c->bits[0] == all && c->bits[1] == all && c->bits[2] == all && c->bits[3] == all &&
	       c->nranges == 2 && c->ranges[0][0] == 0x80 && c->ranges[0][1] == SurrLo - 1 &&
	       c->ranges[1][0] == SurrHi + 1 && c->ranges[1][1] == MaxRune;
}

typedef struct Range {
	int32_t lo, hi;
} Range;

/* normalize merges sorted ranges that overlap or are adjacent, in place. */
static int normalize(Range *r, int n) {
	int m = 0;
	for (int i = 0; i < n; i++) {
		if (m > 0 && r[i].lo <= r[m - 1].hi + 1) {
			if (r[i].hi > r[m - 1].hi)
				r[m - 1].hi = r[i].hi;
			continue;
		}
		r[m++] = r[i];
	}
	return m;
}

static void imagechar(Buf *b, int32_t r, bool lone) {
	if (lone) {
		quotebyte(b, (uint8_t)r, '\'');
		return;
	}
	uint8_t e[4];
	int n = utf8encode(e, r);
	Buf t = {0};
	quoteuset(&t, (const char *)e, (size_t)n, false, '\'');
	bufadd(b, t.b + 1, t.n - 2);
	free(t.b);
}

static void runend(Buf *b, int32_t r, bool lone) {
	if (r == '.')
		bufputs(b, "\\.");
	else
		imagechar(b, r, lone);
}

/* writeruns writes runs of 4 or more as x..y, shorter runs listed. */
static void writeruns(Buf *b, const Range *runs, int n, bool lone) {
	for (int i = 0; i < n; i++) {
		const Range r = runs[i];
		int64_t size = (int64_t)r.hi - r.lo + 1;
		if (r.lo < SurrLo && r.hi > SurrHi)
			size -= SurrHi - SurrLo + 1;
		if (size >= 4) {
			runend(b, r.lo, lone);
			bufputs(b, "..");
			runend(b, r.hi, lone);
			continue;
		}
		for (int32_t x = r.lo; x <= r.hi; x++)
			if (x < SurrLo || x > SurrHi)
				imagechar(b, x, lone);
	}
}

/* imageuset writes image(c) as a uset literal, u'...': &uset by name;
 * else, for up to 256 members, every member listed; else ranges, code
 * points first, then bytes, runs of 4 or more as x..y. */
void imageuset(Buf *b, const Uset *c) {
	if (isuniv(c)) {
		bufputs(b, "&uset");
		return;
	}
	bufputc(b, '$');
	if (usetsize(c) <= 256) {
		Buf t = {0};
		bool bytes = usetstring(&t, c);
		quoteuset(b, t.b ? t.b : "", t.n, bytes, '\'');
		free(t.b);
		return;
	}
	bufputc(b, '\'');
	/* Code points, with ASCII members joined to the ranges above them and
	 * runs across the surrogates joined. */
	Range *cps = xcalloc((size_t)RuneSelf + (size_t)c->nranges, sizeof *cps);
	int n = 0;
	for (int x = 0; x < RuneSelf; x++)
		if (uhasbyte(c, x))
			cps[n++] = (Range){x, x};
	for (int i = 0; i < c->nranges; i++)
		cps[n++] = (Range){(int32_t)c->ranges[i][0], (int32_t)c->ranges[i][1]};
	n = normalize(cps, n);
	int m = 0;
	for (int i = 0; i < n; i++) {
		if (m > 0 && cps[m - 1].hi == SurrLo - 1 && cps[i].lo == SurrHi + 1) {
			cps[m - 1].hi = cps[i].hi;
			continue;
		}
		cps[m++] = cps[i];
	}
	writeruns(b, cps, m, false);
	Range lone[128];
	n = 0;
	for (int x = 0x80; x < 256; x++)
		if (uhasbyte(c, x))
			lone[n++] = (Range){x, x};
	writeruns(b, lone, normalize(lone, n), true);
	free(cps);
	bufputc(b, '\'');
}

/* rtos writes a real as iconx's rtos: C's "%.10g", with ".0" added when
 * there is neither a decimal point nor an exponent. */
void rtos(Buf *b, double f) {
	if (isinf(f)) {
		bufputs(b, f > 0 ? "inf.0" : "-inf.0");
		return;
	}
	if (isnan(f)) {
		bufputs(b, "nan.0");
		return;
	}
	char s[64];
	snprintf(s, sizeof s, "%.10g", f + 0.0); /* + 0 avoids "-0" */
	bufputs(b, s);
	if (strpbrk(s, ".e") == NULL)
		bufputs(b, ".0");
}

/* maxDigits: a large integer with an estimated this many digits or more
 * has the image integer(~10^n), as iconx's. */
enum { MaxDigits = 30 };

void bigimage(Buf *b, const Big *x) {
	int64_t slen = x->n - 1; /* index of the most significant digit */
	int64_t dlen = (int64_t)((double)slen * 32 * 0.3010299956639812 +
				 log((double)x->d[slen]) * 0.4342944819032518 + 0.5);
	if (dlen >= MaxDigits) {
		bufprintf(b, "integer(~10^%lld)", (long long)dlen);
		return;
	}
	/* Divide by 10^9 repeatedly, least significant group first. */
	uint32_t *d = xmalloc((size_t)x->n * sizeof *d);
	memcpy(d, x->d, (size_t)x->n * sizeof *d);
	uint32_t groups[8];
	int ng = 0;
	int64_t n = x->n;
	while (n > 0) {
		uint64_t rem = 0;
		for (int64_t i = n - 1; i >= 0; i--) {
			uint64_t cur = rem << 32 | d[i];
			d[i] = (uint32_t)(cur / 1000000000);
			rem = cur % 1000000000;
		}
		groups[ng++] = (uint32_t)rem;
		while (n > 0 && d[n - 1] == 0)
			n--;
	}
	free(d);
	if (x->neg)
		bufputc(b, '-');
	bufprintf(b, "%u", groups[ng - 1]);
	for (int i = ng - 2; i >= 0; i--)
		bufprintf(b, "%09u", groups[i]);
}

/* constimage writes the listing of a constant or a global's initial
 * value, as gcon's constImage. */
void constimage(Buf *b, const Program *p, Value v) {
	switch (VKIND(v)) {
	case KNull:
		bufputs(b, "&null");
		break;
	case KInt:
		bufprintf(b, "%lld", (long long)v.w.i);
		break;
	case KBig:
		bigimage(b, v.w.p);
		break;
	case KReal:
		rtos(b, v.w.r);
		break;
	case KString:
		quote(b, v.w.s, VN(v), '"');
		break;
	case KCset:
		imagecset(b, v.w.p);
		break;
	case KUset:
		imageuset(b, v.w.p);
		break;
	case KProc: {
		const Proc *pr = v.w.p;
		bufputs(b, "procedure ");
		bufstr(b, pr->name);
		break;
	}
	case KRecordType: {
		const RecordType *r = v.w.p;
		bufputs(b, "record ");
		bufstr(b, r->name);
		bufputc(b, '(');
		for (int i = 0; i < r->nfields; i++) {
			if (i > 0)
				bufputs(b, ", ");
			bufstr(b, r->fields[i]);
		}
		bufputc(b, ')');
		break;
	}
	case KBuiltin:
		builtinref(b, &p->builtins[VN(v)]);
		break;
	default:
		bufprintf(b, "? kind %d", VKIND(v));
	}
}
