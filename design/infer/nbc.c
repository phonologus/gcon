/* What a generator could emit for advance from infer's verdicts:
 * C-callable, called directly from main; dt, dx ... mag reals in C
 * doubles; bodies a list (assigned); a and b of type n|R:body (a null
 * check, then body's fields at fixed places, each of type r: no tag
 * test). Kept: Icon's real errors (a non-finite result, division by
 * zero) to the slow path, subscripts' bounds (a failing subscript
 * leaves its assignment undone), a gc poll at each back edge with a
 * and b on the root stack, the &trace test, the shadow record. */
static void nat_slow(const char *why) { fprintf(stderr, "slow path: %s\n", why); abort(); }
#define FIN(x) do { if (!isfinite(x)) nat_slow("real overflow"); } while (0)
enum { BX, BY, BZ, BVX, BVY, BVZ, BMASS };

static inline double rmul(double x, double y) { double r = x * y; FIN(r); return r; }
static inline double radd(double x, double y) { double r = x + y; FIN(r); return r; }
static inline double rsub(double x, double y) { double r = x - y; FIN(r); return r; }
static inline double rdiv(double x, double y) { if (y == 0) nat_slow("error 201"); double r = x / y; FIN(r); return r; }
#define POLL(a, b) do { if (gc_pending) { nat_roots[nat_nroots++] = a; nat_roots[nat_nroots++] = b; \
	gc_collect(); nat_nroots -= 2; } } while (0)
#define BODY(v) (VKIND(v) == KRecord ? ((Record *)(v).w.p)->f : (nat_slow("error 107"), (Value *)0))

static void c_advance(double dt) {
	if (gc_pending) gc_collect();
	if (vm.trace || nat_nshadow >= NATROOTS || nat_nroots + 2 > NATROOTS) nat_slow("trace or depth");
	nat_shadow[nat_nshadow++] = (NatShadow){0, 54};
	Value a = NULLV, b = NULLV;
	if (VKIND(vm.globals[1]) != KList) nat_slow("bodies");
	int64_t n1 = ((List *)vm.globals[1].w.p)->n;
	for (int64_t i = 1; i <= n1; i++) {
		POLL(a, b);
		List *L = vm.globals[1].w.p;
		if (i <= L->n) a = *list_at(L, i - 1);
		int64_t j0, n2 = ((List *)vm.globals[1].w.p)->n;
		if (__builtin_add_overflow(i, 1, &j0)) nat_slow("overflow");
		for (int64_t j = j0; j <= n2; j++) {
			POLL(a, b);
			L = vm.globals[1].w.p;
			if (j <= L->n) b = *list_at(L, j - 1);
			Value *af = BODY(a), *bf = BODY(b);
			double dx = rsub(af[BX].w.r, bf[BX].w.r);
			double dy = rsub(af[BY].w.r, bf[BY].w.r);
			double dz = rsub(af[BZ].w.r, bf[BZ].w.r);
			double d2 = radd(radd(rmul(dx, dx), rmul(dy, dy)), rmul(dz, dz));
			if (d2 < 0) nat_slow("error 205");
			double mag = rdiv(dt, rmul(d2, sqrt(d2)));
			af[BVX] = realval(rsub(af[BVX].w.r, rmul(rmul(dx, bf[BMASS].w.r), mag)));
			af[BVY] = realval(rsub(af[BVY].w.r, rmul(rmul(dy, bf[BMASS].w.r), mag)));
			af[BVZ] = realval(rsub(af[BVZ].w.r, rmul(rmul(dz, bf[BMASS].w.r), mag)));
			bf[BVX] = realval(radd(bf[BVX].w.r, rmul(rmul(dx, af[BMASS].w.r), mag)));
			bf[BVY] = realval(radd(bf[BVY].w.r, rmul(rmul(dy, af[BMASS].w.r), mag)));
			bf[BVZ] = realval(radd(bf[BVZ].w.r, rmul(rmul(dz, af[BMASS].w.r), mag)));
		}
	}
	for (int64_t k = 0;; k++) { /* every a := !bodies */
		POLL(a, b);
		List *L = vm.globals[1].w.p;
		if (k >= L->n) break;
		a = *list_at(L, k);
		Value *af = BODY(a);
		af[BX] = realval(radd(af[BX].w.r, rmul(dt, af[BVX].w.r)));
		af[BY] = realval(radd(af[BY].w.r, rmul(dt, af[BVY].w.r)));
		af[BZ] = realval(radd(af[BZ].w.r, rmul(dt, af[BVZ].w.r)));
	}
	nat_nshadow--;
}

/* advance, entered from the driver: not used once main calls it directly */
static Frame *n0(Frame *f) {
	Value dt = nderef(f->locals[0]);
	if (VKIND(dt) != KReal) nat_slow("not a real");
	c_advance(dt.w.r);
	f->pc = 0;
	return nat_fail(f);
}
