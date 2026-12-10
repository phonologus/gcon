/*
 * inferdump: src/infer.c's properties of every expression of a file, one
 * line each, in the form src/tests/infer.sh compares with Jcon's ast_sem
 * (src/tests/jconsem.awk writes Jcon's the same way):
 *
 *   LINE COL Kind used_as boundedness needs results yields reachable escapes
 *
 * and for each procedure "LINE COL Proc escapes". LINE and COL are where
 * Jcon puts the expression's coordinate: the line in the file, the
 * column counted as Jcon counts it (from 1, tabs to multiples of 8), in
 * the preprocessed text. Expressions from $include'd files are left
 * out. A .icn file is read as Icon 9.5 (with is an identifier).
 *
 *   inferdump FILE
 *
 * $PPDEFS: the predefined symbols, each "1"; $PPPATH: the include path;
 * both separated by spaces.
 */
#include "../infer.h"
#include "../ipp.h"
#include "../syntax.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t words(const char *env, const char ***out) {
	const char *s = getenv(env);
	VEC(const char *) v = {0};
	while (s && *s) {
		while (*s == ' ')
			s++;
		const char *e = s;
		while (*e && *e != ' ')
			e++;
		if (e > s)
			VPUSH(v, xstrndup(s, (size_t)(e - s)));
		s = e;
	}
	*out = v.v;
	return v.n;
}

static const char *src;
static const PPMap *map;
static const char *name;

/* coord prints a token's line and Jcon's column; false if it comes
 * from another file */
static bool coord(Buf *b, Token *t) {
	const char *file;
	long line;
	if (!t)
		return false;
	ipp_locate(map, t->offset, &file, &line);
	if (strcmp(file, name))
		return false;
	size_t s = t->offset;
	while (s > 0 && src[s - 1] != '\n')
		s--;
	int col = 0;
	for (size_t i = s; i <= t->offset; i++)
		col = src[i] == '\t' ? col + 8 - col % 8 : src[i] == '\b' ? (col > 1 ? col - 1 : 0) : col + 1;
	bufprintf(b, "%ld %d ", line, col);
	return true;
}

static void escapes(Buf *b, int e) {
	static const char *const names[] = {"break", "fail", "next", "return", "suspend"};
	bool any = false;
	for (int i = 0; i < 5; i++)
		if (e & 1 << i)
			bufprintf(b, "%s%s", any ? "," : "", names[i]), any = true;
	if (!any)
		bufputs(b, "-");
}

int main(int argc, char **argv) {
	if (argc != 2) {
		fprintf(stderr, "usage: inferdump FILE\n");
		return 2;
	}
	name = argv[1];
	FILE *f = fopen(name, "rb");
	if (!f) {
		perror(name);
		return 1;
	}
	Buf in = {0};
	char chunk[65536];
	size_t k;
	while ((k = fread(chunk, 1, sizeof chunk, f)) > 0)
		bufadd(&in, chunk, k);
	fclose(f);
	PPOptions o = {0};
	const char **names, **values;
	o.npredef = words("PPDEFS", &names);
	values = xcalloc(o.npredef + 1, sizeof *values);
	for (size_t i = 0; i < o.npredef; i++)
		values[i] = "1";
	o.prenames = names, o.prevalues = values;
	const char **path;
	o.nincpath = words("PPPATH", &path);
	o.incpath = path;
	PPResult *r = ipp_preprocess(name, in.b ? in.b : "", in.n, &o);
	if (r->errs.n) {
		fprintf(stderr, "%s\n", ipp_error(&r->errs.v[0]));
		return 1;
	}
	src = r->src.b ? r->src.b : "";
	map = &r->map;
	size_t n = strlen(name);
	bool icon = n > 4 && !strcmp(name + n - 4, ".icn");
	File *file = icon ? syn_parse_icon(src, r->src.n) : syn_parse(src, r->src.n);
	if (file->errs.n) {
		fprintf(stderr, "%s: syntax error at byte %zu: %s\n", name, file->errs.v[0].offset, file->errs.v[0].msg);
		return 1;
	}
	Buf b = {0};
	for (size_t d = 0; d < file->decls.n; d++) {
		Node *p = file->decls.v[d];
		if (p->kind != N_PROC)
			continue;
		IProc *ip = infer_proc(p, src);
		if (coord(&b, p->proc.procedure)) {
			bufputs(&b, "Proc ");
			escapes(&b, ip->escapes);
			bufputc(&b, '\n');
		}
		for (int i = 1; i < ip->n; i++) {
			INode *x = &ip->v[i];
			if (x->kind == IK_NOOP || !coord(&b, x->tok))
				continue;
			bufprintf(&b, "%s %s %s %s %s %s %s ", infer_kind_name(x->kind),
				x->variable ? "variable" : "value", x->bounded ? "bounded" : "unbounded",
				x->needs == 'n' ? "nothing" : x->needs == 's' ? "success" : "value",
				infer_results_name(x->results), x->yields ? "variable" : "value",
				x->reachable ? "yes" : "no");
			escapes(&b, x->escapes);
			bufputc(&b, '\n');
		}
	}
	fwrite(b.b ? b.b : "", 1, b.n, stdout);
	return 0;
}
