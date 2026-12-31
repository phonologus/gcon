/*
 * xfont.c -- the X11 display server's fonts (sdlgfx.h's ft_*): X core
 * fonts, chosen as Icon's X11 backend chooses them.
 * MIT licence, see ../LICENSE.md; alc_font, findfont, okfont, fieldcmp
 * and fontcmp follow Icon 9.5's icon/src/runtime/rxrsc.ri (public
 * domain), given the family, weight, slant and size the protocol's FONT
 * carries (the client parses Icon's font names).
 *
 * Latin-1 is the font's own, a byte a character, drawn as Arizona draws
 * it. For the rest, X's core fonts have a Unicode encoding (iso10646-1) of
 * 16 bits: a character comes from the same font under it; else, an
 * accented letter, from that font's letter with a mark placed on it; else
 * from the nearest of X's other bitmap fonts that has it; else it is "?".
 */
#define _DEFAULT_SOURCE
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <X11/Xatom.h>
#include "x11.h"
#include "../raster/utext.h"

enum { DEFAULTFONTSIZE = 14 };

/* Icon's font flags (icon/src/h/graphics.h), those used here */
enum {
   FONTFLAG_MONO = 0x1, FONTFLAG_PROPORTIONAL = 0x2, FONTFLAG_SANS = 0x4,
   FONTFLAG_SERIF = 0x8, FONTFLAG_ITALIC = 0x20, FONTFLAG_BOLD = 0x800,
};

/* the fields of an X Logical XFnt Description (icon/src/h/xwin.h) */
enum {
   XLFD_Foundry = 1, XLFD_Family = 2, XLFD_Weight = 3, XLFD_Slant = 4,
   XLFD_SetWidth = 5, XLFD_AddStyle = 6, XLFD_Size = 7, XLFD_PointSize = 8,
   XLFD_Spacing = 11, XLFD_CharSet = 13,
};

/* where a character is found */
typedef struct Char {
   unsigned c;
   XFontStruct *fs;		/* NULL: nowhere */
   int other;			/* a font other than the one asked for */
   struct Char *next;
} Char;

enum { HASH = 256 };

typedef struct {
   XFontStruct *fs;
   char *name;			/* as loaded: Arizona's WAttrib("font") */
   int looked;			/* whether what follows is set (lookup) */
   XFontStruct *ucs;		/* the font under iso10646-1, or NULL */
   char *xlfd;			/* its full name */
   int *rank;			/* the other fonts (ucslist), nearest first */
   int nrank;
   int xheight;
   Char *chars[HASH];
} XFnt;

XFontStruct *x_fontstruct(void *f) { return f ? ((XFnt *)f)->fs : NULL; }

/* field i of XLFD s */
static const char *xlfd_field(const char *s, int i)
{
   int j = 0;
   while (j < i) {
      if (*s == '\0')
         return "";
      if (*s++ == '-')
         j++;
   }
   return s;
}

/* the font's size, a scalable font's being n */
static int xlfd_size(const char *s, int n)
{
   const char *f = xlfd_field(s, XLFD_Size);
   int z;
   if (!*f)
      return 0;
   z = atoi(f);
   return z != 0 ? z : n;
}

static XFnt *tryfont(const char *s)
{
   XFontStruct *fs = XLoadQueryFont(xdpy, s);
   XFnt *f;
   if (!fs)
      return NULL;
   if (!(f = calloc(1, sizeof *f))) {
      XFreeFont(xdpy, fs);
      return NULL;
   }
   f->fs = fs;
   if (!(f->name = strdup(s))) {
      XFreeFont(xdpy, fs);
      free(f);
      return NULL;
   }
   return f;
}

/* what XLFD patterns cannot filter: an explicit size, monospacing */
static int okfont(const char *spec, int size, int flags)
{
   if (size > 0 && xlfd_size(spec, size) != size)
      return 0;
   if ((flags & FONTFLAG_MONO) && xlfd_field(spec, XLFD_Spacing)[0] == 'p')
      return 0;
   return 1;
}

/* <0 if font1 matches value in field n and font2 does not, >0 if the
 * reverse, else 0 */
static int fieldcmp(const char *font1, const char *font2, const char *value, int field)
{
   size_t len = strlen(value);
   int r1 = strncmp(xlfd_field(font1, field), value, len) == 0;
   int r2 = strncmp(xlfd_field(font2, field), value, len) == 0;
   return r2 - r1;
}

/* <0 if font1 is better, >0 if font2 is, else 0 */
static int fontcmp(const char *font1, const char *font2, int size, int flags)
{
   int n;
#define PREFER(s, f) do { int r = fieldcmp(font1, font2, s, f); if (r != 0) return r; } while (0)
#define SPURN(s, f) do { int r = fieldcmp(font1, font2, s, f); if (r != 0) return -r; } while (0)
   n = abs(size - xlfd_size(font1, size)) - abs(size - xlfd_size(font2, size));
   if (n != 0)
      return n;
   if (flags & FONTFLAG_SANS) {
      PREFER("sans", XLFD_AddStyle);
      SPURN("serif", XLFD_AddStyle);
   }
   else if (flags & FONTFLAG_SERIF) {
      PREFER("serif", XLFD_AddStyle);
      SPURN("sans", XLFD_AddStyle);
   }
   PREFER("r", XLFD_Slant);
   PREFER("medium", XLFD_Weight);
   SPURN("demi", XLFD_Weight);
   PREFER("normal", XLFD_SetWidth);
   PREFER("iso8859", XLFD_CharSet);
   SPURN("0", XLFD_PointSize);
   PREFER("adobe", XLFD_Foundry);
   return 0;
#undef PREFER
#undef SPURN
}

/* the best font of the family matching the flags and size */
static XFnt *findfont(const char *family, int size, int flags)
{
   char spec[1024];
   const char *weight = flags & FONTFLAG_BOLD ? "bold" : "*";
   const char *slant = flags & FONTFLAG_ITALIC ? "i" : "*";
   const char *spacing = flags & FONTFLAG_PROPORTIONAL ? "p" : "*";
   int n, champ, bestsize = size > 0 ? size : DEFAULTFONTSIZE;
   char **list;
   const char *p;

   snprintf(spec, sizeof spec, "-*-%s-%s-%s-*-*-*-*-*-*-%s-*-*-*", family, weight, slant, spacing);
   list = XListFonts(xdpy, spec, 2500, &n);
   if (!list)
      return NULL;
   champ = 0;
   while (champ < n && !okfont(list[champ], size, flags))
      champ++;
   if (champ >= n) {
      XFreeFontNames(list);
      return NULL;
   }
   for (int c = champ + 1; c < n; c++)
      if (okfont(list[c], size, flags) && fontcmp(list[c], list[champ], bestsize, flags) < 0)
         champ = c;
   /* a scalable font: at the size wanted */
   p = xlfd_field(list[champ], XLFD_Size);
   if (p[0] == '0' && p[1] == '-')
      snprintf(spec, sizeof spec, "%.*s%d%s", (int)(p - list[champ]), list[champ], bestsize, p + 1);
   else
      snprintf(spec, sizeof spec, "%s", list[champ]);
   XFreeFontNames(list);
   return tryfont(spec);
}

/* ---------- characters beyond Latin-1 ---------- */

/* the X server's bitmap fonts in iso10646-1, opened as they are needed.
 * Scalable ones (a size or average width of 0) are left out: the server
 * renders every glyph of one to open it, seconds for a Chinese font. */
static struct { char *name; XFontStruct *fs; int tried; } *ucslist;
static int nucs;

static void listucs(void)
{
   static int done;
   int n;
   char **l;
   if (done)
      return;
   done = 1;
   if (!(l = XListFonts(xdpy, "-*-*-*-*-*-*-*-*-*-*-*-*-iso10646-1", 10000, &n)))
      return;
   if ((ucslist = calloc((size_t)n + 1, sizeof *ucslist)) != NULL)
      for (int i = 0; i < n; i++) {
         if (xlfd_size(l[i], 0) == 0 || atoi(xlfd_field(l[i], 12)) == 0 || strstr(l[i], "-clearlyu pua-") || strstr(l[i], "-clearlyu alternate glyphs-"))
            continue;
         if (nucs && !strcmp(ucslist[nucs - 1].name, l[i]))	/* two directories' */
            continue;
         if ((ucslist[nucs].name = strdup(l[i])) != NULL)
            nucs++;
      }
   XFreeFontNames(l);
}

/* metric: c's metrics in fs, or NULL if fs has no such character (X gives
 * one it lacks no size at all) */
static const XCharStruct *metric(const XFontStruct *fs, unsigned c)
{
   unsigned hi = c >> 8, lo = c & 0xFF;
   const XCharStruct *m;
   if (c > 0xFFFF)
      return NULL;
   if (fs->min_byte1 == 0 && fs->max_byte1 == 0) {
      if (c < fs->min_char_or_byte2 || c > fs->max_char_or_byte2)
         return NULL;
      m = fs->per_char ? &fs->per_char[c - fs->min_char_or_byte2] : &fs->min_bounds;
   }
   else {
      unsigned cols = fs->max_char_or_byte2 - fs->min_char_or_byte2 + 1;
      if (hi < fs->min_byte1 || hi > fs->max_byte1 || lo < fs->min_char_or_byte2 || lo > fs->max_char_or_byte2)
         return NULL;
      m = fs->per_char ? &fs->per_char[(hi - fs->min_byte1) * cols + lo - fs->min_char_or_byte2] : &fs->min_bounds;
   }
   return m->width || m->ascent || m->descent || m->lbearing || m->rbearing ? m : NULL;
}

/* whether field i of two XLFDs is the same, in either case */
static int samefield(const char *a, const char *b, int i)
{
   a = xlfd_field(a, i);
   b = xlfd_field(b, i);
   while (*a && *a != '-' && tolower((unsigned char)*a) == tolower((unsigned char)*b))
      a++, b++;
   return (!*a || *a == '-') && (!*b || *b == '-');
}

/* how far font s is from f: its size first, then its cell, family and face */
static int distance(const XFnt *f, const char *s)
{
   int d = xlfd_size(s, 0) - xlfd_size(f->xlfd, DEFAULTFONTSIZE);
   int n = 10 * abs(d) + (d > 0 ? 2 : 0);
   if (f->fs->min_bounds.width == f->fs->max_bounds.width) {
      int w = atoi(xlfd_field(s, 12)) / 10 - f->fs->max_bounds.width;	/* the average width */
      n += xlfd_field(s, XLFD_Spacing)[0] == 'p' ? 8 : 2 * (abs(w) < 6 ? abs(w) : 6);
   }
   else if (xlfd_field(s, XLFD_Spacing)[0] != 'p')
      n += 3;
   if (!samefield(f->xlfd, s, XLFD_Family)) n += 4;
   if (!samefield(f->xlfd, s, XLFD_Weight)) n += 12;
   if (!samefield(f->xlfd, s, XLFD_Slant)) n += 4;
   return n;
}

static const XFnt *ranking;
static int byrank(const void *a, const void *b)
{
   int i = *(const int *)a, j = *(const int *)b;
   int d = distance(ranking, ucslist[i].name) - distance(ranking, ucslist[j].name);
   return d ? d : i - j;
}

/* lookup finds, once, what f needs for characters beyond Latin-1: its full
 * name (it may have been opened by an alias, "fixed"), itself under
 * iso10646-1, and the order of the other fonts */
static void lookup(XFnt *f)
{
   unsigned long a;
   const char *p;
   const XCharStruct *m;
   char *s, spec[1024];
   if (f->looked)
      return;
   f->looked = 1;
   if (XGetFontProperty(f->fs, XA_FONT, &a) && (s = XGetAtomName(xdpy, (Atom)a)) != NULL) {
      f->xlfd = strdup(s);
      XFree(s);
   }
   if (!f->xlfd || f->xlfd[0] != '-') {
      free(f->xlfd);
      f->xlfd = strdup(f->name);
   }
   if (!f->xlfd)
      return;
   p = xlfd_field(f->xlfd, XLFD_CharSet);
   if (!strncasecmp(p, "iso10646", 8))
      f->ucs = f->fs;
   else if (*p) {
      snprintf(spec, sizeof spec, "%.*siso10646-1", (int)(p - f->xlfd), f->xlfd);
      f->ucs = XLoadQueryFont(xdpy, spec);
   }
   m = metric(f->fs, 'x');
   f->xheight = m && m->ascent > 0 ? m->ascent : f->fs->ascent / 2;
   listucs();
   if (nucs && (f->rank = malloc((size_t)nucs * sizeof *f->rank)) != NULL) {
      for (int i = 0; i < nucs; i++)
         f->rank[i] = i;
      f->nrank = nucs;
      ranking = f;
      qsort(f->rank, (size_t)nucs, sizeof *f->rank, byrank);
   }
}

/* find gives the font that has c: f's own, else another if wanted. What is
 * found is kept, and so is that nothing was. */
static XFontStruct *find(XFnt *f, unsigned c, int others)
{
   Char **h = &f->chars[c % HASH], *p;
   XFontStruct *fs = NULL;
   int other = 0;
   if (c < 0x100)
      return metric(f->fs, c) ? f->fs : NULL;
   for (p = *h; p; p = p->next)
      if (p->c == c)
         return p->other && !others ? NULL : p->fs;
   if (f->ucs && metric(f->ucs, c))
      fs = f->ucs;
   else if (!others)
      return NULL;		/* not kept: it may be asked for with them */
   for (int i = 0; !fs && c <= 0xFFFF && i < f->nrank; i++) {
      int k = f->rank[i];
      if (!ucslist[k].tried) {
         ucslist[k].tried = 1;
         ucslist[k].fs = XLoadQueryFont(xdpy, ucslist[k].name);
      }
      if (ucslist[k].fs && metric(ucslist[k].fs, c)) {
         fs = ucslist[k].fs;
         other = 1;
      }
   }
   if ((p = malloc(sizeof *p)) != NULL) {
      *p = (Char){ c, fs, other || !fs, *h };
      *h = p;
   }
   return fs;
}

/* the two textline.c asks for */
static void *finder(void *f, unsigned c, int others) { return find(f, c, others); }

static int measure(void *fs, unsigned c, tl_metric *t)
{
   const XCharStruct *m = metric(fs, c);
   if (!m)
      return 0;
   *t = (tl_metric){ m->width, m->lbearing, m->rbearing, m->ascent, m->descent };
   return 1;
}

/* x_latin1 gives s, if it is all Latin-1, as X's fonts have it, a byte a
 * character: *b, which the caller frees, and its length; else -1 */
int x_latin1(const char *s, int n, char **b)
{
   int k = 0;
   if (!(*b = malloc((size_t)n + 1)))
      return -1;
   for (int i = 0; i < n; k++) {
      unsigned c = rune(s, n, &i);
      if (c > 0xFF) {
         free(*b);
         return -1;
      }
      (*b)[k] = (char)c;
   }
   return k;
}

/* x_layout lays s out; the caller frees l->g, whose fonts are XFontStructs */
void x_layout(void *fp, const char *s, int n, tl_line *l)
{
   XFnt *f = fp;
   lookup(f);
   tl_layout(&(tl_font){ f, f->fs, f->xheight, finder, measure }, s, n, l);
}

/* ---------- the interface ---------- */

void *ft_open(const char *family, int bold, int italic, int size)
{
   const char *std = NULL;
   int flags = (bold ? FONTFLAG_BOLD : 0) | (italic ? FONTFLAG_ITALIC : 0);
   XFnt *f;

   if (!x_open())
      return NULL;
   if (!strcmp(family, "fixed"))
      return tryfont("fixed");
   if (!strcmp(family, "mono")) {
      std = "lucidatypewriter";
      flags |= FONTFLAG_MONO | FONTFLAG_SANS;
   }
   else if (!strcmp(family, "typewriter")) {
      std = "courier";
      flags |= FONTFLAG_MONO | FONTFLAG_SERIF;
   }
   else if (!strcmp(family, "sans")) {
      std = "helvetica";
      flags |= FONTFLAG_PROPORTIONAL | FONTFLAG_SANS;
   }
   else if (!strcmp(family, "serif")) {
      std = "times";
      flags |= FONTFLAG_PROPORTIONAL | FONTFLAG_SERIF;
   }
   if (std) {			/* the preferred family, then any */
      if ((f = findfont(std, size, flags)) || (f = findfont("*", size, flags)))
         return f;
   }
   else if ((f = findfont(family, size, flags)))
      return f;
   return tryfont(family);	/* an X font name */
}

void ft_metrics(void *f, int *ascent, int *descent, int *maxwidth)
{
   XFontStruct *fs = x_fontstruct(f);
   *ascent = fs ? fs->ascent : 0;
   *descent = fs ? fs->descent : 0;
   *maxwidth = fs ? fs->max_bounds.width : 0;
}

int ft_width(void *f, const char *s, int n)
{
   XFontStruct *fs = x_fontstruct(f);
   char *b;
   int k, w;
   if (!fs || n <= 0)
      return 0;
   if ((k = x_latin1(s, n, &b)) >= 0) {
      w = XTextWidth(fs, b, k);
      free(b);
   }
   else {
      tl_line l;
      x_layout(f, s, n, &l);
      w = l.w;
      free(l.g);
   }
   return w;
}

const char *ft_name(void *f) { return f ? ((XFnt *)f)->name : ""; }
