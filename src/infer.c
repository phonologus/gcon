/*
 * infer: Jcon's ast_sem over gcon's syntax tree (infer.h). The rules,
 * pass by pass, are those of tran/ast_sem.icn (Jcon, at fb3acde), whose
 * header defines each property; the comments here say only where gcon's
 * tree is laid out differently, or where a rule is not obvious.
 */
#include "infer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const kindnames[IK_NKINDS] = {
	[IK_PROC] = "Proc", [IK_IDENT] = "Ident", [IK_INTLIT] = "Intlit",
	[IK_REALLIT] = "Reallit", [IK_STRINGLIT] = "Stringlit", [IK_CSETLIT] = "Csetlit",
	[IK_KEY] = "Key", [IK_FIELD] = "Field", [IK_SCAN] = "Scan",
	[IK_LIMITATION] = "Limitation", [IK_NOT] = "Not", [IK_ALT] = "Alt",
	[IK_REPALT] = "RepAlt", [IK_CASE] = "Case", [IK_IF] = "If",
	[IK_SECTIONOP] = "Sectionop", [IK_BINOP] = "Binop", [IK_UNOP] = "Unop",
	[IK_TOBY] = "ToBy", [IK_MUTUAL] = "Mutual", [IK_COMPOUND] = "Compound",
	[IK_LISTCONSTRUCTOR] = "ListConstructor", [IK_CALL] = "Call",
	[IK_CREATE] = "Create", [IK_EVERY] = "Every", [IK_WHILE] = "While",
	[IK_UNTIL] = "Until", [IK_REPEAT] = "Repeat", [IK_SUSPEND] = "Suspend",
	[IK_RETURN] = "Return", [IK_FAIL] = "Fail", [IK_NEXT] = "Next",
	[IK_BREAK] = "Break", [IK_WITH] = "With", [IK_NOOP] = "NoOp",
};

const char *infer_kind_name(IKind k) { return kindnames[k]; }

const char *infer_results_name(int r) {
	switch (r) {
	case 0: return "one";
	case IR_FAIL: return "at_most_one";
	case IR_NONE: return "none";
	default: return "any_number";
	}
}

/* ------------------------------------------------------------------ */
/* Laying out the tree */

/* work: a syntax node to lay out as the slot-th part of parent */
typedef struct Work {
	Node *n;
	int parent, slot;
} Work;

typedef struct Build {
	const char *src;
	VEC(INode) v;
	VEC(Work) work;
	VEC(IAlias) alias;
} Build;

static int newi(Build *b, IKind k, const char *op, Token *tok, Node *src, int parent, int slot, int nkids) {
	INode in = {0};
	in.kind = k, in.op = op, in.tok = tok, in.src = src, in.parent = parent;
	in.nkids = nkids;
	if (nkids) {
		in.kids = xmalloc((size_t)nkids * sizeof *in.kids);
		for (int i = 0; i < nkids; i++)
			in.kids[i] = -1;
	}
	in.loop = in.target = in.nextbreak = in.firstbreak = in.lastbreak = -1;
	in.needs = 'v';
	int i = (int)b->v.n;
	VPUSH(b->v, in);
	if (parent >= 0)
		b->v.v[parent].kids[slot] = i;
	return i;
}

/* work items are popped last first: parts are pushed in reverse */
static void push(Build *b, Node *n, int parent, int slot) {
	Work w = {n, parent, slot};
	VPUSH(b->work, w);
}

static char *tokstr(Build *b, Token *t) { return xstrndup(b->src + t->offset, t->len); }

/* The prefix tokens that stand for several unary operators, one per
 * character, applied right to left (icont's unopb; Jcon's expr10). */
static bool multiunary(TokKind k) {
	switch (k) {
	case T_DIFF: case T_UNION: case T_INTER: case T_NMNE: case T_SEQ:
	case T_SNE: case T_EQUIV: case T_NEQUIV:
		return true;
	default:
		return false;
	}
}

/* omitted and nargs: as the compiler's (src/compile.c): where icont
 * takes {} and () for an omitted expression, they vanish (else {},
 * [{}], f({}), {}(...)), as in Jcon's tree */
static bool omitted(const Node *e) {
	while (e && (e->kind == N_PAREN || e->kind == N_BLOCK) && e->group.list.elems.n <= 1)
		e = e->group.list.elems.n ? e->group.list.elems.v[0] : NULL;
	return !e;
}

static int nargs(const NodeList *l) {
	return l->elems.n == 1 && omitted(l->elems.v[0]) ? 0 : (int)l->elems.n;
}

static void layout(Build *b, Node *e, int parent, int slot) {
	int i;
	switch (e->kind) {
	case N_IDENT:
		newi(b, IK_IDENT, NULL, e->ident.name, e, parent, slot, 0);
		return;
	case N_LITERAL: {
		IKind k = IK_STRINGLIT;
		switch (e->literal.tok->kind) {
		case T_INTLIT: k = IK_INTLIT; break;
		case T_REALLIT: k = IK_REALLIT; break;
		case T_CSETLIT: case T_USETLIT: k = IK_CSETLIT; break;
		default: break;
		}
		newi(b, k, NULL, e->literal.tok, e, parent, slot, 0);
		return;
	}
	case N_KEYWORD:
		newi(b, IK_KEY, e->keyword.name ? tokstr(b, e->keyword.name) : "", e->keyword.amp, e, parent, slot, 0);
		return;
	case N_UNARY: {
		TokKind k = e->unary.op->kind;
		if (k == T_BAR || k == T_CONCAT || k == T_LCONCAT) {
			/* |x, and ||x and |||x, one repeated alternation as in icont */
			i = newi(b, IK_REPALT, NULL, e->unary.op, e, parent, slot, 1);
			push(b, e->unary.x, i, 0);
		} else if (k == T_NOT) {
			i = newi(b, IK_NOT, NULL, e->unary.op, e, parent, slot, 1);
			push(b, e->unary.x, i, 0);
		} else if (multiunary(k)) {
			const char *s = tok_name(k);
			for (size_t c = 0; s[c]; c++) {
				parent = newi(b, IK_UNOP, xstrndup(s + c, 1), e->unary.op, e, parent, slot, 1);
				slot = 0;
			}
			push(b, e->unary.x, parent, 0);
		} else {
			i = newi(b, IK_UNOP, tok_name(k), e->unary.op, e, parent, slot, 1);
			push(b, e->unary.x, i, 0);
		}
		return;
	}
	case N_BINARY: {
		TokKind k = e->binary.op->kind;
		if (k == T_BAR) {
			/* a | b | c is one alternation, at the first bar */
			VEC(Node *) leaves = {0}, stk = {0};
			Token *first = e->binary.op;
			VPUSH(stk, e);
			while (stk.n) {
				Node *x = stk.v[--stk.n];
				if (x && x->kind == N_BINARY && x->binary.op->kind == T_BAR) {
					if (x != e) {
						IAlias a = {x, (int)b->v.n};
						VPUSH(b->alias, a);
					}
					if (x->binary.op->offset < first->offset)
						first = x->binary.op;
					VPUSH(stk, x->binary.y);
					VPUSH(stk, x->binary.x);
				} else
					VPUSH(leaves, x);
			}
			i = newi(b, IK_ALT, NULL, first, e, parent, slot, (int)leaves.n);
			for (size_t j = leaves.n; j-- > 0;)
				push(b, leaves.v[j], i, (int)j);
			free(leaves.v), free(stk.v);
			return;
		}
		IKind ik = IK_BINOP;
		if (k == T_QMARK || k == T_AUGQMARK)
			ik = IK_SCAN;
		else if (k == T_BACKSLASH)
			ik = IK_LIMITATION;
		i = newi(b, ik, tok_name(k), e->binary.op, e, parent, slot, 2);
		/* Jcon's a_Limitation is (expr, limit): the same order */
		push(b, e->binary.y, i, 1);
		push(b, e->binary.x, i, 0);
		return;
	}
	case N_TOBY:
		i = newi(b, IK_TOBY, NULL, e->toby.to, e, parent, slot, 3);
		push(b, e->toby.z, i, 2);
		push(b, e->toby.y, i, 1);
		push(b, e->toby.x, i, 0);
		return;
	case N_PAREN:
	case N_BLOCK:
	case N_LISTLIT: {
		IKind ik = e->kind == N_PAREN ? IK_MUTUAL : e->kind == N_BLOCK ? IK_COMPOUND : IK_LISTCONSTRUCTOR;
		int n = ik == IK_LISTCONSTRUCTOR ? nargs(&e->group.list) : (int)e->group.list.elems.n;
		/* {} is a compound of one omitted expression, as Jcon's */
		if (ik == IK_COMPOUND && n == 0) {
			newi(b, ik, NULL, e->group.open, e, parent, slot, 1);
			return;
		}
		i = newi(b, ik, NULL, e->group.open, e, parent, slot, n);
		for (int j = n; j-- > 0;)
			push(b, e->group.list.elems.v[j], i, j);
		return;
	}
	case N_INDEX: {
		/* x[i, j] is x[i][j]: the outermost first, all at the [ */
		int n = (int)e->index.list.elems.n;
		if (n == 0)
			n = 1; /* x[] is x[&null] */
		int *chain = xmalloc((size_t)n * sizeof *chain);
		for (int j = n; j-- > 0;) {
			chain[j] = newi(b, IK_BINOP, "[]", e->index.lbrack, e, parent, slot, 2);
			parent = chain[j], slot = 0;
		}
		for (int j = n; j-- > 0;)
			push(b, j < (int)e->index.list.elems.n ? e->index.list.elems.v[j] : NULL, chain[j], 1);
		push(b, e->index.x, chain[0], 0);
		free(chain);
		return;
	}
	case N_SECTION: {
		const char *op = e->section.op->kind == T_PCOLON ? "[+:]" : e->section.op->kind == T_MCOLON ? "[-:]" : "[:]";
		i = newi(b, IK_SECTIONOP, op, e->section.op, e, parent, slot, 3);
		push(b, e->section.hi, i, 2);
		push(b, e->section.lo, i, 1);
		push(b, e->section.x, i, 0);
		return;
	}
	case N_CALL:
	case N_PDCO: {
		int n = e->kind == N_CALL ? nargs(&e->call.args) : (int)e->call.args.elems.n;
		if (e->kind == N_CALL && omitted(e->call.fun)) {
			/* {}(e1, ..., en) is (e1, ..., en); {}() is &fail */
			if (n == 0) {
				newi(b, IK_KEY, "fail", e->call.open, e, parent, slot, 0);
				return;
			}
			i = newi(b, IK_MUTUAL, NULL, e->call.open, e, parent, slot, n);
			for (int j = n; j-- > 0;)
				push(b, e->call.args.elems.v[j], i, j);
			return;
		}
		i = newi(b, IK_CALL, NULL, e->call.open, e, parent, slot, 1 + n);
		b->v.v[i].pdco = e->kind == N_PDCO;
		for (int j = n; j-- > 0;)
			push(b, e->call.args.elems.v[j], i, 1 + j);
		push(b, e->call.fun, i, 0);
		return;
	}
	case N_FIELD:
		i = newi(b, IK_FIELD, NULL, e->field.dot, e, parent, slot, 1);
		push(b, e->field.x, i, 0);
		return;
	case N_CREATE:
		i = newi(b, IK_CREATE, NULL, e->create.create, e, parent, slot, 1);
		push(b, e->create.x, i, 0);
		return;
	case N_IF:
		i = newi(b, IK_IF, NULL, e->if_.if_, e, parent, slot, 3);
		if (!omitted(e->if_.alt)) /* else {} is no else */
			push(b, e->if_.alt, i, 2);
		push(b, e->if_.body, i, 1);
		push(b, e->if_.cond, i, 0);
		return;
	case N_LOOP:
		switch (e->loop.keyword->kind) {
		case T_REPEAT:
			i = newi(b, IK_REPEAT, NULL, e->loop.keyword, e, parent, slot, 1);
			push(b, e->loop.body, i, 0);
			return;
		default: {
			IKind ik = e->loop.keyword->kind == T_EVERY ? IK_EVERY
				: e->loop.keyword->kind == T_WHILE ? IK_WHILE : IK_UNTIL;
			i = newi(b, ik, NULL, e->loop.keyword, e, parent, slot, 2);
			push(b, e->loop.body, i, 1);
			push(b, e->loop.cond, i, 0);
			return;
		}
		}
	case N_WITH:
		i = newi(b, IK_WITH, NULL, e->with.with, e, parent, slot, 2);
		push(b, e->with.body, i, 1);
		push(b, e->with.step, i, 0);
		return;
	case N_RETURN:
		switch (e->ret.keyword->kind) {
		case T_FAIL:
			newi(b, IK_FAIL, NULL, e->ret.keyword, e, parent, slot, 0);
			return;
		case T_SUSPEND:
			i = newi(b, IK_SUSPEND, NULL, e->ret.keyword, e, parent, slot, 2);
			push(b, e->ret.body, i, 1);
			push(b, e->ret.x, i, 0);
			return;
		default:
			i = newi(b, IK_RETURN, NULL, e->ret.keyword, e, parent, slot, 1);
			push(b, e->ret.x, i, 0);
			return;
		}
	case N_BREAK:
		i = newi(b, IK_BREAK, NULL, e->break_.break_, e, parent, slot, 1);
		push(b, e->break_.x, i, 0);
		return;
	case N_NEXT:
		newi(b, IK_NEXT, NULL, e->next.next, e, parent, slot, 0);
		return;
	case N_CASE: {
		/* (expr, label1, body1, ..., default): Jcon's clauses carry no
		 * properties of their own */
		int n = (int)e->case_.clauses.elems.n;
		Node *dflt = NULL;
		int nl = 0;
		for (int j = 0; j < n; j++) {
			Node *c = e->case_.clauses.elems.v[j];
			if (c && c->clause.default_)
				dflt = c->clause.body;
			else if (c)
				nl++;
		}
		i = newi(b, IK_CASE, NULL, e->case_.case_, e, parent, slot, 2 + 2 * nl);
		push(b, dflt, i, 1 + 2 * nl);
		for (int j = n, k = nl; j-- > 0;) {
			Node *c = e->case_.clauses.elems.v[j];
			if (!c || c->clause.default_)
				continue;
			k--;
			push(b, c->clause.body, i, 2 + 2 * k);
			push(b, c->clause.label, i, 1 + 2 * k);
		}
		push(b, e->case_.x, i, 0);
		return;
	}
	default: /* N_BADEXPR, and anything else not an expression */
		newi(b, IK_NOOP, NULL, NULL, e, parent, slot, 0);
		return;
	}
}

/* ------------------------------------------------------------------ */
/* The passes */

#define K(i, j) (v[i].kids[j])

static int res(const INode *v, int k) { return k < 0 ? 0 : v[k].results; }
static bool none(const INode *v, int k) { return k >= 0 && v[k].results == IR_NONE; }
static bool nc(const INode *v, int k) { return k >= 0 && v[k].nc; }
static bool var(const INode *v, int k) { return k >= 0 && v[k].yields; }

static void ctx(INode *v, int k, bool variable, bool bounded, char needs, int loop) {
	if (k < 0)
		return;
	v[k].variable = variable, v[k].bounded = bounded, v[k].needs = needs, v[k].loop = loop;
}

/* sem_rval: whether operand arg of op (of arity operands) may be a
 * variable, when the operation's own may be (parent) */
static bool opvar(const char *op, int arity, int arg, bool parent) {
	if (strstr(op, ":=") && arg == 1)
		return true;
	if (!strcmp(op, "<-") && arg == 1)
		return true;
	if (!strcmp(op, ":=:") || !strcmp(op, "<->"))
		return true;
	if (!strcmp(op, "[]") && arg == 1)
		return parent;
	if (arity == 1 && (!strcmp(op, "!") || !strcmp(op, "?") || !strcmp(op, "/") || !strcmp(op, "\\")))
		return parent;
	return false;
}

/* sem_expr: used_as, boundedness and needs, top down; the breaks of
 * each loop */
static void decorate(INode *v, int n) {
	for (int i = 0; i < n; i++) {
		INode *p = &v[i];
		bool rv = p->variable, bd = p->bounded;
		char nd = p->needs;
		int lp = p->loop;
		switch (p->kind) {
		case IK_PROC:
			ctx(v, K(i, 0), false, true, 'n', -1);
			for (int j = 1; j < p->nkids; j++)
				ctx(v, K(i, j), false, true, 'n', -1);
			break;
		case IK_FIELD:
			ctx(v, K(i, 0), rv, false, 'v', lp);
			break;
		case IK_SCAN: {
			bool q = !strcmp(p->op, "?");
			ctx(v, K(i, 0), !q, false, 'v', lp);
			ctx(v, K(i, 1), rv, q ? bd : false, q ? nd : 'v', lp);
			break;
		}
		case IK_LIMITATION:
			ctx(v, K(i, 1), false, false, 'v', lp);
			ctx(v, K(i, 0), rv, bd, nd, lp);
			break;
		case IK_NOT:
			ctx(v, K(i, 0), false, true, 's', lp);
			break;
		case IK_ALT:
		case IK_REPALT:
			for (int j = 0; j < p->nkids; j++)
				ctx(v, K(i, j), rv, bd, nd, lp);
			break;
		case IK_CASE:
			ctx(v, K(i, 0), false, true, 'v', lp);
			for (int j = 1; j + 1 < p->nkids; j += 2) {
				ctx(v, K(i, j), false, false, 'v', lp);
				ctx(v, K(i, j + 1), rv, bd, nd, lp);
			}
			ctx(v, K(i, p->nkids - 1), rv, bd, nd, lp);
			break;
		case IK_IF:
			ctx(v, K(i, 0), false, true, 's', lp);
			ctx(v, K(i, 1), rv, bd, nd, lp);
			ctx(v, K(i, 2), rv, bd, nd, lp);
			break;
		case IK_SECTIONOP:
			ctx(v, K(i, 0), rv, false, 'v', lp);
			ctx(v, K(i, 1), false, false, 'v', lp);
			ctx(v, K(i, 2), false, false, 'v', lp);
			break;
		case IK_BINOP:
			if (!strcmp(p->op, "&")) {
				ctx(v, K(i, 0), false, false, 's', lp);
				ctx(v, K(i, 1), rv, bd, nd, lp);
			} else {
				ctx(v, K(i, 0), opvar(p->op, 2, 1, rv), false, 'v', lp);
				ctx(v, K(i, 1), opvar(p->op, 2, 2, rv), false, 'v', lp);
			}
			break;
		case IK_UNOP:
			ctx(v, K(i, 0), strcmp(p->op, "@") ? opvar(p->op, 1, 1, rv) : false, false, 'v', lp);
			break;
		case IK_TOBY:
		case IK_LISTCONSTRUCTOR:
			for (int j = 0; j < p->nkids; j++)
				ctx(v, K(i, j), false, false, 'v', lp);
			break;
		case IK_MUTUAL:
		case IK_COMPOUND: {
			bool c = p->kind == IK_COMPOUND;
			for (int j = 0; j + 1 < p->nkids; j++)
				ctx(v, K(i, j), false, c, c ? 'n' : 's', lp);
			if (p->nkids)
				ctx(v, K(i, p->nkids - 1), rv, bd, nd, lp);
			break;
		}
		case IK_CALL:
			ctx(v, K(i, 0), false, false, 'v', lp);
			for (int j = 1; j < p->nkids; j++) {
				int k = K(i, j);
				if (p->pdco) /* as create: no loop outside counts */
					ctx(v, k, true, false, 'v', -1);
				else
					ctx(v, k, !(k >= 0 && v[k].kind == IK_IDENT), false, 'v', lp);
			}
			break;
		case IK_CREATE:
			ctx(v, K(i, 0), true, false, 'v', -1);
			break;
		case IK_EVERY:
			ctx(v, K(i, 0), false, false, 's', i);
			ctx(v, K(i, 1), false, true, 'n', i);
			break;
		case IK_WHILE:
		case IK_UNTIL:
			ctx(v, K(i, 0), false, true, 's', i);
			ctx(v, K(i, 1), false, true, 'n', i);
			break;
		case IK_REPEAT:
			ctx(v, K(i, 0), false, true, 'n', i);
			break;
		case IK_SUSPEND:
			/* a suspended result may be a variable, as a returned one may */
			ctx(v, K(i, 0), true, false, 'v', i);
			ctx(v, K(i, 1), true, true, 'n', i);
			break;
		case IK_RETURN:
			ctx(v, K(i, 0), true, true, 'v', lp);
			break;
		case IK_WITH: /* Gcon's: the step once, the body as the whole */
			ctx(v, K(i, 0), false, true, 'v', lp);
			ctx(v, K(i, 1), rv, bd, nd, lp);
			break;
		case IK_NEXT:
			p->target = lp;
			break;
		case IK_BREAK:
			p->target = lp;
			if (lp >= 0) {
				INode *l = &v[lp];
				if (l->lastbreak >= 0)
					v[l->lastbreak].nextbreak = i;
				else
					l->firstbreak = i;
				l->lastbreak = i;
				/* the operand is evaluated in place of the loop */
				ctx(v, K(i, 0), l->variable, l->bounded, l->needs, l->loop);
			} else
				ctx(v, K(i, 0), false, false, 'v', -1);
			break;
		default:
			break;
		}
	}
}

/* sem_escapes: a break or next leaves everything from itself out to its
 * loop; fail, return and suspend everything out to the procedure, or to
 * a create or an argument of p{...}, which nothing leaves */
static void escapes(INode *v, int n) {
	for (int i = 0; i < n; i++) {
		INode *p = &v[i];
		if (p->kind == IK_BREAK || p->kind == IK_NEXT) {
			if (p->target < 0)
				continue;
			int bit = p->kind == IK_BREAK ? IE_BREAK : IE_NEXT;
			for (int j = i; j >= 0 && j != p->target; j = v[j].parent)
				v[j].escapes |= bit;
		} else if (p->kind == IK_FAIL || p->kind == IK_RETURN || p->kind == IK_SUSPEND) {
			int bit = p->kind == IK_FAIL ? IE_FAIL : p->kind == IK_RETURN ? IE_RETURN : IE_SUSPEND;
			for (int j = i; j >= 0; j = v[j].parent) {
				if (v[j].kind == IK_CREATE)
					break;
				v[j].escapes |= bit;
				int up = v[j].parent;
				if (up >= 0 && v[up].pdco && K(up, 0) != j)
					break;
			}
		}
	}
}

static int either(int a, int b) {
	if (a == IR_NONE)
		return b == IR_NONE ? IR_NONE : b | IR_FAIL;
	return b == IR_NONE ? a | IR_FAIL : a | b;
}

static int keyresults(const char *k) {
	static const char *const one[] = {"ascii", "clock", "cset", "current", "date", "dateline", "digits",
		"dump", "e", "error", "errout", "file", "host", "input", "lcase", "letters", "level", "line",
		"main", "null", "output", "phi", "pi", "pos", "progname", "random", "source", "subject", "time",
		"trace", "ucase", "version"};
	for (size_t i = 0; i < sizeof one / sizeof *one; i++)
		if (!strcmp(k, one[i]))
			return 0;
	if (!strcmp(k, "errornumber") || !strcmp(k, "errortext") || !strcmp(k, "errorvalue"))
		return IR_FAIL;
	if (!strcmp(k, "fail"))
		return IR_NONE;
	return IR_FAIL | IR_RESUME;
}

static bool inlist(const char *s, const char *const *l, size_t n) {
	for (size_t i = 0; i < n; i++)
		if (!strcmp(s, l[i]))
			return true;
	return false;
}

/* what a binary operator adds to its operands */
static int binresults(const char *op) {
	static const char *const zero[] = {"+", "-", "*", "/", "%", "^", "||", "|||", "++", "--", "**", "&",
		":=", ":=:"};
	static const char *const fail[] = {"<", "<=", "=", ">=", ">", "~=", "<<", "<<=", "==", ">>=", ">>",
		"~==", "===", "~===", "[]", "@"};
	char c[8];
	snprintf(c, sizeof c, "%s", op);
	size_t l = strlen(c);
	bool known = inlist(c, zero, sizeof zero / sizeof *zero) || inlist(c, fail, sizeof fail / sizeof *fail);
	if (!known && l > 2 && !strcmp(c + l - 2, ":="))
		c[l - 2] = 0; /* an augmented assignment is as its operator */
	if (inlist(c, zero, sizeof zero / sizeof *zero))
		return 0;
	if (inlist(c, fail, sizeof fail / sizeof *fail))
		return IR_FAIL;
	return IR_FAIL | IR_RESUME;
}

static int unresults(const char *op) {
	if (strchr("+-~*.^", op[0]) && !op[1])
		return 0;
	if (strchr("/\\?@", op[0]) && !op[1])
		return IR_FAIL;
	return IR_FAIL | IR_RESUME;
}

/* a left (or right) operand of an assignment known not to be a keyword */
static bool notkey(const INode *v, int k) {
	if (k < 0)
		return false;
	IKind t = v[k].kind;
	return t == IK_IDENT || t == IK_FIELD || t == IK_SECTIONOP || (t == IK_BINOP && !strcmp(v[k].op, "[]"));
}

/* sem_results, bottom up */
static void results(INode *v, int n) {
	for (int i = n; i-- > 1;) {
		INode *p = &v[i];
		int r = 0;
		switch (p->kind) {
		case IK_IDENT: case IK_INTLIT: case IK_REALLIT: case IK_STRINGLIT: case IK_CSETLIT: case IK_NOOP:
			r = 0;
			break;
		case IK_KEY:
			r = keyresults(p->op);
			break;
		case IK_FIELD:
			r = res(v, K(i, 0));
			break;
		case IK_SCAN:
			r = res(v, K(i, 0)) | res(v, K(i, 1));
			break;
		case IK_LIMITATION:
			r = IR_FAIL | res(v, K(i, 1)) | res(v, K(i, 0));
			break;
		case IK_NOT:
			r = IR_FAIL;
			break;
		case IK_ALT: {
			/* it fails only if every alternative can, and has no
			 * result only if none has */
			r = 5;
			for (int j = 0; j < p->nkids; j++) {
				int c = res(v, K(i, j));
				r &= c == IR_NONE ? 5 : c;
			}
			if (r != 5)
				r = (r & IR_FAIL) | IR_RESUME;
			break;
		}
		case IK_REPALT:
			r = res(v, K(i, 0)) | 3;
			break;
		case IK_CASE: {
			int d = K(i, p->nkids - 1);
			r = d < 0 ? IR_FAIL : res(v, d);
			for (int j = 1; j + 1 < p->nkids; j += 2)
				r = either(r, res(v, K(i, j + 1)));
			break;
		}
		case IK_IF:
			r = either(res(v, K(i, 1)), K(i, 2) < 0 ? IR_FAIL : res(v, K(i, 2)));
			break;
		case IK_SECTIONOP:
			r = IR_FAIL | res(v, K(i, 0)) | res(v, K(i, 1)) | res(v, K(i, 2));
			break;
		case IK_BINOP: {
			r = res(v, K(i, 0)) | res(v, K(i, 1)) | binresults(p->op);
			size_t l = strlen(p->op);
			bool swap = !strcmp(p->op, ":=:");
			/* an assignment to a keyword can fail (&pos := 0) */
			if ((swap || (l >= 2 && !strcmp(p->op + l - 2, ":="))) && !notkey(v, K(i, 0)))
				r |= IR_FAIL;
			if (swap && !notkey(v, K(i, 1)))
				r |= IR_FAIL;
			break;
		}
		case IK_UNOP:
			r = res(v, K(i, 0)) | unresults(p->op);
			break;
		case IK_TOBY:
			r = 3;
			break;
		case IK_MUTUAL:
		case IK_LISTCONSTRUCTOR:
			for (int j = 0; j < p->nkids; j++)
				r |= res(v, K(i, j));
			break;
		case IK_COMPOUND:
			r = p->nkids ? res(v, K(i, p->nkids - 1)) : 0;
			break;
		case IK_CALL: /* nothing is known of what is called */
			r = 3;
			for (int j = 0; j < p->nkids; j++)
				r |= res(v, K(i, j));
			break;
		case IK_CREATE:
			r = 0;
			break;
		case IK_EVERY: case IK_WHILE: case IK_UNTIL: case IK_SUSPEND: case IK_REPEAT: {
			/* no result unless a break exits it, and then its
			 * break's operand's; a loop other than repeat can fail */
			bool any = false;
			for (int b = p->firstbreak; b >= 0; b = v[b].nextbreak) {
				int c = res(v, K(b, 0));
				r = any ? either(r, c) : c;
				any = true;
			}
			if (!any)
				r = IR_NONE;
			if (r != IR_NONE && p->kind != IK_REPEAT)
				r |= IR_FAIL;
			break;
		}
		case IK_WITH:
			r = res(v, K(i, 0)) | res(v, K(i, 1));
			break;
		case IK_RETURN: case IK_BREAK: case IK_FAIL: case IK_NEXT:
			r = IR_NONE;
			break;
		default:
			break;
		}
		/* an operation has no result if an operand has none */
		if (r & IR_NONE)
			r = IR_NONE;
		p->results = r;
	}
}

static bool unopvalue(const char *op) { return !op[1] && strchr("+-~*.^=", op[0]); }

/* sem_yields, bottom up */
static void yields(INode *v, int n) {
	static const char *const valuekeys[] = {"allocated", "ascii", "clock", "collections", "cset", "current",
		"date", "dateline", "digits", "e", "errornumber", "errortext", "errorvalue", "errout", "fail",
		"features", "file", "host", "input", "lcase", "letters", "level", "line", "main", "null", "output",
		"phi", "pi", "regions", "source", "storage", "time", "ucase", "version"};
	static const char *const valueops[] = {"+", "-", "*", "/", "%", "^", "||", "|||", "++", "--", "**", "<",
		"<=", "=", ">=", ">", "~=", "<<", "<<=", "==", ">>=", ">>", "~==", "===", "~==="};
	for (int i = n; i-- > 1;) {
		INode *p = &v[i];
		bool y = false;
		switch (p->kind) {
		case IK_IDENT: case IK_FIELD: case IK_CALL:
			y = true;
			break;
		case IK_KEY:
			y = !inlist(p->op, valuekeys, sizeof valuekeys / sizeof *valuekeys);
			break;
		case IK_SECTIONOP:
			y = var(v, K(i, 0));
			break;
		case IK_UNOP:
			if (!strcmp(p->op, "/") || !strcmp(p->op, "\\"))
				y = var(v, K(i, 0));
			else
				y = !unopvalue(p->op); /* !x, ?x, @x */
			break;
		case IK_BINOP:
			if (!strcmp(p->op, "&"))
				y = var(v, K(i, 1));
			else
				y = !inlist(p->op, valueops, sizeof valueops / sizeof *valueops);
			break;
		case IK_SCAN:
			y = !strcmp(p->op, "?") ? var(v, K(i, 1)) : true;
			break;
		case IK_LIMITATION: case IK_REPALT:
			y = var(v, K(i, 0));
			break;
		case IK_ALT:
			for (int j = 0; j < p->nkids; j++)
				y = y || var(v, K(i, j));
			break;
		case IK_IF:
			y = var(v, K(i, 1)) || var(v, K(i, 2));
			break;
		case IK_CASE:
			for (int j = 2; j < p->nkids; j += 2)
				y = y || var(v, K(i, j));
			y = y || var(v, K(i, p->nkids - 1));
			break;
		case IK_COMPOUND: case IK_MUTUAL:
			y = p->nkids && var(v, K(i, p->nkids - 1));
			break;
		case IK_EVERY: case IK_WHILE: case IK_UNTIL: case IK_REPEAT: case IK_SUSPEND:
			for (int b = p->firstbreak; b >= 0; b = v[b].nextbreak)
				y = y || var(v, K(b, 0));
			break;
		case IK_WITH:
			y = var(v, K(i, 1));
			break;
		default:
			break;
		}
		if (p->results == IR_NONE) /* with no result there is no variable */
			y = false;
		p->yields = y;
	}
}

/* sem_reach in two passes: whether each expression never completes,
 * bottom up (it does not depend on whether it is reached), then
 * whether it is reached, top down */
static void nevercompletes(INode *v, int n) {
	for (int i = n; i-- > 1;) {
		INode *p = &v[i];
		bool c = false;
		switch (p->kind) {
		case IK_FIELD: case IK_NOT: case IK_REPALT: case IK_UNOP:
		case IK_BINOP: case IK_MUTUAL: case IK_LISTCONSTRUCTOR: case IK_TOBY:
		case IK_SECTIONOP: case IK_SCAN: case IK_CALL: case IK_ALT: case IK_CASE:
			/* the first operand; a call p{...}'s function */
			c = p->nkids && nc(v, K(i, 0));
			break;
		case IK_LIMITATION: /* the limit first */
			c = nc(v, K(i, 1));
			break;
		case IK_RETURN: case IK_BREAK: case IK_FAIL: case IK_NEXT:
			c = true;
			break;
		case IK_COMPOUND:
			for (int j = 0; j < p->nkids; j++)
				c = c || nc(v, K(i, j));
			break;
		case IK_IF:
			c = nc(v, K(i, 0)) || (nc(v, K(i, 1)) && nc(v, K(i, 2)));
			break;
		case IK_WHILE: case IK_UNTIL: case IK_EVERY: case IK_SUSPEND:
			c = nc(v, K(i, 0)) && p->firstbreak < 0;
			break;
		case IK_REPEAT:
			c = p->firstbreak < 0;
			break;
		case IK_WITH:
			c = nc(v, K(i, 0)) || nc(v, K(i, 1));
			break;
		default:
			break;
		}
		p->nc = c;
	}
}

static void setdead(INode *v, int k, bool dead) {
	if (k >= 0)
		v[k].reachable = !dead;
}

/* statements, from part j on: each reached unless one before never completes */
static void stmts(INode *v, int i, int j, bool dead) {
	for (; j < v[i].nkids; j++) {
		setdead(v, K(i, j), dead);
		dead = dead || nc(v, K(i, j));
	}
}

/* operands, in order: each reached only if the one before had a result */
static void operands(INode *v, int i, bool dead) {
	for (int j = 0; j < v[i].nkids; j++) {
		setdead(v, K(i, j), dead);
		dead = dead || nc(v, K(i, j)) || none(v, K(i, j));
	}
}

static void reach(INode *v, int n) {
	for (int i = 0; i < n; i++) {
		INode *p = &v[i];
		bool dead = i == 0 ? false : !p->reachable;
		switch (p->kind) {
		case IK_PROC:
			setdead(v, K(i, 0), false);
			stmts(v, i, 1, false);
			break;
		case IK_COMPOUND:
			stmts(v, i, 0, dead);
			break;
		case IK_FIELD: case IK_NOT: case IK_REPALT: case IK_UNOP:
		case IK_CREATE: case IK_RETURN: case IK_BREAK:
			setdead(v, K(i, 0), dead);
			break;
		case IK_CALL:
			if (p->pdco) {
				setdead(v, K(i, 0), dead);
				bool d = dead || nc(v, K(i, 0)) || none(v, K(i, 0));
				for (int j = 1; j < p->nkids; j++)
					setdead(v, K(i, j), d);
				break;
			}
			operands(v, i, dead);
			break;
		case IK_BINOP: case IK_MUTUAL: case IK_LISTCONSTRUCTOR: case IK_TOBY:
		case IK_SECTIONOP: case IK_SCAN:
			operands(v, i, dead);
			break;
		case IK_LIMITATION: /* the limit first */
			setdead(v, K(i, 1), dead);
			setdead(v, K(i, 0), dead || nc(v, K(i, 1)) || none(v, K(i, 1)));
			break;
		case IK_ALT: {
			bool d = dead;
			for (int j = 0; j < p->nkids; j++) {
				setdead(v, K(i, j), d);
				d = d || nc(v, K(i, j));
			}
			break;
		}
		case IK_IF: {
			setdead(v, K(i, 0), dead);
			bool d = dead || nc(v, K(i, 0));
			setdead(v, K(i, 1), none(v, K(i, 0)) || d);
			setdead(v, K(i, 2), d);
			break;
		}
		case IK_CASE: {
			setdead(v, K(i, 0), dead);
			bool d = dead || nc(v, K(i, 0)) || none(v, K(i, 0));
			for (int j = 1; j < p->nkids; j++)
				setdead(v, K(i, j), d);
			break;
		}
		case IK_WHILE: case IK_UNTIL: case IK_EVERY: case IK_SUSPEND: {
			setdead(v, K(i, 0), dead);
			bool d = dead || nc(v, K(i, 0)) || (p->kind != IK_UNTIL && none(v, K(i, 0)));
			setdead(v, K(i, 1), d);
			break;
		}
		case IK_REPEAT:
			setdead(v, K(i, 0), dead);
			break;
		case IK_WITH:
			setdead(v, K(i, 0), dead);
			setdead(v, K(i, 1), dead || nc(v, K(i, 0)) || none(v, K(i, 0)));
			break;
		default:
			break;
		}
	}
}

IProc *infer_proc(Node *proc, const char *src) {
	Build b = {0};
	b.src = src;
	int nbody = (int)proc->proc.body.elems.n;
	int root = newi(&b, IK_PROC, NULL, proc->proc.name, proc, -1, 0, 1 + nbody);
	for (int j = nbody; j-- > 0;)
		push(&b, proc->proc.body.elems.v[j], root, 1 + j);
	if (proc->proc.initial)
		push(&b, proc->proc.initial->initial.x, root, 0);
	while (b.work.n) {
		Work w = b.work.v[--b.work.n];
		if (w.n)
			layout(&b, w.n, w.parent, w.slot);
	}
	free(b.work.v);
	INode *v = b.v.v;
	int n = (int)b.v.n;
	for (int i = n; i-- > 0;) {
		v[i].end = i + 1;
		for (int j = 0; j < v[i].nkids; j++)
			if (v[i].kids[j] >= 0 && v[v[i].kids[j]].end > v[i].end)
				v[i].end = v[v[i].kids[j]].end;
	}
	decorate(v, n);
	escapes(v, n);
	results(v, n);
	yields(v, n);
	nevercompletes(v, n);
	reach(v, n);
	IProc *ip = xcalloc(1, sizeof *ip);
	ip->proc = proc, ip->v = v, ip->n = n;
	ip->alias.v = b.alias.v, ip->alias.n = b.alias.n, ip->alias.cap = b.alias.cap;
	ip->escapes = v[0].escapes & (IE_FAIL | IE_RETURN | IE_SUSPEND);
	return ip;
}

/* ------------------------------------------------------------------ */
/* Step 2: the verdicts on the built program's instructions */

#include "driver.h"

static const char *const opnames[NumOps] = {
	"goto", "igoto", "setlabel", "move", "movevar", "assign", "oper", "call", "resume", "return",
	"fail", "suspend", "once", "isnull", "create", "activate", "coret", "cofail", "scanenter", "scanswap",
};

typedef struct Where {
	IProc *ip;
	int i;
} Where;

static void put(StrMap *m, const Node *n, IProc *ip, int i) {
	if (strmap_get(m, (const char *)&n, sizeof n))
		return; /* the first, the outermost (x[i][j], +(+x)) */
	Where *w = xmalloc(sizeof *w);
	w->ip = ip, w->i = i;
	strmap_put(m, (const char *)&n, sizeof n, w);
}

static void escnames(Buf *b, int e) {
	static const char *const names[] = {"break", "fail", "next", "return", "suspend"};
	bool any = false;
	for (int i = 0; i < 5; i++)
		if (e & 1 << i)
			bufprintf(b, "%s%s", any ? "," : "", names[i]), any = true;
	if (!any)
		bufputs(b, "-");
}

void infer_report(const Front *fr, const Prog *prog, Buf *out) {
	StrMap where = {0};
	for (size_t f = 0; f < fr->n; f++) {
		File *syn = fr->files[f].info->file->syn;
		for (size_t d = 0; d < syn->decls.n; d++) {
			Node *p = syn->decls.v[d];
			if (p->kind != N_PROC)
				continue;
			IProc *ip = infer_proc(p, syn->src);
			for (int i = 0; i < ip->n; i++)
				put(&where, ip->v[i].src, ip, i);
			for (size_t a = 0; a < ip->alias.n; a++)
				put(&where, ip->alias.v[a].n, ip, ip->alias.v[a].i);
		}
	}
	long ninstr = 0, nsrc = 0, ncall = 0, ncallsrc = 0, ncallnotcall = 0, ncallbounded = 0;
	long callres[5] = {0};
	bufputs(out, "# gcon build -infer: each instruction, with the verdicts of the expression\n"
		     "# it was compiled from (src/infer.c): kind, used_as, boundedness, needs,\n"
		     "# results, yields, reachable, escapes; - where it has none.\n");
	for (size_t g = 0; g < prog->globals.n; g++) {
		const Value *v = &prog->globals.v[g];
		if (v->kind != V_PROC)
			continue;
		const Proc *pr = v->proc;
		bufprintf(out, "\nproc %s %s\n", pr->name, pr->file);
		for (size_t k = 0; k < pr->code.n; k++) {
			const Instr *in = &pr->code.v[k];
			ninstr++;
			bufprintf(out, "%5zu %s", k, opnames[in->op]);
			if (in->fn)
				bufprintf(out, " %s", in->fn->name);
			bufprintf(out, " :%d ", in->line);
			Where *w = in->src ? strmap_get(&where, (const char *)&in->src, sizeof in->src) : NULL;
			if (in->op == OpCall)
				ncall++;
			if (!w) {
				bufputs(out, "-\n");
				continue;
			}
			nsrc++;
			const INode *x = &w->ip->v[w->i];
			if (x->kind == IK_PROC) { /* the procedure's own: jumps, once, fail */
				bufputs(out, "Proc\n");
				continue;
			}
			bufprintf(out, "%s %s %s %s %s %s %s ", infer_kind_name(x->kind),
				x->variable ? "variable" : "value", x->bounded ? "bounded" : "unbounded",
				x->needs == 'n' ? "nothing" : x->needs == 's' ? "success" : "value",
				infer_results_name(x->results), x->yields ? "variable" : "value",
				x->reachable ? "yes" : "no");
			escnames(out, x->escapes);
			bufputc(out, '\n');
			if (in->op == OpCall) {
				ncallsrc++;
				if (x->kind != IK_CALL)
					ncallnotcall++;
				if (x->bounded)
					ncallbounded++;
				callres[x->results == 3 ? 2 : x->results == IR_NONE ? 3 : x->results]++;
			}
		}
	}
	bufprintf(out, "\n# instructions %ld, with an expression %ld (%.1f%%)\n", ninstr, nsrc,
		ninstr ? 100.0 * nsrc / ninstr : 0);
	bufprintf(out, "# calls %ld, with an expression %ld, of which not a Call %ld; bounded %ld (%.1f%%);\n",
		ncall, ncallsrc, ncallnotcall, ncallbounded, ncallsrc ? 100.0 * ncallbounded / ncallsrc : 0);
	bufprintf(out, "# results: one %ld, at_most_one %ld, any_number %ld, none %ld\n", callres[0], callres[1],
		callres[2], callres[3]);
}
