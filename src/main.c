/*
 * gcon runs Gcon programs (the Go reference's cmd/gcon).
 *
 *	gcon run file [args...]        run Gcon source, or a built program
 *	gcon build [-o out] file.gcn   build a program: an executable file
 *	gcon dis file                  list the VM code of source or a built program
 *	gcon fmt [-l] [-w] [-d] [path ...]
 *	                               format Gcon source
 *	gcon lsp [-log file] [-docs dir]
 *	                               the language server
 *	gcon vet [-icon95] file.gcn ...
 *	                               report likely mistakes (-icon95: and
 *	                               what is not Icon 9.5)
 *	gcon cvt [-n] [-f] [-o dir] path ...
 *	                               Icon 9.5 source to Gcon (cvt.c)
 *	gcon env                       print gcon's root and library search paths
 *	gcon version                   print gcon's version
 *	gcon help [command | topic]    the manual (help.c, src/help)
 *	gcon doc [flags] [name]        the documentation (doc.c, doc/)
 *
 * Programs run on gcon-vm, the root's (libexec/gcon-vm) or $GCONVM's.
 */
#include "cvt.h"
#include "doc.h"
#include "driver.h"
#include "format.h"
#include "help.h"
#include "ipp.h"
#include "lsp.h"
#include "vet.h"

#include <errno.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Root root;

static Config config(void) {
	Config c = {.root = root.dir};
	return c;
}

/* vm returns the gcon-vm to use, or reports why there is none. */
static const char *vm(void) {
	const char *from;
	const char *p = findvm(root.dir, &from);
	if (!p) {
		fprintf(stderr, "gcon: no gcon-vm: none in the root's libexec, and GCONVM is not set; see gcon env\n");
		exit(1);
	}
	return p;
}

/* build writes the built program, by default named as icont names its
 * output: the main file's name without ".gcn", in the current
 * directory. Flags are parsed as Go's flag package parses them. */
static int build(int argc, char **argv) {
	const char *out = NULL;
	bool nographics = false;
	bool infer = false;
	int i = 0;
	for (; i < argc; i++) {
		char *a = argv[i];
		if (a[0] != '-' || !a[1])
			break;
		if (!strcmp(a, "--")) {
			i++;
			break;
		}
		char *name = a + 1 + (a[1] == '-');
		char *eq = strchr(name, '=');
		size_t nl = eq ? (size_t)(eq - name) : strlen(name);
		if ((nl == 1 && name[0] == 'h') || (nl == 4 && !strncmp(name, "help", 4)))
			help_page("build");
		if (nl == 10 && !strncmp(name, "nographics", 10) && !eq) {
			nographics = true;
			continue;
		}
		if (nl == 5 && !strncmp(name, "infer", 5) && !eq) { /* hidden: the branch infer's report */
			infer = true;
			continue;
		}
		if (nl != 1 || name[0] != 'o') {
			fprintf(stderr, "flag provided but not defined: -%.*s\n", (int)nl, name);
			help_usage("build");
		}
		if (eq)
			out = eq + 1;
		else if (i + 1 < argc)
			out = argv[++i];
		else {
			fprintf(stderr, "flag needs an argument: -o\n");
			help_usage("build");
		}
	}
	if (argc - i != 1)
		help_usage("build");
	const char *src = argv[i];
	if (!out) {
		const char *base = strrchr(src, '/');
		base = base ? base + 1 : src;
		size_t n = strlen(base);
		if (n < 4 || (strcmp(base + n - 4, ".gcn") && strcmp(base + n - 4, ".icn"))) {
			fprintf(stderr, "%s: not a Gcon file: Gcon reads .gcn files, and whole programs of Icon 9.5 from .icn files\n", src);
			return 2;
		}
		out = xstrndup(base, n - 4);
	}
	Config c = config();
	c.nographics = nographics;
	if (infer) {
		Buf b = {0};
		bufprintf(&b, "%s.infer", out);
		c.infer = b.b;
	}
	StrVec errs = {0};
	if (!buildfile(src, out, executable(), &c, &errs)) {
		report(&errs, &c);
		return 1;
	}
	return 0;
}

/* frontinfo is vet's resolver for a program the driver translated. */
static SemaInfo *frontinfo(void *ctx, SemaFile *f) {
	Front *fe = ctx;
	for (size_t i = 0; i < fe->n; i++)
		if (fe->files[i].info->file == f)
			return fe->files[i].info;
	return NULL;
}

/* frontlink is vet's link resolver for a program the driver translated:
 * what front_end recorded for the link declaration's token. */
static VetLinkKind frontlink(void *ctx, SemaInfo *from, Token *name) {
	(void)from;
	Front *fe = ctx;
	for (size_t i = 0; i < fe->nlinks; i++)
		if (fe->links[i].tok == name)
			return (VetLinkKind)fe->links[i].kind;
	return VetLinkOther;
}

/* A program's files' links, transitively, for vet's check of globals
 * declared in two files. */
typedef struct Related {
	Front *fe;
	bool *reach; /* reach[i * n + j]: file i links file j, transitively */
} Related;

static size_t fileindex(Front *fe, SemaFile *f) {
	for (size_t i = 0; i < fe->n; i++)
		if (fe->files[i].info->file == f)
			return i;
	return fe->n;
}

/* related: one file links the other, or the two declarations are one
 * file's, which both include */
static bool related(void *ctx, SemaFile *a, Token *ta, SemaFile *b, Token *tb) {
	Related *r = ctx;
	size_t n = r->fe->n, i = fileindex(r->fe, a), j = fileindex(r->fe, b);
	if (i == n || j == n || r->reach[i * n + j] || r->reach[j * n + i])
		return true;
	const char *fa, *fb;
	long la, lb;
	ipp_locate(r->fe->files[i].map, ta->offset, &fa, &la);
	ipp_locate(r->fe->files[j].map, tb->offset, &fb, &lb);
	(void)la, (void)lb;
	return !strcmp(fa, fb); /* one source file: both from its $include */
}

/* links: file a links file b, directly or through others */
static bool links(void *ctx, SemaFile *a, SemaFile *b) {
	Related *r = ctx;
	size_t n = r->fe->n, i = fileindex(r->fe, a), j = fileindex(r->fe, b);
	return i < n && j < n && r->reach[i * n + j];
}

static Related relations(Front *fe) {
	size_t n = fe->n;
	Related r = {fe, xcalloc(n * n + 1, 1)};
	for (size_t i = 0; i < n; i++) {
		/* from i, depth first */
		size_t *stk = xcalloc(n + 1, sizeof *stk), sp = 0;
		stk[sp++] = i;
		while (sp) {
			size_t x = stk[--sp];
			for (size_t k = 0; k < fe->nlinkedges; k++) {
				size_t y = fe->linkto[k];
				if (fe->linkfrom[k] == x && !r.reach[i * n + y]) {
					r.reach[i * n + y] = true;
					stk[sp++] = y;
				}
			}
		}
		free(stk);
	}
	return r;
}

/* inlib reports whether path is in the root's library. */
static bool inlib(const char *path) {
	if (!root.dir)
		return false;
	char *lib = pathjoin(root.dir, "lib");
	char *ap = pathabs(path);
	size_t n = strlen(lib);
	return !strncmp(ap, lib, n) && ap[n] == '/';
}

/* vet: gcon vet [-icon95] file.gcn ...: each file as a program, with
 * the files it links; findings in files outside the root's library are
 * reported as "file:line: message". Exit status 1 if there are any, 2
 * if a program cannot be translated. */
static int vet(int argc, char **argv) {
	VetOptions opts = {0};
	int i = 0;
	for (; i < argc; i++) {
		char *a = argv[i];
		if (a[0] != '-' || !a[1])
			break;
		if (!strcmp(a, "--")) {
			i++;
			break;
		}
		char *name = a + 1 + (a[1] == '-');
		if (!strcmp(name, "h") || !strcmp(name, "help"))
			help_page("vet");
		if (strcmp(name, "icon95")) {
			fprintf(stderr, "flag provided but not defined: -%s\n", name);
			help_usage("vet");
		}
		opts.icon95 = true;
	}
	if (i == argc)
		help_usage("vet");
	Config c = config();
	int status = 0;
	bool found = false;
	/* the files named share what they link: a finding is printed once, though
	   each program that reaches its file finds it again */
	StrMap seen = {0};
	Buf line = {0};
	/* first every program's files, by absolute path: a file named is a root
	   unless another file named has it in its program, and it has not
	   that file in its own (a module named beside its program is vetted
	   in the program, not as one: a name declared by a file it does not
	   link is no mistake) */
	int nargs = argc - i;
	Front **fes = xmalloc(sizeof *fes * (size_t)(nargs ? nargs : 1));
	StrMap *files = xmalloc(sizeof *files * (size_t)(nargs ? nargs : 1));
	char **absp = xmalloc(sizeof *absp * (size_t)(nargs ? nargs : 1));
	for (int a = 0; a < nargs; a++, i++) {
		fes[a] = NULL;
		files[a] = (StrMap){0};
		absp[a] = pathabs(argv[i]);
		const char *path = argv[i];
		size_t pl = strlen(path);
		if (pl > 4 && !strcmp(path + pl - 4, ".icn")) { /* Gcon builds 9.5 but does not vet it */
			fprintf(stderr, "gcon vet: %s: not a Gcon file: gcon vet checks .gcn files (Gcon builds and runs Icon 9.5, but vets Gcon; gcon cvt converts it)\n", path);
			status = 2;
			continue;
		}
		FILE *fp = fopen(path, "rb");
		if (!fp) {
			fprintf(stderr, "gcon vet: open %s: %s\n", path, strerror(errno));
			status = 2;
			continue;
		}
		Buf src = {0};
		char chunk[65536];
		size_t k;
		while ((k = fread(chunk, 1, sizeof chunk, fp)) > 0)
			bufadd(&src, chunk, k);
		fclose(fp);
		StrVec errs = {0};
		Front *fe = front_end(path, src.b ? src.b : "", src.n, &c, &errs);
		if (!fe) {
			report(&errs, &c);
			status = 2;
			continue;
		}
		fes[a] = fe;
		for (size_t j = 0; j < fe->n; j++) {
			char *p = pathabs(fe->paths[j]);
			strmap_put(&files[a], p, strlen(p), fe);
			free(p);
		}
	}
	for (int a = 0; a < nargs; a++) {
		Front *fe = fes[a];
		if (!fe)
			continue;
		bool root = true;
		for (int b = 0; b < nargs && root; b++)
			if (b != a && fes[b] && strmap_get(&files[b], absp[a], strlen(absp[a])) &&
			    !strmap_get(&files[a], absp[b], strlen(absp[b])))
				root = false;
		if (!root)
			continue;
		Related rel = relations(fe);
		for (size_t j = 0; j < fe->n; j++) {
			if (inlib(fe->paths[j]))
				continue;
			VetFindings out = {0};
			opts.link = frontlink, opts.linkctx = fe;
			opts.related = related, opts.links = links, opts.relatedctx = &rel;
			opts.libdir = c.root ? pathjoin(c.root, "lib/gcon") : NULL;
			vet_file(fe->prog, fe->files[j].info, frontinfo, fe, opts, &out);
			for (size_t m = 0; m < out.n; m++) {
				const char *file;
				long ln;
				ipp_locate(fe->files[j].map, out.v[m].offset, &file, &ln);
				line.n = 0;
				bufprintf(&line, "%s:%ld: %s\n", file, ln, out.v[m].msg);
				if (!strmap_get(&seen, line.b, line.n)) {
					strmap_put(&seen, line.b, line.n, &seen);
					fputs(line.b, stdout);
				}
				found = found || !out.v[m].doc; /* a doc comment's warning: not a mistake */
			}
		}
	}
	strmap_free(&seen);
	free(line.b);
	if (status)
		return status;
	return found ? 1 : 0;
}

/* sq quotes s for sh. */
static void sq(const char *s) {
	putchar('\'');
	for (; *s; s++) {
		if (*s == '\'')
			fputs("'\\''", stdout);
		else
			putchar(*s);
	}
	putchar('\'');
}

static void var(const char *name, const char *val) {
	printf("%s=", name);
	sq(val ? val : "");
	putchar('\n');
}

static void joined(const char *name, StrVec v) {
	Buf b = {0};
	bufputc(&b, '.');
	for (size_t i = 0; i < v.n; i++) {
		bufputc(&b, ':');
		bufputs(&b, v.v[i]);
	}
	var(name, b.b);
}

/* env prints gcon's root and search paths, as go env prints Go's, in a
 * form sh can read. */
static void env(void) {
	Config c = config();
	var("GCONROOT", root.dir);
	var("GCONROOTFROM", root.source);
	var("IPATH", getenv("IPATH"));
	var("LPATH", getenv("LPATH"));
	joined("GCONLINKPATH", cfg_libpath(&c));
	joined("GCONINCLUDEPATH", cfg_includepath(&c));
	const char *from;
	const char *p = findvm(root.dir, &from);
	var("GCONVM", p);
	var("GCONVMFROM", from);
	var("GCONVERSION", GCON_VERSION);
}

int main(int argc, char **argv) {
	if (argc > 0 && argv[0] && *argv[0])
		gcon_argv0 = argv[0];
	if (argc < 2)
		help_overview();
	const char *cmd = argv[1];
	if (!strcmp(cmd, "help"))
		return help_main(argc - 1, argv + 1);
	root = root_find();
	Config c = config();
	if (!strcmp(cmd, "run")) {
		/* flags before the file, as Go's; everything after it is the
		 * program's */
		int i = 2;
		for (; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {
			const char *name = argv[i] + 1 + (argv[i][1] == '-');
			if (help_isflag(argv[i]))
				help_page("run");
			if (!strcmp(argv[i], "--")) {
				i++;
				break;
			}
			if (strcmp(name, "nographics")) {
				fprintf(stderr, "flag provided but not defined: -%s\n", name);
				help_usage("run");
			}
			c.nographics = true;
		}
		if (i >= argc)
			help_usage("run");
		return execvm(vm(), argv[i], argv + i + 1, argc - i - 1, false, &c);
	}
	if (!strcmp(cmd, "build"))
		return build(argc - 2, argv + 2);
	if (!strcmp(cmd, "dis")) {
		if (argc == 3 && help_isflag(argv[2]))
			help_page("dis");
		if (argc != 3)
			help_usage("dis");
		return execvm(vm(), argv[2], NULL, 0, true, &c);
	}
	if (!strcmp(cmd, "doc"))
		return doc_main(argc - 1, argv + 1);
	if (!strcmp(cmd, "lsp"))
		return lsp_main(argc - 1, argv + 1);
	if (!strcmp(cmd, "vet"))
		return vet(argc - 2, argv + 2);
	if (!strcmp(cmd, "cvt"))
		return cvt_main(argc - 1, argv + 1, &c);
	if (!strcmp(cmd, "fmt"))
		return format_main(argc - 1, argv + 1);
	if (!strcmp(cmd, "env") || !strcmp(cmd, "version")) {
		if (argc == 3 && help_isflag(argv[2]))
			help_page(cmd);
		if (argc != 2)
			help_usage(cmd);
		if (!strcmp(cmd, "env"))
			env();
		else
			printf("gcon %s\n", GCON_VERSION);
		return 0;
	}
	fprintf(stderr, "gcon %s: unknown command\nRun 'gcon help' for usage.\n", cmd);
	return 2;
}
