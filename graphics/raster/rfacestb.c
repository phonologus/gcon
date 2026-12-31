/*
 * rfacestb.c -- rface.h's outline faces by stb_truetype (../../deps/stb,
 * public domain): TrueType and CFF outlines, no hinting. The SDL server's
 * on macOS, where there is no FreeType. MIT licence, see ../LICENSE.md.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
   unsigned char *data;		/* the file's bytes, and where in them it is */
   int offset;
   stbtt_fontinfo info;
   Face *next;
};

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

Face *face_open(const fontfile *ff, int fallback)
{
   static Face *faces;
   unsigned char *data = readfile(ff->path);
   stbtt_fontinfo info;
   int n, off = -1;
   Face *f;
   if (!data)
      return NULL;
   n = stbtt_GetNumberOfFonts(data);
   if (n < 1)
      n = 1;
   for (int i = 0; i < n && off < 0; i++) {
      int o = stbtt_GetFontOffsetForIndex(data, i);
      if (o >= 0 && stbtt_InitFont(&info, data, o) && psnamed(&info, ff->ps))
         off = o;
   }
   if (off < 0) {		/* the first face, then */
      off = stbtt_GetFontOffsetForIndex(data, 0);
      if (off < 0 || !stbtt_InitFont(&info, data, off))
         return NULL;
   }
   if (fallback && (stbtt__find_table(data, (stbtt_uint32)off, "sbix")
          || stbtt__find_table(data, (stbtt_uint32)off, "CBDT")))
      return NULL;		/* its outlines are dummies */
   for (f = faces; f; f = f->next)
      if (f->data == data && f->offset == off)
         return f;
   if (!(f = malloc(sizeof *f)))
      return NULL;
   *f = (Face){ data, off, info, faces };
   return faces = f;
}

double face_em(Face *f) { return 1 / (double)stbtt_ScaleForMappingEmToPixels(&f->info, 1); }

void face_heights(Face *f, int *ascent, int *descent)
{
   int gap;
   stbtt_GetFontVMetrics(&f->info, ascent, descent, &gap);
}

int face_glyph(Face *f, unsigned c) { return stbtt_FindGlyphIndex(&f->info, (int)c); }

int face_advance(Face *f, int gid)
{
   int adv, lsb;
   stbtt_GetGlyphHMetrics(&f->info, gid, &adv, &lsb);
   return adv;
}

int face_kern(Face *f, int left, int right) { return stbtt_GetGlyphKernAdvance(&f->info, left, right); }

int face_box(Face *f, int gid, int b[4])
{
   return !stbtt_IsGlyphEmpty(&f->info, gid) && stbtt_GetGlyphBox(&f->info, gid, &b[0], &b[1], &b[2], &b[3])
      && b[0] < b[2] && b[1] < b[3];
}

/* its full name (name ID 4, which the platform's lookup finds again), else
 * its family and style */
void face_name(Face *f, char *buf, size_t n)
{
   char fam[128], sty[64];
   if (nameid(&f->info, 4, fam, sizeof fam))
      sty[0] = '\0';
   else {
      if (!nameid(&f->info, 1, fam, sizeof fam))
         strcpy(fam, "?");
      if (!nameid(&f->info, 2, sty, sizeof sty))
         sty[0] = '\0';
   }
   snprintf(buf, n, "%s%s%s", fam, sty[0] ? " " : "", sty);
}

unsigned char *face_render(Face *f, int gid, float px, int *w, int *h, int *x0, int *y0)
{
   int x1, y1;
   float sc = stbtt_ScaleForMappingEmToPixels(&f->info, px);
   unsigned char *bm;
   stbtt_GetGlyphBitmapBox(&f->info, gid, sc, sc, x0, y0, &x1, &y1);
   *w = x1 - *x0;
   *h = y1 - *y0;
   if (*w <= 0 || *h <= 0 || !(bm = malloc((size_t)*w * *h)))
      return NULL;
   stbtt_MakeGlyphBitmap(&f->info, bm, *w, *h, *w, sc, sc, gid);
   return bm;
}
