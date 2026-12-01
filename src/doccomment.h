/*
 * Doc comments (doccomment.c), as Go's: lightweight and heuristic. The
 * comment lines directly before a declaration, or an IPL-style "#:" on
 * its line, document it. Their text is read as Go reads a doc comment
 * (design/design.md, "Documentation"):
 *
 *   - a blank comment line separates paragraphs;
 *   - indented lines (more than the comment's own indentation) are kept
 *     as they are, as code;
 *   - a line beginning "-", "*", "+" or "1." is a list item;
 *   - "# Heading" (written "## Heading" in the source) is a heading;
 *   - a rule (a line of #, =, - or *) is dropped;
 *   - everything else is literal text: no other markup.
 *
 * And, so that a procedure reads as a built-in's reference entry (the
 * Icon book's Appendix D, doc/ref), the reference's schematic:
 *
 *   - a first line that is a synopsis, a call with its result's type
 *     and perhaps a tag ("uleft(s1, i, s2) : s3   position at left"),
 *     standing alone, is shown as the synopsis;
 *   - a paragraph beginning "Default:" or "Defaults:", "Error:" or
 *     "Errors:" is a table of its items, which semicolons separate, each
 *     an argument (or error number) and what follows ("Defaults: i 1;
 *     s2 " ""); one beginning "See also:", "Values:", "Initial value:" or
 *     "Link:" (the graphics book's) is a line of that label and its text.
 *
 * The result is the documentation's Markdown (markdown.h), for gcon doc
 * and gcon lsp's hover.
 */
#ifndef GCON_DOCCOMMENT_H
#define GCON_DOCCOMMENT_H

#include "util.h"

/* doccomment_md reads n comment lines, each as written ("# text",
 * "#: summary"), and produces their Markdown ("" for none). */
char *doccomment_md(char *const *lines, size_t n);

/* A declaration of a source file, for gcon doc FILE. */
typedef struct DocDecl {
	char *kind;  /* "procedure", "record", "global" */
	char *name;  /* the first name, for a global */
	char *decl;  /* its heading, as written: "procedure f(a, b)" */
	char *doc;   /* its doc comment, as Markdown, or "" */
	int line;
	char **lines; /* its doc comment's lines as written, above it (not "#:") */
	size_t nlines;
	int firstline; /* the first of them's line */
} DocDecl;

typedef VEC(DocDecl) DocDecls;

/* doccomment_file reads a source file's declarations (those at the
 * start of a line) and their doc comments, and the file's own comment:
 * the comment at its top, unless that documents the first declaration
 * (no blank line between them). */
DocDecls doccomment_file(const char *src, size_t n, char **filedoc);

/* A doc comment that will not read as its author meant: gcon vet's
 * warnings, which do not affect its exit status. */
typedef struct DocWarning {
	int line;
	char *msg;
} DocWarning;

typedef VEC(DocWarning) DocWarnings;

/* DocNamed reports whether name (n bytes) is another declaration whose
 * own doc comment begins with its name: a comment copied from it would
 * too. */
typedef bool DocNamed(void *ctx, const char *name, size_t n);

/* doccomment_lint appends the warnings about d's doc comment:
 *
 *   - it begins with the name of another declaration, whose own comment
 *     begins with that name, as a comment copied with its procedure does;
 *   - a line is indented a little (one to three columns) directly after
 *     a line of text, so it is shown as code, where it was probably meant
 *     to continue it (a hanging indent, aligned deeper, is layout);
 *   - a line directly after a list item is not indented, so it ends
 *     the list and begins a paragraph. */
void doccomment_lint(const DocDecl *d, DocNamed *named, void *ctx, DocWarnings *out);

/* doccomment_firstword is the identifier d's doc comment begins with, if
 * a space follows it ("total adds ..."), or NULL. */
char *doccomment_firstword(const DocDecl *d);

/* doccomment_tidy is gcon fmt's tidying of a doc comment in the
 * reference's schematic (its first line a synopsis): its n lines as
 * written ("# text") rewritten, the tag at column 40, one blank line
 * between blocks, the fields together, their values aligned and a
 * Default's or Error's items one to a line; NULL if it is not in the
 * schematic (or holds what gcon fmt must keep as it is). */
char **doccomment_tidy(char *const *lines, size_t n, size_t *outn);

#endif
