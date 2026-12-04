/*
 * Name resolution (sema.h), transliterated from the Go reference's
 * internal/sema, whose diagnostics are icont's: the same kind of local
 * declared twice is "redeclared identifier", different kinds
 * "inconsistent redeclaration" (tsym.c's install); two procedures or
 * records of a name, in any files, "inconsistent redeclaration"
 * (tsym.c, lglob.c); a duplicate record field "redeclared identifier";
 * an unknown keyword "invalid keyword"; an undeclared identifier a
 * warning (lsym.c, under -u).
 */
#include "sema.h"

#include <stdlib.h>
#include <string.h>

static const char *const kindnames[S_NKINDS] = {
	"parameter", "local", "static", "undeclared local", "global", "procedure",
	"record", "field", "built-in function", "preprocessor symbol",
};

const char *sym_kind_name(SymKind k) { return (unsigned)k < S_NKINDS ? kindnames[k] : "?"; }

static const char *text(SemaFile *f, Token *t) { return f->syn->src + t->offset; }

static size_t tokindex(SemaFile *f, Token *t) { return (size_t)(t - f->syn->toks.v); }

static Symbol *newsym(const char *name, size_t n, SymKind k, SemaFile *f, Token *decl, Node *node) {
	Symbol *s = xcalloc(1, sizeof *s);
	s->name = xstrndup(name, n);
	s->kind = k;
	s->file = f;
	s->decl = decl;
	s->node = node;
	return s;
}

static SymVec *vecat(StrMap *m, const char *name, size_t n) {
	SymVec *v = strmap_get(m, name, n);
	if (!v) {
		v = xcalloc(1, sizeof *v);
		strmap_put(m, name, n, v);
	}
	return v;
}

static void addglobal(Program *p, Token *t, SymKind k, SemaFile *f, Node *n) {
	if (!t || t->kind != T_IDENT)
		return;
	Symbol *s = newsym(text(f, t), t->len, k, f, t, n);
	/* a library module's procedures and globals apart (its records are
	 * an error: their values would carry its names into the program),
	 * and a .gcn file's private ones */
	const char *scope = k == S_RECORD ? NULL : sema_scope(f, s->name);
	if (scope) {
		s->module = scope;
		VPUSH(*vecat(&p->modglobals, text(f, t), t->len), s);
	} else
		VPUSH(*vecat(&p->globals, text(f, t), t->len), s);
}

/* linkedname gives the base name of a link declaration's file: the
 * name, as a string or not, or a path ending in /name, less any .icn or .gcn,
 * as the linker finds it; NULL for a malformed one. */
static char *linkedname(SemaFile *f, Token *t) {
	const char *s = text(f, t);
	size_t n = t->len;
	if (t->kind == T_STRINGLIT && n >= 2)
		s++, n -= 2;
	else if (t->kind != T_IDENT)
		return NULL;
	if (n >= 4 && (!memcmp(s + n - 4, ".icn", 4) || !memcmp(s + n - 4, ".gcn", 4)))
		n -= 4;
	for (size_t i = n; i-- > 0;)
		if (s[i] == '/') {
			s += i + 1, n -= i + 1;
			break;
		}
	return xstrndup(s, n);
}

/* linkmodule records that f links the file name. */
static void linkmodule(SemaFile *f, const char *name) {
	if (!name)
		return;
	VPUSH(f->linknames, xstrndup(name, strlen(name)));
}

bool sema_links(const SemaFile *f, const char *module) {
	if (!module)
		return true;
	if (!strcmp(module, "gcon"))
		return f->gcon;
	if (f->module && !strcmp(f->module, module))
		return true;
	for (size_t i = 0; i < f->linknames.n; i++)
		if (!strcmp(f->linknames.v[i], module))
			return true;
	return false;
}

const char *sema_modulename(const char *libdir, const char *abspath) {
	const char *slash = strrchr(abspath, '/');
	if (!slash)
		return NULL;
	size_t dn = (size_t)(slash - abspath), n = libdir ? strlen(libdir) : 0;
	while (n && libdir[n - 1] == '/')
		n--;
	/* in the root's lib/gcon, or in any Gcon tree's: a checkout's own
	 * library is Gcon's library whichever root found it */
	bool inroot = n && dn == n && !strncmp(abspath, libdir, n);
	bool intree = dn >= 9 && !strncmp(slash - 9, "/lib/gcon", 9);
	if (!inroot && !intree)
		return NULL;
	const char *base = slash + 1;
	size_t bn = strlen(base);
	if (bn > 4 && !strcmp(base + bn - 4, ".gcn"))
		bn -= 4;
	return xstrndup(base, bn);
}

const char *sema_globalname(const Symbol *s) {
	if (!s->module)
		return s->name;
	Buf b = {0};
	bufprintf(&b, "%s.%s", s->module, s->name);
	return b.b;
}

const char *sema_scope(const SemaFile *f, const char *name) {
	if (f->module)
		return f->module;
	return f->privscope && name[0] == '_' ? f->privscope : NULL;
}

/* privscopes gives each .gcn file of files that is not a module its
 * private scope: its base name less .gcn, unless an earlier file's
 * scope or any module has it, then with #2, #3, ... */
static void privscopes(SemaFile **files, size_t n) {
	StrMap taken = {0};
	for (size_t i = 0; i < n; i++)
		if (files[i]->module)
			strmap_put(&taken, files[i]->module, strlen(files[i]->module), (void *)1);
	for (size_t i = 0; i < n; i++) {
		SemaFile *f = files[i];
		free((char *)f->privscope);
		f->privscope = NULL;
		if (f->module || !f->gcon)
			continue;
		const char *base = strrchr(f->path, '/');
		base = base ? base + 1 : f->path;
		size_t bn = strlen(base);
		if (bn > 4 && !strcmp(base + bn - 4, ".gcn"))
			bn -= 4;
		Buf b = {0};
		bufadd(&b, base, bn);
		for (int k = 2; strmap_get(&taken, b.b, b.n); k++) {
			b.n = 0;
			bufadd(&b, base, bn);
			bufprintf(&b, "#%d", k);
		}
		strmap_put(&taken, b.b, b.n, (void *)1);
		f->privscope = b.b;
	}
	strmap_free(&taken);
}

Program *sema_program(SemaFile **files, size_t n, bool complete) {
	Program *p = xcalloc(1, sizeof *p);
	p->files = files;
	p->nfiles = n;
	p->complete = complete;
	/* a .gcn file is Gcon (lex_gconfile), with its private scope */
	for (size_t i = 0; i < n; i++)
		files[i]->gcon = lex_gconfile(files[i]->path);
	privscopes(files, n);
	for (size_t i = 0; i < n; i++) {
		SemaFile *f = files[i];
		/* a module of Gcon's library sees its own names */
		for (size_t k = 0; k < f->linknames.n; k++)
			free((char *)f->linknames.v[k]);
		f->linknames.n = 0;
		if (f->module)
			linkmodule(f, f->module);
		for (size_t j = 0; j < f->syn->decls.n; j++) {
			Node *d = f->syn->decls.v[j];
			switch (d->kind) {
			case N_LINK:
				for (size_t k = 0; k < d->link.files.elems.n; k++)
					if (d->link.files.elems.v[k]) {
						char *name = linkedname(f, d->link.files.elems.v[k]);
						linkmodule(f, name);
						free(name);
					}
				break;
			case N_GLOBAL:
				for (size_t k = 0; k < d->global.names.elems.n; k++)
					addglobal(p, d->global.names.elems.v[k], S_GLOBAL, f, d);
				break;
			case N_PROC:
				addglobal(p, d->proc.name, S_PROCEDURE, f, d);
				break;
			case N_RECORD:
				addglobal(p, d->record.name, S_RECORD, f, d);
				for (size_t k = 0; k < d->record.fields.elems.n; k++) {
					Token *t = d->record.fields.elems.v[k];
					if (t)
						VPUSH(*vecat(&p->fields, text(f, t), t->len),
							newsym(text(f, t), t->len, S_FIELD, f, t, d));
				}
				break;
			default:
				break;
			}
		}
	}
	return p;
}

static StrMap builtinsyms; /* name -> Symbol *, shared */

/* withgraphics: whether the graphics built-ins exist (sema_graphics) */
static bool withgraphics = true;

void sema_graphics(bool on) { withgraphics = on; }

Symbol *sema_global(Program *p, const char *name, size_t n) {
	SymVec *syms = strmap_get(&p->globals, name, n);
	if (syms) {
		for (size_t i = 0; i < syms->n; i++)
			if (syms->v[i]->kind != S_GLOBAL)
				return syms->v[i];
		if (syms->n)
			return syms->v[0];
	}
	const BuiltinFunc *bf = builtin_function(name, n);
	if (!bf || (bf->graphics && !withgraphics))
		return NULL;
	Symbol *s = strmap_get(&builtinsyms, name, n);
	if (!s) {
		s = newsym(name, n, S_BUILTIN, NULL, NULL, NULL);
		s->builtin = bf;
		strmap_put(&builtinsyms, name, n, s);
	}
	return s;
}

/* before reports whether a's declaration precedes b's, in the order of
 * the program's files and then of position. */
static bool before(Program *p, Symbol *a, Symbol *b) {
	if (a->file != b->file) {
		for (size_t i = 0; i < p->nfiles; i++) {
			if (p->files[i] == a->file)
				return true;
			if (p->files[i] == b->file)
				return false;
		}
	}
	return a->decl->offset < b->decl->offset;
}

/* ------------------------------------------------------------------ */

typedef struct Resolver {
	Program *p;
	SemaInfo *info;
	SemaFile *f;
	Node *proc;
	ProcLocals *locals;
} Resolver;

/* diag records a diagnostic at t: "\"<t's text>\": msg". */
static Diagnostic *diag(Resolver *r, Token *t, Severity sev, const char *msg) {
	Buf b = {0};
	bufputc(&b, '"');
	bufadd(&b, text(r->f, t), t->len);
	bufprintf(&b, "\": %s", msg);
	Diagnostic d = {t->offset, t->offset + t->len, sev, b.b, NULL};
	VPUSH(r->info->diags, d);
	return &r->info->diags.v[r->info->diags.n - 1];
}

static void use(Resolver *r, Token *t, Symbol *s) { r->info->uses[tokindex(r->f, t)] = s; }
static Symbol *usedby(Resolver *r, Token *t) { return r->info->uses[tokindex(r->f, t)]; }

/* globaldeclname records the symbol declared by t and reports
 * inconsistent redeclarations: two procedures or records of the same
 * name, in any files of the program, as icont does. In Icon 9.5 a
 * global declaration may share its name with anything (it is the
 * procedure's or record's global); in a .gcn program a name declared in
 * two files, a global among them, is an error, at each of them (so
 * that an editor shows it in either file): every file sees the others'
 * globals without declaring them again. A private name (one of a
 * module or a .gcn file's own, sema_scope) meets only its scope's. */
static void globaldeclname(Resolver *r, Token *t, SymKind k) {
	if (!t || t->kind != T_IDENT)
		return;
	/* a library module's procedures and globals are apart, and a .gcn
	 * file's private ones (addglobal) */
	StrMap *m = k != S_RECORD && sema_scope(r->f, text(r->f, t)) ? &r->p->modglobals : &r->p->globals;
	SymVec *syms = strmap_get(m, text(r->f, t), t->len);
	Symbol *mine = NULL;
	for (size_t i = 0; syms && i < syms->n; i++)
		if (syms->v[i]->decl == t)
			mine = syms->v[i];
	if (!mine)
		return;
	use(r, t, mine);
	/* Report at each conflicting declaration after the first. */
	for (size_t i = 0; i < syms->n; i++) {
		Symbol *s = syms->v[i];
		if (s == mine || (mine->module && strcmp(s->module, mine->module)))
			continue;
		if (s->kind == S_GLOBAL || k == S_GLOBAL) {
			if (r->f->gcon && !mine->module && s->file != mine->file) {
				/* the other file by its base name (the place is related) */
				const char *other = strrchr(s->file->path, '/');
				other = other ? other + 1 : s->file->path;
				Buf b = {0};
				bufprintf(&b, "declared in two files, also in %s: .gcn files share their globals without declaring them again", other);
				diag(r, t, SEV_ERROR, b.b)->related = s;
				return;
			}
			continue;
		}
		if (before(r->p, s, mine)) {
			diag(r, t, SEV_ERROR, "inconsistent redeclaration")->related = s;
			return;
		}
	}
}

/* macro returns the symbol for a preprocessor symbol in force at t, if
 * any: one defined in (or included into) the file, or predefined. */
static StrMap predefdefs; /* name -> MacroDef *, shared */

static Symbol *macro(Resolver *r, Token *t) {
	if (r->f->preprocessed)
		return NULL;
	MacroDef *def = NULL;
	const char *name = text(r->f, t);
	for (size_t i = 0; i < r->f->nmacros; i++) {
		MacroScope *m = &r->f->macros[i];
		if (strlen(m->def->name) == t->len && !memcmp(m->def->name, name, t->len) &&
		    m->from <= t->offset && t->offset < m->until)
			def = m->def;
	}
	if (!def) {
		const Predefined *pd = builtin_predefined(name, t->len);
		if (!pd)
			return NULL;
		def = strmap_get(&predefdefs, name, t->len);
		if (!def) {
			def = xcalloc(1, sizeof *def);
			def->name = pd->name;
			def->value = "1";
			def->path = "";
			def->predefined = pd;
			strmap_put(&predefdefs, name, t->len, def);
		}
	}
	char key[sizeof def];
	memcpy(key, &def, sizeof def);
	Symbol *s = strmap_get(&r->info->macrosyms, key, sizeof key);
	if (!s) {
		s = newsym(def->name, strlen(def->name), S_MACRO, NULL, NULL, NULL);
		s->macro = def;
		strmap_put(&r->info->macrosyms, key, sizeof key, s);
	}
	return s;
}

static Symbol *getlocal(Resolver *r, Token *t) {
	return r->locals ? strmap_get(&r->locals->byname, text(r->f, t), t->len) : NULL;
}

static void putlocal(Resolver *r, Symbol *s) {
	strmap_put(&r->locals->byname, s->name, strlen(s->name), s);
	VPUSH(r->locals->syms, s);
}

Symbol *sema_modglobal(Program *p, const SemaFile *f, const char *name, size_t n) {
	SymVec *syms = strmap_get(&p->modglobals, name, n);
	for (size_t i = 0; syms && i < syms->n; i++) {
		Symbol *s = syms->v[i];
		bool own = (f->module && !strcmp(f->module, s->module)) || s->file == f;
		/* a name beginning with _ is its file's own, private */
		if (own || (name[0] != '_' && sema_links(f, s->module)))
			return s;
	}
	return NULL;
}

/* global finds a global name as the resolver's file sees it: the
 * program's own declarations first, as a declaration hides a built-in;
 * then the procedures and globals of the library modules the file links;
 * then the built-ins, Gcon's only in a .gcn file (sema_links). In a
 * module's own file its modules' names come first, and in any file its
 * private ones, so that a program cannot reach inside it. */
static Symbol *global(Resolver *r, Token *t) {
	Symbol *m = sema_modglobal(r->p, r->f, text(r->f, t), t->len);
	if (m && (r->f->module || m->file == r->f))
		return m;
	Symbol *s = sema_global(r->p, text(r->f, t), t->len);
	if (s && s->kind != S_BUILTIN)
		return s;
	if (m)
		return m;
	if (s && s->builtin && !sema_links(r->f, builtin_module(s->builtin)))
		return NULL;
	return s;
}

/* ident resolves an identifier used in an expression. A preprocessor
 * symbol takes precedence over everything: icont substitutes it before
 * parsing. */
static void ident(Resolver *r, Token *t) {
	Symbol *s;
	if ((s = macro(r, t)) || (s = getlocal(r, t)) || (s = global(r, t))) {
		use(r, t, s);
		return;
	}
	s = newsym(text(r->f, t), t->len, S_IMPLICIT, r->f, t, r->proc);
	putlocal(r, s);
	use(r, t, s);
	if (r->p->complete)
		diag(r, t, SEV_WARNING, "undeclared identifier");
}

/* isassignop reports whether k assigns to its left operand. */
static bool isassignop(TokKind k) {
	const char *s = tok_name(k);
	size_t n = strlen(s);
	return !strcmp(s, ":=:") || !strcmp(s, "<-") || !strcmp(s, "<->") || (n >= 2 && !strcmp(s + n - 2, ":="));
}

/* An entry of the expression walk's stack: a node to visit, or (post)
 * one whose children have been visited. */
typedef struct Pending {
	Node *n;
	bool post;
} Pending;

static void pushchild(void *ctx, Token *t, Node *n) {
	(void)t;
	if (n) {
		Pending e = {n, false};
		VPUSH(*(VEC(Pending) *)ctx, e);
	}
}

/* expr resolves an expression and everything in it, in source order. */
static void expr(Resolver *r, Node *x) {
	if (!x)
		return;
	VEC(Pending) stk = {0}, kids = {0};
	Pending root = {x, false};
	VPUSH(stk, root);
	while (stk.n) {
		Pending e = stk.v[--stk.n];
		Node *n = e.n;
		if (e.post) {
			/* Assigning to a built-in function is legal, but replaces
			 * it throughout the program: usually a variable that
			 * happens to share its name (e.g. "name" or "pos").
			 * Assigning to procedures and record constructors is an
			 * Icon idiom, so is not reported. */
			Node *id = n->binary.x;
			Symbol *s;
			if (id && id->kind == N_IDENT && id->ident.name && n->binary.op &&
			    isassignop(n->binary.op->kind) && (s = usedby(r, id->ident.name)) && s->kind == S_BUILTIN) {
				Buf b = {0};
				bufprintf(&b, "assignment to built-in function \"%s\" replaces it throughout the program", s->name);
				Diagnostic d = {id->ident.name->offset, id->ident.name->offset + id->ident.name->len,
					SEV_WARNING, b.b, NULL};
				VPUSH(r->info->diags, d);
			}
			continue;
		}
		switch (n->kind) {
		case N_IDENT:
			if (n->ident.name)
				ident(r, n->ident.name);
			continue;
		case N_KEYWORD: {
			Token *t = n->keyword.name;
			if (!t)
				continue;
			const Keyword *k = builtin_keyword(text(r->f, t), t->len);
			if (!k)
				diag(r, t, SEV_ERROR, "invalid keyword");
			else if (!sema_links(r->f, builtin_keymodule(k))) {
				Buf b = {0};
				bufprintf(&b, "\"&%s\": a Gcon keyword, which needs a .gcn file", k->name);
				Diagnostic d = {t->offset, t->offset + t->len, SEV_ERROR, b.b, NULL};
				VPUSH(r->info->diags, d);
			}
			r->info->keywords[tokindex(r->f, t)] = k;
			r->info->iskeyword[tokindex(r->f, t)] = true;
			continue;
		}
		case N_LITERAL:
			if (n->literal.tok && n->literal.tok->kind == T_USETLIT && !n->literal.tok->implicit && !r->f->gcon)
				diag(r, n->literal.tok, SEV_ERROR, "a uset literal, which needs a .gcn file");
			if (n->literal.tok && n->literal.tok->kind == T_STRINGLIT && !n->literal.tok->implicit && !r->f->gcon &&
			    text(r->f, n->literal.tok)[0] == '$')
				diag(r, n->literal.tok, SEV_ERROR, "a $\"...\" string, which needs a .gcn file");
			continue;
		case N_FIELD:
			if (n->field.name) {
				Token *t = n->field.name;
				SymVec *v = strmap_get(&r->p->fields, text(r->f, t), t->len);
				static SymVec none;
				r->info->fielduses[tokindex(r->f, t)] = v ? v : &none;
			}
			break;
		case N_BINARY: {
			Pending post = {n, true};
			VPUSH(stk, post);
			break;
		}
		default:
			break;
		}
		/* Visit the child nodes in source order. */
		kids.n = 0;
		syn_children(n, pushchild, &kids);
		for (size_t i = kids.n; i-- > 0;)
			VPUSH(stk, kids.v[i]);
	}
	free(stk.v);
	free(kids.v);
}

static void procdecl(Resolver *r, Node *d);

static void decl(Resolver *r, Node *d) {
	switch (d->kind) {
	case N_GLOBAL:
		for (size_t i = 0; i < d->global.names.elems.n; i++)
			globaldeclname(r, d->global.names.elems.v[i], S_GLOBAL);
		break;
	case N_RECORD: {
		if (r->f->module && d->record.name)
			diag(r, d->record.name, SEV_ERROR,
				"a record in a module of Gcon's library, whose values would carry its names into the program");
		globaldeclname(r, d->record.name, S_RECORD);
		StrMap seen = {0};
		for (size_t i = 0; i < d->record.fields.elems.n; i++) {
			Token *t = d->record.fields.elems.v[i];
			if (!t)
				continue;
			SymVec *v = strmap_get(&r->p->fields, text(r->f, t), t->len);
			for (size_t j = 0; v && j < v->n; j++)
				if (v->v[j]->decl == t)
					use(r, t, v->v[j]);
			/* As icont, which installs fields as identifiers. */
			if (strmap_get(&seen, text(r->f, t), t->len))
				diag(r, t, SEV_ERROR, "redeclared identifier");
			strmap_put(&seen, text(r->f, t), t->len, t);
		}
		strmap_free(&seen);
		break;
	}
	case N_INVOCABLE:
		for (size_t i = 0; i < d->invocable.items.elems.n; i++) {
			Token *t = d->invocable.items.elems.v[i]->invitem.name;
			Symbol *s;
			if (t && t->kind == T_IDENT && (s = global(r, t)))
				use(r, t, s);
		}
		break;
	case N_PROC:
		globaldeclname(r, d->proc.name, S_PROCEDURE);
		procdecl(r, d);
		break;
	default:
		break;
	}
}

/* declare declares a parameter, local or static: as icont's install,
 * the same kind twice is redeclared, different kinds inconsistent. */
static void declare(Resolver *r, Token *t, SymKind k) {
	if (!t || t->kind != T_IDENT)
		return;
	Symbol *old = getlocal(r, t);
	if (old) {
		diag(r, t, SEV_ERROR, old->kind == k ? "redeclared identifier" : "inconsistent redeclaration")
			->related = old;
		use(r, t, old);
		return;
	}
	Symbol *s = newsym(text(r->f, t), t->len, k, r->f, t, r->proc);
	putlocal(r, s);
	use(r, t, s);
}

static void procdecl(Resolver *r, Node *d) {
	r->proc = d;
	r->locals = xcalloc(1, sizeof *r->locals);
	r->locals->proc = d;
	VPUSH(r->info->locals, r->locals);
	for (size_t i = 0; i < d->proc.params.elems.n; i++)
		declare(r, d->proc.params.elems.v[i], S_PARAM);
	for (size_t i = 0; i < d->proc.locals.n; i++) {
		Node *l = d->proc.locals.v[i];
		SymKind k = l->local.keyword && l->local.keyword->kind == T_STATIC ? S_STATIC : S_LOCAL;
		for (size_t j = 0; j < l->local.names.elems.n; j++)
			declare(r, l->local.names.elems.v[j], k);
	}
	if (d->proc.initial)
		expr(r, d->proc.initial->initial.x);
	for (size_t i = 0; i < d->proc.body.elems.n; i++)
		expr(r, d->proc.body.elems.v[i]);
	r->proc = NULL;
	r->locals = NULL;
}

/* A stable sort of the diagnostics by offset (insertion: they are
 * nearly in order already). */
static void sortdiags(SemaInfo *info) {
	for (size_t i = 1; i < info->diags.n; i++) {
		Diagnostic d = info->diags.v[i];
		size_t j = i;
		for (; j > 0 && info->diags.v[j - 1].offset > d.offset; j--)
			info->diags.v[j] = info->diags.v[j - 1];
		info->diags.v[j] = d;
	}
}

SemaInfo *sema_resolve(Program *p, SemaFile *f) {
	size_t nt = f->syn->toks.n;
	SemaInfo *info = xcalloc(1, sizeof *info);
	info->file = f;
	info->uses = xcalloc(nt, sizeof *info->uses);
	info->fielduses = xcalloc(nt, sizeof *info->fielduses);
	info->keywords = xcalloc(nt, sizeof *info->keywords);
	info->iskeyword = xcalloc(nt, sizeof *info->iskeyword);
	Resolver r = {.p = p, .info = info, .f = f};
	for (size_t i = 0; i < f->syn->decls.n; i++)
		decl(&r, f->syn->decls.v[i]);
	sortdiags(info);
	return info;
}

ProcLocals *sema_locals(SemaInfo *info, Node *proc) {
	for (size_t i = 0; i < info->locals.n; i++)
		if (info->locals.v[i]->proc == proc)
			return info->locals.v[i];
	return NULL;
}

static void freesym(Symbol *s) {
	free((char *)s->name);
	free(s);
}

static void freesyms(void *ctx, const char *key, size_t n, void *val) {
	(void)ctx, (void)key, (void)n;
	SymVec *v = val;
	for (size_t i = 0; i < v->n; i++)
		freesym(v->v[i]);
	free(v->v);
	free(v);
}

void sema_free_program(Program *p) {
	if (!p)
		return;
	strmap_each(&p->globals, freesyms, NULL);
	strmap_free(&p->globals);
	strmap_each(&p->fields, freesyms, NULL);
	strmap_free(&p->fields);
	strmap_each(&p->modglobals, freesyms, NULL);
	strmap_free(&p->modglobals);
	free(p);
}

static void freemacrosym(void *ctx, const char *key, size_t n, void *val) {
	(void)ctx, (void)key, (void)n;
	freesym(val);
}

void sema_free_info(SemaInfo *info) {
	if (!info)
		return;
	free(info->uses);
	free(info->fielduses);
	free((void *)info->keywords);
	free(info->iskeyword);
	for (size_t i = 0; i < info->locals.n; i++) {
		ProcLocals *pl = info->locals.v[i];
		for (size_t j = 0; j < pl->syms.n; j++)
			freesym(pl->syms.v[j]);
		free(pl->syms.v);
		strmap_free(&pl->byname);
		free(pl);
	}
	free(info->locals.v);
	for (size_t i = 0; i < info->diags.n; i++)
		free((char *)info->diags.v[i].msg);
	free(info->diags.v);
	strmap_each(&info->macrosyms, freemacrosym, NULL);
	strmap_free(&info->macrosyms);
	free(info);
}
