/*
 * native.h: what C generated from a Gcon program (self/cgen.gcn) calls
 * in gcon-vm's runtime (design/design.md, "a native back end through
 * C"). A native program is its procedures as C functions, each
 * Frame *(Frame *f), and the built program it was generated from, which
 * native_main loads as gcon-vm loads a file, then runs with each
 * procedure's code replaced by its function.
 */
#ifndef GCON_NATIVE_H
#define GCON_NATIVE_H

#include "vm.h"

#include <math.h>
#include <stdlib.h>

typedef Frame *(*NativeFn)(Frame *f);

/* nderef is deref with the variables of structures inline too: a
 * record's field and a list's element, read without a call. */
static inline Value nderef(Value v) {
	switch (VKIND(v)) {
	case KRef:
		return *(Value *)v.w.p;
	case KField:
		return ((Record *)v.w.p)->f[VN(v)];
	case KListElem: {
		List *l = v.w.p;
		return (int64_t)VN(v) < l->n ? *list_at(l, (int64_t)VN(v)) : NULLV;
	}
	}
	return isvar(v) ? derefvar(v) : v;
}

/* Instructions not done inline: interp.c, as its loop does them. Each
 * sets f->pc to where f goes on, or returns another frame to run. */
Frame *nat_oper(Frame *f, Instr *in);
Frame *nat_assign(Frame *f, Instr *in);
Frame *nat_call(Frame *f, Instr *in);
Frame *nat_resume(Frame *f, Instr *in);
Frame *nat_return(Frame *f, Instr *in);
Frame *nat_fail(Frame *f);
Frame *nat_suspend(Frame *f, Instr *in);
Frame *nat_activate(Frame *f, Instr *in);
Frame *nat_coret(Frame *f, Instr *in);
Frame *nat_cofail(void);
void nat_create(Frame *f, Instr *in);
void nat_scanenter(Frame *f, Instr *in);
void nat_scanswap(Frame *f, Instr *in);

/* native_main runs the encoded program prog (n bytes), whose procedures,
 * in its order, are fns; argv[0] is the program's name. */
int native_main(const unsigned char *prog, size_t n, NativeFn *fns, int nfns, int argc, char **argv);

#endif
