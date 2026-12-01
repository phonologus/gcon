/*
 * Doc comments (doccomment.h): comment lines to the documentation's
 * Markdown, by Go's rules, without recursion.
 */
#include "doccomment.h"

#include <stdlib.h>
#include <string.h>

/* text is a comment line's text: the # taken off, a ":" after it (the
 * IPL's summary mark) too, tabs expanded as in the file (the # in
 * column 1). NULL for a rule. */
static char *text(const char *line) {
	const char *s = line;
	int col = 0;
	if (*s == '#')
		s++, col++;
	if (*s == ':')
		s++, col++;
	bool rule = true;
	for (const char *p = s; *p; p++)
		if (!strchr("#=-*_ \t\r", *p))
			rule = false;
	if (rule && strspn(s + strspn(s, " \t"), "#=-*_") >= 3)
		return NULL;
	Buf b = {0};
	for (; *s && *s != '\r' && *s != '\n'; s++) {
		if (*s == '\t') {
			do
				bufputc(&b, ' '), col++;
			while (col % 8);
		} else
			bufputc(&b, *s), col++;
	}
	while (b.n && b.b[b.n - 1] == ' ')
		b.b[--b.n] = 0;
	return b.b ? b.b : xstrndup("", 0);
}

static size_t indent(const char *s) { return strspn(s, " "); }

/* listmarker: the width of a list item's marker at s, or 0. */
static size_t listmarker(const char *s) {
	if ((s[0] == '-' || s[0] == '*' || s[0] == '+') && s[1] == ' ')
		return 2;
	size_t i = 0;
	while (s[i] >= '0' && s[i] <= '9')
		i++;
	if (i && i < 4 && (s[i] == '.' || s[i] == ')') && s[i + 1] == ' ')
		return i + 2;
	return 0;
}

/* esc appends literal text, escaped so that Markdown reads it as text:
 * its punctuation, and at the start of a line what would begin a block. */
static void esc(Buf *b, const char *s, bool linestart) {
	if (linestart && (strchr("#|>-=+", s[0]) || listmarker(s))) { /* * and _ are escaped below */
		size_t k = strspn(s, "0123456789");
		bufadd(b, s, k);
		s += k;
		bufputc(b, '\\');
	}
	for (; *s; s++) {
		if (strchr("\\`*[]<_", *s))
			bufputc(b, '\\');
		bufputc(b, *s);
	}
}

/* sep ends what b holds with a blank line, before a new block. */
static void sep(Buf *b) {
	while (b->n && !(b->n >= 2 && b->b[b->n - 1] == '\n' && b->b[b->n - 2] == '\n'))
		bufputc(b, '\n');
}

/* code appends lines [from, to) of t as a code block, less their
 * common indentation; blank lines at its end are dropped. */
static void code(Buf *b, char *const *t, size_t from, size_t to) {
	while (to > from && !*t[to - 1])
		to--;
	size_t min = (size_t)-1;
	for (size_t i = from; i < to; i++)
		if (*t[i] && indent(t[i]) < min)
			min = indent(t[i]);
	sep(b);
	bufputs(b, "```\n");
	for (size_t i = from; i < to; i++) {
		const char *s = *t[i] ? t[i] + min : t[i];
		if (!strncmp(s, "```", 3))
			bufputc(b, ' ');
		bufputs(b, s);
		bufputc(b, '\n');
	}
	bufputs(b, "```\n");
}

/* synopsis reports whether s is a reference synopsis, as the book's
 * Appendix D writes them: a call, a colon and its result's type, and
 * perhaps a tag after it ("ucenter(s1, i, s2) : s3   center string"). */
static bool synopsis(const char *s) {
	size_t i = 0;
	if (!((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= 'A' && s[0] <= 'Z') || s[0] == '_'))
		return false;
	while ((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= '0' && s[i] <= '9') || s[i] == '_')
		i++;
	if (s[i] != '(')
		return false;
	const char *close = strchr(s + i, ')');
	return close && !strncmp(close, ") : ", 4);
}

/* textfield reports whether a field of kind is text, not a table: See
 * also, and the graphics book's Values, Initial value and Link. */
static bool textfield(char kind) { return kind != 'D' && kind != 'E'; }

/* textlabel: a text field's label. */
static const char *textlabel(char kind) {
	return kind == 'V' ? "Values:" : kind == 'I' ? "Initial value:" : kind == 'L' ? "Link:" : "See also:";
}

/* schemlabel: the length of a schematic paragraph's label at s
 * ("Defaults: ", "Error: ", "See also: ", "Initial value: "), and its
 * kind, or 0. */
static size_t schemlabel(const char *s, char *kind) {
	static const struct {
		const char *label;
		char kind;
	} labels[] = {{"Defaults:", 'D'}, {"Default:", 'D'}, {"Errors:", 'E'}, {"Error:", 'E'}, {"See also:", 'S'},
		/* the graphics book's */
		{"Values:", 'V'}, {"Initial value:", 'I'}, {"Link:", 'L'}};
	for (size_t i = 0; i < sizeof labels / sizeof labels[0]; i++) {
		size_t n = strlen(labels[i].label);
		if (!strncmp(s, labels[i].label, n) && (s[n] == ' ' || !s[n])) {
			*kind = labels[i].kind;
			return n + (s[n] == ' ');
		}
	}
	return 0;
}

/* schematic appends a Default, Error or text field's paragraph (its text,
 * the label gone) as the reference writes it: a table of the items its
 * semicolons separate, each the argument (or error number) and what
 * follows, or a text field's label in bold and the text. */
static void schematic(Buf *b, char kind, const char *text) {
	sep(b);
	if (textfield(kind)) {
		bufprintf(b, "**%s** ", textlabel(kind));
		esc(b, text, false);
		bufputc(b, '\n');
		return;
	}
	size_t items = 1;
	for (const char *p = text; *p; p++)
		items += *p == ';';
	bufprintf(b, "| %s%s | |\n|---|---|\n", kind == 'D' ? "Default" : "Error", items > 1 ? "s" : "");
	const char *p = text;
	while (*p) {
		const char *e = strchr(p, ';');
		if (!e)
			e = p + strlen(p);
		while (p < e && *p == ' ')
			p++;
		const char *sp = p;
		while (sp < e && *sp != ' ')
			sp++;
		char *head = xstrndup(p, (size_t)(sp - p)), *rest = xstrndup(sp < e ? sp + 1 : sp, (size_t)(e - (sp < e ? sp + 1 : sp)));
		size_t rn = strlen(rest);
		while (rn && rest[rn - 1] == ' ')
			rest[--rn] = 0;
		if (kind == 'D') {
			bufputs(b, "| `");
			bufputs(b, head);
			bufputs(b, "` | ");
		} else {
			bufputs(b, "| ");
			esc(b, head, false);
			bufputs(b, " | ");
		}
		/* a table cell: | escaped too */
		for (const char *r = rest; *r; r++) {
			if (strchr("\\`*[]<_|", *r))
				bufputc(b, '\\');
			bufputc(b, *r);
		}
		bufputs(b, " |\n");
		free(head);
		free(rest);
		p = *e ? e + 1 : e;
	}
}

char *doccomment_md(char *const *lines, size_t n) {
	VEC(char *) t = {0};
	for (size_t i = 0; i < n; i++) {
		char *s = text(lines[i]);
		if (s)
			VPUSH(t, s);
	}
	/* the comment's own indentation: the least of its lines' */
	size_t base = (size_t)-1;
	for (size_t i = 0; i < t.n; i++)
		if (t.v[i][0] && indent(t.v[i]) < base)
			base = indent(t.v[i]);
	if (base == (size_t)-1)
		return xstrndup("", 0);
	for (size_t i = 0; i < t.n; i++)
		t.v[i] = t.v[i][0] ? t.v[i] + base : t.v[i];
	Buf b = {0};
	enum { None, Para, Item } st = None;
	size_t first = 0;
	while (first < t.n && !*t.v[first])
		first++;
	for (size_t i = 0; i < t.n;) {
		const char *s = t.v[i];
		if (!*s) {
			st = None;
			i++;
			continue;
		}
		/* the reference's schematic: a synopsis as the first line, and
		 * Default, Error and See also paragraphs */
		if (i == first && synopsis(s) && (i + 1 == t.n || !*t.v[i + 1])) {
			code(&b, t.v, i, i + 1);
			i++;
			continue;
		}
		char kind;
		size_t lab;
		if (st != Para && indent(s) == 0 && (lab = schemlabel(s, &kind))) {
			/* items: separated by semicolons, or one to a line, a line
			 * indented to the value's column beginning the next (as
			 * gcon fmt lays them out); one indented further continues
			 * an item's text */
			size_t vc = lab + indent(s + lab);
			Buf para = {0};
			bufputs(&para, s + vc);
			size_t j = i + 1;
			while (j < t.n && *t.v[j] && !schemlabel(t.v[j], &(char){0})) {
				bool item = !textfield(kind) && indent(t.v[j]) == vc && !(para.n && para.b[para.n - 1] == ';');
				bufputs(&para, item ? "; " : " ");
				bufputs(&para, t.v[j] + indent(t.v[j]));
				j++;
			}
			schematic(&b, kind, para.b ? para.b : "");
			free(para.b);
			st = None;
			i = j;
			continue;
		}
		size_t in = indent(s), mk = listmarker(s);
		if (st == Item && in > 0 && !listmarker(s + in)) {
			/* an item's continuation */
			bufputc(&b, ' ');
			esc(&b, s + in, false);
			i++;
			continue;
		}
		if (in > 0) {
			/* code: indented lines, and blank lines between them */
			size_t j = i;
			while (j < t.n && (!*t.v[j] || indent(t.v[j]) > 0))
				j++;
			code(&b, t.v, i, j);
			st = None;
			i = j;
			continue;
		}
		if (s[0] == '#' && s[1] == ' ') {
			sep(&b);
			bufputs(&b, "### ");
			esc(&b, s + 2, false);
			bufputc(&b, '\n');
			st = None;
			i++;
			continue;
		}
		if (mk) {
			if (st != Item)
				sep(&b);
			else
				bufputc(&b, '\n');
			if (s[0] >= '0' && s[0] <= '9')
				bufprintf(&b, "%d. ", atoi(s)); /* numbered, as written */
			else
				bufputs(&b, "- ");
			esc(&b, s + mk, false);
			st = Item;
			i++;
			continue;
		}
		if (st == Para)
			bufputc(&b, ' ');
		else
			sep(&b);
		esc(&b, s, st != Para);
		st = Para;
		i++;
	}
	while (b.n && b.b[b.n - 1] == '\n')
		b.b[--b.n] = 0;
	return b.b ? b.b : xstrndup("", 0);
}

/* declaration: the kind of declaration a line begins, or NULL. */
static const char *declaration(const char *s, size_t n, const char **name, size_t *namelen) {
	static const char *const kinds[] = {"procedure", "record", "global"};
	for (size_t k = 0; k < 3; k++) {
		size_t kl = strlen(kinds[k]);
		if (n > kl && !strncmp(s, kinds[k], kl) && (s[kl] == ' ' || s[kl] == '\t')) {
			const char *p = s + kl;
			while (p < s + n && (*p == ' ' || *p == '\t'))
				p++;
			const char *q = p;
			while (q < s + n && ((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9') || *q == '_'))
				q++;
			if (q == p)
				return NULL;
			*name = p, *namelen = (size_t)(q - p);
			return kinds[k];
		}
	}
	return NULL;
}

DocDecls doccomment_file(const char *src, size_t n, char **filedoc) {
	DocDecls v = {0};
	*filedoc = xstrndup("", 0);
	VEC(char *) cmt = {0}; /* the comment lines just above */
	int cmtline = 0;       /* the first of them's line */
	bool top = true;       /* no code yet */
	bool gap = false;      /* a blank line since the comment */
	int line = 0;
	for (size_t i = 0; i < n;) {
		const char *e = memchr(src + i, '\n', n - i);
		size_t len = e ? (size_t)(e - (src + i)) : n - i;
		const char *s = src + i;
		line++;
		i += len + 1;
		size_t sp = 0;
		while (sp < len && (s[sp] == ' ' || s[sp] == '\t'))
			sp++;
		if (sp == len || (len - sp == 1 && s[sp] == '\r')) {
			if (cmt.n)
				gap = true;
			continue;
		}
		if (s[sp] == '#') {
			if (gap) {
				/* a comment before a blank line: the file's, at its top */
				if (top && !**filedoc)
					*filedoc = doccomment_md(cmt.v, cmt.n);
				cmt.n = 0;
				gap = false;
			}
			if (!cmt.n)
				cmtline = line;
			VPUSH(cmt, xstrndup(s + sp, len - sp));
			continue;
		}
		const char *name;
		size_t nl;
		const char *kind = sp == 0 ? declaration(s, len, &name, &nl) : NULL;
		if (top && cmt.n && !**filedoc && (gap || !kind)) {
			/* the comment at the top, before a blank line or code that is not
			 * a declaration: the file's */
			*filedoc = doccomment_md(cmt.v, cmt.n);
			cmt.n = 0;
		}
		if (kind) {
			if (gap)
				cmt.n = 0;
			size_t above = cmt.n; /* the comment lines above, before a "#:" */
			/* the heading: the line, to a comment on it */
			size_t hl = len;
			const char *hash = memchr(s, '#', len);
			if (hash) {
				/* an IPL summary, "#:", on the line */
				if (hash + 1 < s + len && hash[1] == ':')
					VPUSH(cmt, xstrndup(hash, (size_t)(s + len - hash)));
				hl = (size_t)(hash - s);
			}
			while (hl && (s[hl - 1] == ' ' || s[hl - 1] == '\t' || s[hl - 1] == '\r'))
				hl--;
			char **lines = xcalloc(above + 1, sizeof *lines);
			if (above)
				memcpy(lines, cmt.v, above * sizeof *lines);
			DocDecl d = {(char *)kind, xstrndup(name, nl), xstrndup(s, hl), doccomment_md(cmt.v, cmt.n), line,
				lines, above, cmtline};
			VPUSH(v, d);
		}
		top = false;
		cmt.n = 0;
		gap = false;
	}
	if (top && cmt.n && !**filedoc)
		*filedoc = doccomment_md(cmt.v, cmt.n);
	return v;
}

static bool identchar(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }

/* inheading reports whether the identifier w (n bytes) is in the
 * declaration's heading: one of a global's names, say. */
static bool inheading(const char *decl, const char *w, size_t n) {
	char *word = xstrndup(w, n);
	for (const char *s = decl; (s = strstr(s, word));) {
		if ((s == decl || !identchar((unsigned char)s[-1])) && !identchar((unsigned char)s[n]))
			return true;
		s++;
	}
	return false;
}

static void warn(DocWarnings *out, int line, const char *msg) {
	DocWarning w = {line, xstrndup(msg, strlen(msg))};
	VPUSH(*out, w);
}

void doccomment_lint(const DocDecl *d, DocNamed *named, void *ctx, DocWarnings *out) {
	/* the lines' text, and each one's line in the file */
	VEC(char *) t = {0};
	VEC(int) at = {0};
	for (size_t i = 0; i < d->nlines; i++) {
		char *s = text(d->lines[i]);
		if (s) {
			VPUSH(t, s);
			VPUSH(at, d->firstline + (int)i);
		}
	}
	size_t base = (size_t)-1;
	for (size_t i = 0; i < t.n; i++)
		if (t.v[i][0] && indent(t.v[i]) < base)
			base = indent(t.v[i]);
	if (base == (size_t)-1)
		return;
	for (size_t i = 0; i < t.n; i++)
		t.v[i] = t.v[i][0] ? t.v[i] + base : t.v[i];

	/* a comment that begins with another declaration's name */
	for (size_t i = 0; i < t.n; i++) {
		const char *s = t.v[i];
		if (!*s)
			continue;
		size_t n = 0;
		while (identchar((unsigned char)s[n]))
			n++;
		if (n && !(s[0] >= '0' && s[0] <= '9') && s[n] == ' ' && !inheading(d->decl, s, n) && named(ctx, s, n)) {
			Buf m = {0};
			bufprintf(&m, "doc comment begins with \"%.*s\", another declaration's name, but documents \"%s\"", (int)n, s, d->name);
			warn(out, at.v[i], m.b);
		}
		break;
	}

	/* lines that will not read as they look: as the reader reads them */
	enum { None, Para, Item, Code } st = None;
	for (size_t i = 0; i < t.n; i++) {
		const char *s = t.v[i];
		if (!*s) {
			if (st != Code)
				st = None;
			continue;
		}
		size_t in = indent(s);
		bool mk = listmarker(s) != 0, head = s[0] == '#' && s[1] == ' ';
		if (st == Para && in > 0 && in <= 3) {
			warn(out, at.v[i], "doc comment: a line indented a little directly after text is shown as code; "
				"put a blank line before code, or take the indentation off to continue the text");
			st = Code;
			continue;
		}
		if (st == Item && in == 0 && !mk && !head) {
			warn(out, at.v[i], "doc comment: a line directly after a list item ends the list; "
				"indent it to continue the item, or put a blank line before it");
			st = Para;
			continue;
		}
		if (in > 0 && st != Item)
			st = Code;
		else if (head)
			st = None;
		else if (mk || (st == Item && in > 0))
			st = Item;
		else
			st = Para;
	}
}

char *doccomment_firstword(const DocDecl *d) {
	for (size_t i = 0; i < d->nlines; i++) {
		char *s = text(d->lines[i]);
		if (!s || !*s)
			continue;
		s += indent(s);
		size_t n = 0;
		while (identchar((unsigned char)s[n]))
			n++;
		return n && !(s[0] >= '0' && s[0] <= '9') && s[n] == ' ' ? xstrndup(s, n) : NULL;
	}
	return NULL;
}

/* ---- gcon fmt: a doc comment in the reference's schematic, tidied */

enum { TagColumn = 40, TidyWidth = 72 };

typedef struct Field {
	char kind;      /* 'D', 'E'; or a text field: 'S', 'V', 'I', 'L' (textfield) */
	char **head;    /* D, E: each item's argument (or error number) */
	char **rest;    /*        and its text */
	size_t n;
	char *text;     /* S */
} Field;

/* tidyfield reads a field paragraph, lines [i, j) of t (the first
 * holding the label), as doccomment_md reads it. */
static Field tidyfield(char *const *t, size_t i, size_t j, char kind) {
	Field f = {.kind = kind};
	size_t lab = schemlabel(t[i], &(char){0});
	size_t vc = lab + indent(t[i] + lab);
	Buf b = {0};
	bufputs(&b, t[i] + vc);
	for (size_t k = i + 1; k < j; k++) {
		bool item = !textfield(kind) && indent(t[k]) == vc && !(b.n && b.b[b.n - 1] == ';');
		bufputs(&b, item ? "; " : " ");
		bufputs(&b, t[k] + indent(t[k]));
	}
	char *s = b.b ? b.b : xstrndup("", 0);
	if (textfield(kind)) {
		f.text = s;
		return f;
	}
	VEC(char *) hv = {0};
	VEC(char *) rv = {0};
	for (char *p = s; *p;) {
		char *e = strchr(p, ';');
		if (!e)
			e = p + strlen(p);
		while (p < e && *p == ' ')
			p++;
		char *q = p;
		while (q < e && *q != ' ')
			q++;
		char *r = q;
		while (r < e && *r == ' ')
			r++;
		size_t rn = (size_t)(e - r);
		while (rn && r[rn - 1] == ' ')
			rn--;
		if (q > p) {
			/* a Default's argument may be several: "x, y" */
			if (kind == 'D')
				while (q > p && q[-1] == ',' && r < e) {
					q = r;
					while (q < e && *q != ' ')
						q++;
					r = q;
					while (r < e && *r == ' ')
						r++;
					rn = (size_t)(e - r);
					while (rn && r[rn - 1] == ' ')
						rn--;
				}
			VPUSH(hv, xstrndup(p, (size_t)(q - p)));
			VPUSH(rv, xstrndup(r, rn));
		}
		p = *e ? e + 1 : e;
	}
	free(s);
	f.head = hv.v, f.rest = rv.v, f.n = hv.n;
	return f;
}

typedef VEC(char *) Lines;

/* wrapped appends text after prefix (which ends where the text begins),
 * wrapping it at TidyWidth onto lines indented to wcol. */
static void wrapped(Lines *out, const char *prefix, const char *text, size_t wcol) {
	Buf b = {0};
	bufputs(&b, prefix);
	int first = 1; /* the prefix ends where the text begins */
	const char *p = text;
	while (*p) {
		while (*p == ' ')
			p++;
		const char *e = p;
		while (*e && *e != ' ')
			e++;
		if (!*p)
			break;
		if (!first && b.n + 1 + (size_t)(e - p) > TidyWidth) {
			VPUSH(*out, b.b);
			b = (Buf){0};
			bufputs(&b, "#");
			for (size_t k = 1; k < wcol; k++)
				bufputc(&b, ' ');
			first = 1;
		}
		if (!first)
			bufputc(&b, ' ');
		bufadd(&b, p, (size_t)(e - p));
		first = 0;
		p = e;
	}
	VPUSH(*out, b.b ? b.b : xstrndup("#", 1));
}


static const char *fieldlabel(const Field *f) {
	if (textfield(f->kind))
		return textlabel(f->kind);
	if (f->kind == 'D')
		return f->n > 1 ? "Defaults:" : "Default:";
	return f->n > 1 ? "Errors:" : "Error:";
}

/* emitfields appends fields, after a blank line: their values aligned
 * after the longest label, and each Default or Error item on its own
 * line, its argument (or number) padded to the widest. */
static void emitfields(Lines *out, Field *fs, size_t nf) {
	if (!nf)
		return;
	size_t labw = 0;
	for (size_t k = 0; k < nf; k++)
		if (strlen(fieldlabel(&fs[k])) > labw)
			labw = strlen(fieldlabel(&fs[k]));
	size_t vc = 2 + labw + 1; /* "# ", the label, a space */
	VPUSH(*out, xstrndup("#", 1));
	for (size_t k = 0; k < nf; k++) {
		Field *f = &fs[k];
		if (textfield(f->kind)) {
			Buf p = {0};
			bufprintf(&p, "# %-*s ", (int)labw, fieldlabel(f));
			wrapped(out, p.b, f->text, vc);
			continue;
		}
		size_t hw = 0;
		for (size_t m = 0; m < f->n; m++)
			if (strlen(f->head[m]) > hw)
				hw = strlen(f->head[m]);
		for (size_t m = 0; m < f->n; m++) {
			Buf p = {0};
			if (m == 0)
				bufprintf(&p, "# %-*s %-*s ", (int)labw, fieldlabel(f), (int)hw, f->head[m]);
			else
				bufprintf(&p, "#%*s%-*s ", (int)(vc - 1), "", (int)hw, f->head[m]);
			wrapped(out, p.b, f->rest[m], vc + hw + 1);
		}
	}
}

char **doccomment_tidy(char *const *lines, size_t n, size_t *outn) {
	Lines t = {0};
	for (size_t i = 0; i < n; i++) {
		char *s = text(lines[i]);
		if (!s || lines[i][0] != '#' || lines[i][1] == ':')
			return NULL; /* a rule, or not a plain comment: left as it is */
		VPUSH(t, s);
	}
	size_t base = (size_t)-1;
	for (size_t i = 0; i < t.n; i++)
		if (t.v[i][0] && indent(t.v[i]) < base)
			base = indent(t.v[i]);
	if (base == (size_t)-1)
		return NULL;
	for (size_t i = 0; i < t.n; i++)
		t.v[i] = t.v[i][0] ? t.v[i] + base : t.v[i];
	size_t i = 0;
	while (i < t.n && !*t.v[i])
		i++;
	if (i == t.n || !synopsis(t.v[i]))
		return NULL;

	Lines out = {0};
	/* the synopsis, its tag (after two or more spaces) at TagColumn */
	const char *s = t.v[i], *c = strstr(s, ") : ");
	const char *tag = c ? strstr(c, "  ") : NULL;
	size_t sn = tag ? (size_t)(tag - s) : strlen(s);
	Buf b = {0};
	bufputs(&b, "# ");
	bufadd(&b, s, sn);
	if (tag) {
		while (*tag == ' ')
			tag++;
		do
			bufputc(&b, ' ');
		while (b.n < 2 + TagColumn || b.b[b.n - 2] != ' ');
		bufputs(&b, tag);
	}
	VPUSH(out, b.b);
	i++;
	/* the rest, block by block: paragraphs and code as they are, one
	 * blank line between blocks; consecutive fields as one block */
	VEC(Field) fields = {0};
	while (i < t.n) {
		if (!*t.v[i]) {
			i++;
			continue;
		}
		char kind;
		size_t j = i + 1;
		if (indent(t.v[i]) == 0 && schemlabel(t.v[i], &kind)) {
			while (j < t.n && *t.v[j] && !schemlabel(t.v[j], &(char){0}))
				j++;
			VPUSH(fields, tidyfield(t.v, i, j, kind));
			i = j;
			continue;
		}
		emitfields(&out, fields.v, fields.n);
		fields.n = 0;
		while (j < t.n && *t.v[j] && !(indent(t.v[j]) == 0 && schemlabel(t.v[j], &(char){0})))
			j++;
		VPUSH(out, xstrndup("#", 1));
		for (size_t k = i; k < j; k++) {
			Buf l = {0};
			bufputs(&l, "# ");
			bufputs(&l, t.v[k]);
			VPUSH(out, l.b);
		}
		i = j;
	}
	emitfields(&out, fields.v, fields.n);
	*outn = out.n;
	return out.v;
}
