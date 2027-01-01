/*
 * gcon-vm: the virtual machine for gcon's bytecode (design/design.md).
 * It loads a built program and runs it, or lists it.
 */
#include "vm.h"
#include "gfx.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(void) {
	fputs("usage: gcon-vm [-progname name] program [argument ...]\n"
	      "       gcon-vm -dis program\n"
	      "       gcon-vm -version\n"
	      "a program is a file, or -fd N: an open descriptor\n",
	      stderr);
	exit(2);
}

/* readfile returns the contents of path, or, where fd >= 0, of the open
 * descriptor fd from its offset; or NULL with errno set. */
static uint8_t *readfile(const char *path, int fd, size_t *np) {
	FILE *f = fd >= 0 ? fdopen(fd, "rb") : fopen(path, "rb");
	if (f == NULL)
		return NULL;
	Buf b = {0};
	char chunk[65536];
	size_t n;
	while ((n = fread(chunk, 1, sizeof chunk, f)) > 0)
		bufadd(&b, chunk, n);
	int err = ferror(f) ? errno : 0;
	fclose(f);
	if (err) {
		free(b.b);
		errno = err;
		return NULL;
	}
	*np = b.n;
	return b.b ? (uint8_t *)b.b : xmalloc(1);
}

/* load returns the program in the file path (or the descriptor fd, where
 * fd >= 0, path naming it), a built program or an encoded one, or reports
 * why not and exits. */
static Program *load(const char *path, int fd) {
	size_t n, len;
	uint8_t *data = readfile(path, fd, &n);
	if (data == NULL) {
		fprintf(stderr, "gcon-vm: %s: %s\n", path, strerror(errno));
		exit(1);
	}
	const uint8_t *enc = encoded(data, n, &len);
	if (enc == NULL) {
		fprintf(stderr, "%s: not a built Gcon program\n", path);
		exit(1);
	}
	Program *p;
	Buf *err = decode(enc, len, &p);
	if (err) {
		fprintf(stderr, "%s: ", path);
		fwrite(err->b, 1, err->n, stderr);
		fputc('\n', stderr);
		exit(1);
	}
	return p; /* data stays: the program's strings point into it */
}

/* loadarg loads the program argv[*i] names, a path or -fd N, and steps
 * *i past it; NULL if there is none. gcon run passes a translated program
 * as -fd N, a temporary file deleted at once and inherited across the
 * exec: no path needed, so no /dev/fd (Haiku has none). */
static Program *loadarg(int argc, char **argv, int *i, const char **name) {
	if (*i >= argc)
		return NULL;
	if (strcmp(argv[*i], "-fd") == 0) {
		if (*i + 1 >= argc)
			return NULL;
		char *end;
		errno = 0;
		long fd = strtol(argv[*i + 1], &end, 10);
		if (errno || end == argv[*i + 1] || *end || fd < 0 || fd > INT_MAX)
			return NULL;
		*name = argv[*i + 1];
		*i += 2;
		return load(*name, (int)fd);
	}
	if (argv[*i][0] == '-')
		return NULL;
	*name = argv[*i];
	*i += 1;
	return load(*name, -1);
}

/* fpath_root appends the root's lib (gcon-vm is ROOT/libexec/gcon-vm)
 * to FPATH, where the IPL's cfunc.icn finds libcfunc.so, as iconx
 * appends its own bin (imain.r). */
static void fpath_root(void) {
	char self[PATH_MAX];
	if (!selfexe(self))
		return;
	char *s = strrchr(self, '/');
	if (!s)
		return;
	*s = 0; /* ROOT/libexec */
	if (!(s = strrchr(self, '/')))
		return;
	strcpy(s, "/lib"); /* ROOT/lib */
	const char *p = getenv("FPATH");
	Buf b = {0};
	bufprintf(&b, "%s %s", p ? p : ".", self);
	setenv("FPATH", b.b, 1);
}

bool nographics;
bool iconprogram;
const char *versiontext = "Gcon (Icon Language Version 9.5)";

/* language reports whether p's build information records language
 * as its language (gcon writes "Icon 9.5" for a program built from a
 * .icn main file, nothing for a Gcon program). */
static bool language(const Program *p, const char *language) {
	size_t k = strlen(language);
	for (int i = 0; i < p->ninfo; i++)
		if (p->infokeys[i].n == 8 && !memcmp(p->infokeys[i].s, "language", 8))
			return p->infovals[i].n == k && !memcmp(p->infovals[i].s, language, k);
	return false;
}

/* versionof is &version for p: the implementation that built it, named
 * by its build information's first key (gcon, or gicon: the command
 * of ./build.sh --gicon), with its version, and the language: "Gcon
 * v0.14.0 (Icon Language Version 9.5)", "gicon v0.14.0 (Icon Language
 * Version 9.5)" (design/design.md, "Decided (Sean, 2026-12-12): the
 * --gicon root's command is gicon"). A program with neither key, from
 * an older gcon, is Gcon's. */
static char *versionof(const Program *p) {
	const char *name = "Gcon";
	Str v = {0};
	for (int i = 0; i < p->ninfo; i++) {
		Str k = p->infokeys[i];
		if (k.n == 5 && !memcmp(k.s, "gicon", 5))
			name = "gicon", v = p->infovals[i];
		else if (k.n == 4 && !memcmp(k.s, "gcon", 4))
			name = "Gcon", v = p->infovals[i];
	}
	Buf b = {0};
	bufprintf(&b, "%s%s%.*s (Icon Language Version 9.5)", name, v.n ? " " : "", (int)v.n, v.s);
	return b.b;
}

/* withgraphics reports whether p was built with graphics: whether the
 * preprocessor symbols its build information records include
 * _GRAPHICS, which gcon -nographics leaves out. A program without them
 * has graphics. */
static bool withgraphics(const Program *p) {
	static const char sym[] = "_GRAPHICS=1";
	size_t k = sizeof sym - 1;
	for (int i = 0; i < p->ninfo; i++) {
		Str key = p->infokeys[i], v = p->infovals[i];
		if (key.n != 10 || memcmp(key.s, "predefined", 10))
			continue;
		for (size_t j = 0; j + k <= v.n; j++) /* a whole symbol: not _GCON_GRAPHICS */
			if ((j == 0 || v.s[j - 1] == ' ') && !memcmp(v.s + j, sym, k) && (j + k == v.n || v.s[j + k] == ' '))
				return true;
		return false;
	}
	return true;
}

int main(int argc, char **argv) {
	if (argc > 0)
		vm_argv0 = argv[0];
	if (argc == 2 && strcmp(argv[1], "-version") == 0) {
		printf("gcon-vm %s\n", GCONVM_VERSION);
		return 0;
	}
	if (argc >= 3 && strcmp(argv[1], "-dis") == 0) {
		int i = 2;
		const char *name;
		Program *p = loadarg(argc, argv, &i, &name);
		if (p == NULL || i != argc)
			usage();
		Buf b = {0};
		disasm(&b, p);
		fwrite(b.b, 1, b.n, stdout);
		return fflush(stdout) == 0 ? 0 : 1;
	}
	/* Run the program with its arguments. &progname is its name as
	 * given, as iconx's is the icode file's, unless -progname gives
	 * another: gcon run passes a translated program as -fd N, with the
	 * name the source would have when built. */
	const char *progname = NULL, *name;
	int i = 1;
	if (argc >= 3 && strcmp(argv[1], "-progname") == 0) {
		progname = argv[2];
		i = 3;
	}
	fpath_root();
	Program *p = loadarg(argc, argv, &i, &name);
	if (p == NULL)
		usage();
	nographics = !withgraphics(p);
	iconprogram = language(p, "Icon 9.5");
	versiontext = versionof(p);
	builtins_init();
	if (iconprogram)
		icon_arity();
	link_program(p);
	return run_program(p, progname ? progname : name, argc - i, argv + i);
}
