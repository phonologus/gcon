/*
 * rface.h -- outline font files for rfont.c: finding them (../src/fontmac.c,
 * CoreText; ../src/fontlinux.c, fontconfig) and reading them (rfacestb.c,
 * stb_truetype, on macOS; rfaceft.c, FreeType, elsewhere). MIT licence,
 * see ../LICENSE.md.
 */
#ifndef GCON_RFACE_H
#define GCON_RFACE_H
#include <stddef.h>

/* a face of a font file, as the platform's lookup names it */
typedef struct {
   char path[4096];
   char ps[256];		/* its PostScript name, "" if not known */
   int index;			/* its number in the file, a named instance's above 16 bits (FreeType's); -1: go by ps */
   char vars[256];		/* a variable font's axes ("wght=400"), or "" */
   char name[200];		/* the name the lookup finds it by again, or "" */
} fontfile;

/* finds a font by a portable family or a name; 0 if there is none */
int font_lookup(const char *family, int bold, int italic, fontfile *ff);
/* the platform's nth choice (from 0) for a character that family lacks;
 * 0 if it has no more */
int font_fallback(const char *family, int bold, int italic, unsigned c, int nth, fontfile *ff);

/* An open face. Measures are in font units, y up. */
typedef struct Face Face;

/* face_open opens a face, or NULL. One opened already is the same Face.
 * As a fallback, a font whose glyphs are colour bitmaps is refused. */
Face *face_open(const fontfile *ff, int fallback);
double face_em(Face *f);
void face_heights(Face *f, int *ascent, int *descent);	/* descent below 0 */
int face_glyph(Face *f, unsigned c);			/* 0: none */
int face_advance(Face *f, int gid);
int face_kern(Face *f, int left, int right);
int face_box(Face *f, int gid, int b[4]);		/* the ink's x0 y0 x1 y1; 0 if there is none */
/* the font's own name for itself */
void face_name(Face *f, char *buf, size_t n);
/* face_render draws a glyph with px pixels to the em: its coverage, w * h
 * bytes (malloc'd), the box's top left at (x0, y0) from the pen, y down; NULL
 * if it is empty */
unsigned char *face_render(Face *f, int gid, float px, int *w, int *h, int *x0, int *y0);

#endif
