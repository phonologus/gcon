/*
 * Literals (lit.h), transcribed from the Go reference's internal/lit.
 */
#include "lit.h"

#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static LitError *errorf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static LitError *errorf(const char *fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	int k = vsnprintf(NULL, 0, fmt, ap);
	va_end(ap);
	LitError *e = xmalloc(sizeof *e);
	e->msg = xmalloc((size_t)k + 1);
	e->len = (size_t)k;
	va_start(ap, fmt);
	vsnprintf(e->msg, (size_t)k + 1, fmt, ap);
	va_end(ap);
	return e;
}

/* errtok: the message prefix, then the token's text (all of it: it may
 * hold NUL bytes). */
static LitError *errtok(const char *prefix, const char *tok, size_t n) {
	Buf b = {0};
	bufputs(&b, prefix);
	bufadd(&b, tok, n);
	LitError *e = xmalloc(sizeof *e);
	e->msg = b.b;
	e->len = b.n;
	return e;
}

/* esc: the character after a backslash for the one-character escapes
 * (icont's esctab), 0 if it stands for itself. \8 and \9 are backspace
 * and tab: esctab's entries for them follow its octal digits. */
static int esc(unsigned char e) {
	switch (e) {
	case 'b': case 'B': return '\b';
	case 'd': case 'D': return 0177;
	case 'e': case 'E': return 033;
	case 'f': case 'F': return '\f';
	case 'l': case 'L': case 'n': case 'N': return '\n';
	case 'r': case 'R': return '\r';
	case 't': case 'T': return '\t';
	case 'v': case 'V': return '\v';
	case '8': return 010;
	case '9': return 011;
	}
	return -1;
}

static bool isOctal(unsigned char c) { return '0' <= c && c <= '7'; }

static bool hexVal(unsigned char c, int *v) {
	if ('0' <= c && c <= '9')
		*v = c - '0';
	else if ('a' <= c && c <= 'f')
		*v = c - 'a' + 10;
	else if ('A' <= c && c <= 'F')
		*v = c - 'A' + 10;
	else
		return false;
	return true;
}

static bool isSpace(unsigned char c) {
	return c == ' ' || c == '\t' || c == '\n' || c == '\v' || c == '\f' || c == '\r';
}

/* A decoded character of a literal: its bytes, and whether it was
 * written as an escape. */
typedef struct Piece {
	uint8_t b[4];
	uint8_t n;
	bool esc;
} Piece;

typedef VEC(Piece) Pieces;

static void add(Pieces *ps, const void *p, size_t n, bool e) {
	Piece pc = {.n = (uint8_t)n, .esc = e};
	memcpy(pc.b, p, n);
	VPUSH(*ps, pc);
}

static void add1(Pieces *ps, int c, bool e) {
	uint8_t b = (uint8_t)c;
	add(ps, &b, 1, e);
}

/* decode decodes a string, cset or uset literal token (from its opening
 * quote: a $ is the caller's) into pieces. \[hex] is an escape only in
 * Gcon's literals, $'...' and $"..." (uni); in a string or cset, as in
 * 9.5, "\[" is the character [. In Gcon's literals the old \u and \U
 * escapes are errors that name the new form. */
static LitError *decode(const char *tok, size_t tn, bool uni, Pieces *out) {
	if (tn < 2 || (tok[0] != '"' && tok[0] != '\'') || tok[tn - 1] != tok[0]) {
		return errtok("malformed literal ", tok, tn);
	}
	const uint8_t *src = (const uint8_t *)tok + 1;
	size_t n = tn - 2;
	Pieces ps = {0};
	long cont = -1;         /* ps.n at a '_' followed only by blanks, else -1 */
	for (size_t i = 0; i < n;) {
		uint8_t c = src[i];
		if (c == '\n') {
			/* A '_' that was the last non-blank before the newline
			 * joins the next line, from its first non-blank, dropping
			 * the '_'. */
			if (cont >= 0)
				ps.n = (size_t)cont;
			i++;
			while (i < n && isSpace(src[i]))
				i++;
			cont = -1;
			continue;
		}
		if (c == '\\' && i + 1 < n) {
			cont = -1;
			i++;
			uint8_t e = src[i];
			i++;
			if (isOctal(e)) {
				int v = e - '0';
				for (int k = 1; k < 3 && i < n && isOctal(src[i]); k++) {
					v = v << 3 | (src[i] - '0');
					i++;
				}
				v &= 0377;
				add1(&ps, v, true);
			} else if (e == 'x' || e == 'X') {
				/* up to two hex digits; none gives NUL, as in icont */
				int v = 0, d;
				for (int k = 0; k < 2 && i < n; k++) {
					if (!hexVal(src[i], &d))
						break;
					v = v << 4 | d;
					i++;
				}
				add1(&ps, v, true);
			} else if (e == '^' && i < n) {
				add1(&ps, src[i] & 037, true);
				i++;
			} else if (uni && e == '[') {
				/* \[hex]: a code point, 1 to 6 hex digits closed by ] */
				int32_t v = 0;
				int k = 0, d;
				while (k < 6 && i < n && hexVal(src[i], &d)) {
					v = v << 4 | d;
					i++;
					k++;
				}
				if (k == 0 || i >= n || src[i] != ']') {
					free(ps.v);
					return errorf("\\[ escape needs 1 to 6 hex digits and a closing ]");
				}
				i++;
				if (v > MaxRune || (0xD800 <= v && v <= 0xDFFF)) {
					free(ps.v);
					return errorf("invalid code point U+%X", (unsigned)v);
				}
				uint8_t b[4];
				add(&ps, b, (size_t)utf8encode(b, v), true);
			} else if (uni && (e == 'u' || e == 'U')) {
				/* Gcon's old escapes: name the new form */
				int32_t v = 0;
				int k = 0, d;
				while (k < (e == 'u' ? 4 : 6) && i < n && hexVal(src[i], &d)) {
					v = v << 4 | d;
					i++;
					k++;
				}
				free(ps.v);
				if (k == 0)
					return errorf("\\%c is no longer an escape: a code point is written \\[hex]", e);
				return errorf("\\%c%.*s is now written \\[%x]", e, k, (const char *)src + i - k, (unsigned)v);
			} else {
				int x = esc(e);
				if (x >= 0)
					add1(&ps, x, true);
				else if (e >= 0x80) {
					i--; /* an escaped non-ASCII character */
					int w;
					utf8decode(src + i, n - i, &w); /* a UTF-8 character is one piece */
					add(&ps, src + i, (size_t)w, true);
					i += (size_t)w;
				} else
					add1(&ps, e, true);
			}
			continue;
		}
		if (c >= 0x80) {
			int w;
			utf8decode(src + i, n - i, &w); /* a UTF-8 character is one piece */
			add(&ps, src + i, (size_t)w, false);
			i += (size_t)w;
			cont = -1;
			continue;
		}
		if (c == '_')
			cont = (long)ps.n;
		else if (!isSpace(c))
			cont = -1;
		add1(&ps, c, false);
		i++;
	}
	*out = ps;
	return NULL;
}

LitError *lit_string(const char *tok, size_t n, char **out, size_t *outn) {
	Pieces ps;
	bool uni = n > 0 && tok[0] == '$'; /* $"...": \[hex] escapes */
	LitError *err = decode(tok + uni, n - uni, uni, &ps);
	if (err)
		return err;
	Buf b = {0};
	bufadd(&b, "", 0);
	for (size_t i = 0; i < ps.n; i++)
		bufadd(&b, ps.v[i].b, ps.v[i].n);
	free(ps.v);
	*out = b.b;
	*outn = b.n;
	return NULL;
}

/* ustr decodes the quoted string at tok[*i] (a ${...} member or range
 * end, taking \[hex]) into *s, *sn, and moves *i past it. */
static LitError *ustr(const char *tok, size_t n, size_t *i, char **s, size_t *sn) {
	size_t j = *i + 1;
	while (j < n && tok[j] != '"')
		j += tok[j] != '\\' ? 1 : j + 1 < n && tok[j + 1] == '^' ? 3 : 2; /* as the lexer: "\^c" takes one more */
	if (j >= n)
		return errtok("unclosed string in ", tok, n);
	Pieces ps;
	LitError *err = decode(tok + *i, j + 1 - *i, true, &ps);
	if (err)
		return err;
	Buf b = {0};
	bufadd(&b, "", 0);
	for (size_t k = 0; k < ps.n; k++)
		bufadd(&b, ps.v[k].b, ps.v[k].n);
	free(ps.v);
	*s = b.b, *sn = b.n;
	*i = j + 1;
	return NULL;
}

static void ublank(const char *tok, size_t n, size_t *i) {
	while (*i < n && isSpace((unsigned char)tok[*i]))
		(*i)++;
}

static int ucmp(const char *a, size_t an, const char *b, size_t bn) {
	int c = memcmp(a, b, an < bn ? an : bn);
	return c ? c : (an > bn) - (an < bn);
}

void lit_usetfree(LitUset *u) {
	for (size_t i = 0; i < u->nranges; i++) {
		free(u->ranges[i].lo);
		free(u->ranges[i].hi);
	}
	free(u->ranges);
	u->ranges = NULL, u->nranges = 0;
}

LitError *lit_uset(const char *tok, size_t n, LitUset *out) {
	memset(out, 0, sizeof *out);
	if (n >= 2 && (tok[0] == 'u' || tok[1] == '\''))
		return errorf("%s'...' is gone: a uset is written ${\"...\", \"a\"..\"z\"}", tok[0] == 'u' ? "u" : "$");
	if (n < 3 || tok[0] != '$' || tok[1] != '{' || tok[n - 1] != '}')
		return errtok("malformed literal ", tok, n);
	VEC(LitUrange) rs = {0};
	LitError *err = NULL;
	size_t i = 2, end = n - 1;
	ublank(tok, end, &i);
	while (i < end) {
		LitUrange r = {0};
		char c = tok[i];
		if (c == '"') { /* a member, or a range "a".."z" or "z".. */
			if ((err = ustr(tok, end, &i, &r.lo, &r.nlo)))
				break;
			ublank(tok, end, &i);
			if (i + 1 < end && tok[i] == '.' && tok[i + 1] == '.') {
				i += 2;
				ublank(tok, end, &i);
				if (i < end && tok[i] == '"') {
					if ((err = ustr(tok, end, &i, &r.hi, &r.nhi)))
						break;
				} else
					r.end = LitEndNone;
			} else {
				r.hi = xmalloc(r.nlo + 1);
				memcpy(r.hi, r.lo, r.nlo);
				r.nhi = r.nlo;
			}
		} else if (c == '[' || c == '(') { /* interval notation */
			i++;
			ublank(tok, end, &i);
			if (i >= end || tok[i] != '"') {
				err = errtok("a range's lower end must be a string in ", tok, n);
				break;
			}
			if ((err = ustr(tok, end, &i, &r.lo, &r.nlo)))
				break;
			if (c == '(') { /* ("m", is ["m\x00", */
				r.lo = xrealloc(r.lo, r.nlo + 2);
				r.lo[r.nlo++] = 0;
			}
			ublank(tok, end, &i);
			if (i >= end || tok[i] != ',') {
				err = errtok("expected \",\" in a range in ", tok, n);
				break;
			}
			i++;
			ublank(tok, end, &i);
			if (i < end && tok[i] == '"') {
				if ((err = ustr(tok, end, &i, &r.hi, &r.nhi)))
					break;
				ublank(tok, end, &i);
				if (i >= end || (tok[i] != ']' && tok[i] != ')')) {
					err = errtok("expected \"]\" or \")\" closing a range in ", tok, n);
					break;
				}
				r.end = tok[i] == ']' ? LitEndClosed : LitEndOpen;
			} else {
				if (i >= end || tok[i] != ')') {
					err = errtok("a range with no upper end is closed by \")\" in ", tok, n);
					break;
				}
				r.end = LitEndNone;
			}
			i++;
		} else {
			err = errtok("expected a string or a range in ", tok, n);
			break;
		}
		if (r.end != LitEndNone && ucmp(r.lo, r.nlo, r.hi, r.nhi) > 0) {
			free(r.lo), free(r.hi);
			err = errtok("descending range in ", tok, n);
			break;
		}
		VPUSH(rs, r);
		ublank(tok, end, &i);
		if (i < end) {
			if (tok[i] != ',') {
				err = errtok("expected \",\" between members in ", tok, n);
				break;
			}
			i++;
			ublank(tok, end, &i);
			if (i >= end) {
				err = errtok("a trailing \",\" in ", tok, n);
				break;
			}
		}
	}
	out->ranges = rs.v;
	out->nranges = rs.n;
	if (err)
		lit_usetfree(out);
	return err;
}

/* parseInt decodes the digits of the integer literal tok in base. */
static LitError *parseInt(const char *tok, size_t tn, const char *digits, size_t n, int base, LitNumber *out) {
	for (size_t i = 0; i < n; i++) {
		unsigned char c = (unsigned char)digits[i] | 0x20;
		if (!(('0' <= c && c <= '9') || ('a' <= c && c <= 'z'))) {
			return errtok("invalid digits in ", tok, tn);
		}
	}
	BigNat b;
	if (n == 0 || !bignat_parse(digits, n, base, &b)) {
		return errtok("invalid digits in ", tok, tn);
	}
	memset(out, 0, sizeof *out);
	if (bignat_int64(&b, &out->i)) {
		free(b.d);
		return NULL;
	}
	out->big = b;
	out->isbig = true;
	return NULL;
}

LitError *lit_number(const char *tok, size_t n, LitNumber *out) {
	size_t i;
	for (i = 0; i < n && tok[i] != 'r' && tok[i] != 'R'; i++)
		;
	if (i < n && i > 0) {
		/* strconv.Atoi of the base: an optional sign, decimal digits */
		size_t j = 0;
		bool neg = false;
		if (tok[0] == '+' || tok[0] == '-')
			neg = tok[0] == '-', j = 1;
		long base = 0;
		bool ok = j < i;
		for (; j < i && ok; j++) {
			if (tok[j] < '0' || tok[j] > '9' || base > 1000000)
				ok = false;
			else
				base = base * 10 + (tok[j] - '0');
		}
		if (neg)
			base = -base;
		if (!ok || base < 2 || base > 36) {
			return errtok("invalid radix in ", tok, n);
		}
		return parseInt(tok, n, tok + i + 1, n - i - 1, (int)base, out);
	}
	if (memchr(tok, '.', n) || memchr(tok, 'e', n) || memchr(tok, 'E', n)) {
		/* strconv.ParseFloat: correctly rounded; out of range is an
		 * error, underflow is not */
		char *s = xstrndup(tok, n), *end;
		errno = 0;
		double f = strtod(s, &end);
		bool bad = end != s + n || n == 0 || (errno == ERANGE && isinf(f));
		/* strtod takes forms ParseFloat does not ("inf", hex, "nan");
		 * a lexed real is digits, '.', 'e' and a sign only */
		for (size_t k = 0; k < n && !bad; k++)
			if (!strchr("0123456789.eE+-", s[k]))
				bad = true;
		free(s);
		if (bad) {
			return errtok("invalid real literal ", tok, n);
		}
		memset(out, 0, sizeof *out);
		out->real = f;
		out->isreal = true;
		return NULL;
	}
	return parseInt(tok, n, tok, n, 10, out);
}
