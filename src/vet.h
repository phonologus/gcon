/*
 * gcon vet: as Go's vet, it reports what is almost certainly a mistake
 * (design/design.md, "gcon vet"). The first checks find code that fails
 * at run time:
 *
 *   - a field reference x.name where no record has a field name
 *     (run-time error 207);
 *   - a numeric comparison with a literal that is not a number (102);
 *   - a call of a local or static that shadows a procedure, record
 *     constructor or built-in function and is never assigned (106);
 *   - string invocation ("name"(...)) of a procedure or record the
 *     linker discards, not being reached from main or declared
 *     invocable (106);
 *   - a global declared in two files of a program, neither linking the
 *     other: one variable, as in Icon, perhaps by accident;
 *   - a link declaration whose file is the program's own main file, so
 *     that nothing is linked.
 *
 * and, if asked (icon95), what is not Icon 9.5: gcon's \u and \U
 * escapes, cset ranges and uset literals, its built-ins and keywords,
 * and links to its own library, lib/gcon (not file
 * mode "u", which is 9.5's too). The checks of the whole program
 * (fields, string invocation) are made only for a complete program
 * that declares main.
 *
 * It also warns, without changing the exit status, of doc comments
 * that will not read as meant and of locals and statics declared and
 * never used.
 */
#ifndef GCON_VET_H
#define GCON_VET_H

#include "sema.h"

typedef struct VetFinding {
	SemaFile *file;
	size_t offset, end; /* byte span in file->syn */
	char *msg;
	bool warning; /* a warning, not a mistake: a doc comment's (doccomment.h)
		       * or an unused local's, which does not change vet's exit
		       * status */
	bool unused;  /* an unused local's: the language server marks it
		       * unnecessary, as editors fade it */
} VetFinding;
typedef VEC(VetFinding) VetFindings;

/* How a link declaration's file resolved, as the caller's linker sees
 * it: VetLinkSelf, to the program's own main file (already part of the
 * program, so nothing is linked, as in icont); VetLinkGcon, to gcon's
 * own library (lib/gcon), which is not Icon 9.5's; VetLinkMissing, to no
 * file found (the language server's, which builds nothing: the driver
 * reports a missing file itself). */
typedef enum VetLinkKind { VetLinkOther, VetLinkSelf, VetLinkGcon, VetLinkMissing } VetLinkKind;
typedef VetLinkKind VetLink(void *ctx, SemaInfo *from, Token *name);

typedef struct VetOptions {
	bool icon95; /* also report what is not Icon 9.5 */
	VetLink *link; /* how link declarations resolved; NULL if not known */
	void *linkctx;
	/* the root's lib/gcon, whose modules' public procedures are names only
	 * where linked: an undeclared call of one is reported; NULL if none */
	const char *libdir;
	/* whether two declarations of a global name in different files are
	 * meant as one variable: one file links the other (transitively), or
	 * both are one declaration from a file both include. NULL: the
	 * check of globals declared in two files is not made. */
	bool (*related)(void *ctx, SemaFile *a, Token *ta, SemaFile *b, Token *tb);
	void *relatedctx;
	/* whether file a links file b, directly or through others (a
	 * declaration in b is then a's to use, meant); relatedctx is its
	 * ctx. NULL: not known, every other file is taken not to. */
	bool (*links)(void *ctx, SemaFile *a, SemaFile *b);
	/* also the resolver's warnings (sema.h: an undeclared identifier,
	 * an assignment to a built-in function), as warnings: gcon vet
	 * prints them; the language server shows them itself, and leaves
	 * this false */
	bool resolver;
	/* report a field no record has wherever it is named, though the
	 * program has no main or does not reach it: the program given is all
	 * there is to know the field by (the language server's: the file's
	 * directory, and what the file links) */
	bool allfields;
} VetOptions;

/* VetResolver returns the resolution of a file of the program; vet
 * asks for files other than the one it checks only when it needs to
 * know which procedures the linker keeps. */
typedef SemaInfo *VetResolver(void *ctx, SemaFile *f);

/* vet_file appends the findings in file f (resolved as info) of
 * program p to out, in source order. */
void vet_file(Program *p, SemaInfo *info, VetResolver *resolve, void *ctx, VetOptions opts, VetFindings *out);

#endif
