/*
 * textline.h -- a line of text in bitmap fonts, laid out: X's own (../x11)
 * and the misc-fixed ones compiled in (rfont.c). MIT licence, see
 * ../LICENSE.md.
 */
#ifndef TEXTLINE_H
#define TEXTLINE_H

/* a glyph's advance, and its ink from the pen at the baseline, as X's
 * XCharStruct has it: from lb to rb, asc up and desc down */
typedef struct {
   int w, lb, rb, asc, desc;
} tl_metric;

/* the font asked for. A face is whatever find and measure take it to be. */
typedef struct {
   void *font;
   void *face;			/* its own face, which has all its Latin-1 */
   int xheight;
   void *(*find)(void *font, unsigned c, int others);	/* the font's face with c, or, if others, any font's; or NULL */
   int (*measure)(void *face, unsigned c, tl_metric *m);	/* 0 if it has no c */
} tl_font;

typedef struct {
   void *face;
   unsigned c;			/* its character there */
   int x, y, w;			/* where, from the line's start, y down; its advance */
} tl_glyph;

typedef struct {
   tl_glyph *g;
   int n;
   int w;			/* the line's width */
   int x0, y0, x1, y1;		/* its ink, with the origin */
} tl_line;

/* tl_layout lays out s, UTF-8, from (0, 0); the caller frees l->g */
void tl_layout(const tl_font *f, const char *s, int n, tl_line *l);

#endif
