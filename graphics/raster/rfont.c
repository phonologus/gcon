/*
 * rfont.c -- fonts for the canvases of raster/: X's misc-fixed bitmap
 * fonts (deps/fixed, compiled in by bdf2c.sh as fixedfonts.inc) and,
 * where the server can find the platform's fonts (RFONT_LOOKUP: its
 * font_lookup, CoreText or fontconfig, ../src/fontmac.c, fontlinux.c),
 * TrueType and CFF outline fonts, rasterized by stb_truetype (deps/stb,
 * public domain). Text is UTF-8; no hinting, no OpenType layout, but
 * kerning (the kern table, and GPOS pairs), so no shaping of Arabic or
 * Indic scripts, and text goes left to right whatever its script. MIT
 * licence, see ../LICENSE.md.
 *
 * A character an outline font lacks is drawn from another (font_fallback:
 * the platform's choice), or, where it is an accented letter, made of its
 * parts. A letter and a combining mark become the font's own accented
 * letter where it has one (compose.h); any other mark is centred on the
 * letter's ink, above or below what is there already. The bitmap fonts
 * hold Latin-1 alone: "?" for the rest.
 *
 * Without a lookup (the headless server): "fixed" is X's 6x13; Icon's
 * portable families (mono, typewriter, sans, serif) take the misc-fixed
 * font nearest the size, with its bold (B) and oblique (O) faces; any
 * other name fails. With one (the SDL and Wayland servers): every name
 * goes to the lookup, as the SDL server's fonts did ("fixed" and "mono"
 * the platform's monospace), and only a misc-fixed font's own name
 * (6x13, 7x13B) opens it, in either case.
 *
 * An outline font's size is its em in pixels; its ascent and descent
 * are the hhea table's, rounded up; its maximum width is over the
 * printable Latin-1 characters, as X's max_bounds.width over a core
 * font's repertoire. A string's width is its advances and kerning,
 * rounded once. Glyphs are rendered at the canvas's scale and cached.
 */
#include "rfont.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "sdlgfx.h"
#include "bdf.h"
#include "fixedfonts.inc"

#ifdef RFONT_LOOKUP
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#pragma GCC diagnostic pop

#include "compose.h"
#include "../../vm/src/wcwidth.h"

int font_lookup(const char *family, int bold, int italic, char *path, int pathlen, char *psname, int pslen,
   char *name, int namelen);
/* the platform's nth choice (from 0) of an outline font for a character
 * that family lacks; 0 if it has no more */
int font_fallback(const char *family, int bold, int italic, unsigned c, int nth, char *path, int pathlen,
   char *psname, int pslen);
#endif

#ifdef RFONT_LOOKUP
/* a glyph rendered at one scale */
typedef struct Glyph {
   int face, gid, s;
   unsigned char *bm;		/* w * h coverage, or NULL if empty */
   int w, h, x0, y0;		/* its box, device pixels from the pen at the baseline */
   struct Glyph *next;
} Glyph;

/* a font file's face; a font's first is its own, the rest fallbacks */
typedef struct {
   const unsigned char *data;	/* the file's bytes, and where in them it is */
   int offset;
   stbtt_fontinfo info;
   float scale;			/* font units to logical pixels */
} Face;

/* where a character is found */
typedef struct Char {
   unsigned c;
   int face, gid;		/* gid 0: nowhere, the font's own missing glyph */
   float adv;			/* advance, logical pixels */
   struct Char *next;
} Char;

enum { HASH = 256 };
#endif

typedef struct {
   const BdfFont *bdf;		/* a bitmap font; else an outline one */
   int ascent, descent, maxw;
#ifdef RFONT_LOOKUP
   Face *faces;
   int nfaces;
   int size, bold, italic;
   char *family;		/* as asked for, for font_fallback */
   float xheight;		/* logical pixels */
   Char *chars[HASH];
   Glyph *glyphs[HASH];
   char name[256];		/* "Full Name,size" (ft_name) */
#endif
} Font;

/* rune is the character at s[*i], *i then after it. Text comes as valid
 * UTF-8 (gcon-vm's gp_text); anything else gives U+FFFD, a byte at a time. */
static unsigned rune(const char *s, int n, int *i)
{
   unsigned char c = (unsigned char)s[(*i)++];
   int k = c < 0x80 ? 0 : c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : -1;
   unsigned r = c & (0x3Fu >> (k > 0 ? k : 0));
   if (k == 0)
      return c;
   if (k < 0 || *i + k > n)
      return 0xFFFD;
   for (int j = 0; j < k; j++) {
      if (((unsigned char)s[*i + j] & 0xC0) != 0x80)
         return 0xFFFD;
      r = r << 6 | (s[*i + j] & 0x3F);
   }
   *i += k;
   return r;
}

/* ---------- bitmap fonts ---------- */

static Font *bitmapfont(const BdfFont *b)
{
   static Font *made[64];
   for (int i = 0; i < nbdffonts && i < 64; i++)
      if (&bdffonts[i] == b) {
         if (!made[i] && (made[i] = calloc(1, sizeof *made[i])) != NULL) {
            made[i]->bdf = b;
            made[i]->ascent = b->ascent;
            made[i]->descent = b->descent;
            made[i]->maxw = b->maxw;
         }
         return made[i];
      }
   return NULL;
}

static const BdfFont *bdfnamed(const char *name)
{
   for (int i = 0; i < nbdffonts; i++)
      if (!strcasecmp(name, bdffonts[i].name))	/* parsefont lowercases */
         return &bdffonts[i];
   return NULL;
}

#ifndef RFONT_LOOKUP
/* the misc-fixed font nearest size with the faces asked for; failing
 * that, without the oblique, then without the bold; the first of equals */
static const BdfFont *bdfnearest(int bold, int italic, int size)
{
   const BdfFont *best = NULL;
   if (size <= 0)
      size = 14;
   for (int pass = 0; pass < 3 && !best; pass++) {
      int wantb = pass < 2 ? bold : 0, wanto = pass < 1 ? italic : 0;
      for (int i = 0; i < nbdffonts; i++) {
         const BdfFont *f = &bdffonts[i];
         if (f->bold != wantb || f->italic != wanto)
            continue;
         if (!best || abs(f->pixel - size) < abs(best->pixel - size))
            best = f;
      }
   }
   return best;
}
#endif

/* ---------- outline fonts ---------- */

#ifdef RFONT_LOOKUP
/* the font files read, kept: a font is opened at many sizes */
typedef struct File {
   char *path;
   unsigned char *data;
   struct File *next;
} File;

static File *files;

static unsigned char *readfile(const char *path)
{
   for (File *f = files; f; f = f->next)
      if (!strcmp(f->path, path))
         return f->data;
   FILE *fp = fopen(path, "rb");
   if (!fp)
      return NULL;
   unsigned char *b = NULL;
   size_t n = 0, cap = 0, k;
   for (;;) {
      if (n == cap) {
         unsigned char *nb = realloc(b, cap = cap ? 2 * cap : 1 << 20);
         if (!nb) {
            free(b);
            fclose(fp);
            return NULL;
         }
         b = nb;
      }
      if ((k = fread(b + n, 1, cap - n, fp)) == 0)
         break;
      n += k;
   }
   fclose(fp);
   File *f = malloc(sizeof *f);
   if (!f) {
      free(b);
      return NULL;
   }
   size_t pn = strlen(path) + 1;
   if (!(f->path = malloc(pn))) { /* strdup is not strict C */
      free(f);
      free(b);
      return NULL;
   }
   memcpy(f->path, path, pn);
   f->data = b;
   f->next = files;
   files = f;
   return b;
}

/* whether the face's PostScript name (name ID 6) is ps */
static int psnamed(const stbtt_fontinfo *info, const char *ps)
{
   int len;
   const char *s = stbtt_GetFontNameString(info, &len, STBTT_PLATFORM_ID_MICROSOFT,
      STBTT_MS_EID_UNICODE_BMP, STBTT_MS_LANG_ENGLISH, 6);
   if (s) {			/* UTF-16BE */
      size_t n = strlen(ps);
      if ((size_t)len != 2 * n)
         return 0;
      for (size_t i = 0; i < n; i++)
         if (s[2 * i] != 0 || s[2 * i + 1] != ps[i])
            return 0;
      return 1;
   }
   s = stbtt_GetFontNameString(info, &len, STBTT_PLATFORM_ID_MAC, STBTT_MAC_EID_ROMAN,
      STBTT_MAC_LANG_ENGLISH, 6);
   return s && (size_t)len == strlen(ps) && !memcmp(s, ps, (size_t)len);
}

/* nameid: the face's name id as UTF-8 into buf (Microsoft's UTF-16BE
 * names, else the Mac's Roman ones as they are); 0 if it has none */
static int nameid(const stbtt_fontinfo *info, int id, char *buf, size_t n)
{
   int len;
   size_t k = 0;
   const char *s = stbtt_GetFontNameString(info, &len, STBTT_PLATFORM_ID_MICROSOFT,
      STBTT_MS_EID_UNICODE_BMP, STBTT_MS_LANG_ENGLISH, id);
   if (s) {
      for (int i = 0; i + 1 < len; i += 2) {
         unsigned c = (unsigned char)s[i] << 8 | (unsigned char)s[i + 1];
         if (c < 0x80 && k + 1 < n)
            buf[k++] = (char)c;
         else if (c < 0x800 && k + 2 < n) {
            buf[k++] = (char)(0xC0 | c >> 6);
            buf[k++] = (char)(0x80 | (c & 0x3F));
         } else if (c >= 0x800 && k + 3 < n) {
            buf[k++] = (char)(0xE0 | c >> 12);
            buf[k++] = (char)(0x80 | (c >> 6 & 0x3F));
            buf[k++] = (char)(0x80 | (c & 0x3F));
         }
      }
   } else if ((s = stbtt_GetFontNameString(info, &len, STBTT_PLATFORM_ID_MAC, STBTT_MAC_EID_ROMAN,
                  STBTT_MAC_LANG_ENGLISH, id)) != NULL)
      for (int i = 0; i < len && k + 1 < n; i++)
         buf[k++] = s[i];
   buf[k] = '\0';
   return k > 0;
}

/* the font's name: its full name (name ID 4, which the platforms'
 * lookups find again), else its family and style, and the size */
static void fontname(Font *f, int size)
{
   char fam[128], sty[64];
   if (nameid(&f->faces[0].info, 4, fam, sizeof fam))
      sty[0] = '\0';
   else {
      if (!nameid(&f->faces[0].info, 1, fam, sizeof fam))
         strcpy(fam, "?");
      if (!nameid(&f->faces[0].info, 2, sty, sizeof sty))
         sty[0] = '\0';
   }
   snprintf(f->name, sizeof f->name, "%s%s%s,%d", fam, sty[0] ? " " : "", sty, size);
}

/* loadface adds the face ps of the file at path to f's: its number, or -1.
 * One f has already is not loaded twice. */
static int loadface(Font *f, const char *path, const char *ps)
{
   unsigned char *data = readfile(path);
   stbtt_fontinfo info;
   int n, off = -1;
   Face *faces;
   if (!data)
      return -1;
   n = stbtt_GetNumberOfFonts(data);
   if (n < 1)
      n = 1;
   for (int i = 0; i < n && off < 0; i++) {
      int o = stbtt_GetFontOffsetForIndex(data, i);
      if (o >= 0 && stbtt_InitFont(&info, data, o) && psnamed(&info, ps))
         off = o;
   }
   if (off < 0) {		/* the first face, then */
      off = stbtt_GetFontOffsetForIndex(data, 0);
      if (off < 0 || !stbtt_InitFont(&info, data, off))
         return -1;
   }
   if (f->nfaces > 0 && (stbtt__find_table(data, (stbtt_uint32)off, "sbix")
          || stbtt__find_table(data, (stbtt_uint32)off, "CBDT")))
      return -1;		/* a fallback of bitmaps in colour: its outlines are dummies */
   for (int i = 0; i < f->nfaces; i++)
      if (f->faces[i].data == data && f->faces[i].offset == off)
         return i;
   if (!(faces = realloc(f->faces, (size_t)(f->nfaces + 1) * sizeof *faces)))
      return -1;
   f->faces = faces;
   faces[f->nfaces] = (Face){ data, off, info, stbtt_ScaleForMappingEmToPixels(&info, (float)f->size) };
   return f->nfaces++;
}

/* blank: whether c is drawn as nothing, so an empty glyph is right for it */
static int blank(unsigned c)
{
   return c <= 0x20 || (c >= 0x7F && c <= 0xA0) || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) || c == 0x2028
      || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000 || c == 0x2800;
}

/* ignored: format characters, which have no place in the line: joiners,
 * directional marks, variation selectors, tags */
static int ignored(unsigned c)
{
   return (c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E) || (c >= 0x2060 && c <= 0x206F)
      || c == 0xFEFF || c == 0x034F || (c >= 0xFE00 && c <= 0xFE0F) || (c >= 0xE0000 && c <= 0xE0FFF);
}

/* combining: whether c goes on the character before it */
static int combining(unsigned c)
{
   return c >= 0x300 && !ignored(c) && u8cpwidth(c, 1) == 0;
}

/* gidof: the glyph face i has for c, or 0; an empty one is none (a font of
 * bitmaps or colour layers, which stb cannot draw) */
static int gidof(Font *f, int i, unsigned c)
{
   int g = stbtt_FindGlyphIndex(&f->faces[i].info, (int)c);
   return g && i > 0 && !blank(c) && stbtt_IsGlyphEmpty(&f->faces[i].info, g) ? 0 : g;
}

/* find gives where c is: f's own face, else a fallback if wanted. What is
 * found is kept, so the platform is asked once for each character. */
static const Char *find(Font *f, unsigned c, int fallback)
{
   static Char none;
   Char **h = &f->chars[c % HASH], *p;
   for (p = *h; p; p = p->next)
      if (p->c == c)
         return p->face > 0 && !fallback ? &none : p;
   int face = 0, gid = gidof(f, 0, c), adv, lsb;
   if (!gid && c >= 0x80 && !blank(c)) {
      char path[4096], ps[256];
      if (!fallback)
         return &none;		/* not kept: it may be asked for with one */
      for (int nth = 0; !gid && nth < 16; nth++) {
         if (!font_fallback(f->family, f->bold, f->italic, c, nth, path, sizeof path, ps, sizeof ps))
            break;
         if ((face = loadface(f, path, ps)) >= 0)
            gid = gidof(f, face, c);
      }
      if (!gid)
         face = 0;
   }
   if (!(p = malloc(sizeof *p)))
      return &none;
   stbtt_GetGlyphHMetrics(&f->faces[face].info, gid, &adv, &lsb);
   *p = (Char){ c, face, gid, adv * f->faces[face].scale, *h };
   return *h = p;
}

/* compose: the one character a and b make, or 0 */
static unsigned compose(unsigned a, unsigned b)
{
   int lo = 0, hi = (int)(sizeof composed / sizeof composed[0]) - 1;
   if (a >= 0x1100 && a < 0x1113 && b >= 0x1161 && b < 0x1176)	/* Hangul, by rule */
      return 0xAC00 + ((a - 0x1100) * 21 + (b - 0x1161)) * 28;
   if (a >= 0xAC00 && a < 0xD7A4 && (a - 0xAC00) % 28 == 0 && b > 0x11A7 && b < 0x11C3)
      return a + (b - 0x11A7);
   while (lo <= hi) {
      int m = (lo + hi) / 2;
      if (composed[m].a == a && composed[m].b == b)
         return composed[m].c;
      if (composed[m].a < a || (composed[m].a == a && composed[m].b < b))
         lo = m + 1;
      else
         hi = m - 1;
   }
   return 0;
}

/* parts: the two characters c is made of; 0 if it is not */
static int parts(unsigned c, unsigned *a, unsigned *b)
{
   for (size_t i = 0; i < sizeof composed / sizeof composed[0]; i++)
      if (composed[i].c == c) {
         *a = composed[i].a;
         *b = composed[i].b;
         return 1;
      }
   return 0;
}

/* a glyph in its place: logical pixels, from the text's start and up from
 * the baseline */
typedef struct {
   int face, gid;
   double x, y;
} Placed;

/* a line of text being laid out */
typedef struct {
   Font *f;
   Placed *g;			/* the glyphs, n of them, room for cap */
   int n, cap;
   double pen;			/* where the next letter goes */
   int base;			/* the last letter's place in g, or -1 */
   unsigned c;			/* the letter */
   double start;		/* the pen before it, kerned */
   int marks;			/* whether marks have been put on it */
   double x0, y0, x1, y1;	/* the ink of it and its marks, y up; x0 > x1: none */
   double top, bottom;		/* the whole line's, y up */
} Line;

static void extend(Line *l, double y0, double y1)
{
   if (y0 < l->bottom) l->bottom = y0;
   if (y1 > l->top) l->top = y1;
}

/* inkbox: a glyph's ink, logical pixels, y up; 0 if it has none */
static int inkbox(Font *f, const Char *c, double b[4])
{
   int x0, y0, x1, y1;
   double s = f->faces[c->face].scale;
   if (!stbtt_GetGlyphBox(&f->faces[c->face].info, c->gid, &x0, &y0, &x1, &y1) || x0 >= x1 || y0 >= y1)
      return 0;
   b[0] = x0 * s; b[1] = y0 * s; b[2] = x1 * s; b[3] = y1 * s;
   return 1;
}

static int add(Line *l, const Char *c, double x, double y)
{
   if (l->n == l->cap) {
      int cap = l->cap ? 2 * l->cap : 64;
      Placed *g = realloc(l->g, (size_t)cap * sizeof *g);
      if (!g)
         return 0;
      l->g = g;
      l->cap = cap;
   }
   l->g[l->n++] = (Placed){ c->face, c->gid, x, y };
   return 1;
}

/* setbase makes glyph c (of the character ch) the line's last letter, at
 * l->start */
static void setbase(Line *l, const Char *c, unsigned ch)
{
   double b[4];
   l->c = ch;
   l->g[l->base] = (Placed){ c->face, c->gid, l->start, 0 };
   l->pen = l->start + c->adv;
   l->x0 = 1;
   l->x1 = 0;
   if (inkbox(l->f, c, b)) {
      l->x0 = l->start + b[0]; l->y0 = b[1]; l->x1 = l->start + b[2]; l->y1 = b[3];
      extend(l, b[1], b[3]);
   }
}

static void letter(Line *l, const Char *c, unsigned ch)
{
   double start = l->pen;
   if (l->base >= 0 && l->g[l->base].face == c->face)
      start += stbtt_GetGlyphKernAdvance(&l->f->faces[c->face].info, l->g[l->base].gid, c->gid)
         * l->f->faces[c->face].scale;
   if (!add(l, c, start, 0))
      return;
   l->base = l->n - 1;
   l->start = start;
   l->marks = 0;
   setbase(l, c, ch);
}

/* mark puts the combining mark c on the last letter: centred on its ink,
 * and moved up or down, if it goes above or below, past the ink there, by
 * as much as the font has it from a letter of the x-height. */
static void mark(Line *l, const Char *c, unsigned ch)
{
   Font *f = l->f;
   double b[4], x, y = 0;
   int above;
   if (!inkbox(f, c, b))
      return;
   above = b[1] >= 0.6 * f->xheight;
   if (above && !l->marks && (l->c == 'i' || l->c == 'j')) {	/* no dot under a mark */
      const Char *d = find(f, l->c == 'i' ? 0x131 : 0x237, 0);
      if (d->gid)
         setbase(l, d, l->c);
   }
   if (ch >= 0x35C && ch <= 0x362)	/* one over two letters */
      x = l->pen - (b[0] + b[2]) / 2;
   else if (l->x0 > l->x1)
      x = (l->start + l->pen) / 2 - (b[0] + b[2]) / 2;
   else
      x = (l->x0 + l->x1) / 2 - (b[0] + b[2]) / 2;
   if (l->x0 <= l->x1) {
      if (above) {
         double gap = fmax(b[1] - f->xheight, 0.04 * f->size);
         y = fmax(0, l->y1 + gap - b[1]);
         l->y1 = b[3] + y;
      } else if (b[3] <= 0.2 * f->xheight) {
         y = fmin(0, fmin(l->y0, 0) - fmax(-b[3], 0) - b[3]);
         l->y0 = b[1] + y;
      }
   }
   extend(l, b[1] + y, b[3] + y);
   if (add(l, c, x, y))
      l->marks = 1;
}

static void put1(Line *l, unsigned c)
{
   Font *f = l->f;
   const Char *g;
   unsigned a, b, one = 0;
   if (ignored(c))
      return;
   if (l->base >= 0 && combining(c)) {
      if (!l->marks && (one = compose(l->c, c)) != 0 && (g = find(f, one, 0))->gid) {
         setbase(l, g, one);
         return;
      }
      if (!l->marks && one >= 0xAC00 && one < 0xD7A4) {	/* no marks of jamo */
         setbase(l, find(f, one, 1), one);
         return;
      }
      g = find(f, c, 1);
      if (g->gid)
         mark(l, g, c);
      return;
   }
   g = find(f, c, 0);
   if (!g->gid && c >= 0xC0 && parts(c, &a, &b)) {	/* of f's letter and a mark, sooner than another font's */
      unsigned a1, b1;
      if (find(f, a, 0)->gid || (parts(a, &a1, &b1) && find(f, a1, 0)->gid)) {
         if (find(f, b, 1)->gid) {
            put1(l, a);
            put1(l, b);
            return;
         }
      }
   }
   letter(l, g->gid ? g : find(f, c, 1), c);
}

/* layout lays s out; the caller frees l->g */
static void layout(Font *f, const char *s, int n, Line *l)
{
   memset(l, 0, sizeof *l);
   l->f = f;
   l->base = -1;
   for (int i = 0; i < n;)
      put1(l, rune(s, n, &i));
}

static Font *outlinefont(const char *path, const char *ps, const char *family, int bold, int italic, int size)
{
   Font *f;
   double b[4];
   if (!(f = calloc(1, sizeof *f)))
      return NULL;
   f->size = size > 0 ? size : 14;
   f->bold = bold;
   f->italic = italic;
   if ((f->family = malloc(strlen(family) + 1)) != NULL)
      strcpy(f->family, family);
   if (!f->family || loadface(f, path, ps) < 0) {
      free(f->family);
      free(f);
      return NULL;
   }
   int asc, desc, gap;
   stbtt_GetFontVMetrics(&f->faces[0].info, &asc, &desc, &gap);
   f->ascent = (int)ceil(asc * f->faces[0].scale);
   f->descent = (int)ceil(-desc * f->faces[0].scale);
   for (unsigned c = 32; c < 256; c++) {
      int adv, lsb;
      if (c >= 127 && c < 160)
         continue;
      stbtt_GetGlyphHMetrics(&f->faces[0].info, stbtt_FindGlyphIndex(&f->faces[0].info, (int)c), &adv, &lsb);
      if ((int)lroundf(adv * f->faces[0].scale) > f->maxw)
         f->maxw = (int)lroundf(adv * f->faces[0].scale);
   }
   if (f->maxw == 0)
      f->maxw = f->size;
   f->xheight = inkbox(f, find(f, 'x', 0), b) ? (float)b[3] : 0.5f * f->size;
   fontname(f, f->size);
   return f;
}
#endif

/* ---------- the interface ---------- */

const int ft_latin1 = 0;

void *ft_open(const char *family, int bold, int italic, int size)
{
   const BdfFont *b = bdfnamed(family);
   if (b)
      return bitmapfont(b);
#ifdef RFONT_LOOKUP
   char path[4096], ps[256];
   char name[200];
   if (!font_lookup(family, bold, italic, path, sizeof path, ps, sizeof ps, name, sizeof name))
      return NULL;
   Font *f = outlinefont(path, ps, family, bold, italic, size);
   if (f && name[0])		/* the lookup's name for it, which it finds again */
      snprintf(f->name, sizeof f->name, "%s,%d", name, size > 0 ? size : 14);
   return f;
#else
   if (!strcmp(family, "fixed"))
      return bitmapfont(bdfnamed("6x13"));
   if (strcmp(family, "mono") && strcmp(family, "typewriter") && strcmp(family, "sans")
       && strcmp(family, "serif"))
      return NULL;
   return bitmapfont(bdfnearest(bold, italic, size));
#endif
}

const char *ft_name(void *fp)
{
   Font *f = fp;
   if (!f)
      return "";
   if (f->bdf)
      return f->bdf->name;
#ifdef RFONT_LOOKUP
   return f->name;
#else
   return "";
#endif
}

void ft_metrics(void *fp, int *ascent, int *descent, int *maxwidth)
{
   Font *f = fp;
   *ascent = f ? f->ascent : 0;
   *descent = f ? f->descent : 0;
   *maxwidth = f ? f->maxw : 0;
}

/* the bitmap font's glyph for c */
static const BdfGlyph *bdfglyph(const Font *f, unsigned c) { return &f->bdf->g[c < 256 ? c : '?']; }

int ft_width(void *fp, const char *s, int n)
{
   Font *f = fp;
   int w = 0;
   if (!f || n <= 0)
      return 0;
   if (f->bdf)
      for (int i = 0; i < n;)
         w += bdfglyph(f, rune(s, n, &i))->dw;
#ifdef RFONT_LOOKUP
   else {
      Line l;
      layout(f, s, n, &l);
      w = (int)lround(l.pen);
      free(l.g);
   }
#endif
   return w;
}

void rf_ink(void *fp, const char *s, int n, int *left, int *right, int *up, int *down)
{
   Font *f = fp;
   *left = *right = *up = *down = 0;
   if (!f || n <= 0)
      return;
   *up = f->ascent;
   *down = f->descent;
   if (f->bdf) {
      *right = ft_width(f, s, n);
      return;
   }
#ifdef RFONT_LOOKUP
   Line l;
   int room = f->maxw > 2 * f->size ? f->maxw : 2 * f->size;	/* for overhangs, either side */
   layout(f, s, n, &l);
   *left = -room;
   *right = (int)lround(l.pen) + room;
   if (l.top > *up)
      *up = (int)ceil(l.top);
   if (-l.bottom > *down)
      *down = (int)ceil(-l.bottom);
   free(l.g);
#endif
}

#ifdef RFONT_LOOKUP
/* the glyph gid of a face at scale s, rendered once */
static Glyph *glyph(Font *f, int face, int gid, int s)
{
   Glyph **h = &f->glyphs[(unsigned)(gid * 7 + face * 31 + s) % HASH], *g;
   int x0, y0, x1, y1;
   float sc = f->faces[face].scale * s;
   for (g = *h; g; g = g->next)
      if (g->gid == gid && g->face == face && g->s == s)
         return g;
   if (!(g = calloc(1, sizeof *g)))
      return NULL;
   g->face = face;
   g->gid = gid;
   g->s = s;
   g->next = *h;
   *h = g;
   stbtt_GetGlyphBitmapBox(&f->faces[face].info, gid, sc, sc, &x0, &y0, &x1, &y1);
   if (x1 > x0 && y1 > y0 && (g->bm = malloc((size_t)(x1 - x0) * (y1 - y0))) != NULL) {
      g->w = x1 - x0;
      g->h = y1 - y0;
      g->x0 = x0;
      g->y0 = y0;
      stbtt_MakeGlyphBitmap(&f->faces[face].info, g->bm, g->w, g->h, g->w, sc, sc, gid);
   }
   return g;
}
#endif

static void put(uint8_t *mask, int stride, const int r[4], int x, int y, uint8_t v)
{
   if (x >= r[0] && x < r[2] && y >= r[1] && y < r[3]) {
      uint8_t *m = mask + (size_t)y * stride + x;
      if (v > *m)
         *m = v;
   }
}

void rf_draw(void *fp, uint8_t *mask, int stride, const int r[4], int s, int x, int y, const char *str, int n)
{
   Font *f = fp;
   if (!f)
      return;
   if (f->bdf) {
      for (int i = 0, pen = x; i < n;) {
         const BdfGlyph *gl = bdfglyph(f, rune(str, n, &i));
         if (gl->bits >= 0) {
            int bpr = (gl->w + 7) / 8, top = y - gl->yo - gl->h;
            for (int row = 0; row < gl->h; row++) {
               const unsigned char *b = f->bdf->bits + gl->bits + row * bpr;
               for (int col = 0; col < gl->w; col++)
                  if (b[col >> 3] & (0x80 >> (col & 7)))
                     for (int yy = 0; yy < s; yy++)
                        for (int xx = 0; xx < s; xx++)
                           put(mask, stride, r, (pen + gl->xo + col) * s + xx, (top + row) * s + yy, 255);
            }
         }
         pen += gl->dw;
      }
      return;
   }
#ifdef RFONT_LOOKUP
   Line l;
   layout(f, str, n, &l);
   for (int i = 0; i < l.n; i++) {
      Glyph *g = glyph(f, l.g[i].face, l.g[i].gid, s);
      if (g && g->bm) {
         int ox = (int)lround((x + l.g[i].x) * s) + g->x0, oy = y * s - (int)lround(l.g[i].y * s) + g->y0;
         for (int row = 0; row < g->h; row++)
            for (int col = 0; col < g->w; col++)
               if (g->bm[row * g->w + col])
                  put(mask, stride, r, ox + col, oy + row, g->bm[row * g->w + col]);
      }
   }
   free(l.g);
#endif
}
