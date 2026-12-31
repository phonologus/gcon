/*
 * bdf.h -- bitmap fonts compiled in from BDF files (bdf2c.sh writes
 * the tables, from deps/fixed). Every glyph fills the font's cell. MIT
 * licence, see ../LICENSE.md.
 */
#ifndef GCON_BDF_H
#define GCON_BDF_H

typedef struct {
   const char *name;		/* "6x13", "7x13B" */
   int pixel, ascent, descent;
   int bold, italic;		/* B and O faces */
   int w, h, yo;		/* the cell, its foot yo from the baseline, y up; w is the advance */
   int n;			/* the characters it has */
   const unsigned short *code;	/* them, in order */
   const unsigned char *bits;	/* their glyphs: h rows of (w + 7) / 8 bytes */
} BdfFont;

#endif
