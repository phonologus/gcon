/*
 * native.c: a native program's start (native.h): the built program it
 * embeds loaded as gcon-vm's main loads a file, its procedures given
 * their C functions, then run by interp.c's driver for native code.
 */
#include "native.h"
#include "gfx.h"

#include <stdio.h>
#include <string.h>

extern bool native_mode; /* interp.c */

/* As main.c's: built with graphics unless its predefined symbols lack
 * _GRAPHICS (gcon -nographics). */
static bool withgraphics(const Program *p) {
	static const char sym[] = "_GRAPHICS=1";
	size_t k = sizeof sym - 1;
	for (int i = 0; i < p->ninfo; i++) {
		Str key = p->infokeys[i], v = p->infovals[i];
		if (key.n != 10 || memcmp(key.s, "predefined", 10))
			continue;
		for (size_t j = 0; j + k <= v.n; j++)
			if ((j == 0 || v.s[j - 1] == ' ') && !memcmp(v.s + j, sym, k) && (j + k == v.n || v.s[j + k] == ' '))
				return true;
		return false;
	}
	return true;
}

int native_main(const unsigned char *prog, size_t n, NativeFn *fns, int nfns, int argc, char **argv) {
	vm_argv0 = argv[0];
	Program *p;
	Buf *err = decode(prog, n, &p);
	if (err) {
		fprintf(stderr, "%s: ", argv[0]);
		fwrite(err->b, 1, err->n, stderr);
		fputc('\n', stderr);
		return 1;
	}
	if (p->nprocs != nfns) {
		fprintf(stderr, "%s: %d procedures, %d functions\n", argv[0], p->nprocs, nfns);
		return 1;
	}
	nographics = !withgraphics(p);
	builtins_init();
	link_program(p);
	for (int i = 0; i < nfns; i++)
		p->procs[i].native = (void *)fns[i];
	native_mode = true;
	return run_program(p, argv[0], argc - 1, argv + 1);
}
