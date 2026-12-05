/*
 * Ksets: sets of strings (design/design.md, "Decision (Sean,
 * 2026-12-04): ksets"), beside csets (sets of bytes) and usets (sets of
 * characters). The universe is every string, &kset, so a kset may be
 * infinite: complement, and every string beginning with a prefix.
 *
 * A kset is kept as its endpoints (vm.h): e[0] < e[1] < ... in byte
 * order, the set being the half-open intervals [e[0], e[1]), [e[2],
 * e[3]), ..., the last without end if their number is odd. A string is
 * a member if the number of endpoints at or below it is odd. Every
 * string s has a least successor, s || "\x00" (nothing lies between
 * them), so the member s is [s, s\x00), and every string beginning with
 * p is [p, q), q the least string above them all: p without its
 * trailing \xff bytes, its last byte incremented (no end if none is
 * left). The algebra merges two endpoint arrays; complement adds or
 * removes the endpoint "". The representation is canonical, so ===,
 * hashing and order compare endpoints.
 */
#include "vm.h"

#include <stdlib.h>
#include <string.h>

Kset *KsetUniv;

/* ---- Strings in byte order ---- */

static int scmp(String a, String b) {
	int64_t n = a.n < b.n ? a.n : b.n;
	int c = n ? memcmp(a.s, b.s, (size_t)n) : 0;
	return c ? c : (a.n > b.n) - (a.n < b.n);
}

static bool hasprefix(String s, String p) { return s.n >= p.n && (p.n == 0 || !memcmp(s.s, p.s, (size_t)p.n)); }

/* withbyte is s || c, in the heap. */
static String withbyte(String s, int c) {
	SB b = {0};
	sbgrow(&b, (size_t)s.n + 1);
	sbadd(&b, s.s, (size_t)s.n);
	sbputc(&b, c);
	return sbstring(&b);
}

/* above is the least string above every string beginning with p, in
 * the heap; false if there is none (p is empty or all \xff). */
static bool above(String p, String *out) {
	int64_t m = p.n;
	while (m > 0 && (uint8_t)p.s[m - 1] == 0xff)
		m--;
	if (m == 0)
		return false;
	SB b = {0};
	sbgrow(&b, (size_t)m);
	sbadd(&b, p.s, (size_t)m);
	b.b[m - 1]++;
	*out = sbstring(&b);
	return true;
}

/* zeros is k if b is a followed by k zero bytes, else -1. */
static int64_t zeros(String a, String b) {
	if (!hasprefix(b, a))
		return -1;
	for (int64_t i = a.n; i < b.n; i++)
		if (b.s[i])
			return -1;
	return b.n - a.n;
}

/* ---- Making a kset ---- */

static Kset *newkset(const String *e, int64_t n) {
	Kset *k = gcnew(sizeof *k, T_KSET);
	k->n = n;
	if (n) {
		k->e = gcnew((size_t)n * sizeof(String), T_STRINGS);
		memcpy(k->e, e, (size_t)n * sizeof(String));
	}
	return k;
}

/* IV: half-open intervals [lo, hi) being gathered (inf: no end), in
 * malloc'd memory. */
typedef struct Iv {
	String lo, hi;
	bool inf;
} Iv;

typedef struct IVs {
	Iv *v;
	int64_t n, cap;
} IVs;

static void ivadd(IVs *l, String lo, String hi, bool inf) {
	if (l->n == l->cap) {
		l->cap = l->cap ? 2 * l->cap : 16;
		l->v = xrealloc(l->v, (size_t)l->cap * sizeof *l->v);
	}
	l->v[l->n++] = (Iv){lo, hi, inf};
}

static void ivpoint(IVs *l, String s) { ivadd(l, s, withbyte(s, 0), false); }

static void ivprefix(IVs *l, String p) {
	String q = {"", 0};
	bool end = above(p, &q);
	ivadd(l, p, q, !end);
}

static int locmp(const void *a, const void *b) { return scmp(((const Iv *)a)->lo, ((const Iv *)b)->lo); }

/* ivmake is the kset of the intervals l, which it frees: sorted,
 * merged where they overlap or touch. */
static Kset *ivmake(IVs *l) {
	if (l->n) /* no intervals: l->v may be null, which qsort may not take */
		qsort(l->v, (size_t)l->n, sizeof *l->v, locmp);
	String *e = xmalloc((size_t)(2 * l->n + 1) * sizeof *e);
	int64_t n = 0;
	for (int64_t i = 0; i < l->n;) {
		Iv c = l->v[i++];
		if (!c.inf && scmp(c.lo, c.hi) >= 0)
			continue;
		while (i < l->n && (c.inf || scmp(l->v[i].lo, c.hi) <= 0)) {
			Iv x = l->v[i++];
			if (c.inf)
				continue;
			if (x.inf)
				c.inf = true;
			else if (scmp(x.hi, c.hi) > 0)
				c.hi = x.hi;
		}
		e[n++] = c.lo;
		if (c.inf)
			break;
		e[n++] = c.hi;
	}
	Kset *k = newkset(e, n);
	free(e);
	free(l->v);
	return k;
}

Kset *ksetofstrings(const String *s, int64_t n, bool prefix) {
	IVs l = {0};
	for (int64_t i = 0; i < n; i++)
		if (prefix)
			ivprefix(&l, s[i]);
		else
			ivpoint(&l, s[i]);
	return ivmake(&l);
}

static String bytestr(int c) {
	char b = (char)c;
	return strcopy(&b, 1);
}

Kset *ksetofcset(const Cset *c, bool prefix) {
	IVs l = {0};
	for (int i = 0; i < 256; i++)
		if (cset_has(c, i)) {
			if (prefix)
				ivprefix(&l, bytestr(i));
			else
				ivpoint(&l, bytestr(i));
		}
	return ivmake(&l);
}

Kset *ksetofuset(const Uset *u, bool prefix) {
	IVs l = {0};
	UsetIter it = {0};
	String s;
	while (uset_next(u, &it, &s))
		if (prefix)
			ivprefix(&l, s);
		else
			ivpoint(&l, s);
	return ivmake(&l);
}

/* ---- Membership ---- */

/* below is the number of k's endpoints at or below x. */
static int64_t below(const Kset *k, String x) {
	int64_t lo = 0, hi = k->n;
	while (lo < hi) {
		int64_t m = lo + (hi - lo) / 2;
		if (scmp(k->e[m], x) <= 0)
			lo = m + 1;
		else
			hi = m;
	}
	return lo;
}

bool kset_has(const Kset *k, const char *p, int64_t n) { return below(k, (String){p, n}) & 1; }

/* ---- The algebra ---- */

/* ksetop merges the endpoints of a and b: the result changes where
 * a's or b's membership does, if its own changes with it. */
Kset *ksetop(int op, const Kset *a, const Kset *b) {
	String *e = xmalloc((size_t)(a->n + b->n + 1) * sizeof *e);
	int64_t n = 0, i = 0, j = 0;
	bool ina = false, inb = false, in = false;
	while (i < a->n || j < b->n) {
		int c = i == a->n ? 1 : j == b->n ? -1 : scmp(a->e[i], b->e[j]);
		String x = c <= 0 ? a->e[i] : b->e[j];
		if (c <= 0)
			ina = !ina, i++;
		if (c >= 0)
			inb = !inb, j++;
		bool r = op == '+' ? ina || inb : op == '*' ? ina && inb : ina && !inb;
		if (r != in)
			e[n++] = x, in = r;
	}
	Kset *k = newkset(e, n);
	free(e);
	return k;
}

Kset *kcomplement(const Kset *k) {
	if (k->n > 0 && k->e[0].n == 0)
		return newkset(k->e + 1, k->n - 1);
	String *e = xmalloc((size_t)(k->n + 1) * sizeof *e);
	e[0] = (String){"", 0};
	if (k->n)
		memcpy(e + 1, k->e, (size_t)k->n * sizeof *e);
	Kset *r = newkset(e, k->n + 1);
	free(e);
	return r;
}

/* ---- Size, members, order ---- */

int64_t kset_size(const Kset *k) {
	if (k->n & 1)
		return -1;
	int64_t n = 0;
	for (int64_t i = 0; i < k->n; i += 2) {
		int64_t z = zeros(k->e[i], k->e[i + 1]);
		if (z < 0)
			return -1;
		n += z;
	}
	return n;
}

/* member is lo followed by z zero bytes. */
static String member(String lo, int64_t z) {
	if (z == 0)
		return lo;
	SB b = {0};
	sbgrow(&b, (size_t)(lo.n + z));
	sbadd(&b, lo.s, (size_t)lo.n);
	for (int64_t i = 0; i < z; i++)
		sbputc(&b, 0);
	return sbstring(&b);
}

bool kset_next(const Kset *k, KsetIter *it, String *out) {
	while (2 * it->pair + 1 < k->n) {
		String lo = k->e[2 * it->pair], hi = k->e[2 * it->pair + 1];
		if (it->j < hi.n - lo.n) {
			*out = member(lo, it->j++);
			return true;
		}
		it->pair++;
		it->j = 0;
	}
	return false;
}

String kset_nth(const Kset *k, int64_t i) {
	for (int64_t p = 0; p + 1 < k->n; p += 2) {
		int64_t z = k->e[p + 1].n - k->e[p].n;
		if (i < z)
			return member(k->e[p], i);
		i -= z;
	}
	return (String){"", 0};
}

int kset_compare(const Kset *a, const Kset *b) {
	for (int64_t i = 0; i < a->n && i < b->n; i++) {
		int c = scmp(a->e[i], b->e[i]);
		if (c)
			return c;
	}
	return (a->n > b->n) - (a->n < b->n);
}

bool kset_equal(const Kset *a, const Kset *b) { return a->n == b->n && kset_compare(a, b) == 0; }

uint64_t kset_hash(const Kset *k) {
	uint64_t h = 0x9e3779b97f4a7c15u;
	for (int64_t i = 0; i < k->n; i++) {
		h = (h ^ (uint64_t)k->e[i].n) * 1099511628211u;
		for (int64_t j = 0; j < k->e[i].n; j++)
			h = (h ^ (uint8_t)k->e[i].s[j]) * 1099511628211u;
	}
	return h;
}

/* ---- Csets and usets of a kset ---- */

Cset *kset_cset(const Kset *k) {
	Cset *c = gcnew(sizeof *c, T_CSET);
	for (int i = 0; i < 256; i++) {
		char b = (char)i;
		if (kset_has(k, &b, 1))
			cset_set(c, i);
	}
	return c;
}

/* The code points from 0x80, less the surrogates, are numbered in
 * order from 0; their encodings are then in byte order too. */
enum { NCP = (SurrLo - 0x80) + (MaxRune + 1 - (SurrHi + 1)) };

static int32_t cpat(int64_t i) { return (int32_t)(i < SurrLo - 0x80 ? i + 0x80 : i - (SurrLo - 0x80) + SurrHi + 1); }

/* firstcp is the number of the first code point whose encoding is at
 * least x (NCP if none). */
static int64_t firstcp(String x) {
	int64_t lo = 0, hi = NCP;
	while (lo < hi) {
		int64_t m = lo + (hi - lo) / 2;
		uint8_t e[4];
		int w = utf8encode(e, cpat(m));
		if (scmp((String){(const char *)e, w}, x) < 0)
			lo = m + 1;
		else
			hi = m;
	}
	return lo;
}

Uset *kset_uset(const Kset *k) {
	uint64_t bits[4] = {0};
	for (int i = 0; i < 256; i++) {
		char b = (char)i;
		if (kset_has(k, &b, 1))
			bits[i >> 6] |= (uint64_t)1 << (i & 63);
	}
	uint32_t(*r)[2] = NULL;
	int n = 0, cap = 0;
	for (int64_t p = 0; p < k->n; p += 2) {
		int64_t lo = firstcp(k->e[p]), hi = p + 1 < k->n ? firstcp(k->e[p + 1]) : NCP;
		if (lo >= hi)
			continue;
		if (n + 2 > cap) {
			cap = cap ? 2 * cap : 8;
			r = xrealloc(r, (size_t)cap * sizeof *r);
		}
		r[n][0] = (uint32_t)cpat(lo), r[n][1] = (uint32_t)cpat(hi - 1), n++;
		if (r[n - 1][0] < SurrLo && r[n - 1][1] > SurrHi) { /* split at the surrogates */
			r[n][0] = SurrHi + 1, r[n][1] = r[n - 1][1], n++;
			r[n - 2][1] = SurrLo - 1;
		}
	}
	Uset *u = uset_make(bits, r, n);
	free(r);
	return u;
}

/* ---- Images ----
 *
 * image(k) is an expression that makes k again, canonical (one kset,
 * one image): kset(...) and prefix(...) of lists and uset literals,
 * joined by ++ and --, or ~(...) of the complement's. Every kset is
 * made from members and prefixes, so it is a tree of them: P(p), the
 * strings beginning with p, holds the point p and the P(pc) for each
 * byte c; a node is uniform (P(p) all in or all out) unless an
 * endpoint lies strictly inside P(p), i.e. begins with p and is longer.
 * A term flips a node, or a point, from what its parent made it (the
 * node's default): a node's cost is the fewest terms that give it its
 * members, flipping the node itself or not (not, on a tie), and the
 * image is those terms, ancestors before descendants (by length), each
 * term's sign the member status it gives. As CIDR aggregation makes an
 * address range prefixes, but with differences allowed.
 *
 * The nodes that are not uniform are the proper prefixes of endpoints:
 * found breadth first (a parent before its children), costed in
 * reverse (children first), and their terms gathered in order; nothing
 * recurses. */


typedef struct Node {
	int64_t a, b;    /* the endpoints strictly inside P(p): e[a..b) */
	int64_t len;     /* p is e[a]'s first len bytes */
	int64_t base;    /* the endpoints at or below p */
	int64_t parent;  /* -1 for the root */
	int64_t cost[2]; /* the fewest terms for P(p), its default out (0) or in (1) */
	bool flip[2];    /* whether those flip the node */
	int64_t sum[2];  /* its child nodes' costs, by its own status */
	bool status;     /* in emitting: its status, after any flip */
} Node;

typedef struct Nodes {
	Node *v;
	int64_t n, cap;
} Nodes;

static void nodeadd(Nodes *l, Node x) {
	if (l->n == l->cap) {
		l->cap = l->cap ? 2 * l->cap : 32;
		l->v = xrealloc(l->v, (size_t)l->cap * sizeof *l->v);
	}
	l->v[l->n++] = x;
}

typedef struct Term {
	String s;
	bool prefix; /* P(s), else the point s */
	bool in;     /* the sign: ++ (in), -- (out) */
} Term;

typedef struct Terms {
	Term *v;
	int64_t n, cap;
} Terms;

static void termadd(Terms *l, String s, bool prefix, bool in) {
	if (l->n == l->cap) {
		l->cap = l->cap ? 2 * l->cap : 32;
		l->v = xrealloc(l->v, (size_t)l->cap * sizeof *l->v);
	}
	l->v[l->n++] = (Term){s, prefix, in};
}

static int byteat(String s, int64_t i) { return (uint8_t)s.s[i]; }

/* walk visits node x's 256 children: each(ctx, g0, g1, c, node, st)
 * for a child pc holding endpoints e[g0..g1) (a node if one is longer
 * than pc; else uniform, of status st), and run(ctx, c, count, st) for
 * each run of count children from pc holding none, uniform. */
typedef void (*RunFn)(void *, int, int, bool);
typedef void (*EachFn)(void *, int64_t, int64_t, int, bool, bool);

static void walk(const Kset *k, Node node, RunFn run, EachFn each, void *ctx) {
	const Node *x = &node; /* a copy: finding the nodes grows their array */
	int64_t cnt = x->base;
	int c = 0;
	for (int64_t i = x->a; i < x->b;) {
		int byte = byteat(k->e[i], x->len);
		if (byte > c)
			run(ctx, c, byte - c, cnt & 1);
		int64_t g0 = i, eq = 0;
		bool node = false;
		for (; i < x->b && byteat(k->e[i], x->len) == byte; i++)
			if (k->e[i].n == x->len + 1)
				eq = 1;
			else
				node = true;
		each(ctx, g0, i, byte, node, (cnt + eq) & 1);
		cnt += i - g0;
		c = byte + 1;
	}
	if (c < 256)
		run(ctx, c, 256 - c, cnt & 1);
}

/* Finding the nodes: a child holding a longer endpoint is one. */
typedef struct Find {
	const Kset *k;
	Nodes *l;
	int64_t self;
} Find;

static void findrun(void *ctx, int c, int count, bool st) { (void)ctx, (void)c, (void)count, (void)st; }

static void findeach(void *ctx, int64_t g0, int64_t g1, int c, bool node, bool st) {
	(void)c, (void)st;
	Find *f = ctx;
	if (!node)
		return;
	int64_t len = f->l->v[f->self].len + 1, a = g0;
	if (f->k->e[a].n == len) /* the endpoint pc itself, at P(pc)'s start */
		a++;
	String p = {f->k->e[a].s, len};
	nodeadd(f->l, (Node){.a = a, .b = g1, .len = len, .base = below(f->k, p), .parent = f->self});
}

/* Costing: uni[s] counts the uniform children whose status is not s. */
typedef struct Cost {
	int64_t uni[2];
} Cost;

static void costrun(void *ctx, int c, int count, bool st) {
	(void)c;
	((Cost *)ctx)->uni[!st] += count;
}

static void costeach(void *ctx, int64_t g0, int64_t g1, int c, bool node, bool st) {
	(void)g0, (void)g1;
	if (!node)
		costrun(ctx, c, 1, st);
}

/* Emitting: a term for each uniform child whose status is not the
 * node's. */
typedef struct Emit {
	Terms *t;
	String p;
	bool status;
} Emit;

static void emitrun(void *ctx, int c, int count, bool st) {
	Emit *m = ctx;
	if (st != m->status)
		for (int i = c; i < c + count; i++)
			termadd(m->t, withbyte(m->p, i), true, st);
}

static void emiteach(void *ctx, int64_t g0, int64_t g1, int c, bool node, bool st) {
	(void)g0, (void)g1;
	if (!node)
		emitrun(ctx, c, 1, st);
}

/* termcmp: ancestors first, by length; then prefixes before points, ++
 * before --, and the strings in order. */
static int termcmp(const void *x, const void *y) {
	const Term *a = x, *b = y;
	if (a->s.n != b->s.n)
		return a->s.n < b->s.n ? -1 : 1;
	if (a->prefix != b->prefix)
		return a->prefix ? -1 : 1;
	if (a->in != b->in)
		return a->in ? -1 : 1;
	return scmp(a->s, b->s);
}

/* ischar reports whether s is one character: one byte, or one code
 * point's encoding. */
static bool ischar(String s) {
	if (s.n <= 1)
		return s.n == 1; /* "" is no character */
	int w;
	utf8decode((const uint8_t *)s.s, (size_t)s.n, &w);
	return w == s.n;
}

/* call writes prefix(...) or kset(...) of the strings v[0..n): a uset
 * literal if they are characters (two or more); a string alone for
 * prefix; else a list. */
static void call(Buf *b, bool prefix, const String *v, int64_t n, bool chars) {
	bufputs(b, prefix ? "prefix(" : "kset(");
	if (chars) {
		uint64_t bits[4] = {0};
		uint32_t(*r)[2] = xmalloc((size_t)n * sizeof *r);
		int nr = 0;
		for (int64_t i = 0; i < n; i++) {
			if (v[i].n == 1) {
				int c = (uint8_t)v[i].s[0];
				bits[c >> 6] |= (uint64_t)1 << (c & 63);
				continue;
			}
			int w;
			int32_t cp = utf8decode((const uint8_t *)v[i].s, (size_t)v[i].n, &w);
			r[nr][0] = r[nr][1] = (uint32_t)cp, nr++;
		}
		Uset *u = uset_make(bits, r, nr);
		free(r);
		imageuset(b, u);
	} else if (prefix && n == 1)
		quote(b, v[0].s, (size_t)v[0].n, '"');
	else {
		bufputc(b, '[');
		for (int64_t i = 0; i < n; i++) {
			if (i)
				bufputs(b, ", ");
			quote(b, v[i].s, (size_t)v[i].n, '"');
		}
		bufputc(b, ']');
	}
	bufputc(b, ')');
}

/* imageterms writes the terms t[from..], signs inverted if invert: a
 * run of terms of one kind and sign as one call (two, the characters
 * apart), joined by ++ and --. It returns the number of calls. */
static int64_t imageterms(Buf *b, const Terms *t, int64_t from, bool invert) {
	String *chars = xmalloc((size_t)(t->n + 1) * sizeof *chars);
	String *others = xmalloc((size_t)(t->n + 1) * sizeof *others);
	int64_t calls = 0;
	for (int64_t i = from; i < t->n;) {
		bool prefix = t->v[i].prefix, in = t->v[i].in;
		int64_t nc = 0, no = 0, j = i;
		for (; j < t->n && t->v[j].prefix == prefix && t->v[j].in == in; j++)
			nc += ischar(t->v[j].s);
		bool lit = nc > 1; /* one character alone is written as a string, in order */
		nc = 0;
		for (; i < j; i++)
			if (lit && ischar(t->v[i].s))
				chars[nc++] = t->v[i].s;
			else
				others[no++] = t->v[i].s;
		const char *op = in != invert ? " ++ " : " -- ";
		if (nc) {
			if (calls++)
				bufputs(b, op);
			call(b, prefix, chars, nc, true);
		}
		if (no) {
			if (calls++)
				bufputs(b, op);
			call(b, prefix, others, no, false);
		}
	}
	free(chars);
	free(others);
	return calls;
}

void imagekset(Buf *b, const Kset *k) {
	if (k->n == 0) {
		bufputs(b, "kset([])");
		return;
	}
	if (k->n == 1 && k->e[0].n == 0) {
		bufputs(b, "&kset");
		return;
	}
	Nodes l = {0};
	{
		Node r = {.a = 0, .b = k->n, .len = 0, .base = 0, .parent = -1};
		if (k->e[0].n == 0) /* the endpoint "", at P("")'s start */
			r.a = 1, r.base = 1;
		nodeadd(&l, r);
	}
	for (int64_t x = 0; x < l.n; x++) { /* breadth first: parents before children */
		Find f = {k, &l, x};
		walk(k, l.v[x], findrun, findeach, &f);
	}
	for (int64_t x = l.n - 1; x >= 0; x--) { /* children first */
		Node *y = &l.v[x];
		Cost c = {{0, 0}};
		walk(k, *y, costrun, costeach, &c);
		bool pt = y->base & 1; /* the point p itself */
		for (int d = 0; d < 2; d++) {
			int64_t keep = (pt != d) + c.uni[d] + y->sum[d];
			int64_t flip = 1 + (pt == d) + c.uni[!d] + y->sum[!d];
			y->flip[d] = flip < keep;
			y->cost[d] = y->flip[d] ? flip : keep;
		}
		if (y->parent >= 0)
			for (int d = 0; d < 2; d++)
				l.v[y->parent].sum[d] += y->cost[d];
	}
	Terms t = {0};
	for (int64_t x = 0; x < l.n; x++) { /* parents first: a node's default is its parent's status */
		Node *y = &l.v[x];
		bool d = y->parent < 0 ? false : l.v[y->parent].status;
		bool st = y->flip[d] ? !d : d;
		y->status = st;
		String p = {k->e[y->a].s, y->len};
		if (st != d)
			termadd(&t, p, true, st);
		bool pt = y->base & 1;
		if (pt != st)
			termadd(&t, p, false, pt);
		Emit m = {&t, p, st};
		walk(k, *y, emitrun, emiteach, &m);
	}
	free(l.v);
	if (t.n > 0)
		qsort(t.v, (size_t)t.n, sizeof *t.v, termcmp);
	if (t.n > 0 && t.v[0].prefix && t.v[0].s.n == 0) { /* &kset -- ...: ~ of the complement's */
		Buf in = {0};
		int64_t calls = imageterms(&in, &t, 1, true);
		bufputc(b, '~');
		if (calls > 1)
			bufputc(b, '(');
		bufadd(b, in.b, in.n);
		if (calls > 1)
			bufputc(b, ')');
		free(in.b);
	} else
		imageterms(b, &t, 0, false);
	free(t.v);
}

/* ---- The functions ---- */

#define FN(f) static bool f(Builtin *b, Value *a, int n, Value *out)

/* strings gathers the strings of a list or a set (error 103 for a
 * member that is not one, as Icon converts), malloc'd. */
static String *strings(Value x, int64_t *n) {
	Value *v;
	int64_t k;
	if (VKIND(x) == KList) {
		List *l = x.w.p;
		v = list_at(l, 0), k = l->n;
	} else {
		OMap *m = &((Set *)x.w.p)->m;
		v = m->keys, k = m->n;
	}
	String *s = xmalloc((size_t)(k + 1) * sizeof *s);
	*n = 0;
	for (int64_t i = 0; i < k; i++)
		if (VKIND(v[i]) != KNone)
			s[(*n)++] = muststr(v[i]);
	return s;
}

/* kset(x): exactly x's members: a list's or a set's strings, a uset's
 * one-character strings, a cset's one-byte strings; a kset is itself.
 * A string is error 158: the kset of it, or of its characters, would be
 * a guess (Sean, 2026-12-04). */
FN(f_kset) {
	(void)b;
	Value x = ARG(0);
	switch (VKIND(x)) {
	case KKset:
		*out = x;
		return true;
	case KCset:
		*out = ptrval(KKset, ksetofcset(x.w.p, false));
		return true;
	case KUset:
		*out = ptrval(KKset, ksetofuset(x.w.p, false));
		return true;
	case KList:
	case KSet: {
		int64_t k;
		String *s = strings(x, &k);
		*out = ptrval(KKset, ksetofstrings(s, k, false));
		free(s);
		return true;
	}
	}
	runerrv(158, x);
}

/* prefix(x): every string beginning with one of x's members: a string
 * (one prefix), a list's or a set's strings, a uset's characters, a
 * cset's bytes. prefix("") is &kset. */
FN(f_prefix) {
	(void)b;
	Value x = ARG(0);
	switch (VKIND(x)) {
	case KCset:
		*out = ptrval(KKset, ksetofcset(x.w.p, true));
		return true;
	case KUset:
		*out = ptrval(KKset, ksetofuset(x.w.p, true));
		return true;
	case KList:
	case KSet: {
		int64_t k;
		String *s = strings(x, &k);
		*out = ptrval(KKset, ksetofstrings(s, k, true));
		free(s);
		return true;
	}
	}
	String s = muststr(x);
	*out = ptrval(KKset, ksetofstrings(&s, 1, true));
	return true;
}

FN(k_kset) {
	(void)b, (void)a, (void)n;
	*out = ptrval(KKset, KsetUniv);
	return true;
}

static Builtin fns[] = {
	{.name = "kset", .fn = f_kset},
	{.name = "prefix", .fn = f_prefix},
};

static Builtin ops[] = {
	{.name = "&kset", .key = "&kset", .fn = k_kset},
};

void kset_init(void) {
	String e = {"", 0};
	KsetUniv = newkset(&e, 1);
	gcroot((void **)&KsetUniv);
	for (size_t i = 0; i < sizeof fns / sizeof fns[0]; i++)
		reg(&fns[i], BuiltinFunction);
	for (size_t i = 0; i < sizeof ops / sizeof ops[0]; i++)
		reg(&ops[i], BuiltinOp);
}
