/*
 * fontlinux.c -- font lookup on Linux (and other non-Apple Unix) via
 * fontconfig. (icon-sdl fork; MIT licence, see LICENSE.md.)
 *
 * Icon's portable families map to fontconfig's generic families. Any
 * other name must be one of the matched font's family names or its full
 * name, or a family and a style ("Unifont Regular"), ignoring case:
 * fontconfig always returns something, where X
 * fails a request for a font it doesn't have. Only outline fonts (TrueType
 * and OpenType) are used: stb_truetype draws outlines only.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fontconfig/fontconfig.h>
#include "sdlgfx.h"

int font_lookup(const char *family, int bold, int italic,
   char *path, int pathlen, char *psname, int pslen, char *name, int namelen);
int font_fallback(const char *family, int bold, int italic, unsigned c, int nth,
   char *path, int pathlen, char *psname, int pslen);

/* MONOSTANDIN names the monospaced families that stand in for a
 * monospace alias that finds a proportional font: the system defines
 * none (Haiku, whose fontconfig then gives Noto Sans) */
#define MONOSTANDIN "\001mono"

static const char *generic(const char *f)
{
   if (!strcmp(f, MONOSTANDIN))
      return "Noto Sans Mono,DejaVu Sans Mono,Liberation Mono,Cousine";
   if (!strcmp(f, "mono") || !strcmp(f, "fixed")) return "monospace";
   if (!strcmp(f, "typewriter"))
      return "Nimbus Mono PS,Liberation Mono,Courier New,Courier,monospace";
   if (!strcmp(f, "sans")) return "sans-serif";
   if (!strcmp(f, "serif")) return "serif";
   return NULL;
}

/* classic gives the portable family standing in for a family of X's
 * core fonts or the Mac's, which programs written for Arizona's Icon
 * name (the IPL: helvetica, times, lucidasanstypewriter), where the
 * system has no such font (Haiku has none of them; Sean, 2026-12-11) */
static const char *classic(const char *f)
{
   static const char *const map[][2] = {
      {"helvetica", "sans"}, {"arial", "sans"}, {"geneva", "sans"},
      {"lucida", "sans"}, {"lucidasans", "sans"}, {"lucida sans", "sans"},
      {"times", "serif"}, {"times new roman", "serif"},
      {"new century schoolbook", "serif"}, {"newcenturyschlbk", "serif"},
      {"palatino", "serif"}, {"charter", "serif"}, {"utopia", "serif"},
      {"lucidabright", "serif"}, {"lucida bright", "serif"},
      {"courier", "typewriter"}, {"courier new", "typewriter"},
      {"lucidatypewriter", "typewriter"}, {"lucidasanstypewriter", "typewriter"},
      {"lucida sans typewriter", "typewriter"}, {"monaco", "typewriter"},
   };
   for (size_t i = 0; i < sizeof map / sizeof map[0]; i++)
      if (FcStrCmpIgnoreCase((const FcChar8 *)f, (const FcChar8 *)map[i][0]) == 0)
         return map[i][1];
   return NULL;
}

static int named(FcPattern *m, const char *object, const char *want)
{
   FcChar8 *s;
   for (int i = 0; FcPatternGetString(m, object, i, &s) == FcResultMatch; i++)
      if (FcStrCmpIgnoreCase(s, (const FcChar8 *)want) == 0)
         return 1;
   return 0;
}

/* lookup finds family (with style, if not NULL: then bold and italic
 * are the style's) */
static int lookup(const char *family, const char *style, int bold, int italic,
   char *path, int pathlen, char *psname, int pslen, char *name, int namelen)
{
   const char *g = style ? NULL : generic(family);
   FcPattern *p, *m;
   FcResult res;
   FcChar8 *file, *ps;
   int ok = 0;

   if (!FcInit())
      return 0;
   p = FcPatternCreate();
   if (!p)
      return 0;
   if (g) {
      FcPattern *q = FcNameParse((const FcChar8 *)g);	/* family list */
      FcChar8 *fam;
      for (int i = 0; q && FcPatternGetString(q, FC_FAMILY, i, &fam) == FcResultMatch; i++)
         FcPatternAddString(p, FC_FAMILY, fam);
      if (q) FcPatternDestroy(q);
   }
   else
      FcPatternAddString(p, FC_FAMILY, (const FcChar8 *)family);
   if (style)
      FcPatternAddString(p, FC_STYLE, (const FcChar8 *)style);
   else {
      FcPatternAddInteger(p, FC_WEIGHT, bold ? FC_WEIGHT_BOLD : FC_WEIGHT_REGULAR);
      FcPatternAddInteger(p, FC_SLANT, italic ? FC_SLANT_ITALIC : FC_SLANT_ROMAN);
   }
   FcPatternAddBool(p, FC_OUTLINE, FcTrue);
   FcConfigSubstitute(NULL, p, FcMatchPattern);
   FcDefaultSubstitute(p);
   m = FcFontMatch(NULL, p, &res);
   FcPatternDestroy(p);
   if (!m)
      return 0;
   if (g && (!strcmp(family, "mono") || !strcmp(family, "fixed")
             || !strcmp(family, "typewriter"))) {
      int sp;
      if (FcPatternGetInteger(m, FC_SPACING, 0, &sp) != FcResultMatch || sp < FC_DUAL) {
         FcPatternDestroy(m);
         return lookup(MONOSTANDIN, NULL, bold, italic, path, pathlen,
            psname, pslen, name, namelen);
      }
   }
   if ((style ? named(m, FC_FAMILY, family) && named(m, FC_STYLE, style)
              : g || named(m, FC_FAMILY, family) || named(m, FC_FULLNAME, family))
       && FcPatternGetString(m, FC_FILE, 0, &file) == FcResultMatch
       && strlen((char *)file) < (size_t)pathlen) {
      strcpy(path, (char *)file);
      if (FcPatternGetString(m, FC_POSTSCRIPT_NAME, 0, &ps) == FcResultMatch
          && strlen((char *)ps) < (size_t)pslen)
         strcpy(psname, (char *)ps);
      else
         psname[0] = '\0';
      /* its name: fontconfig's family and style ("Unifont Regular"),
       * which font_lookup finds again */
      FcChar8 *fam, *sty;
      name[0] = '\0';
      if (FcPatternGetString(m, FC_FAMILY, 0, &fam) == FcResultMatch) {
         if (FcPatternGetString(m, FC_STYLE, 0, &sty) == FcResultMatch)
            snprintf(name, (size_t)namelen, "%s %s", (char *)fam, (char *)sty);
         else
            snprintf(name, (size_t)namelen, "%s", (char *)fam);
      }
      ok = 1;
   }
   FcPatternDestroy(m);
   return ok;
}

/* font_lookup finds a font by a portable family, a family, a full
 * name, or a family and style as font pickers show them ("Unifont
 * Regular", "DejaVu Sans Mono Bold"), whose full name fontconfig may
 * not have (Debian's Unifont's is "Unifont"); a classic family the
 * system lacks (Helvetica) by its portable stand-in (sans). */
int font_lookup(const char *family, int bold, int italic,
   char *path, int pathlen, char *psname, int pslen, char *name, int namelen)
{
   char buf[256];
   const char *c;
   if (lookup(family, NULL, bold, italic, path, pathlen, psname, pslen, name, namelen))
      return 1;
   if ((c = classic(family)) != NULL)
      return lookup(c, NULL, bold, italic, path, pathlen, psname, pslen, name, namelen);
   if (generic(family) || strlen(family) >= sizeof buf)
      return 0;
   strcpy(buf, family);
   for (char *sp = strrchr(buf, ' '); sp; sp = strrchr(buf, ' ')) {
      *sp = '\0';			/* buf the family, the rest the style */
      if (buf[0] && lookup(buf, family + (sp - buf) + 1, bold, italic, path, pathlen, psname, pslen, name, namelen))
         return 1;
   }
   return 0;
}

/* font_fallback: fontconfig's fonts in order of nearness to family (and
 * language, by its configuration), the nth of those that have c. The
 * order is asked for once for each family and style. */
int font_fallback(const char *family, int bold, int italic, unsigned c, int nth,
   char *path, int pathlen, char *psname, int pslen)
{
   static struct sorted {
      char *family;
      int bold, italic;
      FcFontSet *set;
      struct sorted *next;
   } *all;
   struct sorted *s;
   for (s = all; s && (strcmp(s->family, family) || s->bold != bold || s->italic != italic); s = s->next)
      ;
   if (!s) {
      const char *g = generic(family);
      FcPattern *p;
      FcResult res;
      if (!g && (g = classic(family)) != NULL)
         g = generic(g);
      if (!FcInit() || !(p = g ? FcNameParse((const FcChar8 *)g) : FcPatternCreate()))
         return 0;
      if (!g)
         FcPatternAddString(p, FC_FAMILY, (const FcChar8 *)family);
      FcPatternAddInteger(p, FC_WEIGHT, bold ? FC_WEIGHT_BOLD : FC_WEIGHT_REGULAR);
      FcPatternAddInteger(p, FC_SLANT, italic ? FC_SLANT_ITALIC : FC_SLANT_ROMAN);
      FcPatternAddBool(p, FC_OUTLINE, FcTrue);
      FcConfigSubstitute(NULL, p, FcMatchPattern);
      FcDefaultSubstitute(p);
      if ((s = malloc(sizeof *s)) != NULL && (s->family = malloc(strlen(family) + 1)) == NULL) {
         free(s);
         s = NULL;
      }
      if (!s) {
         FcPatternDestroy(p);
         return 0;
      }
      strcpy(s->family, family);
      s->bold = bold;
      s->italic = italic;
      s->set = FcFontSort(NULL, p, FcFalse, NULL, &res);
      s->next = all;
      all = s;
      FcPatternDestroy(p);
   }
   for (int i = 0; s->set && i < s->set->nfont; i++) {
      FcPattern *m = s->set->fonts[i];
      FcCharSet *cs;
      FcBool outline;
      FcChar8 *file, *ps;
      if (FcPatternGetCharSet(m, FC_CHARSET, 0, &cs) != FcResultMatch || !FcCharSetHasChar(cs, c)
          || FcPatternGetBool(m, FC_OUTLINE, 0, &outline) != FcResultMatch || !outline
          || FcPatternGetString(m, FC_FILE, 0, &file) != FcResultMatch || strlen((char *)file) >= (size_t)pathlen)
         continue;
      if (nth-- > 0)
         continue;
      strcpy(path, (char *)file);
      psname[0] = '\0';
      if (FcPatternGetString(m, FC_POSTSCRIPT_NAME, 0, &ps) == FcResultMatch && strlen((char *)ps) < (size_t)pslen)
         strcpy(psname, (char *)ps);
      return 1;
   }
   return 0;
}
