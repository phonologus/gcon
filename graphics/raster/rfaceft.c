/*
 * rfaceft.c -- rface.h's outline faces by the system's FreeType, for the
 * servers that find their fonts by fontconfig (which itself needs it):
 * whatever outlines it reads, CFF2 and variable fonts among them, no
 * hinting. MIT licence, see ../LICENSE.md.
 *
 * Kerning is stb_truetype's (../../deps/stb, public domain): FreeType reads
 * the kern table, and many fonts have their pairs in GPOS alone.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_BBOX_H
#include FT_MULTIPLE_MASTERS_H
#include FT_TRUETYPE_TABLES_H
#include "rface.h"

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

struct Face {
   char *path, *vars;
   int index;
   FT_Face ft;
   unsigned char *file;		/* the file's bytes, if stb is to read its tables */
   int sfnt;			/* info serves for heights and kerning */
   stbtt_fontinfo info;
   Face *next;
};

/* bytes reads a file whole */
static unsigned char *bytes(const char *path, long *n)
{
   FILE *fp = fopen(path, "rb");
   unsigned char *b = NULL;
   if (!fp)
      return NULL;
   if (fseek(fp, 0, SEEK_END) == 0 && (*n = ftell(fp)) > 0 && fseek(fp, 0, SEEK_SET) == 0
       && (b = malloc((size_t)*n)) != NULL && fread(b, 1, (size_t)*n, fp) != (size_t)*n) {
      free(b);
      b = NULL;
   }
   fclose(fp);
   return b;
}

/* setvars sets a variable font's axes from fontconfig's "wght=400,wdth=100" */
static void setvars(FT_Library lib, FT_Face ft, const char *vars)
{
   FT_MM_Var *mm;
   FT_Fixed at[16];
   if (!vars[0] || FT_Get_MM_Var(ft, &mm))
      return;
   if (mm->num_axis <= 16) {
      for (FT_UInt i = 0; i < mm->num_axis; i++)
         at[i] = mm->axis[i].def;
      for (const char *s = vars; s && *s; s = strchr(s, ',') ? strchr(s, ',') + 1 : NULL) {
         char tag[5];
         double v;
         if (sscanf(s, " %4[^=]=%lf", tag, &v) != 2)
            continue;
         for (FT_UInt i = 0; i < mm->num_axis; i++) {
            FT_ULong t = mm->axis[i].tag;
            char name[5] = { (char)(t >> 24), (char)(t >> 16), (char)(t >> 8), (char)t, 0 };
            if (!strcmp(tag, name))
               at[i] = (FT_Fixed)(v * 65536);
         }
      }
      FT_Set_Var_Design_Coordinates(ft, mm->num_axis, at);
   }
   FT_Done_MM_Var(lib, mm);
}

Face *face_open(const fontfile *ff, int fallback)
{
   static FT_Library lib;
   static Face *faces;
   FT_ULong len = 0;
   FT_Face ft;
   Face *f;
   int index = ff->index < 0 ? 0 : ff->index, off;
   long n;
   for (f = faces; f; f = f->next)
      if (f->index == index && !strcmp(f->path, ff->path) && !strcmp(f->vars, ff->vars))
         return f;
   if (!lib && FT_Init_FreeType(&lib))
      return NULL;
   if (FT_New_Face(lib, ff->path, index, &ft))
      return NULL;
   if (!FT_IS_SCALABLE(ft) || (fallback && (!FT_Load_Sfnt_Table(ft, FT_MAKE_TAG('C', 'B', 'D', 'T'), 0, NULL, &len)
             || !FT_Load_Sfnt_Table(ft, FT_MAKE_TAG('s', 'b', 'i', 'x'), 0, NULL, &len)))) {
      FT_Done_Face(ft);
      return NULL;
   }
   setvars(lib, ft, ff->vars);
   if (!(f = calloc(1, sizeof *f)) || !(f->path = malloc(strlen(ff->path) + 1))
       || !(f->vars = malloc(strlen(ff->vars) + 1))) {
      if (f)
         free(f->path);
      free(f);
      FT_Done_Face(ft);
      return NULL;
   }
   strcpy(f->path, ff->path);
   strcpy(f->vars, ff->vars);
   f->index = index;
   f->ft = ft;
   /* the tables stb is to read; not a font in another wrapping (Type 1, WOFF),
    * and not a fallback's, whose files are large and seldom kern */
   if (!fallback && FT_IS_SFNT(ft) && (f->file = bytes(ff->path, &n)) != NULL && n > 12
       && (off = stbtt_GetFontOffsetForIndex(f->file, index & 0xFFFF)) >= 0) {
      f->sfnt = 1;
      f->info.data = f->file;
      f->info.fontstart = off;
      f->info.hhea = (int)stbtt__find_table(f->file, (stbtt_uint32)off, "hhea");
      f->info.kern = (int)stbtt__find_table(f->file, (stbtt_uint32)off, "kern");
      f->info.gpos = (int)stbtt__find_table(f->file, (stbtt_uint32)off, "GPOS");
   }
   f->next = faces;
   return faces = f;
}

double face_em(Face *f) { return f->ft->units_per_EM ? f->ft->units_per_EM : 1000; }

/* the hhea table's, where there is one: FreeType may give OS/2's */
void face_heights(Face *f, int *ascent, int *descent)
{
   *ascent = f->ft->ascender;
   *descent = f->ft->descender;
   if (f->sfnt && f->info.hhea) {
      int a, d, gap;
      stbtt_GetFontVMetrics(&f->info, &a, &d, &gap);
      if (a || d) {
         *ascent = a;
         *descent = d;
      }
   }
}

int face_glyph(Face *f, unsigned c) { return (int)FT_Get_Char_Index(f->ft, c); }

static int load(Face *f, int gid) { return !FT_Load_Glyph(f->ft, (FT_UInt)gid, FT_LOAD_NO_SCALE); }

int face_advance(Face *f, int gid) { return load(f, gid) ? (int)f->ft->glyph->metrics.horiAdvance : 0; }

int face_kern(Face *f, int left, int right)
{
   FT_Vector v;
   if (f->sfnt)
      return stbtt_GetGlyphKernAdvance(&f->info, left, right);
   if (!FT_HAS_KERNING(f->ft) || FT_Get_Kerning(f->ft, (FT_UInt)left, (FT_UInt)right, FT_KERNING_UNSCALED, &v))
      return 0;
   return (int)v.x;
}

int face_box(Face *f, int gid, int b[4])
{
   FT_BBox box;
   if (!load(f, gid) || f->ft->glyph->format != FT_GLYPH_FORMAT_OUTLINE || f->ft->glyph->outline.n_points == 0
       || FT_Outline_Get_BBox(&f->ft->glyph->outline, &box))
      return 0;
   b[0] = (int)box.xMin; b[1] = (int)box.yMin; b[2] = (int)box.xMax; b[3] = (int)box.yMax;
   return b[0] < b[2] && b[1] < b[3];
}

void face_name(Face *f, char *buf, size_t n)
{
   snprintf(buf, n, "%s%s%s", f->ft->family_name ? f->ft->family_name : "?", f->ft->style_name ? " " : "",
      f->ft->style_name ? f->ft->style_name : "");
}

unsigned char *face_render(Face *f, int gid, float px, int *w, int *h, int *x0, int *y0)
{
   FT_GlyphSlot g = f->ft->glyph;
   unsigned char *bm;
   if (FT_Set_Char_Size(f->ft, 0, (FT_F26Dot6)(px * 64 + 0.5f), 72, 72)
       || FT_Load_Glyph(f->ft, (FT_UInt)gid, FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP)
       || g->format != FT_GLYPH_FORMAT_OUTLINE || FT_Render_Glyph(g, FT_RENDER_MODE_NORMAL)
       || g->bitmap.pixel_mode != FT_PIXEL_MODE_GRAY)
      return NULL;
   *w = (int)g->bitmap.width;
   *h = (int)g->bitmap.rows;
   *x0 = g->bitmap_left;
   *y0 = -g->bitmap_top;
   if (*w <= 0 || *h <= 0 || !(bm = malloc((size_t)*w * *h)))
      return NULL;
   for (int row = 0; row < *h; row++)
      memcpy(bm + (size_t)row * *w, g->bitmap.buffer + (ptrdiff_t)row * g->bitmap.pitch, (size_t)*w);
   return bm;
}
