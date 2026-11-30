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
	      "       gcon-vm -version\n",
	      stderr);
	exit(2);
}

/* readfile returns the contents of path, or NULL with errno set. */
static uint8_t *readfile(const char *path, size_t *np) {
	FILE *f = fopen(path, "rb");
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

/* load returns the program in the file path, a built program or an
 * encoded one, or reports why not and exits. */
static Program *load(const char *path) {
	size_t n, len;
	uint8_t *data = readfile(path, &n);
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
	if (argc == 3 && strcmp(argv[1], "-dis") == 0) {
		Program *p = load(argv[2]);
		Buf b = {0};
		disasm(&b, p);
		fwrite(b.b, 1, b.n, stdout);
		return fflush(stdout) == 0 ? 0 : 1;
	}
	/* Run the program with its arguments. &progname is its name as
	 * given, as iconx's is the icode file's, unless -progname gives
	 * another: gcon run passes a translated program as /dev/fd/N, with
	 * the name the source would have when built. */
	const char *progname = NULL;
	int i = 1;
	if (argc >= 3 && strcmp(argv[1], "-progname") == 0) {
		progname = argv[2];
		i = 3;
	}
	if (i < argc && argv[i][0] != '-') {
		fpath_root();
		Program *p = load(argv[i]);
		nographics = !withgraphics(p);
		builtins_init();
		link_program(p);
		return run_program(p, progname ? progname : argv[i], argc - i - 1, argv + i + 1);
	}
	usage();
}
