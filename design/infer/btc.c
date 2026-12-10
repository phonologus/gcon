/* What a generator could emit for tree and check from infer's verdicts:
 * both C-callable, their callees known (g0 check, g3 node, g4 tree), d
 * an integer, t of type n|R:node (a null check, then node's fields at
 * fixed places). Kept: a gc poll at each entry, pointers live across a
 * call on the root stack, the &trace test, the shadow record. */
static void nat_slow(const char *why) { fprintf(stderr, "slow path: %s\n", why); abort(); }

static Record *c_tree(int64_t d) {
	if (gc_pending) gc_collect();
	if (vm.trace || nat_nshadow >= NATROOTS || nat_nroots + 2 > NATROOTS) nat_slow("trace or depth");
	nat_shadow[nat_nshadow++] = (NatShadow){4, 9};
	RecordType *rt = vm.globals[3].w.p;
	Record *r;
	if (d == 0)
		r = construct(rt, NULL, 0);
	else {
		int64_t d1;
		if (__builtin_sub_overflow(d, 1, &d1)) nat_slow("overflow");
		Record *a = c_tree(d1);
		nat_roots[nat_nroots++] = ptrval(KRecord, a);
		Record *b = c_tree(d1);
		nat_roots[nat_nroots++] = ptrval(KRecord, b);
		Value args[2] = {ptrval(KRecord, a), ptrval(KRecord, b)};
		r = construct(rt, args, 2);
		nat_nroots -= 2;
	}
	nat_nshadow--;
	return r;
}

static int64_t c_check(Value t) {
	if (gc_pending) gc_collect();
	if (vm.trace || nat_nshadow >= NATROOTS || nat_nroots + 1 > NATROOTS) nat_slow("trace or depth");
	if (VKIND(t) != KRecord) nat_slow("error 107"); /* n|R:node: the null check */
	nat_shadow[nat_nshadow++] = (NatShadow){0, 13};
	Record *r = t.w.p;
	int64_t res;
	if (VKIND(r->f[0]) == KNull)
		res = 1;
	else {
		nat_roots[nat_nroots++] = t;
		int64_t a = c_check(r->f[0]), b;
		if (__builtin_add_overflow(1, a, &res)) nat_slow("overflow");
		b = c_check(r->f[1]);
		if (__builtin_add_overflow(res, b, &res)) nat_slow("overflow");
		nat_nroots--;
	}
	nat_nshadow--;
	return res;
}

/* check and tree, entered from the driver (main's calls) */
static Frame *n0(Frame *f) {
	f->pc = 15;
	f->temps[10] = intval(c_check(nderef(f->locals[0])));
	return nat_return(f, &f->proc->code[15]);
}
static Frame *n3(Frame *f) {
	Value d = nderef(f->locals[0]);
	if (VKIND(d) != KInt) nat_slow("not a small integer");
	f->pc = 14;
	f->temps[11] = ptrval(KRecord, c_tree(d.w.i));
	return nat_return(f, &f->proc->code[14]);
}
