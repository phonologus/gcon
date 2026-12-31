/*
 * gcon vet (vet.h). The tree is walked with an explicit stack.
 */
#include "vet.h"
#include "doccomment.h"

#include "lit.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Kid {
	Token *t;
	Node *n;
} Kid;
typedef VEC(Kid) KidStack;

static void push(void *ctx, Token *t, Node *n) {
	Kid k = {t, n};
	VPUSH(*(KidStack *)ctx, k);
}

/* walk calls f for every node of the file, parents before children. */
typedef void NodeFn(void *ctx, Node *n);
static void walk(File *file, NodeFn *f, void *ctx) {
	KidStack stk = {0}, kids = {0};
	syn_file_children(file, push, &kids);
	for (size_t i = kids.n; i-- > 0;)
		if (kids.v[i].n)
			VPUSH(stk, kids.v[i]);
	while (stk.n) {
		Node *n = stk.v[--stk.n].n;
		f(ctx, n);
		kids.n = 0;
		syn_children(n, push, &kids);
		for (size_t i = kids.n; i-- > 0;)
			if (kids.v[i].n)
				VPUSH(stk, kids.v[i]);
	}
	free(stk.v);
	free(kids.v);
}

typedef struct SymUse {
	Symbol *sym;
	VEC(Token *) calls;
	bool assigned;
} SymUse;

typedef struct Vet {
	Program *p;
	SemaInfo *info;
	File *syn;
	VetOptions opts;
	VetFindings *out;
	bool whole; /* a complete program with main */
	bool icon;  /* the file is Icon's (.icn): Gcon's names and advice are not its */
	VEC(SymUse) syms;
	VEC(Token *) strinv; /* "name"(...) */
	Node *proc;           /* the procedure being walked */
	VEC(Token *) fields;  /* field names no record has */
	VEC(Node *) fieldprocs; /* the procedure of each */
	VetResolver *resolve;
	void *ctx;
} Vet;

static size_t tokidx(Vet *v, Token *t) { return (size_t)(t - v->syn->toks.v); }
static const char *ttext(Vet *v, Token *t) { return v->syn->src + t->offset; }

static void report(Vet *v, Token *t, char *msg) {
	VetFinding f = {v->info->file, t->offset, t->offset + t->len, msg, false, false};
	VPUSH(*v->out, f);
}

/* vanishes reports e, () or {} written where icont takes it for an
 * omitted expression (syn_omitted), with what icont makes of it and what
 * the Icon book does (design/book.md, R2: () and {} are expressions,
 * &null). Its span is e's outer brackets. */
static void vanishes(Vet *v, const Node *e, const char *msg) {
	Token *a = e->group.open, *b = e->group.close ? e->group.close : a;
	if (!a)
		return;
	VetFinding f = {v->info->file, a->offset, b->offset + b->len, xstrndup(msg, strlen(msg)), true, false}; /* a warning */
	VPUSH(*v->out, f);
}

/* bookforms reports the four forms in which icont makes () or {}
 * vanish. */
static void bookforms(Vet *v, Node *n) {
	switch (n->kind) {
	case N_LISTLIT:
		if (n->group.list.elems.n == 1 && n->group.list.elems.v[0] && syn_omitted(n->group.list.elems.v[0]))
			vanishes(v, n->group.list.elems.v[0],
				"() or {} as a list's only element: icont makes the list [], the Icon book a list of one &null");
		break;
	case N_CALL:
		if (n->call.fun && syn_omitted(n->call.fun))
			vanishes(v, n->call.fun,
				n->call.args.elems.n ? "() or {} invoked: icont makes {}(e1, ..., en) (e1, ..., en), the Icon book invokes &null: run-time error 106"
						     : "() or {} invoked: icont makes {}() fail, the Icon book invokes &null: run-time error 106");
		if (n->call.args.elems.n == 1 && n->call.args.elems.v[0] && syn_omitted(n->call.args.elems.v[0]))
			vanishes(v, n->call.args.elems.v[0],
				"() or {} as the only argument: icont passes no argument, the Icon book one, &null");
		break;
	case N_IF:
		if (n->if_.alt && syn_omitted(n->if_.alt))
			vanishes(v, n->if_.alt,
				"else () or else {}: icont takes it for no else clause, so the if fails when its condition fails; the Icon book gives &null");
		break;
	default:
		break;
	}
}

/* bookescapes reports, once a literal, an escape that icont reads as its
 * escape table has it and the Icon book does not list (design/book.md,
 * R3): \8 and \9, which icont makes the characters 8 and 9, and the
 * capitals \B \D \E \F \L \N \R \T \V, which it makes the lower case
 * escapes. The book: the backslash is ignored. */
static void bookescapes(Vet *v) {
	static const char caps[] = "BDEFLNRTV";
	static const char *const what[] = {"a backspace", "a delete", "an escape", "a formfeed", "a linefeed",
		"a newline", "a return", "a tab", "a vertical tab"};
	for (size_t i = 0; i < v->syn->toks.n; i++) {
		Token *t = &v->syn->toks.v[i];
		if (t->implicit || (t->kind != T_STRINGLIT && t->kind != T_CSETLIT) || ttext(v, t)[0] == '$')
			continue;
		const char *s = ttext(v, t);
		const char *kind = t->kind == T_STRINGLIT ? "string" : "cset";
		for (size_t j = 1; j + 1 < t->len; j++) {
			if (s[j] != '\\')
				continue;
			char c = s[++j];
			const char *cap = strchr(caps, c);
			Buf m = {0};
			if (c == '8' || c == '9')
				bufprintf(&m, "\\%c in a %s: icont makes it the character \\x0%c, the Icon book the digit %c", c, kind, c, c);
			else if (c && cap)
				bufprintf(&m, "\\%c in a %s: icont makes it %s, as \\%c, the Icon book the letter %c", c, kind,
					what[cap - caps], c + ('a' - 'A'), c);
			else if (c >= '0' && c <= '7') { /* octal: up to three digits */
				for (int k = 1; k < 3 && j + 1 < t->len - 1 && s[j + 1] >= '0' && s[j + 1] <= '7'; k++)
					j++;
				continue;
			} else if (c == '^') { /* a control escape: the next character is its */
				j++;
				continue;
			} else
				continue; /* \x's digits are hex, never 8, 9 or a capital that matters */
			VetFinding f = {v->info->file, t->offset, t->offset + t->len, m.b, true, false}; /* a warning */
			VPUSH(*v->out, f);
			break;
		}
	}
}

/* quoted gives a literal as written, shortened if long. */
static char *quoted(Vet *v, Token *t) {
	Buf b = {0};
	if (t->len <= 24)
		bufadd(&b, ttext(v, t), t->len);
	else {
		bufadd(&b, ttext(v, t), 20);
		bufputs(&b, "...");
		bufputc(&b, ttext(v, t)[t->len - 1]);
	}
	return b.b;
}

static SymUse *symuse(Vet *v, Symbol *s) {
	for (size_t i = 0; i < v->syms.n; i++)
		if (v->syms.v[i].sym == s)
			return &v->syms.v[i];
	SymUse u = {0};
	u.sym = s;
	VPUSH(v->syms, u);
	return &v->syms.v[v->syms.n - 1];
}

static Symbol *identsym(Vet *v, Node *n) {
	if (!n || n->kind != N_IDENT || !n->ident.name)
		return NULL;
	return v->info->uses[tokidx(v, n->ident.name)];
}

static bool isnumcmp(TokKind k) {
	switch (k) {
	case T_NMLT: case T_NMLE: case T_NMEQ: case T_NMGT: case T_NMGE: case T_NMNE:
	case T_AUGNMLT: case T_AUGNMLE: case T_AUGNMEQ: case T_AUGNMGT: case T_AUGNMGE: case T_AUGNMNE:
		return true;
	default:
		return false;
	}
}

/* isassign: := :=: <- <-> and the augmented assignments. */
static bool isassign(TokKind k) {
	if (k == T_SWAP || k == T_REVASSIGN || k == T_REVSWAP)
		return true;
	const char *s = tok_name(k);
	size_t n = strlen(s);
	return tok_operator(k) && n >= 2 && !strcmp(s + n - 2, ":=");
}

/* nonnumeric reports whether a string or cset literal certainly does
 * not convert to a number: it has no digit. */
static bool nonnumeric(Vet *v, Token *t) {
	const char *src = ttext(v, t);
	if (t->kind != T_STRINGLIT && t->kind != T_CSETLIT)
		return false;
	char *s;
	size_t n;
	if (lit_string(src, t->len, &s, &n))
		return false;
	for (size_t i = 0; i < n; i++)
		if (s[i] >= '0' && s[i] <= '9')
			return false;
	return true;
}

/* ---- setmix: a cset and a uset mixed ---- */

enum { SetUnknown, SetCset, SetUset, SetKset };

/* builtinnamed reports whether n names the built-in function name (not
 * hidden by a declaration). */
static bool builtinnamed(Vet *v, Node *n, const char *name) {
	Symbol *s = identsym(v, n);
	return s && s->kind == S_BUILTIN && !strcmp(s->name, name);
}

/* settype gives the kind of set n certainly produces, if it is a cset,
 * a uset or a kset: literals, the cset keywords, &uset and &kset,
 * cset(...), uset(...), kset(...) and prefix(...), and ~, ++, -- and
 * ** of these (a string literal takes the kind of the other operand). */
static int settype(Vet *v, Node *n) {
	if (!n)
		return SetUnknown;
	switch (n->kind) {
	case N_PAREN:
		return n->group.list.elems.n == 1 ? settype(v, n->group.list.elems.v[0]) : SetUnknown;
	case N_LITERAL:
		if (!n->literal.tok)
			return SetUnknown;
		return n->literal.tok->kind == T_CSETLIT ? SetCset : n->literal.tok->kind == T_USETLIT ? SetUset : SetUnknown;
	case N_KEYWORD: {
		Token *t = n->keyword.name;
		if (!t)
			return SetUnknown;
		static const char *const csets[] = {"cset", "ascii", "digits", "letters", "lcase", "ucase"};
		for (size_t i = 0; i < sizeof csets / sizeof csets[0]; i++)
			if (t->len == strlen(csets[i]) && !memcmp(ttext(v, t), csets[i], t->len))
				return SetCset;
		if (t->len == 4 && !memcmp(ttext(v, t), "uset", 4))
			return SetUset;
		if (t->len == 4 && !memcmp(ttext(v, t), "kset", 4))
			return SetKset;
		return SetUnknown;
	}
	case N_UNARY:
		return n->unary.op && n->unary.op->kind == T_TILDE ? settype(v, n->unary.x) : SetUnknown;
	case N_BINARY: {
		TokKind op = n->binary.op ? n->binary.op->kind : T_ILLEGAL;
		if (op != T_UNION && op != T_INTER && op != T_DIFF)
			return SetUnknown;
		int x = settype(v, n->binary.x), y = settype(v, n->binary.y);
		bool xs = n->binary.x && n->binary.x->kind == N_LITERAL && n->binary.x->literal.tok &&
			  n->binary.x->literal.tok->kind == T_STRINGLIT;
		bool ys = n->binary.y && n->binary.y->kind == N_LITERAL && n->binary.y->literal.tok &&
			  n->binary.y->literal.tok->kind == T_STRINGLIT;
		if (x == y || ys)
			return x;
		return xs ? y : SetUnknown;
	}
	case N_CALL:
		if (builtinnamed(v, n->call.fun, "cset"))
			return SetCset;
		if (builtinnamed(v, n->call.fun, "uset"))
			return SetUset;
		if (builtinnamed(v, n->call.fun, "kset") || builtinnamed(v, n->call.fun, "prefix"))
			return SetKset;
		return SetUnknown;
	default:
		return SetUnknown;
	}
}

static bool mixed(int a, int b) { return (a == SetCset && b == SetUset) || (a == SetUset && b == SetCset); }

static bool isstrlit(Node *n) {
	return n && n->kind == N_LITERAL && n->literal.tok && n->literal.tok->kind == T_STRINGLIT;
}

static const char *setname(int k) { return k == SetCset ? "cset" : k == SetUset ? "uset" : "string"; }

/* ksetmix reports a kset meeting a cset, a uset or a string literal
 * where gcon raises run-time error 158 (++, --, ** and their
 * assignments: nothing converts silently to a kset), and === or ~===
 * of them, never identical; and kset of a string literal (158: the
 * kset of the string, or of its characters, would be ambiguous). */
static bool ksetmix(Vet *v, Node *n) {
	Buf m = {0};
	if (n->kind == N_BINARY && n->binary.op) {
		TokKind op = n->binary.op->kind;
		int x = settype(v, n->binary.x), y = settype(v, n->binary.y);
		int other = x == SetKset ? y : y == SetKset ? x : SetKset;
		Node *on = x == SetKset ? n->binary.y : n->binary.x;
		if (other == SetKset || (other == SetUnknown && !isstrlit(on)))
			return false;
		if (op == T_UNION || op == T_INTER || op == T_DIFF || op == T_AUGUNION || op == T_AUGINTER || op == T_AUGDIFF)
			bufprintf(&m, "a kset and a %s mixed: run-time error 158 (kset(x) converts a %s)", setname(other),
			          other == SetUnknown ? "list of strings" : setname(other));
		else if (op == T_EQUIV || op == T_NEQUIV)
			bufprintf(&m, "a kset and a %s are never identical", setname(other));
		else
			return false;
		report(v, n->binary.op, m.b);
		return true;
	}
	if (n->kind == N_CALL && builtinnamed(v, n->call.fun, "kset") && n->call.args.elems.n >= 1 &&
	    isstrlit(n->call.args.elems.v[0])) {
		bufputs(&m, "kset of a string: run-time error 158 (kset([s]) for the string, kset(uset(s)) for its characters)");
		report(v, n->call.fun->ident.name, m.b);
		return true;
	}
	return false;
}

/* setmix reports a cset and a uset that meet where gcon raises run-time
 * error 128 (++, --, **, their assignments, bal's arguments, cset of a
 * uset), and === or ~=== of the two, which compare values that can
 * never be identical. */
static void setmix(Vet *v, Node *n) {
	if (ksetmix(v, n))
		return;
	if (n->kind == N_BINARY && n->binary.op) {
		TokKind op = n->binary.op->kind;
		int x = settype(v, n->binary.x), y = settype(v, n->binary.y);
		if (!mixed(x, y))
			return;
		if (op == T_UNION || op == T_INTER || op == T_DIFF || op == T_AUGUNION || op == T_AUGINTER ||
		    op == T_AUGDIFF)
			report(v, n->binary.op, xstrndup("a cset and a uset mixed: run-time error 128 (uset(c) converts a cset)", strlen("a cset and a uset mixed: run-time error 128 (uset(c) converts a cset)")));
		else if (op == T_EQUIV || op == T_NEQUIV)
			report(v, n->binary.op, xstrndup("a cset and a uset are never identical", strlen("a cset and a uset are never identical")));
		return;
	}
	if (n->kind != N_CALL)
		return;
	NodeVec *args = &n->call.args.elems;
	if (builtinnamed(v, n->call.fun, "cset") && args->n >= 1 && settype(v, args->v[0]) == SetUset) {
		report(v, n->call.fun->ident.name, xstrndup("cset of a uset: run-time error 128", strlen("cset of a uset: run-time error 128")));
		return;
	}
	if (builtinnamed(v, n->call.fun, "bal")) {
		int seen = SetUnknown;
		for (size_t i = 0; i < args->n && i < 3; i++) {
			int t = settype(v, args->v[i]);
			if (mixed(seen, t)) {
				report(v, n->call.fun->ident.name, xstrndup("bal with a cset and a uset: run-time error 128", strlen("bal with a cset and a uset: run-time error 128")));
				return;
			}
			if (t != SetUnknown)
				seen = t;
		}
	}
}

static void visit(void *ctx, Node *n) {
	Vet *v = ctx;
	setmix(v, n);
	bookforms(v, n);
	switch (n->kind) {
	case N_LINK:
		if (!v->opts.link)
			break;
		for (size_t i = 0; i < n->link.files.elems.n; i++) {
			Token *t = n->link.files.elems.v[i];
			if (!t)
				continue;
			VetLinkKind k = v->opts.link(v->opts.linkctx, v->info, t);
			Buf m = {0};
			if (!v->icon && t->kind == T_IDENT && t->len == 4 && (!memcmp(ttext(v, t), "utf8", 4) || !memcmp(ttext(v, t), "gcon", 4)))
				/* v0.9.1's link utf8, and link gcon before .gcn: as the driver says it */
				bufprintf(&m, "link %.4s is gone: Gcon source is a .gcn file", ttext(v, t));
			else if (k == VetLinkSelf)
				bufprintf(&m, "link %s: this is the program's own file, so nothing is linked", quoted(v, t));
			else if (k == VetLinkGcon && v->opts.icon95)
				bufprintf(&m, "link %s: a Gcon library module, not in Icon 9.5", quoted(v, t));
			else
				continue;
			report(v, t, m.b);
		}
		break;
	case N_PROC:
		v->proc = n;
		break;
	case N_BINARY: {
		TokKind op = n->binary.op ? n->binary.op->kind : T_ILLEGAL;
		if (isnumcmp(op)) {
			Node *sides[2] = {n->binary.x, n->binary.y};
			for (int i = 0; i < 2; i++) {
				Node *s = sides[i];
				if (s && s->kind == N_LITERAL && s->literal.tok && nonnumeric(v, s->literal.tok)) {
					Buf m = {0};
					bufprintf(&m, "numeric comparison with %s, which is not a number: run-time error 102",
						quoted(v, s->literal.tok));
					report(v, s->literal.tok, m.b);
				}
			}
		} else if (isassign(op)) {
			Symbol *s = identsym(v, n->binary.x);
			if (s)
				symuse(v, s)->assigned = true;
			if (op == T_SWAP || op == T_REVSWAP) {
				s = identsym(v, n->binary.y);
				if (s)
					symuse(v, s)->assigned = true;
			}
		}
		break;
	}
	case N_CALL: {
		Node *f = n->call.fun;
		if (!f)
			break;
		Symbol *s = identsym(v, f);
		if (s && (s->kind == S_LOCAL || s->kind == S_STATIC || s->kind == S_IMPLICIT))
			VPUSH(symuse(v, s)->calls, f->ident.name);
		if (f->kind == N_LITERAL && f->literal.tok && f->literal.tok->kind == T_STRINGLIT)
			VPUSH(v->strinv, f->literal.tok);
		break;
	}
	case N_FIELD: {
		Token *t = n->field.name;
		if ((!v->whole && !v->opts.allfields) || !t)
			break;
		SymVec *fs = v->info->fielduses[tokidx(v, t)];
		if (fs && fs->n == 0 && v->proc) {
			VPUSH(v->fields, t);
			VPUSH(v->fieldprocs, v->proc);
		}
		break;
	}
	case N_KEYWORD: {
		Token *t = n->keyword.name;
		if (!v->opts.icon95 || !t)
			break;
		const Keyword *k = v->info->keywords[tokidx(v, t)];
		if (k && k->gcon) {
			Buf m = {0};
			bufprintf(&m, "&%s: a Gcon keyword, not in Icon 9.5", k->name);
			report(v, t, m.b);
		}
		break;
	}
	case N_WITH:
		if (v->opts.icon95) {
			Buf m = {0};
			bufputs(&m, "with: a Gcon control structure, not in Icon 9.5");
			report(v, n->with.with, m.b);
		}
		break;
	case N_IDENT: {
		Symbol *s = identsym(v, n);
		if (v->opts.icon95 && s && s->kind == S_BUILTIN && s->builtin && s->builtin->gcon) {
			Buf m = {0};
			bufprintf(&m, "%s: a Gcon built-in function, not in Icon 9.5", s->name);
			report(v, n->ident.name, m.b);
		}
		break;
	}
	default:
		break;
	}
}

/* literals95 reports gcon's literal syntax: uset literals and $"..."
 * strings. */
static void literals95(Vet *v) {
	for (size_t i = 0; i < v->syn->toks.n; i++) {
		Token *t = &v->syn->toks.v[i];
		if (t->implicit)
			continue;
		if (t->kind == T_USETLIT)
			report(v, t, xstrndup("uset literal: not in Icon 9.5", 29));
		else if (t->kind == T_STRINGLIT && ttext(v, t)[0] == '$')
			report(v, t, xstrndup("$\"...\" string: not in Icon 9.5", 30));
	}
}

/* uescapes reports \u or \U in a string or cset literal: as in 9.5, it
 * is the letter, not an escape, so "café" is likely meant as Go's
 * (Gcon writes a code point \[hex], in $"..." or $'...'). */
static void uescapes(Vet *v) {
	for (size_t i = 0; i < v->syn->toks.n; i++) {
		Token *t = &v->syn->toks.v[i];
		if (t->implicit || (t->kind != T_STRINGLIT && t->kind != T_CSETLIT) || ttext(v, t)[0] == '$')
			continue;
		const char *s = ttext(v, t);
		for (size_t j = 1; j + 1 < t->len; j++) {
			if (s[j] == '\\') {
				if (s[j + 1] == 'u' || s[j + 1] == 'U') {
					Buf m = {0};
					bufprintf(&m, "\\%c in a %s is the letter %c, as in Icon 9.5: a code point is written \\[hex], in $\"...\" or $'...'",
						s[j + 1], t->kind == T_STRINGLIT ? "string" : "cset", s[j + 1]);
					report(v, t, m.b);
					break;
				}
				/* \[hex] as Gcon writes a code point, which a plain
				 * literal reads as Icon 9.5 does: "\[e9]" is "[e9]",
				 * silently. A \[ not so followed (a bracket escaped)
				 * is not reported. */
				size_t k = j + 2;
				while (k < t->len && k - (j + 2) < 6 && s[k] && strchr("0123456789abcdefABCDEF", s[k]))
					k++;
				if (s[j + 1] == '[' && k > j + 2 && k < t->len && s[k] == ']') {
					Buf m = {0};
					bufprintf(&m, "\\[%.*s] in a %s is the text [%.*s], as in Icon 9.5: \\[hex] is an escape only in $\"...\" or $'...'",
						(int)(k - j - 2), s + j + 2, t->kind == T_STRINGLIT ? "string" : "cset", (int)(k - j - 2), s + j + 2);
					report(v, t, m.b);
					break;
				}
				j++; /* the escaped character */
			}
		}
	}
}

typedef VEC(const char *) NameVec;

static void addname(void *ctx, const char *key, size_t n, void *val) {
	(void)val;
	VPUSH(*(NameVec *)ctx, xstrndup(key, n));
}

/* kept computes the procedures and records the linker keeps: main, the
 * names declared invocable, and everything they refer to; NULL if
 * "invocable all" keeps them all (unless ignoreall: then the procedures
 * the program names, as if it were absent). */
static StrMap *kept(Vet *v, bool ignoreall) {
	Program *p = v->p;
	NameVec work = {0};
	VPUSH(work, "main");
	StrMap refs = {0}; /* procedure name -> StrMap of global names */
	for (size_t i = 0; i < p->nfiles; i++) {
		SemaFile *sf = p->files[i];
		File *syn = sf->syn;
		for (size_t j = 0; j < syn->decls.n; j++) {
			Node *d = syn->decls.v[j];
			if (d->kind != N_INVOCABLE)
				continue;
			for (size_t k = 0; k < d->invocable.items.elems.n; k++) {
				Node *it = d->invocable.items.elems.v[k];
				Token *t = it ? it->invitem.name : NULL;
				if (!t)
					continue;
				if (t->kind == T_IDENT) {
					if (!ignoreall)
						return NULL; /* invocable all */
					continue;
				}
				char *s;
				size_t n;
				if (t->kind == T_STRINGLIT && !lit_string(syn->src + t->offset, t->len, &s, &n))
					VPUSH(work, xstrndup(s, n));
			}
		}
		SemaInfo *info = sf == v->info->file ? v->info : v->resolve(v->ctx, sf);
		for (size_t j = 0; j < info->locals.n; j++) {
			Node *proc = info->locals.v[j]->proc;
			Token *name = proc->proc.name;
			if (!name)
				continue;
			/* the procedure's tokens: from its name to its end (or, if it
			 * has none, the end of the file) */
			size_t lo = (size_t)(name - syn->toks.v), hi = syn->toks.n;
			if (proc->proc.end)
				hi = (size_t)(proc->proc.end - syn->toks.v) + 1;
			StrMap *r = strmap_get(&refs, syn->src + name->offset, name->len);
			if (!r) {
				r = xcalloc(1, sizeof *r);
				strmap_put(&refs, syn->src + name->offset, name->len, r);
			}
			for (size_t k = lo; k < hi; k++) {
				Symbol *s = info->uses[k];
				if (s && (s->kind == S_PROCEDURE || s->kind == S_RECORD || s->kind == S_GLOBAL))
					strmap_put(r, s->name, strlen(s->name), (void *)1);
			}
		}
	}
	StrMap *keep = xcalloc(1, sizeof *keep);
	while (work.n) {
		const char *name = work.v[--work.n];
		if (strmap_get(keep, name, strlen(name)))
			continue;
		strmap_put(keep, name, strlen(name), (void *)1);
		StrMap *r = strmap_get(&refs, name, strlen(name));
		if (r)
			strmap_each(r, addname, &work);
	}
	return keep;
}

/* named: another declaration of the file whose doc comment begins with
 * its own name (ctx: a StrMap of them). */
static bool named(void *ctx, const char *name, size_t n) {
	return strmap_get(ctx, name, n) != NULL;
}

/* docwarnings reports doc comments that will not read as their authors
 * meant (doccomment.h): warnings, which do not change vet's exit
 * status. */
static void docwarnings(Vet *v) {
	char *filedoc;
	DocDecls ds = doccomment_file(v->syn->src, v->syn->n, &filedoc);
	DocWarnings ws = {0};
	StrMap selfnamed = {0}; /* declarations whose comments begin with their names */
	for (size_t i = 0; i < ds.n; i++) {
		char *w = doccomment_firstword(&ds.v[i]);
		if (w && !strcmp(w, ds.v[i].name))
			strmap_put(&selfnamed, w, strlen(w), (void *)1);
	}
	for (size_t i = 0; i < ds.n; i++)
		doccomment_lint(&ds.v[i], named, &selfnamed, &ws);
	for (size_t i = 0; i < ws.n; i++) {
		/* the line's span: from its first byte to its end */
		size_t off = 0;
		for (int line = 1; line < ws.v[i].line && off < v->syn->n; off++)
			if (v->syn->src[off] == '\n')
				line++;
		size_t end = off;
		while (end < v->syn->n && v->syn->src[end] != '\n')
			end++;
		VetFinding f = {v->info->file, off, end, ws.v[i].msg, true, false};
		VPUSH(*v->out, f);
	}
}

static int cmpfinding(const void *a, const void *b) {
	const VetFinding *x = a, *y = b;
	return x->offset < y->offset ? -1 : x->offset > y->offset;
}

/* libmodule gives the module of Gcon's library (a file in libdir) that
 * declares the public procedure name, or NULL: read once, the
 * procedures declared at the start of a line, less those beginning
 * with _, which are private. */
static const char *libmodule(const char *libdir, const char *name) {
	static StrMap mods; /* name -> module */
	static char *loaded;
	if (!libdir)
		return NULL;
	if (!loaded || strcmp(loaded, libdir)) {
		loaded = xstrndup(libdir, strlen(libdir));
		mods = (StrMap){0};
		DIR *d = opendir(libdir);
		struct dirent *e;
		while (d && (e = readdir(d))) {
			size_t n = strlen(e->d_name);
			if (n < 5 || strcmp(e->d_name + n - 4, ".gcn"))
				continue;
			char *mod = xstrndup(e->d_name, n - 4);
			Buf path = {0};
			bufprintf(&path, "%s/%s", libdir, e->d_name);
			FILE *f = fopen(path.b, "r");
			char line[1024];
			while (f && fgets(line, sizeof line, f)) {
				if (strncmp(line, "procedure ", 10))
					continue;
				const char *s = line + 10;
				size_t k = 0;
				while ((s[k] >= 'a' && s[k] <= 'z') || (s[k] >= 'A' && s[k] <= 'Z') || (s[k] >= '0' && s[k] <= '9') || s[k] == '_')
					k++;
				if (k && s[0] != '_')
					strmap_put(&mods, s, k, mod);
			}
			if (f)
				fclose(f);
			free(path.b);
		}
		if (d)
			closedir(d);
	}
	return strmap_get(&mods, name, strlen(name));
}

/* twofiles reports a global this file declares that another file of
 * the program declares too, as a global, procedure or record, where
 * neither file links the other: Icon and Gcon make them one variable,
 * which two files that do not know of each other may share by
 * accident (the IPL's drawlab.icn and fstars.icn, each with its own
 * size). */
static void twofiles(Vet *v) {
	if (!v->opts.related)
		return;
	SemaFile *f = v->info->file;
	for (size_t i = 0; i < v->syn->decls.n; i++) {
		Node *d = v->syn->decls.v[i];
		if (d->kind != N_GLOBAL)
			continue;
		for (size_t k = 0; k < d->global.names.elems.n; k++) {
			Token *t = d->global.names.elems.v[k];
			if (!t || t->kind != T_IDENT || sema_scope(f, ttext(v, t)))
				continue;
			char *name = xstrndup(ttext(v, t), t->len);
			SymVec *syms = strmap_get(&v->p->globals, name, t->len);
			for (size_t j = 0; syms && j < syms->n; j++) {
				Symbol *s = syms->v[j];
				if (!s->file || s->file == f || !s->decl ||
				    v->opts.related(v->opts.relatedctx, f, t, s->file, s->decl))
					continue;
				const char *other = strrchr(s->file->path, '/');
				other = other ? other + 1 : s->file->path;
				Buf b = {0};
				bufprintf(&b, "global %s is also a %s of %s, and neither file links the other: one variable, shared",
				          name, s->kind == S_PROCEDURE ? "procedure" : s->kind == S_RECORD ? "record" : "global", other);
				report(v, t, b.b);
				break;
			}
			free(name);
		}
	}
}

/* replaces reports a procedure, record or global this file declares
 * with the name of a built-in function, where a file of the program
 * that does not link this one uses the name: the declaration replaces
 * the built-in in every file, so that one, which cannot know of it,
 * gets it in place of the built-in it meant (self/'s move and seq;
 * the IPL's window.icn and keypunch.icn's key). A file that links
 * this one means the replacement, and a name used only here is a
 * deliberate replacement: neither is reported. Reported at the
 * declaration, naming the files, since a library file's findings are
 * not shown. */
static void replaces(Vet *v) {
	SemaFile *f = v->info->file;
	for (size_t i = 0; i < v->syn->decls.n; i++) {
		Node *d = v->syn->decls.v[i];
		Token *one[1];
		Token **names;
		size_t nn;
		const char *what;
		if (d->kind == N_PROC) {
			one[0] = d->proc.name, names = one, nn = 1, what = "procedure";
		} else if (d->kind == N_RECORD) {
			one[0] = d->record.name, names = one, nn = 1, what = "record";
		} else if (d->kind == N_GLOBAL) {
			names = d->global.names.elems.v, nn = d->global.names.elems.n, what = "global";
		} else
			continue;
		for (size_t k = 0; k < nn; k++) {
			Token *t = names[k];
			const BuiltinFunc *bf = t && t->kind == T_IDENT ? builtin_function(ttext(v, t), t->len) : NULL;
			if (!bf || sema_scope(f, ttext(v, t)))
				continue;
			SymVec *syms = strmap_get(&v->p->globals, ttext(v, t), t->len);
			Symbol *sym = NULL;
			for (size_t j = 0; syms && j < syms->n; j++)
				if (syms->v[j]->file == f && syms->v[j]->decl == t)
					sym = syms->v[j];
			if (!sym)
				continue;
			Buf users = {0};
			int nusers = 0;
			for (size_t j = 0; j < v->p->nfiles; j++) {
				SemaFile *sf = v->p->files[j];
				/* a Gcon built-in is none in an Icon file: nothing replaced there */
				if (sf == f || (v->opts.links && v->opts.links(v->opts.relatedctx, sf, f)) ||
				    (bf->gcon && lex_iconfile(sf->path)))
					continue;
				SemaInfo *info = v->resolve(v->ctx, sf);
				size_t ntoks = sf->syn->toks.n;
				bool uses = false;
				for (size_t u = 0; u < ntoks && !uses; u++)
					uses = info->uses[u] == sym;
				if (!uses)
					continue;
				if (nusers++ < 3) {
					const char *base = strrchr(sf->path, '/');
					bufprintf(&users, "%s%s", nusers > 1 ? ", " : "", base ? base + 1 : sf->path);
				} else if (nusers == 4)
					bufputs(&users, ", ...");
			}
			if (!nusers)
				continue;
			Buf m = {0};
			bufprintf(&m, "%s %.*s replaces the built-in function %.*s in every file of the program, and %s %s it",
			          what, (int)t->len, ttext(v, t), (int)t->len, ttext(v, t), users.b, nusers > 1 ? "use" : "uses");
			report(v, t, m.b);
			free(users.b);
		}
	}
}

/* symkey is the bytes of the pointer s, a key of a StrMap of symbols. */
typedef struct SymKey {
	char b[sizeof(Symbol *)];
} SymKey;
static SymKey symkey(Symbol *s) {
	SymKey k;
	memcpy(k.b, &s, sizeof k.b);
	return k;
}

/* callsvariable reports whether the procedure proc of the file calls
 * the built-in variable, which reaches a local by its name as a string,
 * so that a local the procedure never names may still be used. */
static bool callsvariable(Vet *v, Node *proc) {
	size_t lo = (size_t)(proc->proc.name - v->syn->toks.v), hi = v->syn->toks.n;
	if (proc->proc.end)
		hi = (size_t)(proc->proc.end - v->syn->toks.v) + 1;
	for (size_t k = lo; k < hi; k++) {
		Symbol *s = v->info->uses[k];
		if (s && s->kind == S_BUILTIN && !strcmp(s->name, "variable"))
			return true;
	}
	return false;
}

/* unusedlocals warns of each local and static a procedure declares and
 * never names again: left on the declaration as the code changed (Sean,
 * 2026-12-13). A warning, not a mistake: it does not change the exit
 * status. A parameter is not reported (a procedure called through a
 * value, a step's i, may have no use for one), nor a local of a
 * procedure that calls variable. A local only assigned is used. */
static void unusedlocals(Vet *v) {
	StrMap used = {0}; /* symkey -> the symbol, named other than where declared */
	for (size_t k = 0; k < v->syn->toks.n; k++) {
		Symbol *s = v->info->uses[k];
		if (s && (s->kind == S_LOCAL || s->kind == S_STATIC) && s->decl != &v->syn->toks.v[k]) {
			SymKey key = symkey(s);
			strmap_put(&used, key.b, sizeof key.b, s);
		}
	}
	for (size_t i = 0; i < v->info->locals.n; i++) {
		ProcLocals *pl = v->info->locals.v[i];
		int checked = 0; /* 1: the procedure calls variable */
		for (size_t j = 0; j < pl->syms.n; j++) {
			Symbol *s = pl->syms.v[j];
			if ((s->kind != S_LOCAL && s->kind != S_STATIC) || !s->decl || s->file != v->info->file)
				continue;
			SymKey key = symkey(s);
			if (strmap_get(&used, key.b, sizeof key.b))
				continue;
			if (!checked)
				checked = pl->proc->proc.name && callsvariable(v, pl->proc) ? 1 : -1;
			if (checked > 0)
				break;
			Buf b = {0};
			bufprintf(&b, "%s \"%s\" declared and never used", sym_kind_name(s->kind), s->name);
			Token *t = s->decl;
			VetFinding f = {v->info->file, t->offset, t->offset + t->len, b.b, true, true};
			VPUSH(*v->out, f);
		}
	}
	strmap_free(&used);
}

void vet_file(Program *p, SemaInfo *info, VetResolver *resolve, void *ctx, VetOptions opts, VetFindings *out) {
	Vet v = {0};
	v.p = p, v.info = info, v.syn = info->file->syn, v.opts = opts, v.resolve = resolve, v.ctx = ctx;
	Symbol *m = sema_global(p, "main", 4);
	v.whole = p->complete && m && m->kind == S_PROCEDURE;
	v.icon = lex_iconfile(info->file->path);
	VetFindings mine = {0};
	v.out = &mine;
	walk(v.syn, visit, &v);
	for (size_t i = 0; i < v.syms.n; i++) {
		SymUse *u = &v.syms.v[i];
		if (u->assigned || !u->calls.n)
			continue;
		Symbol *g = sema_global(p, u->sym->name, strlen(u->sym->name));
		if (g && g->kind == S_BUILTIN && g->builtin->gcon && v.icon) /* not a name in Icon */
			g = NULL;
		/* an undeclared call of a procedure of a library module the
		 * file does not link */
		/* (Gcon's library: not an Icon file's to need) */
		const char *mod = !v.icon && u->sym->kind == S_IMPLICIT && (!g || g->kind == S_GLOBAL) ? libmodule(opts.libdir, u->sym->name) : NULL;
		if (mod) {
			for (size_t j = 0; j < u->calls.n; j++) {
				Buf b = {0};
				bufprintf(&b, "call of \"%s\", here an undeclared local, never assigned: run-time error 106 "
					"(Gcon's %s needs link %s)", u->sym->name, u->sym->name, mod);
				report(&v, u->calls.v[j], b.b);
			}
			continue;
		}
		if (!g || (g->kind != S_PROCEDURE && g->kind != S_RECORD && g->kind != S_BUILTIN))
			continue;
		const char *what = g->kind == S_PROCEDURE ? "procedure" : g->kind == S_RECORD ? "record constructor"
												 : "built-in function";
		if (u->sym->kind == S_IMPLICIT)
			continue;
		for (size_t j = 0; j < u->calls.n; j++) {
			Buf b = {0};
			bufprintf(&b, "call of %s \"%s\", which shadows the %s and is never assigned: run-time error 106",
				sym_kind_name(u->sym->kind), u->sym->name, what);
			report(&v, u->calls.v[j], b.b);
		}
	}
	/* Field references only in procedures the program reaches (ignoring
	 * "invocable all", which keeps everything for string invocation):
	 * the others almost certainly never run, and a library's records may
	 * be its callers'. With allfields, the others too: a procedure being
	 * written, in an editor, is called by nothing yet. */
	StrMap *reach = v.whole && v.fields.n ? kept(&v, true) : NULL;
	for (size_t i = 0; i < v.fields.n; i++) {
		Token *name = v.fieldprocs.v[i]->proc.name;
		bool reached = reach && name && strmap_get(reach, v.syn->src + name->offset, name->len);
		if (!reached && !opts.allfields)
			continue;
		Token *t = v.fields.v[i];
		Buf m = {0};
		bufprintf(&m, "no record %shas a field \"%.*s\": run-time error 207",
			reached ? "" : "in this directory, or linked, ", (int)t->len, ttext(&v, t));
		report(&v, t, m.b);
	}
	if (v.whole && v.strinv.n) {
		StrMap *keep = kept(&v, false); /* NULL: invocable all */
		for (size_t i = 0; keep && i < v.strinv.n; i++) {
			Token *t = v.strinv.v[i];
			char *s;
			size_t n;
			if (lit_string(ttext(&v, t), t->len, &s, &n))
				continue;
			Symbol *g = sema_global(p, s, n);
			if (!g || (g->kind != S_PROCEDURE && g->kind != S_RECORD) || strmap_get(keep, s, n))
				continue;
			Buf b = {0};
			bufprintf(&b,
				"string invocation of %s \"%.*s\", which the linker discards: run-time error 106 "
				"(declare it invocable)",
				g->kind == S_PROCEDURE ? "procedure" : "record constructor", (int)n, s);
			report(&v, t, b.b);
		}
	}
	twofiles(&v);
	replaces(&v);
	docwarnings(&v);
	unusedlocals(&v);
	if (opts.resolver) /* the resolver's warnings, as the language server shows them */
		for (size_t i = 0; i < info->diags.n; i++) {
			Diagnostic *d = &info->diags.v[i];
			if (d->severity != SEV_WARNING)
				continue;
			VetFinding f = {info->file, d->offset, d->end, (char *)d->msg, true, false};
			VPUSH(mine, f);
		}
	bookescapes(&v); /* where icont and the Icon book differ: both builds, both languages */
	if (!v.icon) /* Gcon's advice: Icon has no \[hex] */
		uescapes(&v);
	if (opts.icon95)
		literals95(&v);
	if (mine.n)
		qsort(mine.v, mine.n, sizeof *mine.v, cmpfinding);
	for (size_t i = 0; i < mine.n; i++)
		VPUSH(*out, mine.v[i]);
}
