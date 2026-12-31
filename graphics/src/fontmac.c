/*
 * fontmac.c -- font lookup on macOS via CoreText (plain C API).
 * (icon-sdl fork; MIT licence, see LICENSE.md.)
 *
 * Icon's portable families map to macOS fonts. Any other name must be
 * the found font's family or full name (ignoring case): CoreText would
 * otherwise substitute a fallback silently, where X fails the request.
 */
#include <string.h>
#include <CoreText/CoreText.h>
#include "sdlgfx.h"

int font_lookup(const char *family, int bold, int italic,
   char *path, int pathlen, char *psname, int pslen, char *found, int foundlen);
int font_fallback(const char *family, int bold, int italic, unsigned c, int nth,
   char *path, int pathlen, char *psname, int pslen);

static const char *generic(const char *f)
{
   if (!strcmp(f, "mono") || !strcmp(f, "fixed")) return "Menlo";
   if (!strcmp(f, "typewriter")) return "Courier";
   if (!strcmp(f, "sans")) return "Helvetica";
   if (!strcmp(f, "serif")) return "Times";
   return NULL;
}

static int same(CFStringRef a, CFStringRef b)
{
   return a && b && CFStringCompare(a, b, kCFCompareCaseInsensitive) == kCFCompareEqualTo;
}

int font_lookup(const char *family, int bold, int italic,
   char *path, int pathlen, char *psname, int pslen, char *found, int foundlen)
{
   const char *g = generic(family);
   CFStringRef name, want, fam, full;
   CTFontRef f, t;
   CFURLRef url;
   CFStringRef ps;
   CTFontSymbolicTraits traits = 0;
   int ok = 0;

   (void)foundlen;
   found[0] = '\0';		/* rfont names it from the font's full name */

   name = CFStringCreateWithCString(NULL, g ? g : family, kCFStringEncodingUTF8);
   f = CTFontCreateWithName(name, 12.0, NULL);
   CFRelease(name);
   if (!f)
      return 0;
   if (!g) {				/* must be the font asked for */
      want = CFStringCreateWithCString(NULL, family, kCFStringEncodingUTF8);
      fam = CTFontCopyFamilyName(f);
      full = CTFontCopyFullName(f);
      ok = same(want, fam) || same(want, full);
      if (want) CFRelease(want);
      if (fam) CFRelease(fam);
      if (full) CFRelease(full);
      if (!ok) {
         CFRelease(f);
         return 0;
      }
      ok = 0;
   }
   if (bold) traits |= kCTFontBoldTrait;
   if (italic) traits |= kCTFontItalicTrait;
   if (traits) {
      t = CTFontCreateCopyWithSymbolicTraits(f, 0.0, NULL, traits, traits);
      if (t) { CFRelease(f); f = t; }
   }
   url = CTFontCopyAttribute(f, kCTFontURLAttribute);
   ps = CTFontCopyPostScriptName(f);
   if (url && ps
       && CFURLGetFileSystemRepresentation(url, true, (UInt8 *)path, pathlen)
       && CFStringGetCString(ps, psname, pslen, kCFStringEncodingUTF8))
      ok = 1;
   if (url) CFRelease(url);
   if (ps) CFRelease(ps);
   CFRelease(f);
   return ok;
}

/* where a font's file is, and its PostScript name; 0 if it has no file */
static int fileof(CTFontRef f, char *path, int pathlen, char *psname, int pslen)
{
   CFURLRef url = CTFontCopyAttribute(f, kCTFontURLAttribute);
   CFStringRef ps = CTFontCopyPostScriptName(f);
   int ok = url && ps && CFURLGetFileSystemRepresentation(url, true, (UInt8 *)path, pathlen)
      && CFStringGetCString(ps, psname, pslen, kCFStringEncodingUTF8);
   if (url) CFRelease(url);
   if (ps) CFRelease(ps);
   return ok;
}

/* font_fallback: CoreText's choice for c; then, since that may be a font
 * stb_truetype cannot read (Apple's own formats, or colour bitmaps), some
 * that cover much. rfont.c passes over one that lacks c. */
int font_fallback(const char *family, int bold, int italic, unsigned c, int nth,
   char *path, int pathlen, char *psname, int pslen)
{
   static const char *const wide[] = {
      "Hiragino Sans", "Songti SC", "Apple SD Gothic Neo", "Arial Unicode MS", "STIX Two Text", "STIX Two Math", "Apple Symbols"
   };
   const char *g = generic(family);
   CTFontSymbolicTraits traits = (bold ? kCTFontBoldTrait : 0) | (italic ? kCTFontItalicTrait : 0);
   CTFontRef f, t;
   CFStringRef s;
   int ok;
   if (nth > (int)(sizeof wide / sizeof wide[0]))
      return 0;
   if (!(s = CFStringCreateWithCString(NULL, nth > 0 ? wide[nth - 1] : g ? g : family, kCFStringEncodingUTF8)))
      return 0;
   f = CTFontCreateWithName(s, 12.0, NULL);
   CFRelease(s);
   if (!f)
      return 0;
   if (traits && (t = CTFontCreateCopyWithSymbolicTraits(f, 0.0, NULL, traits, traits))) {
      CFRelease(f);
      f = t;
   }
   if (nth == 0) {
      UniChar u[2] = { (UniChar)c, 0 };
      CFIndex n = 1;
      if (c >= 0x10000) {
         u[0] = (UniChar)(0xD800 + ((c - 0x10000) >> 10));
         u[1] = (UniChar)(0xDC00 + ((c - 0x10000) & 0x3FF));
         n = 2;
      }
      if ((s = CFStringCreateWithCharacters(NULL, u, n)) != NULL) {
         if ((t = CTFontCreateForString(f, s, CFRangeMake(0, n))) != NULL) {
            CFRelease(f);
            f = t;
         }
         CFRelease(s);
      }
   }
   ok = fileof(f, path, pathlen, psname, pslen);
   CFRelease(f);
   if (!ok && nth <= (int)(sizeof wide / sizeof wide[0]))	/* on to the next */
      return font_fallback(family, bold, italic, c, nth + 1, path, pathlen, psname, pslen);
   return ok;
}
