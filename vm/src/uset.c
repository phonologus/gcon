/*
 * Usets: sets of strings (design/design.md, "Sets of strings"), each a
 * union of intervals of strings in byte order (vm.h): a literal's
 * members and ranges (${"x", "a".."z", ["a", "m")}), a string's
 * elements under a step, a cset's one-byte strings, and what ++, **,
 * -- and ~ make of them. The algebra is closed: every string has a
 * least successor, s || "\x00", so a lower end is always an included
 * one, and only upper ends are open or absent.
 */
#include "vm.h"

#include <stdlib.h>
#include <string.h>

Uset *UsetUniv;

Uset *newuset(void) { return gcnew(sizeof(Uset), T_USET); }

/* ---- Strings in byte order ---- */

static int scmp(String a, String b) {
	int64_t n = a.n < b.n ? a.n : b.n;
	int c = n ? memcmp(a.s, b.s, (size_t)n) : 0;
	return c ? c : (a.n > b.n) - (a.n < b.n);
}

/* zeros is k if b is a followed by k zero bytes, else -1. */
static int64_t zeros(String a, String b) {
	if (b.n < a.n || (a.n && memcmp(a.s, b.s, (size_t)a.n)))
		return -1;
	for (int64_t i = a.n; i < b.n; i++)
		if (b.s[i])
			return -1;
	return b.n - a.n;
}

/* succ is a's least successor, a || "\x00". */
static String succ(String a) {
	SB b = {0};
	sbgrow(&b, (size_t)a.n + 1);
	sbadd(&b, a.s, (size_t)a.n);
	sbputc(&b, 0);
	return sbstring(&b);
}

/* upcmp orders two ranges' upper ends. */
static int upcmp(const URange *a, const URange *b) {
	if (a->end == UEndNone || b->end == UEndNone)
		return (a->end == UEndNone) - (b->end == UEndNone);
	int c = scmp(a->hi, b->hi);
	if (c)
		return c;
	return (a->end == UEndClosed) - (b->end == UEndClosed);
}

/* below reports whether x lies at or below r's upper end. */
static bool below(String x, const URange *r) {
	if (r->end == UEndNone)
		return true;
	int c = scmp(x, r->hi);
	return c < 0 || (c == 0 && r->end == UEndClosed);
}

/* empty reports whether r holds no string. */
static bool empty(const URange *r) {
	return r->end != UEndNone && !below(r->lo, r);
}

/* ---- Making a set ---- */

static int locmp(const void *a, const void *b) {
	return scmp(((const URange *)a)->lo, ((const URange *)b)->lo);
}

static void setbits(Uset *u) {
	memset(u->bits, 0, sizeof u->bits);
	for (int c = 0; c < 256; c++) {
		char b = (char)c;
		if (uset_has(u, &b, 1))
			u->bits[c >> 6] |= (uint64_t)1 << (c & 63);
	}
}

/* canon makes the n ranges r canonical, in place: sorted, merged where
 * they overlap or touch, an open end at s\x00 a closed one at s, empty
 * ones dropped. It returns how many are left. */
static int canon(URange *r, int n) {
	int k = 0;
	for (int i = 0; i < n; i++) {
		URange x = r[i];
		if (x.end == UEndOpen && x.hi.n > 0 && x.hi.s[x.hi.n - 1] == 0) /* [lo, s\0) is [lo, s] */
			x.hi.n--, x.end = UEndClosed;
		if (!empty(&x))
			r[k++] = x;
	}
	qsort(r, (size_t)k, sizeof *r, locmp);
	int m = 0;
	for (int i = 0; i < k; i++) {
		if (m > 0) {
			URange *c = &r[m - 1];
			bool touch = c->end == UEndNone || below(r[i].lo, c) ||
				     (c->end == UEndOpen && scmp(r[i].lo, c->hi) == 0) ||
				     (c->end == UEndClosed && zeros(c->hi, r[i].lo) == 1);
			if (touch) {
				if (upcmp(&r[i], c) > 0)
					c->hi = r[i].hi, c->end = r[i].end;
				continue;
			}
		}
		r[m++] = r[i];
	}
	return m;
}

/* uset_make is the set of the n ranges r (lower ends included; r is
 * reordered), in the heap. */
Uset *uset_make(URange *r, int n) {
	int m = canon(r, n);
	Uset *u = newuset();
	if (m) {
		u->ranges = gcnew((size_t)m * sizeof *u->ranges, T_RAW);
		memcpy(u->ranges, r, (size_t)m * sizeof *r);
	}
	u->nranges = m;
	setbits(u);
	return u;
}

/* uset_const is uset_make for a constant of the program (load.c), made
 * before the heap is, in memory never freed, as a constant cset is. */
Uset *uset_const(URange *r, int n) {
	int m = canon(r, n);
	Uset *u = xcalloc(1, sizeof *u);
	if (m) {
		u->ranges = xcalloc((size_t)m, sizeof *u->ranges);
		memcpy(u->ranges, r, (size_t)m * sizeof *r);
	}
	u->nranges = m;
	setbits(u);
	return u;
}

/* RV: ranges being gathered, in malloc'd memory. */
typedef struct RV {
	URange *r;
	int n, cap;
} RV;

static void rvadd(RV *v, String lo, String hi, int end) {
	if (v->n == v->cap) {
		v->cap = v->cap ? 2 * v->cap : 16;
		v->r = xrealloc(v->r, (size_t)v->cap * sizeof *v->r);
	}
	v->r[v->n++] = (URange){lo, hi, end};
}

static Uset *rvmake(RV *v) {
	Uset *u = uset_make(v->r, v->n);
	free(v->r);
	return u;
}

Uset *usetof(String s, int step) {
	RV v = {0};
	if (step == StepBytes) {
		for (int64_t i = 0; i < s.n; i++)
			rvadd(&v, slice(s, i + 1, i + 2), slice(s, i + 1, i + 2), UEndClosed);
	} else {
		Bounds b = step_bounds(s, step);
		for (int64_t i = 0; i < b.n; i++) {
			String e = slice(s, b.off[i] + 1, b.off[i + 1] + 1);
			rvadd(&v, e, e, UEndClosed);
		}
	}
	return rvmake(&v);
}

static String bytestr(int c) {
	static char all[256];
	for (int i = 0; i < 256; i++)
		all[i] = (char)i;
	return (String){all + c, 1};
}

Uset *usetofcset(const Cset *c) {
	RV v = {0};
	for (int i = 0; i < 256; i++)
		if (cset_has(c, (uint8_t)i))
			rvadd(&v, bytestr(i), bytestr(i), UEndClosed);
	return rvmake(&v);
}

Uset *usetrange(String lo, String hi) {
	URange r = {lo, hi, UEndClosed};
	return uset_make(&r, 1);
}

/* ---- Membership ---- */

/* find is the index of the range with the greatest lower end at or
 * below x, or -1. */
static int find(const Uset *c, String x) {
	int lo = 0, hi = c->nranges;
	while (lo < hi) {
		int m = lo + (hi - lo) / 2;
		if (scmp(c->ranges[m].lo, x) <= 0)
			lo = m + 1;
		else
			hi = m;
	}
	return lo - 1;
}

bool uset_has(const Uset *c, const char *p, int64_t n) {
	int i = find(c, (String){p, n});
	return i >= 0 && below((String){p, n}, &c->ranges[i]);
}

/* ---- The algebra ---- */

static Uset *complementof(const URange *r, int n) {
	RV v = {0};
	String prev = {"", 0};
	bool open = true; /* the gap from prev still runs */
	for (int i = 0; i < n; i++) {
		if (scmp(prev, r[i].lo) < 0)
			rvadd(&v, prev, r[i].lo, UEndOpen);
		if (r[i].end == UEndNone) {
			open = false;
			break;
		}
		prev = r[i].end == UEndClosed ? succ(r[i].hi) : r[i].hi;
	}
	if (open)
		rvadd(&v, prev, (String){"", 0}, UEndNone);
	return rvmake(&v);
}

Uset *ucomplement(const Uset *c) { return complementof(c->ranges, c->nranges); }

static Uset *intersect(const Uset *a, const Uset *b) {
	RV v = {0};
	int i = 0, j = 0;
	while (i < a->nranges && j < b->nranges) {
		const URange *x = &a->ranges[i], *y = &b->ranges[j];
		const URange *up = upcmp(x, y) <= 0 ? x : y;
		String lo = scmp(x->lo, y->lo) >= 0 ? x->lo : y->lo;
		rvadd(&v, lo, up->hi, up->end); /* empty if they do not meet: dropped */
		if (up == x)
			i++;
		else
			j++;
	}
	return rvmake(&v);
}

Uset *usetop(int op, const Uset *a, const Uset *b) {
	switch (op) {
	case '+': {
		RV v = {0};
		for (int i = 0; i < a->nranges; i++)
			rvadd(&v, a->ranges[i].lo, a->ranges[i].hi, a->ranges[i].end);
		for (int i = 0; i < b->nranges; i++)
			rvadd(&v, b->ranges[i].lo, b->ranges[i].hi, b->ranges[i].end);
		return rvmake(&v);
	}
	case '*':
		return intersect(a, b);
	default:
		return intersect(a, ucomplement(b));
	}
}

/* ---- Size, order, members ---- */

/* rangesize is the number of strings in r, or -1 if they do not end:
 * only [s, s\0...\0] is finite. */
static int64_t rangesize(const URange *r) {
	if (r->end != UEndClosed)
		return -1;
	int64_t k = zeros(r->lo, r->hi);
	return k < 0 ? -1 : k + 1;
}

int64_t uset_size(const Uset *c) {
	int64_t n = 0;
	for (int i = 0; i < c->nranges; i++) {
		int64_t k = rangesize(&c->ranges[i]);
		if (k < 0)
			return -1;
		n += k;
	}
	return n;
}

bool uset_equal(const Uset *a, const Uset *b) { return uset_compare(a, b) == 0; }

int uset_compare(const Uset *a, const Uset *b) {
	for (int i = 0; i < a->nranges && i < b->nranges; i++) {
		int c = scmp(a->ranges[i].lo, b->ranges[i].lo);
		if (!c)
			c = upcmp(&a->ranges[i], &b->ranges[i]);
		if (c)
			return c;
	}
	return (a->nranges > b->nranges) - (a->nranges < b->nranges);
}

uint64_t uset_hash(const Uset *c) {
	uint64_t h = 1469598103934665603u;
	for (int i = 0; i < c->nranges; i++) {
		const URange *r = &c->ranges[i];
		for (int64_t k = 0; k < r->lo.n; k++)
			h = (h ^ (uint8_t)r->lo.s[k]) * 1099511628211u;
		h = (h ^ (uint64_t)r->end) * 1099511628211u;
		if (r->end != UEndNone)
			for (int64_t k = 0; k < r->hi.n; k++)
				h = (h ^ (uint8_t)r->hi.s[k]) * 1099511628211u;
	}
	return h;
}

bool uset_isuniv(const Uset *c) {
	return c->nranges == 1 && c->ranges[0].lo.n == 0 && c->ranges[0].end == UEndNone;
}

/* member is the string lo || k zero bytes. */
static String member(String lo, int64_t k) {
	if (k == 0)
		return lo;
	SB b = {0};
	sbadd(&b, lo.s, (size_t)lo.n);
	for (int64_t i = 0; i < k; i++)
		sbputc(&b, 0);
	return sbstring(&b);
}

bool uset_next(const Uset *c, UsetIter *it, String *out) {
	while (it->ri < c->nranges) {
		const URange *r = &c->ranges[it->ri];
		if (it->k < rangesize(r)) {
			*out = member(r->lo, it->k++);
			return true;
		}
		it->ri++;
		it->k = 0;
	}
	return false;
}

String uset_nth(const Uset *c, int64_t k) {
	for (int i = 0; i < c->nranges; i++) {
		int64_t n = rangesize(&c->ranges[i]);
		if (k < n)
			return member(c->ranges[i].lo, k);
		k -= n;
	}
	return (String){"", 0};
}

bool uset_string(const Uset *c, String *out) {
	if (c->str) {
		*out = *(String *)c->str;
		return true;
	}
	if (uset_size(c) < 0)
		return false;
	SB b = {0};
	UsetIter it = {0};
	String s;
	while (uset_next(c, &it, &s))
		sbadd(&b, s.s, (size_t)s.n);
	*out = sbstring(&b);
	String *keep = gcnew(sizeof *keep, T_STRHDR);
	*keep = *out;
	((Uset *)c)->str = keep;
	return true;
}

bool uset_cset(const Uset *c, Cset **out) {
	int64_t n = uset_size(c), ones = 0;
	for (int i = 0; i < 4; i++)
		ones += __builtin_popcountll(c->bits[i]);
	if (n != ones)
		return false;
	Cset *r = gcnew(sizeof *r, T_CSET);
	memcpy(r->bits, c->bits, sizeof r->bits);
	*out = r;
	return true;
}

void uset_init(void) {
	URange all = {{"", 0}, {"", 0}, UEndNone};
	UsetUniv = uset_make(&all, 1);
	gcroot((void **)&UsetUniv);
}

/* ---- Images ---- */

/* imageend writes a range's end, a string as a ${...} literal reads it
 * back (\[hex] for a code point that is not printable). */
static void imageend(Buf *b, String s) { quoteuset(b, s.s, (size_t)s.n, false, '"'); }

/* imagerange writes r: a single string bare; else in interval
 * notation, a lower end ending in "\x00" as the open end without it. */
static void imagerange(Buf *b, const URange *r) {
	if (r->end == UEndClosed && scmp(r->lo, r->hi) == 0) {
		imageend(b, r->lo);
		return;
	}
	String lo = r->lo;
	if (lo.n > 0 && lo.s[lo.n - 1] == 0) {
		lo.n--;
		bufputc(b, '(');
	} else
		bufputc(b, '[');
	imageend(b, lo);
	bufputc(b, ',');
	if (r->end == UEndNone) {
		bufputc(b, ')');
		return;
	}
	bufputc(b, ' ');
	imageend(b, r->hi);
	bufputc(b, r->end == UEndClosed ? ']' : ')');
}

/* imageusetmax writes image(c), its first max ranges and "..." if it
 * has more (max < 0: all of them): &U by name, else ${...}. */
void imageusetmax(Buf *b, const Uset *c, int max) {
	if (uset_isuniv(c)) {
		bufputs(b, "&U");
		return;
	}
	bufputs(b, "${");
	for (int i = 0; i < c->nranges; i++) {
		if (i > 0)
			bufputs(b, ", ");
		if (max >= 0 && i == max) {
			bufputs(b, "...");
			break;
		}
		imagerange(b, &c->ranges[i]);
	}
	bufputc(b, '}');
}

void imageuset(Buf *b, const Uset *c) { imageusetmax(b, c, -1); }
