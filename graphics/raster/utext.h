/*
 * utext.h -- what the servers that lay out their own text (rfont.c, and
 * ../x11/xfont.c) ask of Unicode: UTF-8 taken apart, and which characters
 * go on the one before, make one with it, or are drawn as nothing. MIT
 * licence, see ../LICENSE.md; compose.h's data is Unicode's.
 */
#ifndef UTEXT_H
#define UTEXT_H

#include "compose.h"
#include "../../vm/src/wcwidth.h"

/* rune is the character at s[*i], *i then after it. Text comes as valid
 * UTF-8 (gcon-vm's gp_text); anything else gives U+FFFD, a byte at a time. */
static inline unsigned rune(const char *s, int n, int *i)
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

/* blank: whether c is drawn as nothing, so an empty glyph is right for it */
static inline int blank(unsigned c)
{
   return c <= 0x20 || (c >= 0x7F && c <= 0xA0) || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) || c == 0x2028
      || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000 || c == 0x2800;
}

/* ignored: format characters, which have no place in the line: joiners,
 * directional marks, variation selectors, tags */
static inline int ignored(unsigned c)
{
   return (c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E) || (c >= 0x2060 && c <= 0x206F)
      || c == 0xFEFF || c == 0x034F || (c >= 0xFE00 && c <= 0xFE0F) || (c >= 0xE0000 && c <= 0xE0FFF);
}

/* combining: whether c goes on the character before it */
static inline int combining(unsigned c)
{
   return c >= 0x300 && !ignored(c) && u8cpwidth(c, 1) == 0;
}

/* compose: the one character a and b make, or 0 */
static inline unsigned compose(unsigned a, unsigned b)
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
static inline int parts(unsigned c, unsigned *a, unsigned *b)
{
   for (size_t i = 0; i < sizeof composed / sizeof composed[0]; i++)
      if (composed[i].c == c) {
         *a = composed[i].a;
         *b = composed[i].b;
         return 1;
      }
   return 0;
}

#endif
