/* What a generator could emit for fib from infer's verdicts: fib is
 * C-callable (no suspend, switch or unknown callee), its callee known,
 * n an integer (small: int64, an overflow the slow path's), its resumes
 * only failing (dead). Kept: a gc poll, the &trace test, a shadow
 * record per call for &level and tracebacks. */
static void nat_slow(const char *why) { fprintf(stderr, "slow path: %s\n", why); abort(); }

static int64_t c_fib(int64_t n) {
	if (gc_pending) { gc_collect(); }
	if (vm.trace || nat_nshadow >= NATROOTS) nat_slow("trace or depth");
	nat_shadow[nat_nshadow++] = (NatShadow){0, 4};
	int64_t r;
	if (n < 2) { r = n; goto out; }
	nat_shadow[nat_nshadow - 1].line = 5;
	int64_t a, b, n1, n2;
	if (__builtin_sub_overflow(n, 1, &n1)) nat_slow("overflow");
	a = c_fib(n1);
	if (__builtin_sub_overflow(n, 2, &n2)) nat_slow("overflow");
	b = c_fib(n2);
	if (__builtin_add_overflow(a, b, &r)) nat_slow("overflow");
out:
	nat_nshadow--;
	return r;
}

/* fib (fib.gcn): entered from the driver (main's call), as before */
static Frame *n0(Frame *f) {
	Value *const L = f->locals;
	Value n = nderef(L[0]);
	if (VKIND(n) != KInt) nat_slow("not a small integer");
	f->pc = 11;
	f->temps[9] = intval(c_fib(n.w.i));
	return nat_return(f, &f->proc->code[11]);
}
