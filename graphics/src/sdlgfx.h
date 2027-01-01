/*
 * sdlgfx.h -- the interface between a display server's protocol reader
 * (main.c, common to all) and its three layers: canvases (cv_*), windows
 * and events (pl_*), fonts (ft_*). The SDL server's are plat.c and
 * ../raster (rcanvas.c, rfont.c); the others' are in ../cocoa, ../x11
 * and ../headless. (Forked from icon-sdl's interface between its
 * runtime and its SDL3 + Blend2D backend; MIT licence, see LICENSE.md.)
 *
 * Only plain C types appear here. Canvases, fonts and windows are
 * opaque pointers.
 *
 * Coordinates are Icon's: integer logical pixels, origin top left. A
 * canvas stores its pixels at an integer scale (1 for hidden canvases,
 * the display's backing scale for windows); all reads and writes of
 * pixel values are in logical pixels. Colours are device values
 * 0xRRGGBB, as on a 24-bit TrueColor X display.
 */

#include <stddef.h>
#include <stdio.h>

/* The SDL server: SDL's version (major*10000 + minor*100 + patch), or 0
 * if SDL is not working. */
int sdlgfx_probe(void);
/* A description of the display system for -version ("SDL 3.4.20"), or
 * NULL if it is not working. */
const char *gfx_describe(void);

/*
 * The graphics state of one drawing call, filled in from Icon's context.
 */
typedef struct {
   unsigned int fg, bg;		/* device colours, 0xRRGGBB */
   int drawop;			/* X GC function, 0..15 (DRAWOP_*) */
   int reverse;			/* drawop=reverse: xor with fg ^ bg */
   int linewidth;
   int linestyle;		/* 0 solid, 1 dashed, 2 striped */
   int fillstyle;		/* 0 solid, 2 masked, 3 textured */
   int patw, path;		/* pattern size; 0 if none */
   const unsigned char *pat;	/* patw * path cells, nonzero = set */
   int clipx, clipy, clipw, cliph; /* clipw < 0: no clipping */
   int antialias;		/* blend by coverage, in copy mode without a pattern */
   } sdlgc;

/* canvases */
void *cv_new(int w, int h, int scale, unsigned int bg);
void cv_free(void *cv);
void cv_resize(void *cv, int w, int h, unsigned int bg);
int cv_scale(void *cv);

/* drawing; coordinate arrays are flat lists of ints */
void cv_points(void *cv, const sdlgc *gc, const int *xy, int n);
void cv_lines(void *cv, const sdlgc *gc, const int *xy, int n);
void cv_segments(void *cv, const sdlgc *gc, const int *xyxy, int n);
void cv_rects(void *cv, const sdlgc *gc, const int *xywh, int n);
void cv_fillrects(void *cv, const sdlgc *gc, const int *xywh, int n);
void cv_arcs(void *cv, const sdlgc *gc, const int *xywh,
   const double *angles, int n, int fill);
void cv_fillpoly(void *cv, const sdlgc *gc, const int *xy, int n);
void cv_erase(void *cv, const sdlgc *gc, int x, int y, int w, int h);
void cv_copy(void *src, void *dst, const sdlgc *gc,
   int x, int y, int w, int h, int x2, int y2);
/* returns the text's width */
int cv_text(void *cv, const sdlgc *gc, void *font, int x, int y,
   const char *s, int n, int image);

/* pixel access, in logical pixels; out-of-range pixels read as bg */
void cv_read(void *cv, int x, int y, int w, int h, unsigned int bg,
   unsigned int *out);
void cv_write(void *cv, const sdlgc *gc, int x, int y, int w, int h,
   const unsigned int *px, const unsigned char *opaque);

/* mark a logical area as changed (to be shown again) */
void cv_dirty(void *cv, int x, int y, int w, int h);

/* X's colour names (xcolors.c): 8-bit device values; 1 if found */
int xcolor_lookup(const char *name, int *r, int *g, int *b);

/* for the platform layer: the device pixels and what changed */
void cv_pixels(void *cv, unsigned char **p, long *stride, int *pw, int *ph);
int cv_take_dirty(void *cv, int r[4]);

/* fonts: family is a CoreText/fontconfig name; size in pixels */
void *ft_open(const char *family, int bold, int italic, int size);
void ft_metrics(void *f, int *ascent, int *descent, int *maxwidth);
/* the name of the font found, which WAttrib("font") reports, as
 * Arizona's X11 reports the X font it loaded: an X font name, a bitmap
 * font's ("6x13"), or an outline font's "Family Style,size" */
const char *ft_name(void *f);
/* s, here and in cv_text, is UTF-8, always valid */
int ft_width(void *f, const char *s, int n);

/*
 * The platform layer (plat.c): windows and events. All SDL calls run on
 * the process's main thread; these functions may be called from any
 * Icon thread.
 */

/* Run the interpreter, f(argc, argv), on a new thread; serve windows
 * from this (the main) thread. Does not return. */
int pl_main(int (*f)(int, char **), int argc, char **argv);

/* Before the interpreter exits: close the windows and shut SDL down on
 * the main thread (called from c_exit; also registered with atexit). */
void pl_shutdown(void);

/* window states */
#define PL_NORMAL	0
#define PL_ICONIC	1
#define PL_MAXIMAL	2
#define PL_HIDDEN	3

/* x, y may be PL_NOPOS (INT_MIN) to let the system place the window;
 * *scale receives the canvas scale to use (the display's density) */
#define PL_NOPOS	(-2147483647 - 1)
void *pl_open(const char *title, int x, int y, int w, int h, int state,
   int resizable, int *scale);
void pl_close(void *win);
void pl_show(void *win);
void pl_present(void *win, void *canvas, int lw, int lh, int full);
/* A platform may defer a present (pacing them to the display's frames):
 * pl_due gives the milliseconds until a deferred one is due, -1 if none.
 * When it gives 0 the caller presents (main.c's present(0)) at once. */
int pl_due(void);
void pl_title(void *win, const char *s);
void pl_geometry(void *win, int x, int y, int w, int h);
int pl_position(void *win, int *x, int *y);
void pl_state(void *win, int state);
void pl_resizable(void *win, int on);
void pl_keyrepeat(void *win, int on);	/* a held letter repeats, though the system would offer its accents */
/* the clipboard's text, n bytes of UTF-8: put (1 if it was), and got (from
 * malloc, or NULL if there is none) */
int pl_setclip(void *win, const char *s, size_t n);
char *pl_getclip(void *win, size_t *n);
/* called before the reader waits for fd: returns at once, or, where another
 * program may ask this one for the clipboard's text, answers it until fd is
 * readable */
void pl_serve(int fd);
void pl_raise(void *win);
void pl_cursor(void *win, int cursor);	/* PLC_* */

/* pointer shapes: SDL's SDL_SystemCursor values */
#define PLC_DEFAULT	0
#define PLC_TEXT	1
#define PLC_WAIT	2
#define PLC_CROSSHAIR	3
#define PLC_NS		8
#define PLC_EW		7
#define PLC_MOVE	9
#define PLC_NO		10
#define PLC_POINTER	11
#define PLC_NW		12
#define PLC_N		13
#define PLC_NE		14
#define PLC_E		15
#define PLC_SE		16
#define PLC_S		17
#define PLC_SW		18
#define PLC_W		19
void pl_warp(void *win, int x, int y);
void pl_beep(int volume);
void pl_lower(void *win);
/* the window's icon, from w x h pixels 0xAARRGGBB */
void pl_icon(void *win, const unsigned int *px, int w, int h);
/* show a filled rectangle (logical coordinates, colour 0xRRGGBB) over the
 * window's current contents, without changing its canvas: the text cursor */
void pl_overlay(void *win, int x, int y, int w, int h, unsigned int rgb, int scale);
void pl_display_size(void *win, int *w, int *h);
int pl_global_mouse(int *x, int *y);

/* events, translated to X conventions: characters, X keysyms, X
 * modifier masks, times in milliseconds */
#define PL_KEYCHAR	1	/* code: the character */
#define PL_KEYSYM	2	/* code: an X keysym */
#define PL_PRESS	3	/* code: button 1, 2, 3 */
#define PL_RELEASE	4
#define PL_MOTION	5	/* code: SDL button mask */
#define PL_RESIZE	6	/* x, y: new size */
#define PL_MOVE		7	/* x, y: new position */
#define PL_EXPOSE	8
#define PL_STATE	9	/* code: PL_NORMAL, PL_ICONIC, PL_MAXIMAL */
#define PL_CLOSE	10
#define PL_SCROLL	11	/* dx, dy, right and down: in pixels, or in steps (a wheel's) */
#define PL_UNIT		256	/* of dx and dy: a pixel, or a step */
#define PL_CLICK	3	/* the steps in a wheel's click */

typedef struct {
   void *win;
   int kind;
   long code;
   int x, y;
   long mods;
   unsigned long ms;
   int dx, dy, steps;		/* PL_SCROLL's */
   } pl_event;

int pl_poll(pl_event *e);		/* next event, or 0 if none */
/* whether windows can be shown: a display (HELLO tells the client, which
 * uses the headless server where its default has none) */
int pl_display(void);
/* wait for one, 1 if there is; or until fd can be read, or timeout_ms (-1:
 * for ever); it may return sooner */
int pl_wait(int timeout_ms, int fd);

/* pl_scripted reads a test's item (ICONSDL_TEST_EVENTS), if it is one of
 * these: scroll:DX:DY:X:Y, in pixels; wheel:DX:DY:X:Y, in a wheel's clicks */
static inline int pl_scripted(const char *t, pl_event *e)
{
   int u = PL_UNIT;
   if (sscanf(t, "wheel:%d:%d:%d:%d", &e->dx, &e->dy, &e->x, &e->y) == 4) {
      e->steps = 1;
      u *= PL_CLICK;
   }
   else if (sscanf(t, "scroll:%d:%d:%d:%d", &e->dx, &e->dy, &e->x, &e->y) != 4)
      return 0;
   e->kind = PL_SCROLL;
   e->dx *= u;
   e->dy *= u;
   return 1;
}

/* pl_rune takes the character at *s, UTF-8 a library gave (a key's text), and
 * moves past it; 0 at the end, or where it is not UTF-8 */
static inline long pl_rune(const char **s)
{
   const unsigned char *p = (const unsigned char *)*s;
   int n = p[0] < 0x80 ? 0 : p[0] >= 0xF0 ? 3 : p[0] >= 0xE0 ? 2 : 1;
   long c = n == 0 ? p[0] : n == 1 ? p[0] & 0x1F : n == 2 ? p[0] & 0x0F : p[0] & 0x07;
   if (c == 0 && n == 0)
      return 0;
   for (int i = 1; i <= n; i++) {
      if ((p[i] & 0xC0) != 0x80)
         return 0;
      c = c << 6 | (p[i] & 0x3F);
   }
   *s += n + 1;
   return c;
}


