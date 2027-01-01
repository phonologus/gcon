/*
 * The interpreter (gcon's vm.go, coexpr.go, errors.go): a loop over the
 * running frame's instructions that never recurses in C for Icon-level
 * control. Procedure call, return, suspension and resumption switch
 * frames; a suspended procedure is a frame held in a temporary of its
 * caller; a co-expression is a chain of frames, and switching
 * co-expressions switches the running chain. A run-time error unwinds
 * to run() by longjmp, which converts it to failure if &error allows,
 * or reports it.
 */
#include "vm.h"
#include "tty.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

VM vm;

/* ---- Errors ---- */

static const struct {
	int num;
	const char *text;
} errors[] = {
	{101, "integer expected or out of range"}, {102, "numeric expected"},
	{103, "string expected"}, {104, "cset expected"}, {105, "file expected"},
	{106, "procedure or integer expected"}, {107, "record expected"},
	{108, "list expected"}, {109, "string or file expected"},
	{110, "string or list expected"}, {111, "variable expected"},
	{112, "invalid type to size operation"}, {113, "invalid type to random operation"},
	{114, "invalid type to subscript operation"}, {115, "structure expected"},
	{116, "invalid type to element generator"}, {117, "missing main procedure"},
	{118, "co-expression expected"}, {119, "set expected"},
	{120, "two csets or two sets expected"}, {121, "function not supported"},
	{122, "set or table expected"}, {123, "invalid type"}, {124, "table expected"},
	{125, "list, record, or set expected"}, {126, "list or record expected"},
	{127, "uset expected"}, {128, "cset and uset mixed"}, /* gcon */
	{131, "external expected"}, {132, "incorrect external type"},
	{133, "invalid external value"}, {134, "malformed external value"},
	{140, "window expected"}, {141, "program terminated by window manager"},
	{142, "attempt to read/write on closed window"}, {143, "malformed event queue"},
	{144, "window system error"}, {145, "bad window attribute"},
	{146, "incorrect number of arguments to drawing function"},
	{147, "window attribute cannot be read or written as requested"},
	{156, "step expected"}, /* gcon: `with` */
	{157, "kset expected under this step"}, /* gcon: a cset or uset test under &graphemes or a user's step */
	{158, "kset expected"}, /* gcon: a kset with another kind of value */
	{159, "process expected"}, /* gcon: kill, and close's "w" */
	{160, "co-expression neither new nor parked"}, {161, "activation of a parked co-expression"},
	{162, "co-expression begun by switch has ended"}, /* gcon: switch */
	{201, "division by zero"}, {202, "remaindering by zero"}, {203, "integer overflow"},
	{204, "real overflow, underflow, or division by zero"}, {205, "invalid value"},
	{206, "negative first argument to real exponentiation"}, {207, "invalid field name"},
	{208, "second and third arguments to map of unequal length"},
	{209, "invalid second argument to open"}, {210, "non-ascending arguments to detab/entab"},
	{211, "by value equal to zero"}, {212, "attempt to read file not open for reading"},
	{213, "attempt to write file not open for writing"}, {214, "input/output error"},
	{215, "attempt to refresh &main"}, {216, "external function not found"},
	{220, "position not on a boundary"}, /* gcon: a step's */
	{221, "step does not segment the string"}, /* gcon: a user's step */
	{300, "interrupted"}, {301, "evaluation stack overflow"}, {302, "memory violation"},
	{303, "inadequate space for evaluation stack"}, {304, "inadequate space in qualifier list"},
	{305, "inadequate space for static allocation"}, {306, "inadequate space in string region"},
	{307, "inadequate space in block region"}, {308, "system stack overflow in co-expression"},
	{402, "program not compiled with debugging option"}, {500, "program malfunction"},
	{600, "vidget usage error"},
};

/* gconerror reports whether num is one of Gcon's own run-time errors,
 * which Icon 9.5 has not: an Icon 9.5 program sees no text for it, as
 * under iconx (iconprogram). */
static bool gconerror(int num) {
	return num == 127 || num == 128 || (num >= 156 && num <= 162) || num == 220 || num == 221;
}

const char *errtext(int num) {
	if (iconprogram && gconerror(num))
		return "";
	for (size_t i = 0; i < sizeof errors / sizeof errors[0]; i++)
		if (errors[i].num == num)
			return errors[i].text;
	return "";
}

static _Noreturn void raise_(int num, Value v, bool has, bool fatal) {
	vm.rerrnum = num;
	vm.rerrval = v;
	vm.rerrhas = has;
	vm.rerrfatal = fatal;
	longjmp(vm.jmp, 1);
}

void runerr(int num) { raise_(num, NONE, false, false); }
void runerrv(int num, Value v) { raise_(num, v, true, false); }
void runerr_fatal(int num) { raise_(num, NONE, false, true); }

void vm_exit(int code) {
	tty_restore();
	if (vm.co)
		termdump();
	files_flush_all();
	exit(code);
}

/* convert converts the error being raised to failure if &error allows,
 * reporting whether it did; the running frame then continues at the
 * failing instruction's failure label. */
static bool convert(void) {
	vm.errnum = vm.rerrnum;
	vm.errval = vm.rerrhas ? vm.rerrval : NULLV;
	vm.haveerrval = vm.rerrhas;
	Frame *f = vm.cur;
	if (vm.errorkw == 0 || !f || f->pc >= f->proc->ncode || vm.rerrfatal)
		return false;
	Instr *in = &f->proc->code[f->pc];
	switch (in->op) {
	case OpOper: case OpAssign: case OpActivate: case OpScanEnter:
		break;
	case OpCall: case OpResume:
		f->temps[in->h] = NONE;
		break;
	default:
		return false;
	}
	vm.errorkw--;
	if (vm.haspartial) {
		emit(vm.partialfile, vm.partial.b ? vm.partial.b : "", vm.partial.n, true);
		vm.haspartial = false;
	}
	f->pc = in->l2;
	return true;
}

static _Noreturn void report(void) {
	tty_restore(); /* or the message goes with what was on it */
	flush_output();
	Buf b = {0};
	bufprintf(&b, "\nRun-time error %d\n", vm.rerrnum);
	Frame *f = vm.cur;
	if (f && f->pc < f->proc->ncode) {
		size_t n;
		const char *file = fileat(f->proc, f->pc, &n);
		bufputs(&b, "File ");
		bufadd(&b, file, n);
		bufprintf(&b, "; Line %d\n", f->proc->code[f->pc].line);
	}
	bufputs(&b, errtext(vm.rerrnum));
	bufputc(&b, '\n');
	if (vm.rerrhas) {
		bufputs(&b, "offending value: ");
		outimage(&b, vm.rerrval, 0);
		bufputc(&b, '\n');
	}
	traceback(&b);
	vm.errfile->closed = false;
	emit(vm.errfile, b.b, b.n, true);
	if (vm.haspartial && vm.partialfile && vm.partialfile->w)
		emit(vm.partialfile, vm.partial.b ? vm.partial.b : "", vm.partial.n, false);
	vm_exit(1);
}

/* ---- Frames ---- */

/* Frames that return or fail without ever having suspended are recycled
 * at once (design/design.md, "Frames"): nothing else can refer to them.
 * Free frames are kept by their number of slots, linked through caller;
 * a collection forgets them (the collector then frees them), so what
 * the lists keep is bounded by what was allocated since the last. Up
 * to 1024 slots: at 64, a procedure of a hundred temporaries (phwbi's
 * join, called 732,000 times) made and zeroed a new frame each call,
 * 1.5 GB in all, most of that program's collections. */
enum { MaxRecycled = 1024 };
extern int64_t stress; /* gc.c: GCONVMSTRESS */
static Frame *recycled[MaxRecycled];

void frames_forget(void) { memset(recycled, 0, sizeof recycled); }

/* recycle frees frame f, which has returned or failed, producing v,
 * unless something may still refer to it: it has suspended, or v is a
 * substring of one of its locals. */
static void recycle(Frame *f, Value v) {
	int slots = f->proc->nlocals + f->proc->ntemps;
	if (f->suspended || slots >= MaxRecycled)
		return;
	if (VKIND(v) == KSubstr) {
		Value r = ((Substr *)v.w.p)->v;
		if (VKIND(r) == KRef && (Value *)r.w.p >= f->slots && (Value *)r.w.p < f->slots + slots)
			return;
	}
	if (stress) {
		/* Testing: poison it instead, so that any later use shows. */
		memset(f->slots, 0xA5, (size_t)slots * sizeof(Value));
		f->proc = NULL;
		return;
	}
	f->caller = recycled[slots];
	recycled[slots] = f;
}

/* allocframe makes a frame for a call of p, recycled where one is
 * free: its locals &null, its temporaries empty. */
static inline __attribute__((always_inline)) Frame *allocframe(Proc *p) {
	int slots = p->nlocals + p->ntemps;
	Frame *f;
	if (slots < MaxRecycled && recycled[slots]) {
		f = recycled[slots];
		recycled[slots] = f->caller;
	} else
		f = gcalloc(sizeof *f + (size_t)slots * sizeof(Value), T_FRAME, true); /* zeros: temps NONE */
	f->proc = p;
	f->locals = f->slots;
	f->temps = f->slots + p->nlocals;
	f->pc = p->entry;
	f->suspended = 0;
	f->caller = NULL;
	/* Loops, not memset: most frames have a few slots, and a call to
	 * memset cost 8% of a call of an empty procedure. */
	for (int i = 0; i < p->nlocals; i++)
		f->locals[i] = NULLV;
	/* A recycled frame's temporaries are left as its last activation
	 * left them: storing NONE in each was a fifth of the cost of a call
	 * of a small procedure. Every temporary is written before it is
	 * read: a handle by its call before any resumption, a label by
	 * setlabel before igoto, a scanning environment by scanenter, a
	 * result before its use; error conversion writes NONE itself. A
	 * stale value is a valid one (recycled frames never outlive a
	 * collection: frames_forget), so the collector at worst keeps what
	 * it refers to until it is overwritten; a stale generator handle is
	 * a dead activation's, which newgen may reuse as OpCall's spare
	 * (only for a generator of the same kind), as it reuses one within a
	 * frame. A new frame comes zeroed, and zeros are NONE. */
	return f;
}

static Frame *newframe(Proc *p, Value *args, int nargs) {
	Frame *f = allocframe(p);
	int k = p->nparams;
	if (p->variadic) {
		k--;
		List *rest = newlist(0);
		for (int i = k; i < nargs; i++)
			list_append(rest, args[i]);
		f->locals[k] = ptrval(KList, rest);
	}
	for (int i = 0; i < k && i < nargs; i++)
		f->locals[i] = args[i];
	return f;
}

Value get(Frame *f, Operand o) {
	switch (o.kind) {
	case TempOp: return f->temps[o.index];
	case LocalOp: return f->locals[o.index];
	case GlobalOp: return vm.globals[o.index];
	case ConstOp: return vm.prog->consts[o.index];
	}
	abort();
}

Value ref(Frame *f, Operand o) {
	switch (o.kind) {
	case LocalOp: return ptrval(KRef, &f->locals[o.index]);
	case GlobalOp: return ptrval(KRef, &vm.globals[o.index]);
	}
	return get(f, o);
}

static bool assignop(Frame *f, Operand o, Value v) {
	switch (o.kind) {
	case LocalOp:
		f->locals[o.index] = v;
		return true;
	case GlobalOp:
		vm.globals[o.index] = v;
		return true;
	case TempOp: {
		bool isv;
		bool ok = assignvar(f->temps[o.index], v, &isv);
		if (isv)
			return ok;
	}
	}
	runerrv(111, deref(get(f, o)));
}

static bool isvarop(Frame *f, Operand o) {
	switch (o.kind) {
	case LocalOp: case GlobalOp: return true;
	case TempOp: return isvar(f->temps[o.index]);
	}
	return false;
}

enum { ScratchRoom = 6 };

static __attribute__((noinline)) void growscratch(int cap) {
	vm.nscratch = cap > 16 ? cap * 2 : 32;
	vm.scratch = xcalloc((size_t)vm.nscratch, sizeof(Value)); /* a root: zeroed */
}

/* scratchargs returns the dereferenced values of ops in the VM's scratch
 * buffer, with room for adjustment's padding. Inlined into the calls,
 * with an operand's kind indexing its base (get's switch was a quarter
 * of a short builtin's call). */
static inline __attribute__((always_inline)) Value *scratchargs(Frame *f, Operand *ops, int n, int need) {
	int cap = (n > need ? n : need) + ScratchRoom;
	if (vm.nscratch < cap)
		growscratch(cap);
	Value *const base[] = {[TempOp] = f->temps, [LocalOp] = f->locals,
		[GlobalOp] = vm.globals, [ConstOp] = vm.prog->consts};
	Value *s = vm.scratch;
	for (int i = 0; i < n; i++)
		s[i] = deref(base[ops[i].kind][ops[i].index]);
	return s;
}

/* adjust fits the arguments of a call of builtin b to its parameters:
 * missing ones are &null, extra ones dropped. The buffer has room. */
static int adjust(Builtin *b, Value *args, int n) {
	switch (b->adjmode) {
	case AdjMin:
		for (; n < b->adjn; n++)
			args[n] = NULLV;
		return n;
	case AdjExact:
		for (; n < b->adjn; n++)
			args[n] = NULLV;
		return b->adjn;
	}
	return n;
}

/* retderef: a local of the returning frame, or a substring of one, is
 * dereferenced; other variables are produced as variables (iconx's
 * retderef, which tests a substring's ssvar). */
static Value retderef(Frame *f, Value v) {
	Value b = v;
	if (VKIND(b) == KSubstr)
		b = ((Substr *)b.w.p)->v;
	if (VKIND(b) == KRef) {
		Value *p = b.w.p;
		if (p >= f->locals && p < f->locals + f->proc->nlocals)
			return deref(v);
	}
	return v;
}

/* viaigoto notes, when tracing, that the igoto at f->pc goes to to: a
 * resume of a suspended procedure traces "resumed" at the line the chain
 * of igotos that reached it carries (vm.viaf; compile.c, resumecopies):
 * the first igoto's, or the last marked one's. A resume or igoto with an
 * argument (its own temporary) is marked: a suspended alternative's,
 * whose line stands. What viaigoto notes runs next, and takes it. */
static void viaigoto(Frame *f, int to) {
	int from = vm.viaf == f && vm.viato == f->pc ? vm.viafrom : f->pc;
	if (f->proc->code[f->pc].nargs > 0)
		from = f->pc;
	vm.viaf = NULL;
	Instr *t = &f->proc->code[to];
	if (t->nargs == 0 && (t->op == OpIGoto || (t->op == OpResume && VKIND(f->temps[t->h]) == KFrame)))
		vm.viaf = f, vm.viato = to, vm.viafrom = from;
}

static int64_t framecost(Proc *p) { return 9 + p->nlocals; }

/* deepen: f, called by caller, is as deep as its caller and its own
 * frame's cost; deeper than the limit is a stack overflow (error 301,
 * at the depth a count of the running co-expression's frames' costs
 * reached it, as iconx's). Kept in each frame, not in a count every
 * call and return changes: a return costs nothing, and calls wait on
 * no shared counter, the chain of read-modify-writes deep recursion
 * made of one. A resumed generator is deepened again by its resumer;
 * a chain's root (main's, a co-expression's first) has depth 0. */
static inline __attribute__((always_inline)) void deepen(Frame *f, Frame *caller) {
	int64_t d = caller->depth + framecost(f->proc);
	if (d > vm.stacklimit)
		runerr_fatal(301);
	f->depth = d;
}

/* ---- Co-expressions ---- */

Coexp *newcoexp(Proc *p, int entry, Value *init) {
	Coexp *c = gcnew(sizeof *c, T_COEXP);
	c->serial = ++vm.serial_coexps;
	c->proc = p;
	c->entry = entry;
	c->init = init;
	return c;
}

static Frame *transfer(Coexp *c, Value v, bool ok) {
	vm.co = c;
	Frame *f;
	switch (c->state) {
	case CoNew: {
		Proc *p = c->proc;
		f = gcnew(sizeof *f + (size_t)(p->nlocals + p->ntemps) * sizeof(Value), T_FRAME);
		f->proc = p;
		f->locals = f->slots;
		f->temps = f->slots + p->nlocals;
		memcpy(f->locals, c->init, (size_t)p->nlocals * sizeof(Value));
		memset(f->temps, 0, (size_t)p->ntemps * sizeof(Value));
		f->pc = c->entry;
		f->caller = NULL;
		f->depth = 0; /* a root */
		break;
	}
	case CoResult:
		f = c->frame;
		break;
	case CoWaiting: case CoParked: {
		f = c->frame;
		Instr *in = &f->proc->code[f->pc];
		if (ok) {
			f->temps[in->dst.index] = v;
			f->pc = in->l1;
		} else
			f->pc = in->l2;
		break;
	}
	default:
		abort();
	}
	c->state = CoRunning;
	c->frame = NULL;
	vm.cur = f;
	return f;
}

static Frame *activate(Frame *f, Instr *in, Value target, Value v) {
	if (VKIND(target) != KCoexp)
		runerrv(118, target);
	Coexp *c = target.w.p;
	if (c->state == CoDone) {
		/* As iconx: it is activated, and fails again where it
		 * failed (the frame cofail kept). */
		if (tracing())
			traceco(f, f->pc, "activate", v, c);
		if (tracing()) {
			Coexp *cur = vm.co;
			vm.co = c;
			traceco(c->frame, c->frame->pc, "fail", NONE, cur);
			vm.co = cur;
		}
		f->pc = in->l2;
		return f;
	}
	if (c->state == CoParked)
		runerrv(161, target);
	if (tracing())
		traceco(f, f->pc, "activate", v, c);
	Coexp *cur = vm.co;
	cur->frame = f;
	cur->state = CoWaiting;
	c->activator = cur;
	return transfer(c, v, true);
}

/* coswitch is switch(C), Gcon's: C goes on where it last called switch,
 * or begins; who called it is parked until somebody switches to it, and
 * then finds &null. Neither's activator changes, so what either activates
 * returns to it. Each keeps the scan it was in, as procedures do by
 * nesting: tasks are not nested. */
static Frame *coswitch(Frame *f, Instr *in, Value target) {
	if (VKIND(target) != KCoexp)
		runerrv(118, target);
	Coexp *c = target.w.p, *cur = vm.co;
	f->temps[in->h] = NONE;
	if (c == cur) {
		f->temps[in->dst.index] = NULLV;
		f->pc = in->l1;
		return f;
	}
	if (c->state != CoNew && c->state != CoParked)
		runerrv(160, target);
	if (tracing())
		traceco(f, f->pc, "switch", NONE, c);
	cur->frame = f;
	cur->state = CoParked;
	cur->subject = vm.subject;
	cur->pos = vm.pos;
	cur->scanstep = vm.scanstep;
	if (c->state == CoNew) {
		vm.subject = (String){"", 0};
		vm.pos = 1;
		vm.scanstep = NULLV;
	} else {
		vm.subject = c->subject;
		vm.pos = c->pos;
		vm.scanstep = c->scanstep;
	}
	return transfer(c, NULLV, true);
}

/* One begun by switch has nobody to give a result or its failure to. */
static void noactivator(Coexp *c) {
	if (!c->activator)
		runerr_fatal(162);
}

static Frame *coret(Frame *f, Value v, int resume) {
	Coexp *c = vm.co;
	noactivator(c);
	if (tracing())
		traceco(f, f->pc, "return", v, c->activator);
	c->results++;
	f->pc = resume;
	c->frame = f;
	c->state = CoResult;
	return transfer(c->activator, v, true);
}

static Frame *cofail(void) {
	Coexp *c = vm.co;
	noactivator(c);
	if (tracing())
		traceco(vm.cur, vm.cur->pc, "fail", NONE, c->activator);
	c->state = CoDone;
	c->frame = vm.cur; /* for tracing its activation again; iconx keeps its stack too */
	return transfer(c->activator, NONE, false);
}

/* ---- Generators in temporaries ---- */

static bool gennext(Value h, Value *out) {
	Gen *g = h.w.p;
	if (!g) { /* a restoring builtin's handle: restore &pos and fail */
		vm.pos = (int64_t)VN(h);
		return false;
	}
	return g->next(g, out);
}

static void next(Frame *f, Instr *in, Value h) {
	Value v;
	if (gennext(h, &v)) {
		f->temps[in->h] = h;
		f->temps[in->dst.index] = v;
		f->pc = in->l1;
	} else {
		f->temps[in->h] = NONE;
		f->pc = in->l2;
	}
}

/* ---- Fast paths ---- */

/* operreal is operint's for reals, or a real and an integer: in doubles,
 * as arith and numcompare (num.c) do. It reports false where they are
 * to do it: real %, and a division by zero or an infinite result, the
 * run-time error 204 theirs to report. (Out of line, it cost the reals
 * a sixth and gained the integers nothing.) */
static inline __attribute__((always_inline)) bool operreal(int op, Value xv, Value yv, Value *v, bool *ok) {
	double x = VKIND(xv) == KReal ? xv.w.r : (double)xv.w.i;
	double y = VKIND(yv) == KReal ? yv.w.r : (double)yv.w.i, r;
	switch (op) {
	case IntAdd: r = x + y; break;
	case IntSub: r = x - y; break;
	case IntMul: r = x * y; break;
	case IntDiv:
		if (y == 0)
			return false;
		r = x / y;
		break;
	case IntMod: return false;
	case IntLT: *v = realval(y), *ok = x < y; return true;
	case IntLE: *v = realval(y), *ok = x <= y; return true;
	case IntGT: *v = realval(y), *ok = x > y; return true;
	case IntGE: *v = realval(y), *ok = x >= y; return true;
	case IntEQ: *v = realval(y), *ok = x == y; return true;
	default: *v = realval(y), *ok = x != y; return true;
	}
	if (isinf(r) || isnan(r))
		return false;
	*v = realval(r), *ok = true;
	return true;
}

static bool operint(Frame *f, Instr *in, Builtin *b) {
	int op = b->intop;
	Value v = NONE;
	bool ok;
	if (op >= OpSize) {
		Value x = deref(get(f, in->args[0]));
		Value y = in->nargs > 1 ? deref(get(f, in->args[1])) : NONE;
		switch (op) {
		case OpSize:
			switch (VKIND(x)) {
			case KString: /* in bytes: under a step, its elements are o_size's */
				if (in->step.kind)
					return false;
				v = intval((int64_t)VN(x));
				break;
			case KList: v = intval(((List *)x.w.p)->n); break;
			case KTable: v = intval(((Table *)x.w.p)->m.live); break;
			case KSet: v = intval(((Set *)x.w.p)->m.live); break;
			case KRecord: v = intval(((Record *)x.w.p)->t->nfields); break;
			case KCset: v = intval(cset_size(x.w.p)); break;
			case KUset: v = intval(uset_size(x.w.p)); break;
			default: return false;
			}
			ok = true;
			break;
		case OpPlus:
			if (VKIND(x) != KInt && VKIND(x) != KReal)
				return false;
			v = x, ok = true;
			break;
		case OpNeg:
			if (VKIND(x) == KInt && x.w.i != INT64_MIN)
				v = intval(-x.w.i);
			else if (VKIND(x) == KReal)
				v = realval(-x.w.r);
			else
				return false;
			ok = true;
			break;
		case OpIdent:
			v = y, ok = identical(x, y);
			break;
		case OpIndex: { /* L[i], i an integer; the rest by o_index */
			if (VKIND(x) != KList || VKIND(y) != KInt)
				return false;
			List *l = x.w.p;
			int64_t i = y.w.i;
			if (i <= 0)
				i += l->n + 1;
			ok = i >= 1 && i <= l->n;
			if (ok)
				v = idxval(KListElem, l, i - 1);
			break;
		}
		case OpField: { /* r.f, r a record with f; the rest by fieldfn */
			if (VKIND(x) != KRecord)
				return false;
			int i = fieldindex(b, ((Record *)x.w.p)->t);
			if (i < 0)
				return false;
			v = idxval(KField, x.w.p, i), ok = true;
			break;
		}
		default:
			v = y, ok = !identical(x, y);
		}
	} else {
		Value xv = deref(get(f, in->args[0])), yv = deref(get(f, in->args[1]));
		int kx = VKIND(xv), ky = VKIND(yv);
		if (kx != KInt || ky != KInt) { /* integers, the commonest, first */
			if (!((kx == KReal || kx == KInt) && (ky == KReal || ky == KInt)))
				return false;
			if (!operreal(op, xv, yv, &v, &ok))
				return false;
			goto done;
		}
		int64_t x = xv.w.i, y = yv.w.i, r;
		switch (op) {
		case IntAdd:
			if (!addint(x, y, &r))
				return false;
			v = intval(r), ok = true;
			break;
		case IntSub:
			if (!subint(x, y, &r))
				return false;
			v = intval(r), ok = true;
			break;
		case IntMul:
			if (!mulint(x, y, &r))
				return false;
			v = intval(r), ok = true;
			break;
		case IntDiv: /* truncated, as C's; by 0 (error 201) and the
			      * one overflow left to intarith */
			if (y == 0 || (x == INT64_MIN && y == -1))
				return false;
			v = intval(x / y), ok = true;
			break;
		case IntMod: /* the dividend's sign, as C's; x % -1 is 0 */
			if (y == 0)
				return false; /* run-time error 202 */
			v = intval(y == -1 ? 0 : x % y), ok = true;
			break;
		case IntLT: v = yv, ok = x < y; break;
		case IntLE: v = yv, ok = x <= y; break;
		case IntGT: v = yv, ok = x > y; break;
		case IntGE: v = yv, ok = x >= y; break;
		case IntEQ: v = yv, ok = x == y; break;
		default: v = yv, ok = x != y;
		}
	}
done:
	if (ok) {
		f->temps[in->dst.index] = v;
		f->pc = in->l1;
	} else
		f->pc = in->l2;
	return true;
}

/* bitcall is operint's for iand, ior, ixor and ishift called with two
 * small integers, whose result is one too: a shift out of 64 bits, as
 * any other argument, is left to the function (num.c). */
static inline __attribute__((always_inline)) bool bitcall(Frame *f, Instr *in, Builtin *b) {
	Value xv = deref(get(f, in->args[0])), yv = deref(get(f, in->args[1]));
	if (VKIND(xv) != KInt || VKIND(yv) != KInt)
		return false;
	int64_t x = xv.w.i, y = yv.w.i, r;
	switch (b->intop) {
	case FnAnd: r = x & y; break;
	case FnOr: r = x | y; break;
	case FnXor: r = x ^ y; break;
	default:
		if (y <= 0)
			r = y <= -64 ? (x < 0 ? -1 : 0) : x >> -y;
		else if (y < 63 && (r = (int64_t)((uint64_t)x << y)) >> y == x)
			break;
		else
			return false;
	}
	f->temps[in->h] = NONE;
	f->temps[in->dst.index] = intval(r);
	f->pc = in->l1;
	return true;
}

/* callable converts v, not a procedure, builtin or record constructor,
 * to something a call can invoke with nargs arguments. */
static Value callable(Value v, int nargs) {
	int64_t i;
	if (cvint(v, &i))
		return intval(i);
	String s;
	if (cvstr(v, &s)) {
		Value p = strproc(s, nargs);
		if (VKIND(p) != KNone)
			return p;
	}
	runerrv(106, v);
}

static Value *applyargs(Value x, int *n) {
	if (VKIND(x) == KList) {
		List *l = x.w.p;
		Value *a = gcnew((size_t)(l->n + ScratchRoom + 8) * sizeof(Value), T_VALUES);
		memcpy(a, list_at(l, 0), (size_t)l->n * sizeof(Value));
		*n = (int)l->n;
		return a;
	}
	if (VKIND(x) == KRecord) {
		Record *r = x.w.p;
		Value *a = gcnew((size_t)(r->t->nfields + ScratchRoom + 8) * sizeof(Value), T_VALUES);
		memcpy(a, r->f, (size_t)r->t->nfields * sizeof(Value));
		*n = r->t->nfields;
		return a;
	}
	runerrv(126, x);
}

static char *fromstr(Frame *f) {
	Buf b = {0};
	calledfrom(&b, f);
	return cstr(bufstring(&b));
}

/* ---- The loop ---- */

/* SETSTEP sets the step of an operator or call: its `with`'s hidden local
 * (compile.c, F_WITH), or &null, bytes (step.c), written only when it
 * changes (most instructions have none). Only builtins read vm.step, so
 * operint and the quickened forms, under a step or not, run without it
 * (operint leaves a string's size under a step to o_size). */
#define SETSTEP(f, in) \
	do { \
		if ((in)->step.kind) \
			vm.step = (f)->locals[(in)->step.index]; \
		else if (!ISNULL(vm.step)) \
			vm.step = NULLV; \
	} while (0)

/* Dispatch: computed goto where the compiler has it (GCC, Clang), each
 * handler jumping straight to the next; else a switch. NEXT is the safe
 * point: a collection runs there, when one is due. */
/* ---- Quickening (gcon-jit, stage 1: jit/design.md) ----
 *
 * The loop dispatches on an instruction's qop, which starts as its op,
 * or for an oper or assign QOperInit or QAssignInit.
 * The first time an oper or assign runs, its Init handler looks at
 * the operands' types and may rewrite qop to a form specialised for
 * them, which checks only that they still hold (its guard) and does the
 * work without deciding again what the operation is. A guard that fails
 * is a miss: qop goes back to Init, which may quicken
 * again (to another form) until QMaxMiss misses, when the site stays
 * generic. A form meeting what only the generic handler does (overflow,
 * division by zero, an infinite real, a run-time error) takes the
 * generic path for that execution alone: qslow, not a miss. op itself
 * never changes, so the rest of gcon-vm (error conversion, tracing, the
 * disassembler) sees the instruction as gcon wrote it. GCONVMQUICK=off
 * turns quickening off; built with -DGCON_QUICKFAIL every guard misses,
 * which exercises the fallbacks (tests). */
enum {
	QAddII = NumOps, QSubII, QMulII, QLtII, QLeII, QGtII, QGeII, QEqII, QNeII,
	QAddRR, QSubRR, QMulRR, QDivRR, QLtRR, QLeRR, QGtRR, QGeRR,
	QIndexLI, QField, QAssignL, QAssignG, QAssignLE, QAssignF,
	QSEqSS, QSNeSS, QIdSS, QCatSS, /* strings: ==, ~==, ===, || */
	QOperInit, QAssignInit, /* not yet quickened: quicken, then the generic handler */
	NumQOps
};
enum { QMaxMiss = 4 };

/* QREC is QField's record type, the low 32 bits of its address, kept
 * in the instruction's h: an oper (QField's op) never uses h, which only
 * calls and resumptions do (their generators), so Instr stays 72 bytes. */
#define QREC(in) (*(uint32_t *)&(in)->h)
static __attribute__((noinline, cold)) void quicken_oper(Frame *f, Instr *in, Builtin *b) {
	int op = b->intop, q = -1;
	/* The string operations, on two strings (strings only: a number
	 * converted is the generic handler's). */
	if (in->nargs == 2 && b->key && (b->intop == IntNone || b->intop == OpIdent)) {
		int s = !strcmp(b->key, "==") ? QSEqSS : !strcmp(b->key, "~==") ? QSNeSS :
			!strcmp(b->key, "===") ? QIdSS : !strcmp(b->key, "||") ? QCatSS : -1;
		if (s >= 0 && VKIND(deref(get(f, in->args[0]))) == KString && VKIND(deref(get(f, in->args[1]))) == KString) {
			in->qop = (uint8_t)s;
			return;
		}
		if (s >= 0 && b->intop == IntNone) {
			in->qmiss++;
			return;
		}
	}
	if (op == IntNone || in->nargs < 1 || in->nargs > 2) { /* under a step too: no form depends on it */
		in->qmiss = QMaxMiss;
		return;
	}
	Value x = deref(get(f, in->args[0]));
	Value y = in->nargs > 1 ? deref(get(f, in->args[1])) : NONE;
	int kx = VKIND(x), ky = VKIND(y);
	switch (op) {
	case IntAdd: case IntSub: case IntMul:
	case IntLT: case IntLE: case IntGT: case IntGE: case IntEQ: case IntNE:
		if (kx == KInt && ky == KInt)
			q = QAddII + (op - IntAdd);
		else if (kx == KReal && ky == KReal && op != IntEQ && op != IntNE)
			q = op <= IntMul ? QAddRR + (op - IntAdd) : QLtRR + (op - IntLT);
		break;
	case IntDiv:
		if (kx == KReal && ky == KReal)
			q = QDivRR;
		break;
	case OpIdent: /* on two integers, = (the result is y) */
		if (kx == KInt && ky == KInt)
			q = QEqII;
		break;
	case OpNotIdent:
		if (kx == KInt && ky == KInt)
			q = QNeII;
		break;
	case OpIndex:
		if (kx == KList && ky == KInt)
			q = QIndexLI;
		break;
	case OpField:
		if (kx == KRecord) {
			RecordType *t = ((Record *)x.w.p)->t;
			int i = recfield(t, b->field); /* not fieldindex: one caller keeps it inline in operint */
			if (i >= 0 && i < 256) { /* qfield is a byte */
				/* Every record type is in vm.prog->records,
				 * one array, so its address's low 32 bits
				 * identify it. */
				QREC(in) = (uint32_t)(uintptr_t)t;
				in->qfield = (uint8_t)i;
				q = QField;
			}
		}
		break;
	default: /* no specialised form */
		in->qmiss = QMaxMiss;
		return;
	}
	if (q < 0)
		in->qmiss++;
	else
		in->qop = (uint8_t)q;
}

static __attribute__((noinline, cold)) void quicken_assign(Frame *f, Instr *in) {
	Builtin *ab = in->fnp;
	if ((ab && ab->swap) || in->nargs == 1) {
		in->qmiss = QMaxMiss;
		return;
	}
	switch (in->dst.kind) {
	case LocalOp:
		in->qop = QAssignL;
		return;
	case GlobalOp:
		in->qop = QAssignG;
		return;
	case TempOp:
		switch (VKIND(f->temps[in->dst.index])) {
		case KListElem: in->qop = QAssignLE; return;
		case KField: in->qop = QAssignF; return;
		}
		in->qmiss++;
		return;
	}
	in->qmiss = QMaxMiss;
}

/* unquicken: a guard missed. The site is quickened again when next
 * run, unless it has missed QMaxMiss times: then it stays generic. */
static __attribute__((noinline, cold)) void unquicken(Instr *in) {
	if (in->qmiss < QMaxMiss)
		in->qmiss++;
	if (in->qmiss >= QMaxMiss)
		in->qop = in->op;
	else
		in->qop = in->op == OpOper ? QOperInit : QAssignInit;
}

#ifdef GCON_QUICKFAIL
#define QGUARD(c) (0)
#else
#define QGUARD(c) __builtin_expect(!!(c), 1)
#endif

/* The opcodes the loop dispatches on, in order: what its tables of
 * labels or handlers are made from. */
#define OPLIST(X)                                                                 \
	X(OpGoto) X(OpIGoto) X(OpSetLabel) X(OpMove) X(OpMoveVar) X(OpAssign)     \
	X(OpOper) X(OpCall) X(OpResume) X(OpReturn) X(OpFail) X(OpSuspend)        \
	X(OpOnce) X(OpIsNull) X(OpCreate) X(OpActivate) X(OpCoRet) X(OpCoFail)    \
	X(OpScanEnter) X(OpScanSwap)                                              \
	X(QAddII) X(QSubII) X(QMulII) X(QLtII) X(QLeII) X(QGtII) X(QGeII)         \
	X(QEqII) X(QNeII)                                                         \
	X(QAddRR) X(QSubRR) X(QMulRR) X(QDivRR) X(QLtRR) X(QLeRR) X(QGtRR) X(QGeRR) \
	X(QIndexLI) X(QField) X(QAssignL) X(QAssignG) X(QAssignLE) X(QAssignF)    \
	X(QSEqSS) X(QSNeSS) X(QIdSS) X(QCatSS)                                    \
	X(QOperInit) X(QAssignInit)

/* The handlers below (CASE ... NEXT) are written once and run one of
 * three ways (gcon-jit, stage 1b: jit/design.md):
 *
 * - tail calls, where the compiler has musttail: each handler is a
 *   function of its own, and NEXT a guaranteed tail call through a
 *   table, so that the compiler allocates each handler's registers
 *   alone, not those of one function of all of them; preserve_none,
 *   where there is one, so that no handler saves registers for the
 *   next;
 * - computed goto in one function (GCONVM_GOTO, or no musttail);
 * - a switch (GCONVM_SWITCH, or not GNU C). */
#if defined(__GNUC__) && !defined(GCONVM_SWITCH) && !defined(GCONVM_GOTO) && defined(__has_attribute)
#if __has_attribute(musttail)
#define GCONVM_TAIL 1
#endif
#endif

#ifdef GCONVM_TAIL
/* no_stack_protector: a handler runs once an instruction, and a canary
 * stored and checked in each (Apple's clang protects by default any
 * function whose locals' addresses are taken) costs more than the
 * one-function loop's, checked once a call of loop. */
#if __has_attribute(no_stack_protector)
#define HNOSP __attribute__((no_stack_protector))
#else
#define HNOSP
#endif
#if __has_attribute(preserve_none)
#define HCONV __attribute__((preserve_none))
#else
#define HCONV
#endif
#define HCC HCONV HNOSP /* a calling convention, then what is not one */
#define HDECL(op) static HCC void h_##op(Frame *f, Instr *in);
OPLIST(HDECL)
typedef HCONV void (*Handler)(Frame *f, Instr *in);
static Handler const handlers[] = {
#define HENTRY(op) h_##op,
	OPLIST(HENTRY)
};
_Static_assert(sizeof handlers / sizeof handlers[0] == NumQOps, "handlers");
#define CASE(op)                                     \
	}                                            \
	static HCC void h_##op(Frame *f, Instr *in) {
#define DEFAULT                                      \
	}                                            \
	static HCC __attribute__((unused)) void h_bad(Frame *f, Instr *in) { \
		(void)f, (void)in;
#define DISPATCH(o) __attribute__((musttail)) return handlers[o](f, in)
#define NEXT                                         \
	do {                                         \
		if (gc_pending) {                    \
			vm.cur = f;                  \
			gc_collect();                \
		}                                    \
		in = &f->proc->code[f->pc];          \
		DISPATCH(in->qop);                   \
	} while (0)
#define QSLOW DISPATCH(in->op)
#define QMISS                                \
	do {                                 \
		unquicken(in);               \
		DISPATCH(in->op);            \
	} while (0)
#elif defined(__GNUC__) && !defined(GCONVM_SWITCH)
#define CASE(op) L_##op:
#define DEFAULT L_bad: __attribute__((unused));
#define NEXT                                         \
	do {                                         \
		if (gc_pending) {                    \
			vm.cur = f;                  \
			gc_collect();                \
		}                                    \
		in = &f->proc->code[f->pc];          \
		goto *labels[in->qop];               \
	} while (0)
#define QSLOW goto *labels[in->op]
#define QMISS                                \
	do {                                 \
		unquicken(in);               \
		goto *labels[in->op];        \
	} while (0)
#else
#define CASE(op) case op:
#define DEFAULT default:
#define NEXT continue
/* braces, not do-while: continue must reach the loop */
#define QSLOW                                \
	{                                    \
		generic = 1;                 \
		continue;                    \
	}
#define QMISS                                \
	{                                    \
		unquicken(in);               \
		continue;                    \
	}
#endif

static Frame *unfill(Frame *f, Value v);

#ifdef GCONVM_TAIL
/* What the first CASE closes. */
static HCC __attribute__((unused)) void h_start(Frame *f, Instr *in) {
	(void)f, (void)in;
#else
static void loop(Frame *f) {
	vm.cur = f;
	Instr *in;
#if defined(__GNUC__) && !defined(GCONVM_SWITCH)
	static void *const labels[] = {
#define LENTRY(op) &&L_##op,
		OPLIST(LENTRY)
	};
	_Static_assert(sizeof labels / sizeof labels[0] == NumQOps, "labels");
	NEXT;
	{
		{
#else
	int generic = 0; /* QSLOW: this once, the generic handler */
	for (;;) {
		if (gc_pending) {
			vm.cur = f;
			gc_collect();
		}
		in = &f->proc->code[f->pc];
		switch (generic ? (generic = 0, in->op) : in->qop) {
#endif
#endif
		CASE(OpGoto)
			f->pc = in->l1;
			NEXT;
		CASE(OpIGoto) {
			int to = (int)f->temps[in->x.index].w.i;
			if (__builtin_expect(vm.trace != 0, 0)) /* not tracing(): it counts */
				viaigoto(f, to);
			f->pc = to;
			NEXT;
		}
		CASE(OpSetLabel)
			f->temps[in->dst.index] = intval(in->l1);
			f->pc = in->l2; /* the next, past gotos (threadjumps) */
			NEXT;
		CASE(OpMove)
			f->temps[in->dst.index] = deref(get(f, in->x));
			f->pc = in->l1;
			NEXT;
		CASE(OpMoveVar)
			f->temps[in->dst.index] = ref(f, in->x);
			f->pc = in->l1;
			NEXT;
		CASE(OpAssign) {
			Builtin *ab = in->fnp;
			if (ab && ab->swap) {
				if (!isvarop(f, in->dst))
					runerrv(111, deref(get(f, in->dst)));
				if (!isvarop(f, in->x))
					runerrv(111, deref(get(f, in->x)));
			}
			if (in->nargs == 1) {
				Value dv = ref(f, in->dst), ov = ref(f, in->args[0]);
				if (VKIND(dv) == KSubstr && VKIND(ov) == KSubstr &&
				    ((Substr *)dv.w.p)->v.h == ((Substr *)ov.w.p)->v.h &&
				    ((Substr *)dv.w.p)->v.w.p == ((Substr *)ov.w.p)->v.w.p) {
					Substr *d = dv.w.p, *o = ov.w.p;
					int64_t k = d->n;
					if (!assignop(f, in->dst, deref(get(f, in->x)))) {
						f->pc = in->l2;
						NEXT;
					}
					if (o->pos > d->pos)
						o->pos += d->n - k;
					f->pc = in->l1;
					NEXT;
				}
			}
			if (assignop(f, in->dst, deref(get(f, in->x))))
				f->pc = in->l1;
			else
				f->pc = in->l2;
			NEXT;
		}
		CASE(OpScanEnter)
			scanenter(deref(get(f, in->x)), &f->temps[in->dst.index],
				  in->step.kind ? f->locals[in->step.index] : NULLV);
			f->pc = in->l1;
			NEXT;
		CASE(OpScanSwap)
			scanswap(&f->temps[in->x.index]);
			f->pc = in->l1;
			NEXT;
		CASE(OpIsNull)
			f->pc = VKIND(deref(get(f, in->x))) == KNull ? in->l1 : in->l2;
			NEXT;
		CASE(OpOnce)
			if (VKIND(vm.globals[in->x.index]) == KNull) {
				vm.globals[in->x.index] = intval(1);
				f->pc = in->l2;
			} else
				f->pc = in->l1;
			NEXT;
		CASE(OpOper) {
			Builtin *b = in->fnp;
			if (b->intop != IntNone && operint(f, in, b))
				NEXT;
			SETSTEP(f, in);
			Value *args = scratchargs(f, in->args, in->nargs, 0);
			if (b->reffirst)
				args[0] = ref(f, in->args[0]);
			{ /* v's scope ends before NEXT: GCC's -Wmaybe-musttail-local-addr */
				Value v;
				if (b->fn(b, args, in->nargs, &v)) {
					f->temps[in->dst.index] = v;
					f->pc = in->l1;
				} else
					f->pc = in->l2;
			}
			NEXT;
		}
		CASE(OpCall) {
			SETSTEP(f, in);
			Value fv = deref(get(f, in->x));
			int n = in->nargs;
			/* The common call, of a plain builtin (see setplain): what
			 * the general case below does for it, without its tests. */
			if (VKIND(fv) == KBuiltin && ((Builtin *)fv.w.p)->plain && in->fnp != &applyop) {
				Builtin *b = fv.w.p;
				if (b->intop >= FnAnd && n == 2 && bitcall(f, in, b))
					NEXT;
				Value *args = scratchargs(f, in->args, n, 0);
				if (in->x.kind != ConstOp)
					n = adjust(b, args, n);
				f->temps[in->h] = NONE;
				{
					Value v;
					if (b->fn(b, args, n, &v)) {
						f->temps[in->dst.index] = v;
						f->pc = in->l1;
					} else
						f->pc = in->l2;
				}
				NEXT;
			}
			/* And of a generating builtin (upto, find, ...): as below. */
			if (VKIND(fv) == KBuiltin && ((Builtin *)fv.w.p)->plaingen && in->fnp != &applyop) {
				Builtin *b = fv.w.p;
				Value *args = scratchargs(f, in->args, n, 0);
				if (in->x.kind != ConstOp)
					n = adjust(b, args, n);
				Value old = f->temps[in->h];
				vm.spare = VKIND(old) == KGen ? old.w.p : NULL;
				Gen *g = b->gen(b, args, n);
				vm.spare = NULL;
				next(f, in, ptrval(KGen, g));
				NEXT;
			}
			/* And of a procedure, not variadic: its arguments are
			 * dereferenced straight into its locals (extra ones, as
			 * Icon has them, evaluated and dropped), not by way of the
			 * scratch buffer, then the stack checked, as below. */
			if (VKIND(fv) == KProc && !((Proc *)fv.w.p)->variadic && in->fnp != &applyop) {
				Proc *p = fv.w.p;
				Frame *nf = allocframe(p);
				Value *const base[] = {[TempOp] = f->temps, [LocalOp] = f->locals,
					[GlobalOp] = vm.globals, [ConstOp] = vm.prog->consts};
				int k = p->nparams;
				for (int i = 0; i < n; i++) {
					Value v = deref(base[in->args[i].kind][in->args[i].index]);
					if (i < k)
						nf->locals[i] = v;
				}
				deepen(nf, f);
				if (tracing())
					tracecall(f, f->pc, p, nf->locals, p->nparams);
				vm.level++;
				nf->caller = f;
				f = nf;
				vm.cur = f;
				NEXT;
			}
			/* The arguments are in the scratch buffer, which has room
			 * for adjust's padding (no builtin takes more than six),
			 * unless they come from p ! x. */
			Value *args = scratchargs(f, in->args, n, 0);
			bool apply = in->fnp == &applyop;
			if (apply)
				args = applyargs(args[0], &n);
			switch (VKIND(fv)) {
			case KProc: case KBuiltin: case KRecordType: case KInt:
				break;
			default:
				fv = callable(fv, n);
			}
			/* An assignment takes its variables, by string invocation
			 * (":="(x, 1)) or as the value proc gives (proc(":=", 2)),
			 * but not by p ! L, whose elements are values, as iconx's. */
			if (VKIND(fv) == KBuiltin && ((Builtin *)fv.w.p)->noderef && !apply)
				for (int i = 0; i < in->nargs; i++)
					args[i] = ref(f, in->args[i]);
			switch (VKIND(fv)) {
			case KProc: {
				Proc *p = fv.w.p;
				Frame *nf = newframe(p, args, n);
				deepen(nf, f);
				if (tracing())
					tracecall(f, f->pc, p, nf->locals, p->nparams);
				vm.level++;
				nf->caller = f;
				f = nf;
				vm.cur = f;
				break;
			}
			case KBuiltin: {
				Builtin *b = fv.w.p;
				if (b->reffirst && n > 0 && !apply)
					args[0] = ref(f, in->args[0]);
				if (in->x.kind != ConstOp)
					n = adjust(b, args, n);
				if (b->intop == FnSwitch) {
					f = coswitch(f, in, args[0]);
					NEXT;
				}
				if (b->restore) {
					Value v;
					int64_t old;
					if (b->restore(b, args, n, &v, &old)) {
						f->temps[in->dst.index] = v;
						f->temps[in->h] = idxval(KGen, NULL, old);
						f->pc = in->l1;
					} else {
						f->temps[in->h] = NONE;
						f->pc = in->l2;
					}
				} else if (b->gen) {
					Value old = f->temps[in->h];
					vm.spare = VKIND(old) == KGen ? old.w.p : NULL;
					Gen *g = b->gen(b, args, n);
					vm.spare = NULL;
					next(f, in, ptrval(KGen, g));
				} else {
					f->temps[in->h] = NONE;
					Value v;
					if (b->fn(b, args, n, &v)) {
						f->temps[in->dst.index] = v;
						f->pc = in->l1;
					} else
						f->pc = in->l2;
				}
				NEXT;
			}
			case KRecordType:
				f->temps[in->h] = NONE;
				f->temps[in->dst.index] = ptrval(KRecord, construct(fv.w.p, args, n));
				f->pc = in->l1;
				NEXT;
			case KInt: {
				f->temps[in->h] = NONE;
				int64_t i = fv.w.i;
				if (i >= 1 && i <= n) {
					f->temps[in->dst.index] = args[i - 1];
					f->pc = in->l1;
				} else if (i < 0 && -i <= n) {
					f->temps[in->dst.index] = args[n + i];
					f->pc = in->l1;
				} else
					f->pc = in->l2;
				NEXT;
			}
			default:
				runerrv(106, fv);
			}
			NEXT;
		}
		CASE(OpResume) {
			Value hv = f->temps[in->h];
			/* i to j by k, resumed: stepped here, without the generator
			 * protocol, when it has a next value (tonext otherwise, as
			 * any generator, its state untouched here): every counting
			 * loop's one instruction an iteration. */
			if (VKIND(hv) == KGen && hv.w.p && ((Gen *)hv.w.p)->next == tonext) {
				ToGen *g = hv.w.p;
				int64_t k;
				if (g->started && !__builtin_add_overflow(g->i, g->by, &k) &&
				    (g->by > 0 ? k <= g->j : k >= g->j)) {
					g->i = k;
					f->temps[in->dst.index] = intval(k);
					f->pc = in->l1;
					NEXT;
				}
			}
			switch (VKIND(hv)) {
			case KNone:
				f->pc = in->l2;
				break;
			case KFrame: {
				Frame *h = hv.w.p;
				deepen(h, f);
				if (tracing()) {
					Buf b = {0};
					bufstr(&b, h->proc->name);
					bufputs(&b, " resumed");
					int at = vm.viaf == f && vm.viato == f->pc ? vm.viafrom : f->pc;
					vm.viaf = NULL;
					traceat(f, at, b.b, b.n);
					free(b.b);
				}
				vm.level++;
				h->caller = f;
				f = h;
				vm.cur = f;
				break;
			}
			case KGen:
				next(f, in, hv);
				NEXT;
			default:
				abort();
			}
			NEXT;
		}
		CASE(OpReturn) {
			Value v = retderef(f, ref(f, in->x));
			if (__builtin_expect(f->proc == vm.fillproc, 0)) { /* boundaries filled: run the asker again */
				f = unfill(f, v);
				NEXT;
			}
			vm.level--;
			if (tracing()) {
				Buf b = {0};
				bufstr(&b, f->proc->name);
				bufputs(&b, " returned ");
				outimage(&b, v, 0);
				traceat(f, f->pc, b.b, b.n);
				free(b.b);
			}
			Frame *c = f->caller;
			if (!c) {
				if (vm.co != vm.main) {
					f = cofail();
					NEXT;
				}
				return;
			}
			Instr *ci = &c->proc->code[c->pc];
			c->temps[ci->dst.index] = v;
			c->temps[ci->h] = NONE;
			c->pc = ci->l1;
			recycle(f, v);
			f = c;
			vm.cur = f;
			NEXT;
		}
		CASE(OpFail) {
			if (__builtin_expect(f->proc == vm.fillproc, 0)) {
				f = unfill(f, NONE);
				NEXT;
			}
			vm.level--;
			if (tracing()) {
				Buf b = {0};
				bufstr(&b, f->proc->name);
				bufputs(&b, " failed");
				traceat(f, f->pc, b.b, b.n);
				free(b.b);
			}
			Frame *c = f->caller;
			if (!c) {
				if (vm.co != vm.main) {
					f = cofail();
					NEXT;
				}
				return;
			}
			Instr *ci = &c->proc->code[c->pc];
			c->temps[ci->h] = NONE;
			c->pc = ci->l2;
			recycle(f, NONE);
			f = c;
			vm.cur = f;
			NEXT;
		}
		CASE(OpSuspend) {
			Value v = retderef(f, ref(f, in->x));
			vm.level--;
			if (tracing()) {
				Buf b = {0};
				bufstr(&b, f->proc->name);
				bufputs(&b, " suspended ");
				outimage(&b, v, 0);
				traceat(f, f->pc, b.b, b.n);
				free(b.b);
			}
			f->pc = in->l1;
			f->suspended = 1;
			Frame *c = f->caller;
			if (!c) {
				if (vm.co != vm.main) {
					f = cofail();
					NEXT;
				}
				return;
			}
			Instr *ci = &c->proc->code[c->pc];
			c->temps[ci->dst.index] = v;
			c->temps[ci->h] = ptrval(KFrame, f);
			c->pc = ci->l1;
			f->caller = NULL;
			f = c;
			vm.cur = f;
			NEXT;
		}
		CASE(OpCreate) {
			Value *init = gcnew((size_t)(f->proc->nlocals + 1) * sizeof(Value), T_VALUES);
			memcpy(init, f->locals, (size_t)f->proc->nlocals * sizeof(Value));
			Coexp *c = newcoexp(f->proc, in->l1, init);
			c->from = fromstr(f);
			f->temps[in->dst.index] = ptrval(KCoexp, c);
			f->pc = in->l2;
			NEXT;
		}
		CASE(OpActivate) {
			Value v = in->nargs > 0 ? retderef(f, ref(f, in->args[0])) : NULLV;
			f = activate(f, in, deref(get(f, in->x)), v);
			NEXT;
		}
		CASE(OpCoRet)
			f = coret(f, retderef(f, ref(f, in->x)), in->l1);
			NEXT;
		CASE(OpCoFail)
			f = cofail();
			NEXT;
		/* A site not yet quickened: quicken it if its operands
		 * have a form, then run the generic handler this once. */
		CASE(QOperInit)
			quicken_oper(f, in, in->fnp);
			if (in->qop == QOperInit && in->qmiss >= QMaxMiss)
				in->qop = OpOper;
			QSLOW;
		CASE(QAssignInit)
			quicken_assign(f, in);
			if (in->qop == QAssignInit && in->qmiss >= QMaxMiss)
				in->qop = OpAssign;
			QSLOW;
		/* The quickened forms (above, "Quickening"): each guards
		 * the types it was made for, then does what the generic
		 * handler's fast path would. */
#define QOPS Value qx = deref(get(f, in->args[0])), qy = deref(get(f, in->args[1]))
#define QII if (!QGUARD(VKIND(qx) == KInt && VKIND(qy) == KInt)) QMISS
#define QRR if (!QGUARD(VKIND(qx) == KReal && VKIND(qy) == KReal)) QMISS
#define QARITH(name, fn)                                     \
		CASE(name) {                                 \
			QOPS;                                \
			QII;                                 \
			bool ok;                             \
			{ /* as OpOper's v */                \
				int64_t r;                   \
				ok = fn(qx.w.i, qy.w.i, &r); \
				if (ok)                      \
					f->temps[in->dst.index] = intval(r); \
			}                                    \
			if (__builtin_expect(!ok, 0))        \
				QSLOW;                       \
			f->pc = in->l1;                      \
			NEXT;                                \
		}
#define QCMP(name, cmp, guard)                               \
		CASE(name) {                                 \
			QOPS;                                \
			guard;                               \
			if (cmp) {                           \
				f->temps[in->dst.index] = qy; \
				f->pc = in->l1;              \
			} else                               \
				f->pc = in->l2;              \
			NEXT;                                \
		}
#define QREAL(name, expr)                                    \
		CASE(name) {                                 \
			QOPS;                                \
			QRR;                                 \
			double r = (expr);                   \
			if (__builtin_expect(isinf(r) || isnan(r), 0)) \
				QSLOW;                       \
			f->temps[in->dst.index] = realval(r); \
			f->pc = in->l1;                      \
			NEXT;                                \
		}
		QARITH(QAddII, addint)
		QARITH(QSubII, subint)
		QARITH(QMulII, mulint)
		QCMP(QLtII, qx.w.i < qy.w.i, QII)
		QCMP(QLeII, qx.w.i <= qy.w.i, QII)
		QCMP(QGtII, qx.w.i > qy.w.i, QII)
		QCMP(QGeII, qx.w.i >= qy.w.i, QII)
		QCMP(QEqII, qx.w.i == qy.w.i, QII)
		QCMP(QNeII, qx.w.i != qy.w.i, QII)
		QREAL(QAddRR, qx.w.r + qy.w.r)
		QREAL(QSubRR, qx.w.r - qy.w.r)
		QREAL(QMulRR, qx.w.r * qy.w.r)
		CASE(QDivRR) {
			QOPS;
			QRR;
			if (qy.w.r == 0)
				QSLOW;
			double r = qx.w.r / qy.w.r;
			if (isinf(r) || isnan(r))
				QSLOW;
			f->temps[in->dst.index] = realval(r);
			f->pc = in->l1;
			NEXT;
		}
		QCMP(QLtRR, qx.w.r < qy.w.r, QRR)
		QCMP(QLeRR, qx.w.r <= qy.w.r, QRR)
		QCMP(QGtRR, qx.w.r > qy.w.r, QRR)
		QCMP(QGeRR, qx.w.r >= qy.w.r, QRR)
		CASE(QIndexLI) {
			QOPS;
			if (!QGUARD(VKIND(qx) == KList && VKIND(qy) == KInt))
				QMISS;
			List *l = qx.w.p;
			int64_t i = qy.w.i;
			if (i <= 0)
				i += l->n + 1;
			if (i >= 1 && i <= l->n) {
				f->temps[in->dst.index] = idxval(KListElem, l, i - 1);
				f->pc = in->l1;
			} else
				f->pc = in->l2;
			NEXT;
		}
		/* Two strings: compared or joined as strcompare (num.c) and
		 * o_concat do, without the scratch arguments, the indirect
		 * call and muststr's conversions. Success gives y, as there. */
#define QSS if (!QGUARD(VKIND(qx) == KString && VKIND(qy) == KString)) QMISS
#define QSAME (VN(qx) == VN(qy) && (qx.w.s == qy.w.s || memcmp(qx.w.s, qy.w.s, (size_t)VN(qx)) == 0))
		QCMP(QSEqSS, QSAME, QSS)
		QCMP(QSNeSS, !QSAME, QSS)
		QCMP(QIdSS, QSAME, QSS)
		CASE(QCatSS) {
			QOPS;
			QSS;
			f->temps[in->dst.index] = strval(concat(vstr(qx), vstr(qy)));
			f->pc = in->l1;
			NEXT;
		}
		CASE(QField) {
			Value qx = deref(get(f, in->args[0]));
			if (!QGUARD(VKIND(qx) == KRecord && (uint32_t)(uintptr_t)((Record *)qx.w.p)->t == QREC(in)))
				QMISS;
			f->temps[in->dst.index] = idxval(KField, qx.w.p, in->qfield);
			f->pc = in->l1;
			NEXT;
		}
		CASE(QAssignL)
			f->locals[in->dst.index] = deref(get(f, in->x));
			f->pc = in->l1;
			NEXT;
		CASE(QAssignG)
			vm.globals[in->dst.index] = deref(get(f, in->x));
			f->pc = in->l1;
			NEXT;
		CASE(QAssignLE) {
			Value d = f->temps[in->dst.index];
			if (!QGUARD(VKIND(d) == KListElem))
				QMISS;
			Value v = deref(get(f, in->x));
			List *l = d.w.p;
			if ((int64_t)VN(d) < l->n)
				*list_at(l, (int64_t)VN(d)) = v;
			f->pc = in->l1;
			NEXT;
		}
		CASE(QAssignF) {
			Value d = f->temps[in->dst.index];
			if (!QGUARD(VKIND(d) == KField))
				QMISS;
			((Record *)d.w.p)->f[VN(d)] = deref(get(f, in->x));
			f->pc = in->l1;
			NEXT;
		}
#undef QOPS
#undef QII
#undef QRR
#undef QARITH
#undef QCMP
#undef QREAL
		DEFAULT
			abort();
#ifdef GCONVM_TAIL
}

static void loop(Frame *f) {
	vm.cur = f;
	if (gc_pending)
		gc_collect();
	Instr *in = &f->proc->code[f->pc];
	handlers[in->qop](f, in);
}
#else
		}
	}
}
#endif

/* fillframe is a frame of gcon._stepfill(p, s) (step.c, step_bounds:
 * a built-in under a user's step p wants s's boundaries), called by the
 * frame whose instruction asked: once it returns, that instruction runs
 * again (OpReturn). */
static Frame *fillframe(void) {
	Frame *c = vm.cur, *nf = allocframe(vm.fillproc);
	nf->locals[0] = vm.needstep;
	nf->locals[1] = vm.needstr;
	vm.needstep = vm.needstr = NULLV;
	deepen(nf, c);
	vm.level++;
	nf->caller = c;
	vm.cur = nf;
	return nf;
}

/* unfill leaves the fill frame f, which returned v (NONE if it failed),
 * for its caller, installing the boundaries; the caller's instruction
 * runs again, or raises error 221 for the step (step_install). */
static Frame *unfill(Frame *f, Value v) {
	Frame *c = f->caller;
	Value step = f->locals[0], s = f->locals[1];
	vm.level--;
	recycle(f, NONE);
	vm.cur = c;
	step_install(step, s, VKIND(v) == KNone ? NULLV : v);
	return c;
}

/* run runs the program from frame f0, restarting the loop after each
 * longjmp: a run-time error converted, or boundaries to fill. The frame
 * to run is volatile, as a local set after setjmp must be (GCC's
 * -Wclobbered); it is read once per (re)start, not per instruction. */
static void run(Frame *f0) {
	Frame *volatile f = f0;
	for (;;) {
		int why = setjmp(vm.jmp);
		if (why == 0) {
			loop(f);
			return;
		}
		if (why == 2) { /* boundaries to fill, in Gcon */
			f = fillframe();
			continue;
		}
		if (!convert())
			report();
		f = vm.cur;
	}
}

/* ---- Linking and starting ---- */

static Builtin *resolve(BuiltinRef *r) {
	char *name = cstr(mkstr(r->name.s, (int64_t)r->name.n));
	Builtin *b = NULL;
	switch (r->kind) {
	case BuiltinOp:
		b = findop(name);
		break;
	case BuiltinFunction:
		b = findfn(r->name.s, r->name.n);
		break;
	case BuiltinAsgn:
		return asgnop(r->name);
	case BuiltinApply:
		return &applyop;
	case BuiltinField:
		return fieldop(r->name);
	case BuiltinUnsupported:
		/* A function gcon lacks that gcon-vm has (loadfunc). */
		if ((b = findfn(r->name.s, r->name.n)))
			return b;
		return unsupported(r->name);
	}
	if (!b) {
		fprintf(stderr, "gcon-vm: %s %s is not implemented yet\n",
			r->kind == BuiltinOp ? "operator" : "function", name);
		exit(3);
	}
	return b;
}

static void linkvalue(Value *v) {
	if (VKIND(*v) == KBuiltin)
		*v = ptrval(KBuiltin, vm.builtins[VN(*v)]);
}

/* thread follows gotos from t to the first other instruction (or t,
 * for a loop of gotos alone). */
static int32_t thread(Proc *pr, int32_t t) {
	int32_t u = t;
	for (int i = 0; i < pr->ncode && pr->code[u].op == OpGoto; i++)
		u = pr->code[u].l1;
	return pr->code[u].op == OpGoto ? t : u;
}

/* threadjumps makes each jump to a goto a jump to where the gotos
 * lead, and the procedure's entry the same, so that no goto the code
 * generator leaves in a chain (a quarter of the instructions of a
 * typical program, the first of every procedure) is dispatched. Only
 * the labels each instruction jumps to are changed (dis.c's classes). */
static void threadjumps(Proc *pr) {
	for (int k = 0; k < pr->ncode; k++) {
		Instr *in = &pr->code[k];
		switch (in->op) {
		case OpGoto: case OpSetLabel: case OpOnce: case OpSuspend: case OpCreate: case OpCoRet:
			in->l1 = thread(pr, in->l1);
			break;
		case OpOper: case OpCall: case OpResume: case OpIsNull: case OpActivate: case OpAssign:
			in->l1 = thread(pr, in->l1);
			in->l2 = thread(pr, in->l2);
			break;
		}
	}
	/* An instruction that goes on to the next is given it, threaded,
	 * in a label it does not otherwise use (l1, or l2 where l1 is its
	 * label), so that a goto after it is not dispatched either. Its
	 * handler goes there; the program's file is as gcon wrote it. */
	for (int k = 0; k + 1 < pr->ncode; k++) {
		Instr *in = &pr->code[k];
		switch (in->op) {
		case OpMove: case OpMoveVar: case OpScanEnter: case OpScanSwap:
			in->l1 = thread(pr, k + 1);
			break;
		case OpSetLabel: case OpOnce: case OpCreate:
			in->l2 = thread(pr, k + 1);
			break;
		}
	}
	pr->entry = pr->ncode > 0 ? thread(pr, 0) : 0;
}

void link_program(Program *p) {
	const char *qenv = getenv("GCONVMQUICK");
	bool quickoff = qenv && strcmp(qenv, "off") == 0;
	vm.prog = p;
	vm.builtins = xmalloc((size_t)(p->nbuiltins + 1) * sizeof(Builtin *));
	for (int i = 0; i < p->nbuiltins; i++)
		vm.builtins[i] = resolve(&p->builtins[i]);
	for (int i = 0; i < p->nprocs; i++) {
		Proc *pr = &p->procs[i];
		for (int k = 0; k < pr->ncode; k++)
			pr->code[k].fnp = pr->code[k].fn >= 0 ? vm.builtins[pr->code[k].fn] : NULL;
		threadjumps(pr);
		for (int k = 0; k < pr->ncode; k++) {
			Instr *in = &pr->code[k];
			in->qop = in->op;
			in->qmiss = 0;
			if (!quickoff && in->op == OpOper)
				in->qop = QOperInit;
			else if (!quickoff && in->op == OpAssign)
				in->qop = QAssignInit;
		}
	}
	for (int i = 0; i < p->nconsts; i++)
		linkvalue(&p->consts[i]);
	for (int i = 0; i < p->nglobals; i++)
		linkvalue(&p->globals[i]);
}

int run_program(Program *p, const char *progname, int argc, char **argv) {
	vm.subject = textc("");
	vm.pos = 1;
	vm.scanstep = NULLV;
	vm.step = NULLV;
	vm.progname = textc(progname);
	vm.eventcode = vm.eventsource = vm.eventvalue = NULLV;
	vm.errval = NULLV;
	const char *mstk = getenv("MSTKSIZE");
	vm.stacklimit = 500000;
	if (mstk && atoll(mstk) > 1)
		vm.stacklimit = atoll(mstk) / 2;
	files_init();
	vm.globals = xmalloc((size_t)(p->nglobals + 1) * sizeof(Value));
	memcpy(vm.globals, p->globals, (size_t)p->nglobals * sizeof(Value));
	if (setjmp(vm.jmp) != 0)
		report();
	if (p->main >= 0 && VKIND(vm.globals[p->main]) == KRecordType) {
		/* iconx asks only that main be a procedure value (imain.r), and a
		 * record constructor is one: `record main()` is a program, the
		 * shortest (RosettaCode's "Empty program"), which makes the
		 * record and ends; given fields, the first gets the arguments'
		 * list, as a procedure's first parameter would. */
		RecordType *rt = vm.globals[p->main].w.p;
		Value ra[1];
		int nr = 0;
		if (rt->nfields > 0) {
			List *l = newlist(0);
			for (int i = 0; i < argc; i++)
				list_append(l, strval(textc(argv[i])));
			ra[0] = ptrval(KList, l);
			nr = 1;
		}
		construct(rt, ra, nr);
		vm_exit(0);
	}
	Proc *main = NULL;
	if (p->main >= 0 && VKIND(vm.globals[p->main]) == KProc)
		main = vm.globals[p->main].w.p;
	if (!main)
		runerr(117);
	Value margs[1];
	int nm = 0;
	if (main->nparams > 0) {
		List *l = newlist(0);
		for (int i = 0; i < argc; i++)
			list_append(l, strval(textc(argv[i])));
		margs[0] = ptrval(KList, l);
		nm = 1;
	}
	vm.serial_coexps = 1;
	vm.main = gcnew(sizeof *vm.main, T_COEXP);
	vm.main->serial = 1;
	vm.main->proc = main;
	vm.main->state = CoRunning;
	vm.main->results = 1;
	vm.main->activator = vm.main;
	vm.main->from = "";
	vm.co = vm.main;
	const char *t = getenv("TRACE");
	if (t && *t) {
		char *end;
		long long v = strtoll(t, &end, 10);
		if (*end == 0)
			vm.trace = v;
	}
	Frame *mf = newframe(main, margs, nm);
	mf->depth = 0; /* a root */
	if (tracing())
		tracecall(NULL, 0, main, mf->locals, main->nparams);
	vm.level = 1;
	run(mf);
	vm_exit(0);
}
