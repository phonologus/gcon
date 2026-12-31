/*
 * textline.c -- text in bitmap fonts laid out, as textline.h says. MIT
 * licence, see ../LICENSE.md.
 *
 * Latin-1 is always the font's own, as XDrawString has it. A character
 * beyond it is the font's too if it can be; else, an accented letter, the
 * font's letter with a mark placed on it; else another font's; else "?".
 * Left to right, no shaping.
 */
#include <stdlib.h>
#include <string.h>
#include "textline.h"
#include "utext.h"

typedef struct {
   const tl_font *f;
   tl_line *l;
   int cap;			/* room in l->g */
   int base;			/* the last letter's place there, or -1 */
   unsigned c;			/* the letter */
   int start;			/* where it is */
   int marks;			/* whether marks have been put on it */
   int ink, x0, y0, x1, y1;	/* the ink of it and its marks, if any */
} Line;

static void *find(const Line *l, unsigned c, int others) { return l->f->find(l->f->font, c, others); }

static void inked(tl_line *o, int x0, int y0, int x1, int y1)
{
   if (x0 < o->x0) o->x0 = x0;
   if (y0 < o->y0) o->y0 = y0;
   if (x1 > o->x1) o->x1 = x1;
   if (y1 > o->y1) o->y1 = y1;
}

/* add gives room for one more glyph, or NULL */
static tl_glyph *add(Line *l)
{
   tl_line *o = l->l;
   if (o->n == l->cap) {
      int cap = l->cap ? 2 * l->cap : 64;
      tl_glyph *g = realloc(o->g, (size_t)cap * sizeof *g);
      if (!g)
         return NULL;
      o->g = g;
      l->cap = cap;
   }
   return &o->g[o->n++];
}

/* setbase makes face's c the last letter, in the place of the one there;
 * ch is the letter it stands for */
static void setbase(Line *l, void *face, unsigned c, unsigned ch)
{
   tl_metric m = { 0, 0, 0, 0, 0 };
   l->f->measure(face, c, &m);
   l->l->g[l->base] = (tl_glyph){ face, c, l->start, 0, m.w };
   l->l->w = l->start + m.w;
   l->c = ch;
   l->ink = m.rb > m.lb && m.asc + m.desc > 0;
   if (l->ink) {
      l->x0 = l->start + m.lb; l->x1 = l->start + m.rb;
      l->y0 = -m.asc; l->y1 = m.desc;
      inked(l->l, l->x0, l->y0, l->x1, l->y1);
   }
}

static void letter(Line *l, void *face, unsigned c)
{
   if (!add(l))
      return;
   l->base = l->l->n - 1;
   l->start = l->l->w;
   l->marks = 0;
   setbase(l, face, c, c);
}

/* spacing: the character that shows the combining mark c by itself, which
 * more fonts have, or 0 */
static unsigned spacing(unsigned c)
{
   static const unsigned short t[][2] = {
      { 0x300, 0x60 }, { 0x301, 0xB4 }, { 0x302, 0x5E }, { 0x303, 0x7E }, { 0x304, 0xAF },
      { 0x306, 0x2D8 }, { 0x307, 0x2D9 }, { 0x308, 0xA8 }, { 0x30A, 0x2DA }, { 0x30B, 0x2DD },
      { 0x30C, 0x2C7 }, { 0x327, 0xB8 }, { 0x328, 0x2DB },
   };
   for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
      if (t[i][0] == c)
         return t[i][1];
   return 0;
}

/* mark puts the combining mark c on the last letter, as rfont.c does with
 * outline fonts: centred on its ink, clear of the ink above or below it. A
 * mark of the font's own is taken first, combining or by itself, but
 * ASCII's ^ and ~, often as large as letters, last; nothing if no font has
 * it. */
static void mark(Line *l, unsigned c)
{
   unsigned sp = spacing(c), g = c;
   void *face = find(l, c, 0), *d;
   tl_glyph *put;
   tl_metric m;
   int xh = l->f->xheight, x, y = 0, gap = xh >= 12 ? 2 : 1, above, touching = c == 0x327 || c == 0x328;
   if (!face && sp >= 0x80 && (face = find(l, sp, 0)) != NULL)
      g = sp;
   if (!face)
      face = find(l, c, 1);
   if (!face && sp && (face = find(l, sp, 1)) != NULL)
      g = sp;
   if (!face || !l->f->measure(face, g, &m))
      return;
   above = !touching && (g != c || -m.desc >= xh / 2);
   if (above && !l->marks && (l->c == 'i' || l->c == 'j')
       && (d = find(l, l->c == 'i' ? 0x131 : 0x237, 0)) != NULL)
      setbase(l, d, l->c == 'i' ? 0x131 : 0x237, l->c);	/* no dot under a mark */
   if (c >= 0x35C && c <= 0x362)	/* one over two letters */
      x = l->l->w - (m.lb + m.rb) / 2;
   else {
      int mid2 = l->ink ? l->x0 + l->x1 : l->start + l->l->w;	/* twice the middle */
      x = (mid2 - (m.lb + m.rb) + 1000) / 2 - 500;	/* rounded down, left of 0 too */
   }
   if (l->ink) {
      if (above) {		/* its foot, -desc up, to stand gap above the ink */
         y = l->y0 - gap - m.desc;
         if (g == c && y > 0)	/* a combining one is no lower than it was drawn */
            y = 0;
         l->y0 = y - m.asc;
      }
      else if (touching)
         y = l->y1 > 0 ? l->y1 : 0;
      else if (m.asc <= 1) {
         int top = (l->y1 > 0 ? l->y1 : 0) + gap;
         y = top + m.asc > 0 ? top + m.asc : 0;
         l->y1 = y + m.desc;
      }
   }
   if ((put = add(l)) != NULL) {
      *put = (tl_glyph){ face, g, x, y, m.w };
      inked(l->l, x + m.lb, y - m.asc, x + m.rb, y + m.desc);
      l->marks = 1;
   }
}

static void put1(Line *l, unsigned c)
{
   void *face;
   unsigned a, b, one;
   if (c < 0x100) {
      letter(l, l->f->face, c);
      return;
   }
   if (ignored(c))
      return;
   if (l->base >= 0 && combining(c)) {
      if (!l->marks && (one = compose(l->c, c)) != 0
          && (face = find(l, one, one >= 0xAC00 && one < 0xD7A4)) != NULL)	/* no marks of jamo */
         setbase(l, face, one, one);
      else
         mark(l, c);
      return;
   }
   if (!(face = find(l, c, 0)) && parts(c, &a, &b)) {	/* the font's letter and a mark, sooner than another font's */
      unsigned a1, b1;
      if ((find(l, a, 0) || (parts(a, &a1, &b1) && find(l, a1, 0)))
          && (find(l, b, 1) || (spacing(b) && find(l, spacing(b), 1)))) {
         put1(l, a);
         put1(l, b);
         return;
      }
   }
   if (!face && !(face = find(l, c, 1))) {
      face = l->f->face;
      c = blank(c) ? ' ' : '?';
   }
   letter(l, face, c);
}

void tl_layout(const tl_font *f, const char *s, int n, tl_line *o)
{
   Line l;
   memset(o, 0, sizeof *o);
   memset(&l, 0, sizeof l);
   l.f = f;
   l.l = o;
   l.base = -1;
   for (int i = 0; i < n;)
      put1(&l, rune(s, n, &i));
}
