/*
 * gcon-vm: the virtual machine for gcon's bytecode (design/design.md).
 * Declarations shared by the sources.
 */
#ifndef GCON_VM_H
#define GCON_VM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "format.h"

#define GCONVM_VERSION "0.0.0"

/* util.c */

/* Str is a run of bytes, not NUL-terminated. */
typedef struct Str {
	const char *s;
	size_t n;
} Str;

/* Buf is a growable byte buffer. */
typedef struct Buf {
	char *b;
	size_t n, cap;
} Buf;

void *xmalloc(size_t n);
void *xcalloc(size_t n, size_t size);
void *xrealloc(void *p, size_t n);
void bufadd(Buf *b, const void *p, size_t n);
void bufputc(Buf *b, int c);
void bufputs(Buf *b, const char *s);
void bufstr(Buf *b, Str s);
void bufprintf(Buf *b, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
uint32_t crc32_ieee(const uint8_t *p, size_t n);

/* UTF-8, as Go's unicode/utf8. */
enum { RuneError = 0xFFFD, RuneSelf = 0x80, MaxRune = 0x10FFFF, SurrLo = 0xD800, SurrHi = 0xDFFF };
int32_t utf8decode(const uint8_t *p, size_t n, int *width);
int utf8encode(uint8_t *p, int32_t r);
int32_t utf8decodelast(const uint8_t *p, size_t n, int *width);
bool utf8full(const uint8_t *p, size_t n);
bool isprint_rune(int32_t r); /* Go's strconv.IsPrint */

/* Values: 16 bytes, a header (kind, flags, a 48-bit field) and a word
 * (design/design.md, "Values"). Kinds as gcon's valuecore.go. */
enum Kind {
	KNone, KNull, KInt, KReal, KBig, KString, KCset, KList, KTable, KSet,
	KRecord, KProc, KBuiltin, KRecordType, KCoexp, KFile,
	KRef, KListElem, KField, KSubstr, KVar,
	KFrame, KGen, KScanEnv, KScanEnvBox,
	KExternal, /* a C function's external value (cfunc.c): gcon-vm only */
	KUset,     /* a uset (uset.c) */
	KKset,     /* a kset, a set of strings (kset.c) */
};

typedef struct Value {
	uint64_t h;
	union {
		int64_t i;
		double r;
		void *p;
		const char *s;
	} w;
} Value;

#define VKIND(v) ((int)((v).h & 0xff))
#define VFLAGS(v) ((int)(((v).h >> 8) & 0xff))
#define VN(v) ((v).h >> 16)
#define MKH(k, f, n) ((uint64_t)(k) | (uint64_t)(f) << 8 | (uint64_t)(n) << 16)

/* Cset: a set of the 256 byte values, in bits, as Icon 9.5's. */
typedef struct Cset {
	uint64_t bits[4];
	void *str; /* run time: the cset as a string, once made (a cset never changes) */
} Cset;

/* Uset: the ASCII characters and the non-ASCII bytes in bits, as a
 * cset, and code points from 0x80 in ranges (sorted, disjoint, not
 * adjacent, no surrogates). str comes first after the bits, at the offset
 * a Cset's has, so that the collector marks both alike (gc.c). */
typedef struct Uset {
	uint64_t bits[4];
	void *str; /* run time: the uset as a string, once made */
	int nranges;
	uint32_t (*ranges)[2];
} Uset;
_Static_assert(offsetof(Cset, str) == offsetof(Uset, str), "the collector marks a cset and a uset alike");

/* Big: a large integer, sign and magnitude in base 2^32 digits, least
 * significant first, with no leading zero digits. */
typedef struct Big {
	bool neg;
	int64_t n; /* digits: as many as memory allows, as iconx's */
	uint32_t d[];
} Big;

/* Programs, as gcon's internal/vm/instr.go and value.go. */

typedef struct Operand {
	uint8_t kind;
	int32_t index;
} Operand;

extern const char *const opnames[NumOps];

typedef struct Instr {
	uint8_t op;
	/* Quickening (gcon-jit; interp.c), in what was padding, so that an
	 * Instr is no larger for them (qrec, at the end, makes it 80): what the loop dispatches
	 * on, op or a specialised form of it; the times a guard has
	 * missed; QField's field index. */
	uint8_t qop, qmiss, qfield;
	Operand dst, x;
	int32_t h;
	int32_t nargs;
	int32_t fn; /* index in Program.builtins, or -1 */
	Operand *args;
	void *fnp; /* the Builtin, once linked */
	int32_t l1, l2;
	int32_t line;
	int32_t file; /* 0: the procedure's file; k: its files[k-1] */
	Operand step; /* where the step is (a `with`'s hidden local), or none: bytes */
	uint32_t qrec; /* QField's record type: its address's low 32 bits */
} Instr;
_Static_assert(sizeof(Instr) == 80 || sizeof(void *) != 8, "Instr grew");

typedef struct Proc {
	Str name, file;
	int nparams;
	bool variadic;
	int nlocals;
	int nlocalnames;
	Str *localnames;
	int nstatics;
	int *statics;
	int nfiles;
	Str *files;
	int ntemps;
	int ncode;
	int entry; /* where a call starts: 0, past the gotos (link_program) */
	Instr *code;
} Proc;

typedef struct RecordType {
	Str name;
	int nfields;
	Str *fields;
	int64_t serial; /* the last serial number issued (run time) */
} RecordType;

typedef struct BuiltinRef {
	uint8_t kind;
	Str name;
} BuiltinRef;

typedef struct Program {
	int nbuiltins;
	BuiltinRef *builtins;
	int nrecords;
	RecordType *records;
	int nprocs;
	Proc *procs;
	int nconsts;
	Value *consts;
	int nglobals;
	Value *globals;
	Str *globalnames;
	int64_t main; /* global index of main, or -1 */
	bool *invocable; /* by global; NULL: all */
	int ninfo;
	Str *infokeys, *infovals; /* the build information, sorted by key */
} Program;

/* load.c */
extern const char Magic[8];
const uint8_t *encoded(const uint8_t *data, size_t n, size_t *len);
Buf *decode(const uint8_t *b, size_t n, Program **pp);

/* image.c */
void builtinref(Buf *b, const BuiltinRef *r);
void goquote(Buf *b, const char *s, size_t n);
void quote(Buf *b, const char *s, size_t n, char q);
void quoteutf8(Buf *b, const char *s, size_t n);
void quoteuset(Buf *b, const char *s, size_t n, bool bytes, char q);
void imagecset(Buf *b, const Cset *c);
void imageuset(Buf *b, const Uset *c);
void rtos(Buf *b, double f);
void bigimage(Buf *b, const Big *x);
void constimage(Buf *b, const Program *p, Value v);

/* dis.c */
void disasm(Buf *b, const Program *p);

/* gen_tables.c */
extern const char *const gen_ops[];
extern const int gen_nops;
extern const char *const gen_functions[];
extern const int gen_nfunctions;
extern const uint32_t gen_nonprint[][2];
extern const int gen_nnonprint;

#endif
