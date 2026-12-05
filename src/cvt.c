/*
 * gcon cvt (cvt.h): Icon 9.5 source to Gcon, by edits to the original
 * text, so that what is not changed stays byte for byte, comments and
 * layout included. The files given are read as one set, as Icon 9.5
 * (with an identifier), with the files of Gcon's library they link; a
 * file of the set is one program with the files it links,
 * transitively. The changes, each the difference between Icon 9.5 and
 * Gcon (gcon help icon95):
 *
 *   - with, an identifier in Icon, reserved in Gcon: renamed with_;
 *   - an undeclared identifier named as one of Gcon's built-ins (uset,
 *     kset, prefix, ...): a local in Icon, the built-in in Gcon:
 *     declared local in its procedure;
 *   - a procedure or global whose name begins with _, shared by files
 *     of one program: private to its file in Gcon: renamed without the
 *     _ (as the IPL's _Vbomb is Gcon's Vbomb);
 *   - .icn as .gcn in $include, and in comments naming a file converted
 *     or of the library (a header's File:, Includes:, See also:).
 *
 * Reported, not changed: links to files neither in the set nor in
 * Gcon's library; $includes of .icn files the same; _X_WINDOW_SYSTEM,
 * never defined in Gcon; files not parsed whole; and a procedure,
 * record or global named as one of Gcon's built-ins, which it
 * replaces, as in Icon. (A global declared in two files is Icon's in
 * Gcon too: gcon vet warns of one that may be shared by accident.)
 */
/* lstat, realpath: POSIX, which glibc hides under -std=c11 */
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#else
#define _DEFAULT_SOURCE
#endif
#include "cvt.h"

#include "builtin.h"
#include "help.h"
#include "lexer.h"
#include "syntax.h"

#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct Edit {
	size_t off, len;
	char *text;
} Edit;

/* A declaration of a global name: a procedure, record or global. */
enum { D_PROC, D_RECORD, D_GLOBAL };
typedef struct Decl {
	char *name; /* its name after renaming */
	int kind;
	Token *tok;
} Decl;

/* An identifier in a procedure that is not one of its own: a global, a
 * built-in or an implicit local. */
typedef struct Use {
	Token *tok;
	Node *proc;
} Use;

typedef struct CFile {
	char *path; /* as reported */
	char *abs, *dir;
	char *name; /* base name less its extension */
	char *out;  /* the .gcn written (set files) */
	bool lib;   /* a file of Gcon's library: read, never written */
	char *src;
	size_t n;
	File *syn;
	Lines lines;
	VEC(size_t) links; /* the files it links, resolved */
	bool unresolved;   /* a link not resolved */
	VEC(Decl) decls;
	VEC(Use) uses;
	StrMap locals;  /* proc pointer + name -> (void *)1: a proc's own */
	StrMap macros;  /* $define'd names, its own and its includes' */
	StrMap idents;  /* its identifiers, but the names of files it links */
	StrMap renamed; /* old name -> new: the names renamed in it */
	VEC(Edit) edits;
	bool *reach;    /* the files of its program (set files) */
	bool complete;  /* every link of its program resolved */
	bool broken;    /* not parsed whole: converted by its tokens only */
} CFile;

typedef struct Note {
	size_t file, off;
	char *msg;
	bool check; /* needs a person: the exit status is 1 */
} Note;

static const Config *cfg;
static VEC(CFile *) files;
static VEC(Note) notes;
static StrMap byabs; /* absolute path -> index + 1 */
static StrMap chosen; /* the new names */
static StrMap rename_; /* old name -> new name */
static int status;
static bool dryrun, force;
static bool progmode; /* cvt_program: a program converted in memory */
static char *progfind(const char *name, size_t n, const char *ext, const StrVec *dirs);
static long proglink(const char *name);

static const char *errtext(int e) { return strerror(e); }

static void fail(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void fail(const char *fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	fputs("gcon cvt: ", stderr);
	vfprintf(stderr, fmt, ap);
	fputc('\n', stderr);
	va_end(ap);
	status = 2;
}

static void note(size_t fi, size_t off, bool check, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
static void note(size_t fi, size_t off, bool check, const char *fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	int k = vsnprintf(NULL, 0, fmt, ap);
	va_end(ap);
	char *m = xmalloc((size_t)k + 1);
	va_start(ap, fmt);
	vsnprintf(m, (size_t)k + 1, fmt, ap);
	va_end(ap);
	VPUSH(notes, ((Note){fi, off, m, check}));
}

static void edit(CFile *f, size_t off, size_t len, const char *text) {
	VPUSH(f->edits, ((Edit){off, len, xstrndup(text, strlen(text))}));
}

static bool readfile(const char *path, Buf *b) {
	FILE *fp = fopen(path, "rb");
	if (!fp)
		return false;
	char chunk[65536];
	size_t k;
	while ((k = fread(chunk, 1, sizeof chunk, fp)) > 0)
		bufadd(b, chunk, k);
	bool ok = !ferror(fp);
	fclose(fp);
	bufadd(b, "", 0);
	return ok;
}

static bool exists(const char *path) {
	struct stat st;
	return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static char *dirof(const char *p) {
	const char *s = strrchr(p, '/');
	return s ? xstrndup(p, (size_t)(s - p)) : xstrndup(".", 1);
}

static const char *baseof(const char *p) {
	const char *s = strrchr(p, '/');
	return s ? s + 1 : p;
}

static bool hassuffix(const char *s, size_t n, const char *suf) {
	size_t k = strlen(suf);
	return n >= k && !memcmp(s + n - k, suf, k);
}

static const char *text(CFile *f, Token *t) {
	static Buf b;
	b.n = 0;
	bufadd(&b, f->src + t->offset, t->len);
	bufadd(&b, "", 0);
	return b.b;
}

/* addfile reads and parses a file, once: a set file as Icon 9.5, a
 * library file as Gcon. It returns its index, or -1 if it cannot be
 * read. */
static long addfile(const char *path, bool lib) {
	char *abs = pathabs(path);
	void *had = strmap_get(&byabs, abs, strlen(abs));
	if (had)
		return (long)(size_t)had - 1;
	Buf b = {0};
	if (!readfile(path, &b)) {
		fail("read %s: %s", path, errtext(errno));
		return -1;
	}
	CFile *f = xcalloc(1, sizeof *f);
	f->path = xstrndup(path, strlen(path));
	f->abs = abs;
	f->dir = dirof(abs);
	const char *base = baseof(abs);
	const char *dot = strrchr(base, '.');
	f->name = dot ? xstrndup(base, (size_t)(dot - base)) : xstrndup(base, strlen(base));
	f->lib = lib;
	f->src = b.b;
	f->n = b.n;
	f->syn = lib ? syn_parse(f->src, f->n) : syn_parse_icon(f->src, f->n);
	f->lines = lines_new(f->src, f->n);
	VPUSH(files, f);
	strmap_put(&byabs, abs, strlen(abs), (void *)(files.n));
	return (long)files.n - 1;
}

static int line(CFile *f, size_t off) {
	int l, c;
	lines_position(&f->lines, off, &l, &c);
	return l;
}

/* ---- Walking the tree, without recursion ---- */

typedef VEC(Node *) NodeStack;

static void pushchild(void *ctx, Token *t, Node *n) {
	(void)t;
	if (n)
		VPUSH(*(NodeStack *)ctx, n);
}

static void localkey(Buf *b, Node *proc, const char *name) {
	b->n = 0;
	bufadd(b, &proc, sizeof proc);
	bufputs(b, name);
}

static bool islocal(CFile *f, Node *proc, const char *name) {
	Buf b = {0};
	localkey(&b, proc, name);
	bool r = strmap_get(&f->locals, b.b, b.n) != NULL;
	free(b.b);
	return r;
}

static int cmpuse(const void *a, const void *b) {
	const Use *x = a, *y = b;
	return x->tok->offset < y->tok->offset ? -1 : x->tok->offset > y->tok->offset;
}

/* scan collects a file's declarations and the identifiers of its
 * procedures that are not their own. */
static void scan(CFile *f) {
	Buf key = {0};
	for (size_t i = 0; i < f->syn->decls.n; i++) {
		Node *d = f->syn->decls.v[i];
		switch (d->kind) {
		case N_GLOBAL:
			for (size_t k = 0; k < d->global.names.elems.n; k++) {
				Token *t = d->global.names.elems.v[k];
				if (t && t->kind == T_IDENT)
					VPUSH(f->decls, ((Decl){xstrndup(f->src + t->offset, t->len), D_GLOBAL, t}));
			}
			break;
		case N_RECORD:
			if (d->record.name && d->record.name->kind == T_IDENT)
				VPUSH(f->decls, ((Decl){xstrndup(f->src + d->record.name->offset, d->record.name->len), D_RECORD, d->record.name}));
			break;
		case N_PROC: {
			if (d->proc.name && d->proc.name->kind == T_IDENT)
				VPUSH(f->decls, ((Decl){xstrndup(f->src + d->proc.name->offset, d->proc.name->len), D_PROC, d->proc.name}));
			for (size_t k = 0; k < d->proc.params.elems.n; k++) {
				Token *t = d->proc.params.elems.v[k];
				if (t) {
					localkey(&key, d, text(f, t));
					strmap_put(&f->locals, key.b, key.n, (void *)1);
				}
			}
			for (size_t j = 0; j < d->proc.locals.n; j++) {
				Node *l = d->proc.locals.v[j];
				for (size_t k = 0; k < l->local.names.elems.n; k++) {
					Token *t = l->local.names.elems.v[k];
					if (t) {
						localkey(&key, d, text(f, t));
						strmap_put(&f->locals, key.b, key.n, (void *)1);
					}
				}
			}
			NodeStack stk = {0};
			if (d->proc.initial)
				VPUSH(stk, d->proc.initial);
			for (size_t k = 0; k < d->proc.body.elems.n; k++)
				if (d->proc.body.elems.v[k])
					VPUSH(stk, d->proc.body.elems.v[k]);
			while (stk.n) {
				Node *x = stk.v[--stk.n];
				if (x->kind == N_IDENT && x->ident.name && x->ident.name->kind == T_IDENT) {
					if (!islocal(f, d, text(f, x->ident.name)))
						VPUSH(f->uses, ((Use){x->ident.name, d}));
					continue;
				}
				syn_children(x, pushchild, &stk);
			}
			free(stk.v);
			break;
		}
		default:
			break;
		}
	}
	free(key.b);
	/* in source order (the walk was by a stack) */
	if (f->uses.n)
		qsort(f->uses.v, f->uses.n, sizeof *f->uses.v, cmpuse);
	/* every identifier is a name taken, but the files links name */
	bool *linkname = xcalloc(f->syn->toks.n, 1);
	for (size_t i = 0; i < f->syn->decls.n; i++) {
		Node *d = f->syn->decls.v[i];
		if (d->kind == N_LINK)
			for (size_t k = 0; k < d->link.files.elems.n; k++)
				if (d->link.files.elems.v[k])
					linkname[d->link.files.elems.v[k] - f->syn->toks.v] = true;
	}
	for (size_t i = 0; i < f->syn->toks.n; i++) {
		Token *t = &f->syn->toks.v[i];
		if (t->kind == T_IDENT && !linkname[i])
			strmap_put(&f->idents, f->src + t->offset, t->len, (void *)1);
	}
	free(linkname);
}

/* ---- Directives ---- */

/* A directive line's parts: its name and, for $include and $define,
 * its argument (a file name, quotes removed, or a symbol). */
typedef struct Directive {
	const char *word;
	size_t wordn;
	size_t arg, argn; /* offsets within the line */
} Directive;

static bool isword(unsigned char c) { return c == '_' || ('a' <= (c | 0x20) && (c | 0x20) <= 'z') || ('0' <= c && c <= '9'); }

static Directive directive(const char *s, size_t n) {
	Directive d = {0};
	size_t i = 1; /* after $ */
	while (i < n && (s[i] == ' ' || s[i] == '\t'))
		i++;
	d.word = s + i;
	while (i < n && isword((unsigned char)s[i]))
		i++;
	d.wordn = (size_t)(s + i - d.word);
	while (i < n && (s[i] == ' ' || s[i] == '\t'))
		i++;
	if (i < n && s[i] == '"') {
		d.arg = ++i;
		while (i < n && s[i] != '"')
			i++;
	} else {
		d.arg = i;
		while (i < n && s[i] != ' ' && s[i] != '\t' && s[i] != '#')
			i++;
	}
	d.argn = i - d.arg;
	return d;
}

static bool isdir(Directive d, const char *w) { return d.wordn == strlen(w) && !memcmp(d.word, w, d.wordn); }

/* defines adds the symbols src $defines to m. */
static void defines(const char *src, size_t n, StrMap *m) {
	Tokens ts = lex_tokenize_icon(src, n);
	for (size_t i = 0; i < ts.n; i++)
		for (size_t k = 0; k < ts.v[i].nlead; k++) {
			Trivia *tv = &ts.v[i].lead[k];
			if (tv->kind != TV_DIRECTIVE)
				continue;
			Directive d = directive(src + tv->offset, tv->len);
			if (isdir(d, "define") && d.argn) {
				size_t e = 0;
				while (e < d.argn && isword((unsigned char)src[tv->offset + d.arg + e]))
					e++;
				strmap_put(m, src + tv->offset + d.arg, e, (void *)1);
			}
		}
}

/* findinclude finds the Gcon file a set file's $include of name (a
 * .icn name, written as .gcn) will read: a file of the set, or a .gcn
 * file in its directory or Gcon's include path. NULL if none. */
static char *findinclude(CFile *f, const char *name, size_t n) {
	Buf b = {0};
	bufputs(&b, f->dir);
	bufputc(&b, '/');
	bufadd(&b, name, n);
	if (strmap_get(&byabs, b.b, b.n) && !files.v[(size_t)strmap_get(&byabs, b.b, b.n) - 1]->lib)
		return b.b;
	memcpy(b.b + b.n - 4, ".gcn", 4);
	if (exists(b.b))
		return b.b;
	StrVec inc = cfg_includepath(cfg);
	for (size_t i = 0; i < inc.n; i++) {
		b.n = 0;
		bufputs(&b, inc.v[i]);
		bufputc(&b, '/');
		bufadd(&b, name, n - 4);
		bufputs(&b, ".gcn");
		if (exists(b.b))
			return b.b;
	}
	free(b.b);
	return NULL;
}

/* knownfile reports whether name (n bytes, less .icn) is a file
 * converted or one of Gcon's library. */
static bool knownfile(const char *name, size_t n) {
	for (size_t i = 0; i < files.n; i++)
		if (!files.v[i]->lib && strlen(files.v[i]->name) == n && !memcmp(files.v[i]->name, name, n))
			return true;
	StrVec dirs = cfg_libpath(cfg), inc = cfg_includepath(cfg);
	for (size_t i = 0; i < inc.n; i++)
		VPUSH(dirs, inc.v[i]);
	for (size_t i = 0; i < dirs.n; i++) {
		Buf b = {0};
		bufprintf(&b, "%s/%.*s.gcn", dirs.v[i], (int)n, name);
		bool ok = exists(b.b);
		free(b.b);
		if (ok)
			return true;
	}
	return false;
}

/* directives makes a set file's changes to its directives and header
 * comment, and collects its macros. */
static void directives(size_t fi) {
	CFile *f = files.v[fi];
	defines(f->src, f->n, &f->macros);
	for (size_t i = 0; i < f->syn->toks.n; i++) {
		Token *t = &f->syn->toks.v[i];
		for (size_t k = 0; k < t->nlead; k++) {
			Trivia *tv = &t->lead[k];
			const char *s = f->src + tv->offset;
			if (tv->kind == TV_COMMENT && progmode)
				continue; /* comments are not built */
			if (tv->kind == TV_COMMENT) {
				/* a file name, name.icn, of a file converted or of
				 * Gcon's library: name.gcn, as the IPL's headers
				 * name files (File:, Includes:, See also:) */
				for (size_t j = 1; j + 4 <= tv->len; j++) {
					if (memcmp(s + j, ".icn", 4) || (j + 4 < tv->len && isword((unsigned char)s[j + 4])))
						continue;
					size_t a = j;
					while (a > 1 && (isword((unsigned char)s[a - 1]) || s[a - 1] == '-'))
						a--;
					if (a < j && (a == 1 || s[a - 1] != '/') && knownfile(s + a, j - a))
						edit(f, tv->offset + j, 4, ".gcn");
				}
				continue;
			}
			if (tv->kind != TV_DIRECTIVE)
				continue;
			Directive d = directive(s, tv->len);
			char *icn = NULL;
			if (progmode && isdir(d, "include") && hassuffix(s + d.arg, d.argn, ".icn")) {
				/* an Icon 9.5 file of the program (collect):
				 * included as it is, read converted */
				StrVec inc = cfg_includepath(cfg);
				icn = progfind(s + d.arg, d.argn, "", &inc);
				Buf b = {0};
				if (icn && readfile(icn, &b))
					defines(b.b, b.n, &f->macros);
			}
			if (!icn && isdir(d, "include") && hassuffix(s + d.arg, d.argn, ".icn")) {
				edit(f,tv->offset + d.arg + d.argn - 4, 4, ".gcn");
				char *found = findinclude(f, s + d.arg, d.argn);
				if (found) {
					Buf b = {0};
					if (readfile(found, &b))
						defines(b.b, b.n, &f->macros);
				} else
					note(fi, tv->offset, true, "$include %.*s: neither among the files converted nor in Gcon's library: convert it too",
					     (int)d.argn, s + d.arg);
			}
			/* _X_WINDOW_SYSTEM, as a whole word: reported, not
			 * changed (the IPL's port kept it for X's font names,
			 * and changed keysyms.icn by hand) */
			static const char x11[] = "_X_WINDOW_SYSTEM";
			size_t xn = sizeof x11 - 1;
			/* in a build, a program runs as on an Icon without X11 */
			for (size_t j = 0; !progmode && j + xn <= tv->len; j++) {
				if (memcmp(s + j, x11, xn) || (j && isword((unsigned char)s[j - 1])) ||
				    (j + xn < tv->len && isword((unsigned char)s[j + xn])))
					continue;
				note(fi, tv->offset, true, "_X_WINDOW_SYSTEM is never defined in Gcon: its display servers report keys as X does "
				     "(_GCON_GRAPHICS), but X's font names are its X11 server's alone");
				break;
			}
		}
	}
}

/* ---- Links ---- */

static long resolvelink(size_t fi, const char *name, size_t off) {
	CFile *f = files.v[fi];
	const char *base = baseof(name);
	Buf b = {0};
	if (progmode) {
		/* as the build will find it (driver.c's findlink): name.icn,
		 * as given then on the library path, then name.gcn */
		StrVec lp = cfg_libpath(cfg);
		long k = proglink(name); /* found already, by collect */
		if (k >= 0)
			return k;
		char *p = progfind(name, strlen(name), ".gcn", &lp);
		return p ? addfile(p, true) : -1;
	}
	if (!f->lib) {
		/* a set file: in its directory, then by name anywhere in the set */
		bufprintf(&b, "%s/%s.icn", f->dir, name);
		char *abs = pathclean(b.b);
		void *v = strmap_get(&byabs, abs, strlen(abs));
		if (v && !files.v[(size_t)v - 1]->lib)
			return (long)(size_t)v - 1;
		/* the least deep (as a library's own directory, ipl/procs,
		 * is above its packages'); a tie reported */
		long best = -1, tie = -1;
		int bestdepth = 0;
		for (size_t i = 0; i < files.n && !strchr(name, '/'); i++) {
			if (files.v[i]->lib || strcmp(files.v[i]->name, base))
				continue;
			int depth = 0;
			for (const char *s = files.v[i]->abs; *s; s++)
				depth += *s == '/';
			if (best < 0 || depth < bestdepth)
				best = (long)i, bestdepth = depth, tie = -1;
			else if (depth == bestdepth && tie < 0)
				tie = (long)i;
		}
		if (tie >= 0)
			note(fi, off, true, "link %s: %s and %s among the files converted: taking the first", name, files.v[best]->path, files.v[tie]->path);
		if (best >= 0)
			return best;
	}
	/* a .gcn file: in the file's directory, then on the library path */
	b.n = 0;
	bufprintf(&b, "%s/%s.gcn", f->dir, name);
	if (exists(b.b))
		return addfile(b.b, true);
	StrVec lp = cfg_libpath(cfg);
	for (size_t i = 0; i < lp.n; i++) {
		b.n = 0;
		bufprintf(&b, "%s/%s.gcn", lp.v[i], name);
		if (exists(b.b))
			return addfile(b.b, true);
	}
	return -1;
}

static void links(size_t fi) {
	CFile *f = files.v[fi];
	for (size_t i = 0; i < f->syn->decls.n; i++) {
		Node *d = f->syn->decls.v[i];
		if (d->kind != N_LINK)
			continue;
		for (size_t k = 0; k < d->link.files.elems.n; k++) {
			Token *t = d->link.files.elems.v[k];
			if (!t)
				continue;
			const char *s = f->src + t->offset;
			size_t n = t->len;
			if (n >= 2 && s[0] == '"')
				s++, n -= 2;
			char *name = xstrndup(s, n);
			long li = resolvelink(fi, name, t->offset);
			if (li >= 0) {
				VPUSH(files.v[fi]->links, (size_t)li);
				continue;
			}
			files.v[fi]->unresolved = true;
			if (files.v[fi]->lib)
				continue;
			if (progmode) {
				note(fi, t->offset, true, "cannot resolve reference to file '%s.icn'", name);
				continue;
			}
			Buf b = {0};
			bufprintf(&b, "%s/%s.icn", files.v[fi]->dir, name);
			if (exists(b.b))
				note(fi, t->offset, true, "link %s: %s.icn is not among the files converted: convert it too", name, baseof(name));
			else
				note(fi, t->offset, true, "link %s: not in Gcon's library: convert Icon's %s.icn too", name, baseof(name));
		}
	}
}

/* reach marks the files of fi's program: those it links, transitively. */
static void reach(size_t fi) {
	CFile *f = files.v[fi];
	f->reach = xcalloc(files.n, 1);
	f->complete = true;
	VEC(size_t) stk = {0};
	VPUSH(stk, fi);
	f->reach[fi] = true;
	while (stk.n) {
		CFile *g = files.v[stk.v[--stk.n]];
		if (g->unresolved)
			f->complete = false;
		for (size_t i = 0; i < g->links.n; i++)
			if (!f->reach[g->links.v[i]]) {
				f->reach[g->links.v[i]] = true;
				VPUSH(stk, g->links.v[i]);
			}
	}
	free(stk.v);
}

/* ---- Names ---- */

/* The files a renaming of old touches: those of every program with a
 * file in which old is an identifier. */
static bool *touched(const char *old) {
	size_t on = strlen(old);
	bool *has = xcalloc(files.n, 1), *rel = xcalloc(files.n, 1);
	for (size_t i = 0; i < files.n; i++)
		has[i] = strmap_get(&files.v[i]->idents, old, on) != NULL;
	for (size_t h = 0; h < files.n; h++) {
		CFile *H = files.v[h];
		if (H->lib)
			continue;
		bool in = false;
		for (size_t i = 0; i < files.n && !in; i++)
			in = H->reach[i] && has[i];
		for (size_t i = 0; in && i < files.n; i++)
			rel[i] = rel[i] || H->reach[i];
	}
	free(has);
	return rel;
}

static bool taken(const char *s, const bool *rel) {
	size_t n = strlen(s);
	if (strmap_get(&chosen, s, n) || builtin_function(s, n) || tok_lookup(s, n) != T_IDENT)
		return true;
	for (size_t i = 0; i < files.n; i++)
		if (rel[i] && strmap_get(&files.v[i]->idents, s, n))
			return true;
	return false;
}

/* newname gives a name for old that no file its renaming touches has:
 * want, or want_, want__, ... */
static char *newname(const char *old, const char *want) {
	bool *rel = touched(old);
	Buf b = {0};
	bufputs(&b, want);
	while (taken(b.b, rel))
		bufputc(&b, '_');
	strmap_put(&chosen, b.b, b.n, (void *)1);
	free(rel);
	return b.b;
}

/* fname names a file in a message: by its base name, or by its path
 * if another file of the set has that name too. */
static const char *fname(size_t fi) {
	const char *base = baseof(files.v[fi]->path);
	for (size_t i = 0; i < files.n; i++)
		if (i != fi && !strcmp(baseof(files.v[i]->path), base))
			return files.v[fi]->path;
	return base;
}


/* declares finds file g's declaration of name (after renaming), not
 * removed; private names of library files are not the program's. */
static Decl *declares(CFile *g, const char *name) {
	if (g->lib && name[0] == '_')
		return NULL;
	for (size_t i = 0; i < g->decls.n; i++)
		if (!strcmp(g->decls.v[i].name, name))
			return &g->decls.v[i];
	return NULL;
}

/* progdeclares reports whether a program file fi is part of (its own,
 * or that of a file linking it) declares name: in Icon, its use in fi
 * is then that global. */
static bool progdeclares(size_t fi, const char *name) {
	for (size_t h = 0; h < files.n; h++) {
		CFile *H = files.v[h];
		if (H->lib || !H->reach[fi])
			continue;
		for (size_t j = 0; j < files.n; j++)
			if (H->reach[j] && declares(files.v[j], name))
				return true;
	}
	return false;
}

static const char *declkind(int k) { return k == D_PROC ? "procedure" : k == D_RECORD ? "record" : "global"; }

/* shared finds the procedures and globals named _x that files of one
 * program share, which Gcon would make private to each file, and
 * renames them. */
static void shared(void) {
	StrMap done = {0};
	for (size_t h = 0; h < files.n; h++) {
		CFile *H = files.v[h];
		if (H->lib)
			continue;
		/* name -> the first file of H's program declaring it */
		StrMap decl = {0};
		for (size_t i = 0; i < files.n; i++) {
			CFile *g = files.v[i];
			if (!H->reach[i] || g->lib)
				continue;
			for (size_t k = 0; k < g->decls.n; k++) {
				Decl *d = &g->decls.v[k];
				if (d->name[0] == '_' && d->kind != D_RECORD && !strmap_get(&decl, d->name, strlen(d->name)))
					strmap_put(&decl, d->name, strlen(d->name), (void *)(i + 1));
			}
		}
		for (size_t i = 0; i < files.n; i++) {
			CFile *g = files.v[i];
			if (!H->reach[i] || g->lib)
				continue;
			for (size_t k = 0; k < g->decls.n + g->uses.n; k++) {
				Token *t = k < g->decls.n ? g->decls.v[k].tok : g->uses.v[k - g->decls.n].tok;
				const char *s = text(g, t);
				void *v = strmap_get(&decl, s, t->len);
				if (!v || (size_t)v - 1 == i || strmap_get(&done, s, t->len))
					continue;
				char *nm = xstrndup(s, t->len);
				size_t di = (size_t)v - 1;
				strmap_put(&done, nm, t->len, (void *)1);
				const char *want = nm;
				while (*want == '_')
					want++;
				char *to = newname(nm, *want ? want : "x");
				strmap_put(&rename_, nm, strlen(nm), to);
				CFile *D = files.v[di];
				Decl *dd = NULL;
				for (size_t m = 0; m < D->decls.n && !dd; m++)
					if (!strcmp(D->decls.v[m].name, nm))
						dd = &D->decls.v[m];
				note(di, dd->tok->offset, false, "%s renamed %s: also used in %s, and a name beginning _ is private to its file in Gcon",
				     nm, to, fname(i));
			}
		}
		strmap_free(&decl);
	}
	strmap_free(&done);
	for (size_t i = 0; i < files.n; i++) {
		CFile *f = files.v[i];
		if (f->lib)
			continue;
		for (size_t k = 0; k < f->decls.n; k++) {
			Decl *d = &f->decls.v[k];
			const char *to = strmap_get(&rename_, d->name, strlen(d->name));
			if (to && d->kind != D_RECORD) {
				edit(f, d->tok->offset, d->tok->len, to);
				strmap_put(&f->renamed, d->name, strlen(d->name), (void *)to);
				d->name = (char *)to;
			}
		}
	}
	/* uses: where the program declares the name */
	for (size_t i = 0; i < files.n; i++) {
		CFile *f = files.v[i];
		if (f->lib)
			continue;
		for (size_t k = 0; k < f->uses.n; k++) {
			Token *t = f->uses.v[k].tok;
			const char *s = text(f, t);
			const char *to = strmap_get(&rename_, s, t->len);
			if (!to)
				continue;
			if (progdeclares(i, to)) {
				strmap_put(&f->renamed, s, t->len, (void *)to);
				edit(f, t->offset, t->len, to);
			}
		}
	}
	/* the names in the comments of the files they were renamed in */
	for (size_t i = 0; i < files.n; i++) {
		CFile *f = files.v[i];
		if (f->lib || !f->renamed.n)
			continue;
		for (size_t k = 0; k < f->syn->toks.n; k++) {
			Token *t = &f->syn->toks.v[k];
			for (size_t m = 0; m < t->nlead; m++) {
				Trivia *tv = &t->lead[m];
				if (tv->kind != TV_COMMENT)
					continue;
				const char *s = f->src + tv->offset;
				for (size_t j = 1; j < tv->len; j++) {
					if (s[j] != '_' || isword((unsigned char)s[j - 1]))
						continue;
					size_t e = j;
					while (e < tv->len && isword((unsigned char)s[e]))
						e++;
					const char *to = strmap_get(&f->renamed, s + j, e - j);
					if (to)
						edit(f, tv->offset + j, e - j, to);
					j = e;
				}
			}
		}
	}
}

/* builtins declares local, in its procedure, an undeclared identifier
 * named as one of Gcon's built-ins, which in Icon is a local, and
 * reports a declaration that replaces one. */
static void builtins(void) {
	for (size_t i = 0; i < files.n; i++) {
		CFile *f = files.v[i];
		if (f->lib)
			continue;
		for (size_t k = 0; k < f->decls.n; k++) {
			Decl *d = &f->decls.v[k];
			const BuiltinFunc *b = builtin_function(d->name, strlen(d->name));
			if (b && b->gcon)
				note(i, d->tok->offset, false, "%s %s replaces Gcon's built-in function %s, as in Icon", declkind(d->kind), d->name, d->name);
		}
		/* proc -> the names to declare, in order of first use */
		VEC(Node *) procs = {0};
		VEC(StrVec) want = {0};
		for (size_t k = 0; k < f->uses.n; k++) {
			Token *t = f->uses.v[k].tok;
			Node *p = f->uses.v[k].proc;
			const char *s = text(f, t);
			const BuiltinFunc *b = builtin_function(s, t->len);
			if (!b || !b->gcon || strmap_get(&f->macros, s, t->len) || strmap_get(&rename_, s, t->len))
				continue;
			bool declared = progdeclares(i, s);
			if (declared)
				continue;
			size_t pi = 0;
			while (pi < procs.n && procs.v[pi] != p)
				pi++;
			if (pi == procs.n) {
				VPUSH(procs, p);
				VPUSH(want, ((StrVec){0}));
			}
			StrVec *w = &want.v[pi];
			bool had = false;
			for (size_t j = 0; j < w->n; j++)
				had = had || !strcmp(w->v[j], s);
			if (!had) {
				VPUSH(*w, xstrndup(s, t->len));
				if (f->broken)
					note(i, t->offset, true, "%s: Gcon's built-in function undeclared, Icon's implicit local: declare it local", s);
				else if (!f->complete)
					note(i, t->offset, true, "%s: Gcon's built-in function, unless a file not converted declares it; in Icon a local if none does", s);
				else
					note(i, t->offset, false, "%s declared local: Icon's implicit local, but Gcon's built-in function undeclared", s);
			}
		}
		for (size_t pi = 0; f->complete && !f->broken && pi < procs.n; pi++) {
			Node *p = procs.v[pi];
			Token *hdr = p->proc.semi ? p->proc.semi : p->proc.rparen;
			Token *t = hdr + 1;
			Buf decl = {0};
			bufputs(&decl, "local ");
			for (size_t j = 0; j < want.v[pi].n; j++)
				bufprintf(&decl, "%s%s", j ? ", " : "", want.v[pi].v[j]);
			bool ownline = false; /* in a build, every line kept: never */
			for (size_t k = 0; k < t->nlead; k++)
				ownline = !progmode && (ownline || t->lead[k].kind == TV_NEWLINE);
			if (!ownline) {
				bufputs(&decl, "; ");
				edit(f, t->offset, 0, decl.b);
			} else {
				size_t a = t->offset;
				while (a > 0 && (f->src[a - 1] == ' ' || f->src[a - 1] == '\t'))
					a--;
				Buf ins = {0};
				bufadd(&ins, f->src + a, t->offset - a);
				if (t->kind == T_END)
					bufputs(&ins, "   ");
				bufputs(&ins, decl.b);
				bufputc(&ins, '\n');
				edit(f, a, 0, ins.b);
			}
		}
	}
}

/* with, reserved in Gcon, an identifier in Icon: renamed. */
static void withs(void) {
	char *to = NULL;
	for (size_t i = 0; i < files.n; i++) {
		CFile *f = files.v[i];
		if (f->lib)
			continue;
		size_t first = 0, count = 0;
		for (size_t k = 0; k < f->syn->toks.n; k++) {
			Token *t = &f->syn->toks.v[k];
			if (t->kind != T_IDENT || t->len != 4 || memcmp(f->src + t->offset, "with", 4))
				continue;
			if (!to)
				to = newname("with", "with_");
			edit(f, t->offset, t->len, to);
			if (!count++)
				first = t->offset;
		}
		if (count)
			note(i, first, false, "with renamed %s: a reserved word in Gcon", to);
	}
}

/* ---- Output ---- */

static int cmpedit(const void *a, const void *b) {
	const Edit *x = a, *y = b;
	if (x->off != y->off)
		return x->off < y->off ? -1 : 1;
	/* insertions first, then the longest: what it covers is skipped */
	if ((x->len != 0) != (y->len != 0))
		return x->len != 0 ? 1 : -1;
	return x->len > y->len ? -1 : x->len < y->len;
}

static int cmpnote(const void *a, const void *b) {
	const Note *x = a, *y = b;
	if (x->file != y->file)
		return x->file < y->file ? -1 : 1;
	return x->off < y->off ? -1 : x->off > y->off;
}

static bool mkdirs(const char *dir) {
	char *p = xstrndup(dir, strlen(dir));
	for (char *s = p + 1;; s++) {
		if (*s == '/' || !*s) {
			char c = *s;
			*s = 0;
			if (mkdir(p, 0777) != 0 && errno != EEXIST) {
				free(p);
				return false;
			}
			if (!c)
				break;
			*s = c;
		}
	}
	free(p);
	return true;
}

static Buf convert(CFile *f) {
	if (f->edits.n)
		qsort(f->edits.v, f->edits.n, sizeof *f->edits.v, cmpedit);
	Buf b = {0};
	size_t at = 0;
	for (size_t i = 0; i < f->edits.n; i++) {
		Edit *e = &f->edits.v[i];
		if (e->off < at)
			continue; /* overlaps one made already */
		bufadd(&b, f->src + at, e->off - at);
		bufputs(&b, e->text);
		at = e->off + e->len;
	}
	bufadd(&b, f->src + at, f->n - at);
	return b;
}

static void output(CFile *f) {
	Buf b = convert(f);
	if (dryrun)
		return;
	if (!force && exists(f->out)) {
		fail("%s: exists (gcon cvt -f overwrites)", f->out);
		return;
	}
	char *dir = dirof(f->out);
	if (!mkdirs(dir)) {
		fail("mkdir %s: %s", dir, errtext(errno));
		return;
	}
	FILE *fp = fopen(f->out, "wb");
	if (!fp || fwrite(b.b, 1, b.n, fp) != b.n || fclose(fp) != 0) {
		fail("write %s: %s", f->out, errtext(errno));
		return;
	}
}

/* ---- Inputs ---- */

static const char *odir;

static char *outpath(const char *path, const char *rel) {
	Buf b = {0};
	if (odir) {
		bufputs(&b, odir);
		bufputc(&b, '/');
		bufputs(&b, rel);
	} else
		bufputs(&b, path);
	b.n -= 4;
	bufputs(&b, ".gcn");
	return b.b;
}

static void input(const char *path, const char *rel) {
	long i = addfile(path, false);
	if (i < 0)
		return;
	CFile *f = files.v[i];
	if (f->out)
		return; /* named twice */
	f->out = outpath(path, rel);
	for (size_t k = 0; k < (size_t)i; k++)
		if (files.v[k]->out && !strcmp(files.v[k]->out, f->out))
			fail("%s and %s would both be written as %s", files.v[k]->path, path, f->out);
}

static int cmpname(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

/* walk adds root's .icn files, depth first in lexical order, as gcon
 * fmt walks, without recursion. */
static void walk(const char *root) {
	size_t rn = strlen(root);
	while (rn > 1 && root[rn - 1] == '/')
		rn--;
	VEC(char *) stk = {0};
	VPUSH(stk, xstrndup(root, rn));
	while (stk.n) {
		char *p = stk.v[--stk.n];
		struct stat st;
		if (lstat(p, &st) != 0) {
			fail("lstat %s: %s", p, errtext(errno));
			continue;
		}
		if (!S_ISDIR(st.st_mode)) {
			if (hassuffix(p, strlen(p), ".icn") && S_ISREG(st.st_mode))
				input(p, p + rn + 1);
			continue;
		}
		DIR *d = opendir(p);
		if (!d) {
			fail("open %s: %s", p, errtext(errno));
			continue;
		}
		VEC(char *) ns = {0};
		struct dirent *e;
		while ((e = readdir(d)))
			if (e->d_name[0] != '.')
				VPUSH(ns, xstrndup(e->d_name, strlen(e->d_name)));
		closedir(d);
		if (ns.n)
			qsort(ns.v, ns.n, sizeof *ns.v, cmpname);
		for (size_t i = ns.n; i-- > 0;) {
			Buf c = {0};
			bufprintf(&c, "%s/%s", p, ns.v[i]);
			VPUSH(stk, c.b);
		}
	}
}

int cvt_main(int argc, char **argv, const Config *c) {
	cfg = c;
	int i = 1;
	for (; i < argc; i++) {
		const char *a = argv[i];
		if (a[0] != '-' || !a[1])
			break;
		if (!strcmp(a, "--")) {
			i++;
			break;
		}
		const char *name = a + 1 + (a[1] == '-');
		const char *eq = strchr(name, '=');
		size_t nl = eq ? (size_t)(eq - name) : strlen(name);
		if (help_isflag(a))
			help_page("cvt");
		if (nl == 1 && name[0] == 'n' && !eq)
			dryrun = true;
		else if (nl == 1 && name[0] == 'f' && !eq)
			force = true;
		else if (nl == 1 && name[0] == 'o') {
			if (eq)
				odir = eq + 1;
			else if (i + 1 < argc)
				odir = argv[++i];
			else {
				fprintf(stderr, "flag needs an argument: -o\n");
				help_usage("cvt");
			}
		} else {
			fprintf(stderr, "flag provided but not defined: -%.*s\n", (int)nl, name);
			help_usage("cvt");
		}
	}
	if (i == argc)
		help_usage("cvt");
	for (; i < argc; i++) {
		struct stat st;
		if (stat(argv[i], &st) != 0) {
			fail("stat %s: %s", argv[i], errtext(errno));
			continue;
		}
		if (S_ISDIR(st.st_mode))
			walk(argv[i]);
		else if (!hassuffix(argv[i], strlen(argv[i]), ".icn"))
			fail("%s: not an Icon file: gcon cvt reads Icon 9.5 source, .icn files", argv[i]);
		else
			input(argv[i], baseof(argv[i]));
	}
	size_t nset = files.n;
	/* a file that does not parse whole, a fragment or one whose
	 * $ifdef branches read together are not Icon, is converted by its
	 * tokens: what needs its structure is reported, not made */
	for (size_t k = 0; k < nset; k++) {
		CFile *f = files.v[k];
		if (!f->syn->errs.n)
			continue;
		f->broken = true;
		note(k, f->syn->errs.v[0].offset, true, "not parsed whole (%s): a fragment, or $ifdef branches read together? converted by its tokens only",
		     f->syn->errs.v[0].msg);
	}
	if (status)
		return status;
	/* the files linked, the library's among them, transitively */
	for (size_t k = 0; k < files.n; k++)
		links(k);
	for (size_t k = 0; k < files.n; k++)
		scan(files.v[k]);
	for (size_t k = 0; k < nset; k++)
		directives(k);
	for (size_t k = 0; k < files.n; k++)
		reach(k);
	withs();
	shared();
	builtins();
	if (notes.n)
		qsort(notes.v, notes.n, sizeof *notes.v, cmpnote);
	bool check = false;
	for (size_t k = 0; k < notes.n; k++) {
		CFile *f = files.v[notes.v[k].file];
		printf("%s:%d: %s\n", f->path, line(f, notes.v[k].off), notes.v[k].msg);
		check = check || notes.v[k].check;
	}
	for (size_t k = 0; k < nset; k++)
		output(files.v[k]);
	if (status)
		return status;
	return check ? 1 : 0;
}
/* ---- A program, for gcon build and gcon run of Icon 9.5 ----
 *
 * cvt_program converts a whole program in memory (design.md, "Decision
 * (Sean, 2026-12-05): Gcon builds Icon 9.5 through gcon cvt"): its main
 * file, the .icn files it links and $includes, transitively, found as
 * icont finds them (the name as given, then each directory of the
 * library path, or of the include path); Gcon's library for the rest.
 * Every line stays where it was, so that errors, &line and tracebacks
 * name the Icon source. What needs a person is the build's error. */

/* progcands is name with ext, as given, then by its last component in
 * each of dirs: the files found, in that order. */
static StrVec progcands(const char *name, size_t n, const char *ext, const StrVec *dirs) {
	StrVec c = {0};
	Buf b = {0};
	bufadd(&b, name, n);
	bufputs(&b, ext);
	if (exists(b.b))
		VPUSH(c, xstrndup(b.b, b.n));
	const char *base = name + n;
	while (base > name && base[-1] != '/')
		base--;
	for (size_t i = 0; i < dirs->n; i++) {
		b.n = 0;
		bufputs(&b, dirs->v[i]);
		bufputc(&b, '/');
		bufadd(&b, base, (size_t)(name + n - base));
		bufputs(&b, ext);
		if (exists(b.b))
			VPUSH(c, xstrndup(b.b, b.n));
	}
	free(b.b);
	return c;
}

static char *progfind(const char *name, size_t n, const char *ext, const StrVec *dirs) {
	StrVec c = progcands(name, n, ext, dirs);
	return c.n ? (char *)c.v[0] : NULL;
}

static bool declaresmain(CFile *f) {
	for (size_t i = 0; i < f->syn->decls.n; i++) {
		Node *d = f->syn->decls.v[i];
		if (d->kind == N_PROC && d->proc.name && d->proc.name->len == 4 && !memcmp(f->src + d->proc.name->offset, "main", 4))
			return true;
	}
	return false;
}

/* proglink is the Icon 9.5 file "link name" names, as the build finds
 * it: the first .icn file found that does not declare main (icont
 * passes over a program, never translated to ucode), each one tried
 * added to the set; -1 if none. */
static long proglink(const char *name) {
	StrVec lp = cfg_libpath(cfg);
	StrVec c = progcands(name, strlen(name), ".icn", &lp);
	for (size_t i = 0; i < c.n; i++) {
		long k = addfile(c.v[i], false);
		if (k < 0)
			continue;
		if (!files.v[k]->out)
			files.v[k]->out = "";
		if (!declaresmain(files.v[k]))
			return k;
	}
	return -1;
}
/* linkname is the file a link token t names, its quotes removed. */
static char *linkname(CFile *f, Token *t) {
	const char *s = f->src + t->offset;
	size_t n = t->len;
	if (n >= 2 && s[0] == '"')
		s++, n -= 2;
	return xstrndup(s, n);
}

/* progfile adds the Icon 9.5 file at path to the program's set. */
static void progfile(const char *path) {
	long i = addfile(path, false);
	if (i >= 0 && !files.v[i]->out)
		files.v[i]->out = "";
}

/* collect adds to the set the .icn files the set's files link and
 * include, transitively. */
static void collect(void) {
	StrVec inc = cfg_includepath(cfg);
	for (size_t k = 0; k < files.n; k++) {
		CFile *f = files.v[k];
		for (size_t i = 0; i < f->syn->decls.n; i++) {
			Node *d = f->syn->decls.v[i];
			if (d->kind != N_LINK)
				continue;
			for (size_t j = 0; j < d->link.files.elems.n; j++) {
				Token *t = d->link.files.elems.v[j];
				if (!t)
					continue;
				char *name = linkname(f, t);
				proglink(name);
			}
		}
		for (size_t i = 0; i < f->syn->toks.n; i++) {
			Token *t = &f->syn->toks.v[i];
			for (size_t j = 0; j < t->nlead; j++) {
				Trivia *tv = &t->lead[j];
				if (tv->kind != TV_DIRECTIVE)
					continue;
				const char *s = f->src + tv->offset;
				Directive d = directive(s, tv->len);
				if (!isdir(d, "include") || !hassuffix(s + d.arg, d.argn, ".icn"))
					continue;
				char *p = progfind(s + d.arg, d.argn, "", &inc);
				if (p)
					progfile(p);
			}
		}
	}
}

/* The converted texts, by absolute path. */
static StrMap progtexts;

static bool progsource(void *ctx, const char *path, const char **data, size_t *n) {
	(void)ctx;
	char *abs = pathabs(path);
	CvtText *t = strmap_get(&progtexts, abs, strlen(abs));
	free(abs);
	if (!t)
		return false;
	*data = t->s, *n = t->n;
	return true;
}

bool cvt_program(const char *path, const Config *c, CvtSource *src, StrVec *errs) {
	cfg = c;
	progmode = dryrun = true;
	input(path, baseof(path));
	if (status) {
		Buf m = {0};
		bufprintf(&m, "open %s: cannot read", path);
		VPUSH(*errs, m.b);
		return false;
	}
	collect();
	size_t nset = files.n;
	for (size_t k = 0; k < nset; k++)
		files.v[k]->broken = files.v[k]->syn->errs.n > 0;
	for (size_t k = 0; k < files.n; k++)
		links(k);
	for (size_t k = 0; k < files.n; k++)
		scan(files.v[k]);
	for (size_t k = 0; k < nset; k++)
		directives(k);
	for (size_t k = 0; k < files.n; k++)
		reach(k);
	withs();
	shared();
	builtins();
	if (notes.n)
		qsort(notes.v, notes.n, sizeof *notes.v, cmpnote);
	for (size_t k = 0; k < notes.n; k++) {
		if (!notes.v[k].check)
			continue;
		CFile *f = files.v[notes.v[k].file];
		Buf m = {0};
		/* as the build names it: the main file as given, another by its name */
		bufprintf(&m, "File %s; Line %d # %s (gcon cvt)", notes.v[k].file ? baseof(f->path) : f->path, line(f, notes.v[k].off), notes.v[k].msg);
		VPUSH(*errs, m.b);
	}
	for (size_t k = 0; k < nset; k++) {
		CvtText *t = xcalloc(1, sizeof *t);
		Buf b = convert(files.v[k]);
		t->s = b.b ? b.b : "";
		t->n = b.n;
		strmap_put(&progtexts, files.v[k]->abs, strlen(files.v[k]->abs), t);
	}
	src->source = progsource;
	src->ctx = NULL;
	return errs->n == 0;
}
