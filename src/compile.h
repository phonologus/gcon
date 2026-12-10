/*
 * The compiler (the Go reference's internal/compile): resolved syntax
 * trees to a built program (prog.h), by Proebsting's translation of
 * goal-directed evaluation, without recursion (compile.c).
 */
#ifndef GCON_COMPILE_H
#define GCON_COMPILE_H

#include "ipp.h"
#include "prog.h"
#include "sema.h"

/* A file of the program: its resolution, and the preprocessor's map
 * of where its lines came from (NULL: the lines of file->path). */
typedef struct CompileFile {
	SemaInfo *info;
	const PPMap *map;
} CompileFile;

/* compile_program compiles a program whose files (n, in the order of
 * p's) have been resolved. Errors, as "File F; Line N # msg", are added
 * to errs; the program is returned even if there are some. */
Prog *compile_program(Program *p, CompileFile *files, size_t n, StrVec *errs);

/* compile_optimise is the compiler's last pass over a procedure's linked
 * code (unreachable code and dead labels dropped, values substituted),
 * for infer.c to run again on code it has changed. */
void compile_optimise(InstrVec *code);

/* compile_jumps gives the labels instruction in may jump to (a setlabel's
 * none: its label is reached by an igoto of its temporary), and
 * compile_falls whether control may go on to the next: the rules
 * optimise's reachability follows, for inferprog.c's flow analysis. */
int compile_jumps(const Instr *in, int32_t t[2]);
bool compile_falls(const Instr *in);

#endif
