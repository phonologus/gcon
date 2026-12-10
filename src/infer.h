/*
 * infer: what is known of each expression before it runs (branch
 * infer; design/design.md, "Proposed (Sean, 2026-12-10): `infer`").
 *
 * Step 1: Jcon's ast_sem (github.com/proebsting/jcon,
 * tran/ast_sem.icn, read at fb3acde), its seven syntactic properties of
 * every expression, by its rules, over gcon's syntax tree. Its rules are
 * the specification and its output the oracle (src/tests/infer.sh); none
 * of its code is copied.
 *
 * A procedure's expressions are laid out as Jcon's tree has them (x[i,
 * j] as x[i][j], a | b | c as one alternation, ++x as +(+x), ...), in
 * preorder, so that each pass is a loop over an array: top-down passes
 * ascending, bottom-up ones descending. Nothing recurses.
 */
#ifndef GCON_INFER_H
#define GCON_INFER_H

#include "syntax.h"

/* The kinds of expression, as Jcon's tree names them (a_Binop, ...). */
typedef enum IKind {
	IK_PROC, /* the procedure: its initial expression, then its body */
	IK_IDENT, IK_INTLIT, IK_REALLIT, IK_STRINGLIT, IK_CSETLIT, IK_KEY,
	IK_FIELD, IK_SCAN, IK_LIMITATION, IK_NOT, IK_ALT, IK_REPALT, IK_CASE,
	IK_IF, IK_SECTIONOP, IK_BINOP, IK_UNOP, IK_TOBY, IK_MUTUAL,
	IK_COMPOUND, IK_LISTCONSTRUCTOR, IK_CALL, IK_CREATE, IK_EVERY,
	IK_WHILE, IK_UNTIL, IK_REPEAT, IK_SUSPEND, IK_RETURN, IK_FAIL,
	IK_NEXT, IK_BREAK,
	IK_WITH,  /* Gcon's with p do e: no oracle */
	IK_NOOP,  /* what could not be parsed */
	IK_NKINDS
} IKind;

const char *infer_kind_name(IKind k); /* "Binop", ... */

/* results, as ast_sem's: none of these bits is "one" */
enum { IR_FAIL = 1, IR_RESUME = 2, IR_NONE = 4 };
/* escapes */
enum { IE_BREAK = 1, IE_FAIL = 2, IE_NEXT = 4, IE_RETURN = 8, IE_SUSPEND = 16 };

typedef struct INode {
	IKind kind;
	const char *op; /* Binop, Unop, Scan, Sectionop: the operator, as Jcon spells it */
	Token *tok;     /* where Jcon's coordinate is */
	Node *src;      /* the syntax node (several INodes may share one) */
	int parent;     /* -1 for the procedure */
	int *kids;      /* in Jcon's order; -1 where a part is absent */
	int nkids;
	int end;        /* the subtree is [index, end) */
	bool pdco;      /* a call p{...} */
	/* the seven properties */
	bool variable;  /* used_as */
	bool bounded;   /* boundedness */
	char needs;     /* 'n'othing, 's'uccess, 'v'alue */
	int results;    /* IR_ bits: 0 one, 1 at most one, 3 any number, 4 none */
	bool yields;    /* a result can be a variable */
	bool reachable;
	int escapes;    /* IE_ bits */
	/* working state */
	int loop;       /* the innermost loop in effect for the parts */
	int target;     /* break, next: the loop exited or continued */
	int nextbreak;  /* the loop's breaks, a list through the breaks */
	int firstbreak, lastbreak;
	bool nc;        /* never completes */
} INode;

typedef struct IAlias {
	const Node *n;
	int i;
} IAlias;

typedef struct IProc {
	Node *proc;
	INode *v;
	int n;
	/* syntax nodes with no INode of their own, and the INode they are
	 * part of: the inner bars of a | b | c */
	VEC(IAlias) alias;
	int escapes; /* of the whole procedure: fail, return, suspend */
} IProc;

/* infer_proc decorates the expressions of procedure proc (N_PROC), of
 * the source text src. */
IProc *infer_proc(Node *proc, const char *src);

/* infer_results_name gives ast_sem's name of a results value. */
const char *infer_results_name(int r);

/* infer_report writes, for every procedure of a built program, each
 * instruction with the verdicts of the expression it was compiled from
 * (Instr.src), and a summary: gcon build -infer. */
struct Front;
struct Prog;
void infer_report(const struct Front *fr, const struct Prog *prog, Buf *out);

#endif
