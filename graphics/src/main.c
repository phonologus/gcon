/*
 * main.c -- gcon-graphics, the display server for gcon.
 * MIT licence, see LICENSE.md.
 *
 * Reads requests of the gcon graphics protocol (doc/internals/protocol.md) from
 * a socket and carries them out with the canvas and platform layers.
 * The reader runs where icon-sdl ran its interpreter: on the thread
 * pl_main starts, while SDL keeps the main thread (plat.c).
 */
#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include "sdlgfx.h"

enum { VERSION = 11 };

enum {
   HELLO, CANVAS, FREE, RESIZE, GC, POINTS, LINES, FILLPOLY, SEGMENTS,
   RECTS, FILLRECTS, ARCS, ERASE, COPY, WRITE, READ, COLOR, WAIT, SHOW,
   FONT, TEXT, WIDTH, TITLE, GEOMETRY, STATE, MAP, RESIZABLE, POSITION,
   RAISE, LOWER, CURSOR, WARP, BEEP, DISPLAYSIZE, GLOBALMOUSE, OVERLAY,
   RESERVED36, RESERVED37,	/* version 2's ENCODE, DECODE: image files are the client's */
   ICON, FREEGC, SCALE, KEYREPEAT, SCROLL,
   SETCLIP, GETCLIP, NOPS
};

static int fd = -1;

static void fatal(const char *msg)
{
   fprintf(stderr, "gcon-graphics: %s\n", msg);
   exit(2);
}

/* ---------- reading requests ---------- */

static unsigned char *msg;		/* the current request's body */
static size_t msgcap, msglen, msgpos;

static int readfull(void *p, size_t n)
{
   unsigned char *b = p;
   while (n > 0) {
      ssize_t k = read(fd, b, n);
      if (k < 0 && errno == EINTR)
         continue;
      if (k <= 0)
         return 0;
      b += k;
      n -= (size_t)k;
   }
   return 1;
}

/* next reads the next request; 0 at the end of the connection */
static int next(int *op)
{
   unsigned char h[4];
   if (!readfull(h, 4))
      return 0;
   size_t n = h[0] | h[1] << 8 | h[2] << 16 | (size_t)h[3] << 24;
   if (n < 1 || n > (1u << 30))
      fatal("bad message length");
   if (n > msgcap) {
      msg = realloc(msg, n);
      if (!msg)
         fatal("out of memory");
      msgcap = n;
   }
   if (!readfull(msg, n))
      fatal("connection ended inside a message");
   msglen = n;
   msgpos = 1;
   *op = msg[0];
   return 1;
}

static const unsigned char *take(size_t n)
{
   if (msglen - msgpos < n)
      fatal("message too short");
   const unsigned char *p = msg + msgpos;
   msgpos += n;
   return p;
}

static uint32_t u32(void)
{
   const unsigned char *p = take(4);
   return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static int32_t i32(void) { return (int32_t)u32(); }
static int u8(void) { return *take(1); }

static double f64(void)
{
   uint64_t v = u32();
   v |= (uint64_t)u32() << 32;
   double d;
   memcpy(&d, &v, 8);
   return d;
}

/* str returns a NUL-terminated copy (malloc'd) of a string */
static char *str(size_t *len)
{
   uint32_t n = u32();
   const unsigned char *p = take(n);
   char *s = malloc((size_t)n + 1);
   if (!s)
      fatal("out of memory");
   memcpy(s, p, n);
   s[n] = 0;
   if (len)
      *len = n;
   return s;
}

/* ints reads n ints into a buffer (valid until the next call) */
static int *ints(size_t n)
{
   static int *b;
   static size_t cap;
   if (n > (msglen - msgpos) / 4)
      fatal("message too short");
   if (n > cap) {
      b = realloc(b, n * sizeof *b);
      if (!b)
         fatal("out of memory");
      cap = n;
   }
   for (size_t i = 0; i < n; i++)
      b[i] = i32();
   return b;
}

/* ---------- writing replies ---------- */

static unsigned char *out;
static size_t outlen, outcap;

static void put(const void *p, size_t n)
{
   if (outlen + n > outcap) {
      outcap = (outlen + n) * 2;
      out = realloc(out, outcap);
      if (!out)
         fatal("out of memory");
   }
   memcpy(out + outlen, p, n);
   outlen += n;
}

static void putu32(uint32_t v)
{
   unsigned char b[4] = { v, v >> 8, v >> 16, v >> 24 };
   put(b, 4);
}

static void puti64(int64_t v)
{
   putu32((uint32_t)v);
   putu32((uint32_t)((uint64_t)v >> 32));
}

static void setu32(size_t at, uint32_t v)
{
   out[at] = v; out[at + 1] = v >> 8; out[at + 2] = v >> 16; out[at + 3] = v >> 24;
}

static void begin(int op)
{
   outlen = 0;
   putu32(0);				/* the length, filled in by end */
   unsigned char o = op;
   put(&o, 1);
}

static void end(void)
{
   setu32(0, (uint32_t)(outlen - 4));
   size_t off = 0;
   while (off < outlen) {
      ssize_t k = write(fd, out + off, outlen - off);
      if (k < 0 && errno == EINTR)
         continue;
      if (k <= 0)
         exit(0);			/* the client has gone */
      off += (size_t)k;
   }
}

/* ---------- objects ---------- */

typedef struct Canvas {
   uint32_t id;
   void *cv, *win;
   int w, h;
   int step;			/* pixels to a scrolling event; 0: none wanted */
   int rx, ry;			/* travel short of a step, in PL_UNITs */
   struct Canvas *next;
} Canvas;

typedef struct Gc {
   uint32_t id;
   sdlgc g;
   unsigned char *pat;
   struct Gc *next;
} Gc;

typedef struct Fnt {
   uint32_t id;
   void *f;
   struct Fnt *next;
} Fnt;

static Canvas *canvases;
static Gc *gcs;
static Fnt *fonts;

static Canvas *canvas(uint32_t id)
{
   for (Canvas *c = canvases; c; c = c->next)
      if (c->id == id)
         return c;
   fatal("unknown canvas");
   return NULL;
}

static Gc *gc(uint32_t id)
{
   for (Gc *g = gcs; g; g = g->next)
      if (g->id == id)
         return g;
   fatal("unknown gc");
   return NULL;
}

static Fnt *font(uint32_t id)
{
   for (Fnt *f = fonts; f; f = f->next)
      if (f->id == id)
         return f;
   fatal("unknown font");
   return NULL;
}

/* unshown is set by a drawing request and cleared by a present: what
 * was drawn and not yet shown. */
static int unshown;

static void present(int full)
{
   unshown = 0;
   for (Canvas *c = canvases; c; c = c->next)
      if (c->win)
         pl_present(c->win, c->cv, c->w, c->h, full);
}

enum { IDLE_MS = 16 };		/* a frame */

/* pace shows what the platform deferred (pl_due) once it is due, and
 * what was drawn and not shown once no request has come for a frame,
 * while no request is waiting: a program that draws and then computes
 * or sleeps (delay) still sees its drawing within a frame, as under X,
 * though it never asks for a show. */
static void pace(void)
{
   for (;;) {
      int due = pl_due(), wait;
      if (due == 0) {
         present(0);
         continue;
      }
      if (due < 0 && !unshown) {
         pl_serve(fd);
         return;
      }
      wait = due < 0 || (unshown && due > IDLE_MS) ? IDLE_MS : due;
      struct pollfd p = { fd, POLLIN, 0 };
      if (poll(&p, 1, wait) != 0)
         return;			/* a request (or the end): read it */
      if (unshown)
         present(0);
   }
}

/* ---------- requests ---------- */

static void do_canvas(void)
{
   uint32_t id = u32();
   int x = i32(), y = i32(), w = i32(), h = i32();
   unsigned bg = u32();
   int state = i32(), resizable = u32();
   char *title = str(NULL);
   int scale = 1, ok = 1;
   Canvas *c = calloc(1, sizeof *c);
   if (!c)
      fatal("out of memory");
   for (Canvas *o = canvases; o; o = o->next)
      if (o->id == id)
         fatal("canvas id in use");
   if (w < 1) w = 1;
   if (h < 1) h = 1;
   if (state != PL_HIDDEN) {
      c->win = pl_open(title, x, y, w, h, state, resizable, &scale);
      ok = c->win != NULL;
   }
   if (ok) {
      c->cv = cv_new(w, h, scale, bg);
      ok = c->cv != NULL;
   }
   free(title);
   begin(CANVAS);
   putu32(ok);
   putu32(scale);
   end();
   if (!ok) {
      if (c->win)
         pl_close(c->win);
      free(c);
      return;
   }
   c->id = id;
   c->w = w;
   c->h = h;
   c->next = canvases;
   canvases = c;
   if (c->win) {
      pl_present(c->win, c->cv, w, h, 1);
      pl_state(c->win, state);
   }
}

static void do_free(void)
{
   uint32_t id = u32();
   for (Canvas **p = &canvases; *p; p = &(*p)->next)
      if ((*p)->id == id) {
         Canvas *c = *p;
         *p = c->next;
         if (c->win)
            pl_close(c->win);
         cv_free(c->cv);
         free(c);
         return;
      }
   fatal("unknown canvas");
}

/* FREEGC: the client has freed the context whose gc this was */
static void do_freegc(void)
{
   uint32_t id = u32();
   for (Gc **p = &gcs; *p; p = &(*p)->next)
      if ((*p)->id == id) {
         Gc *g = *p;
         *p = g->next;
         free(g->pat);
         free(g);
         return;
      }
   fatal("unknown gc");
}

static void do_resize(void)
{
   Canvas *c = canvas(u32());
   int w = i32(), h = i32();
   unsigned bg = u32();
   if (w < 1) w = 1;
   if (h < 1) h = 1;
   cv_resize(c->cv, w, h, bg);
   c->w = w;
   c->h = h;
   if (c->win)
      pl_present(c->win, c->cv, w, h, 1);
}

static void do_gc(void)
{
   uint32_t id = u32();
   Gc *g = NULL;
   for (Gc *o = gcs; o; o = o->next)
      if (o->id == id)
         g = o;
   if (!g) {
      g = calloc(1, sizeof *g);
      if (!g)
         fatal("out of memory");
      g->id = id;
      g->next = gcs;
      gcs = g;
   }
   sdlgc *s = &g->g;
   s->fg = u32();
   s->bg = u32();
   s->drawop = u8();
   s->reverse = u8();
   s->linewidth = i32();
   s->linestyle = u8();
   s->fillstyle = u8();
   s->antialias = u8();
   s->clipx = i32();
   s->clipy = i32();
   s->clipw = i32();
   s->cliph = i32();
   s->patw = i32();
   s->path = i32();
   free(g->pat);
   g->pat = NULL;
   if (s->patw > 0 && s->path > 0) {
      size_t n = (size_t)s->patw * s->path;
      g->pat = malloc(n);
      if (!g->pat)
         fatal("out of memory");
      memcpy(g->pat, take(n), n);
   } else
      s->patw = s->path = 0;
   s->pat = g->pat;
}

/* draw handles the requests that are a canvas, a gc and n groups of
 * coordinates */
static void draw(int op)
{
   Canvas *c = canvas(u32());
   Gc *g = gc(u32());
   uint32_t n = u32();
   int k = (op == SEGMENTS || op == RECTS || op == FILLRECTS) ? 4 : 2;
   int *xy = ints((size_t)n * k);
   switch (op) {
   case POINTS: cv_points(c->cv, &g->g, xy, n); break;
   case LINES: cv_lines(c->cv, &g->g, xy, n); break;
   case FILLPOLY: cv_fillpoly(c->cv, &g->g, xy, n); break;
   case SEGMENTS: cv_segments(c->cv, &g->g, xy, n); break;
   case RECTS: cv_rects(c->cv, &g->g, xy, n); break;
   case FILLRECTS: cv_fillrects(c->cv, &g->g, xy, n); break;
   }
}

static void do_arcs(void)
{
   Canvas *c = canvas(u32());
   Gc *g = gc(u32());
   int fill = u8();
   uint32_t n = u32();
   if (n > (msglen - msgpos) / 32)
      fatal("message too short");
   int *xywh = malloc((size_t)n * 4 * sizeof *xywh + 1);
   double *ang = malloc((size_t)n * 2 * sizeof *ang + 1);
   if (!xywh || !ang)
      fatal("out of memory");
   for (uint32_t i = 0; i < n; i++) {
      for (int j = 0; j < 4; j++)
         xywh[4 * i + j] = i32();
      ang[2 * i] = f64();
      ang[2 * i + 1] = f64();
   }
   cv_arcs(c->cv, &g->g, xywh, ang, n, fill);
   free(xywh);
   free(ang);
}

static void do_erase(void)
{
   Canvas *c = canvas(u32());
   Gc *g = gc(u32());
   int x = i32(), y = i32(), w = i32(), h = i32();
   cv_erase(c->cv, &g->g, x, y, w, h);
}

static void do_copy(void)
{
   Canvas *s = canvas(u32()), *d = canvas(u32());
   Gc *g = gc(u32());
   int *a = ints(6);
   cv_copy(s->cv, d->cv, &g->g, a[0], a[1], a[2], a[3], a[4], a[5]);
}

/*
 * SCALE: a region of one canvas drawn into a region of another of a
 * different size (ScaleArea). Done here, once for every server, by
 * reading the source's pixels and writing the destination's: each axis
 * area-averaged where it shrinks and bilinear where it grows, which
 * leaves an unscaled axis exact. Only the destination's pixels on its
 * canvas are computed, and only the source pixels they need are read.
 */

/* taps finds, for each destination index i of [lo, hi), the source
 * indices first[i-lo] .. first[i-lo]+n[i-lo]-1 of n source pixels
 * that make it, and their weights, k to an index. */
static void taps(int src, int dst, int lo, int hi, int k, int *first, int *n, float *wt)
{
   double s = (double)src / dst;
   for (int i = lo; i < hi; i++) {
      int t = i - lo, m = 0;
      float *w = wt + (size_t)t * k;
      if (src > dst) {			/* shrinking: the area covered */
         double a = i * s, b = (i + 1) * s;
         int j0 = (int)a, j1 = (int)ceil(b);
         if (j1 > src)
            j1 = src;
         first[t] = j0;
         for (int j = j0; j < j1 && m < k; j++) {
            double lo2 = a > j ? a : j, hi2 = b < j + 1 ? b : j + 1;
            w[m++] = (float)((hi2 - lo2) / s);
         }
      } else {				/* growing: between two centres */
         double c = (i + 0.5) * s - 0.5;
         int j0 = (int)floor(c);
         double f = c - j0;
         if (j0 < 0)
            j0 = 0, f = 0;
         if (j0 >= src - 1)
            j0 = src - 1, f = 0;
         first[t] = j0;
         w[m++] = (float)(1 - f);
         if (f > 0)
            w[m++] = (float)f;
      }
      n[t] = m;
   }
}

static void do_scale(void)
{
   Canvas *s = canvas(u32()), *d = canvas(u32());
   Gc *g = gc(u32());
   int *a = ints(8);
   int x = a[0], y = a[1], w = a[2], h = a[3];
   int x2 = a[4], y2 = a[5], w2 = a[6], h2 = a[7];
   if (w <= 0 || h <= 0 || w2 <= 0 || h2 <= 0)
      return;
   /* the destination's part on its canvas */
   int dx0 = x2 < 0 ? -x2 : 0, dy0 = y2 < 0 ? -y2 : 0;
   int dx1 = d->w - x2 < w2 ? d->w - x2 : w2;
   int dy1 = d->h - y2 < h2 ? d->h - y2 : h2;
   if (dx0 >= dx1 || dy0 >= dy1)
      return;
   int dw = dx1 - dx0, dh = dy1 - dy0;
   int kx = w > w2 ? (int)ceil((double)w / w2) + 1 : 2;
   int ky = h > h2 ? (int)ceil((double)h / h2) + 1 : 2;
   int *fx = malloc((size_t)dw * sizeof *fx), *nx = malloc((size_t)dw * sizeof *nx);
   int *fy = malloc((size_t)dh * sizeof *fy), *ny = malloc((size_t)dh * sizeof *ny);
   float *wx = malloc((size_t)dw * kx * sizeof *wx);
   float *wy = malloc((size_t)dh * ky * sizeof *wy);
   if (!fx || !nx || !fy || !ny || !wx || !wy)
      fatal("out of memory");
   taps(w, w2, dx0, dx1, kx, fx, nx, wx);
   taps(h, h2, dy0, dy1, ky, fy, ny, wy);
   /* the source pixels they need */
   int sx0 = fx[0], sx1 = fx[dw - 1] + nx[dw - 1];
   int sy0 = fy[0], sy1 = fy[dh - 1] + ny[dh - 1];
   int sw = sx1 - sx0, sh = sy1 - sy0;
   if ((size_t)sw * sh > (1u << 28) || (size_t)dw * dh > (1u << 28))
      fatal("scaled area too large");
   unsigned *src = malloc((size_t)sw * sh * sizeof *src + 1);
   float *row = malloc((size_t)sh * dw * 3 * sizeof *row + 1);
   unsigned *out = malloc((size_t)dw * dh * sizeof *out + 1);
   unsigned char *op = malloc((size_t)dw * dh + 1);
   if (!src || !row || !out || !op)
      fatal("out of memory");
   cv_read(s->cv, x + sx0, y + sy0, sw, sh, g->g.bg, src);
   /* across, each source row */
   for (int r = 0; r < sh; r++)
      for (int i = 0; i < dw; i++) {
         float cr = 0, cg = 0, cb = 0, *wt = wx + (size_t)i * kx;
         const unsigned *p = src + (size_t)r * sw + (fx[i] - sx0);
         for (int t = 0; t < nx[i]; t++) {
            unsigned v = p[t];
            cr += wt[t] * (v >> 16 & 0xFF);
            cg += wt[t] * (v >> 8 & 0xFF);
            cb += wt[t] * (v & 0xFF);
         }
         float *o = row + ((size_t)r * dw + i) * 3;
         o[0] = cr, o[1] = cg, o[2] = cb;
      }
   /* then down */
   for (int j = 0; j < dh; j++)
      for (int i = 0; i < dw; i++) {
         float c[3] = {0, 0, 0}, *wt = wy + (size_t)j * ky;
         for (int t = 0; t < ny[j]; t++) {
            const float *p = row + ((size_t)(fy[j] - sy0 + t) * dw + i) * 3;
            c[0] += wt[t] * p[0], c[1] += wt[t] * p[1], c[2] += wt[t] * p[2];
         }
         unsigned v = 0;
         for (int q = 0; q < 3; q++) {
            int b = (int)(c[q] + 0.5f);
            v = v << 8 | (unsigned)(b < 0 ? 0 : b > 255 ? 255 : b);
         }
         out[(size_t)j * dw + i] = v;
      }
   memset(op, 1, (size_t)dw * dh);
   cv_write(d->cv, &g->g, x2 + dx0, y2 + dy0, dw, dh, out, op);
   free(fx), free(nx), free(fy), free(ny), free(wx), free(wy);
   free(src), free(row), free(out), free(op);
}

static void do_write(void)
{
   Canvas *c = canvas(u32());
   Gc *g = gc(u32());
   int x = i32(), y = i32(), w = i32(), h = i32();
   if (w < 0 || h < 0 || (size_t)w * h > (msglen - msgpos) / 5)
      fatal("message too short");
   size_t n = (size_t)w * h;
   unsigned *px = malloc(n * sizeof *px + 1);
   if (!px)
      fatal("out of memory");
   for (size_t i = 0; i < n; i++)
      px[i] = u32();
   cv_write(c->cv, &g->g, x, y, w, h, px, take(n));
   free(px);
}

static void do_read(void)
{
   Canvas *c = canvas(u32());
   int x = i32(), y = i32(), w = i32(), h = i32();
   unsigned bg = u32();
   if (w < 0 || h < 0 || (size_t)w * h > (1u << 26))
      fatal("bad read size");
   size_t n = (size_t)w * h;
   unsigned *px = malloc(n * sizeof *px + 1);
   if (!px)
      fatal("out of memory");
   cv_read(c->cv, x, y, w, h, bg, px);
   begin(READ);
   for (size_t i = 0; i < n; i++)
      putu32(px[i]);
   end();
   free(px);
}

/* ICON: a canvas's window's icon, from w x h pixels 0xAARRGGBB */
static void do_icon(void)
{
   Canvas *c = canvas(u32());
   int w = i32(), h = i32();
   if (w <= 0 || h <= 0 || (size_t)w * h > (msglen - msgpos) / 4)
      fatal("message too short");
   size_t n = (size_t)w * h;
   unsigned *px = malloc(n * sizeof *px);
   if (!px)
      fatal("out of memory");
   for (size_t i = 0; i < n; i++)
      px[i] = u32();
   if (c->win)
      pl_icon(c->win, px, w, h);
   free(px);
}

static void do_color(void)
{
   char *name = str(NULL);
   int r = 0, g = 0, b = 0;
   int ok = xcolor_lookup(name, &r, &g, &b);
   free(name);
   begin(COLOR);
   putu32(ok);
   putu32(r);
   putu32(g);
   putu32(b);
   end();
}

static void do_font(void)
{
   uint32_t id = u32();
   char *family = str(NULL);
   int bold = u8(), italic = u8(), size = i32();
   void *f = ft_open(family, bold, italic, size);
   int a = 0, d = 0, m = 0;
   const char *name = f ? ft_name(f) : "";
   static int logging = -1;
   if (logging < 0) {
      const char *e = getenv("GCONFONTS");
      logging = e && !strcmp(e, "log");
   }
   if (logging)
      fprintf(stderr, "gcon-graphics: font %s%s%s, %d pixels: %s\n", family, bold ? ", bold" : "",
         italic ? ", italic" : "", size, f ? name : "not found");
   free(family);
   if (f) {
      for (Fnt *o = fonts; o; o = o->next)
         if (o->id == id)
            fatal("font id in use");
      Fnt *n = calloc(1, sizeof *n);
      if (!n)
         fatal("out of memory");
      n->id = id;
      n->f = f;
      n->next = fonts;
      fonts = n;
      ft_metrics(f, &a, &d, &m);
   }
   begin(FONT);
   putu32(f != NULL);
   putu32(a);
   putu32(d);
   putu32(m);
   putu32((uint32_t)strlen(name));
   put(name, strlen(name));
   end();
}

static void do_text(void)
{
   Canvas *c = canvas(u32());
   Gc *g = gc(u32());
   Fnt *f = font(u32());
   int x = i32(), y = i32(), image = u8();
   size_t n;
   char *s = str(&n);	/* UTF-8 */
   cv_text(c->cv, &g->g, f->f, x, y, s, (int)n, image);
   free(s);
}

static void do_width(void)
{
   Fnt *f = font(u32());
   size_t n;
   char *s = str(&n);	/* UTF-8 */
   int w = ft_width(f->f, s, (int)n);
   free(s);
   begin(WIDTH);
   putu32(w);
   end();
}

/* window management: requests on a canvas's window (none for a hidden
 * canvas, so these do nothing there) */
static void do_window(int op)
{
   Canvas *c = canvas(u32());
   switch (op) {
   case TITLE: {
      char *t = str(NULL);
      if (c->win)
         pl_title(c->win, t);
      free(t);
      break;
   }
   case GEOMETRY: {
      int x = i32(), y = i32(), w = i32(), h = i32();
      if (c->win) {
         pl_geometry(c->win, x, y, w, h);
         pl_present(c->win, c->cv, c->w, c->h, 1);
      }
      break;
   }
   case STATE: {
      int s = i32();
      if (c->win)
         pl_state(c->win, s);
      break;
   }
   case RESIZABLE: {
      int on = u8();
      if (c->win)
         pl_resizable(c->win, on);
      break;
   }
   case KEYREPEAT: {
      int on = u8();
      if (c->win)
         pl_keyrepeat(c->win, on);
      break;
   }
   case SCROLL: {
      int step = i32();
      c->step = step > 0 && step <= 10000 ? step : 0;
      c->rx = c->ry = 0;
      break;
   }
   case SETCLIP: {
      size_t n;
      char *s = str(&n);
      int ok = c->win && pl_setclip(c->win, s, n);
      free(s);
      begin(SETCLIP);
      putu32(ok);
      end();
      break;
   }
   case GETCLIP: {
      size_t n = 0;
      char *s = c->win ? pl_getclip(c->win, &n) : NULL;
      begin(GETCLIP);
      putu32(s != NULL);
      putu32((uint32_t)n);
      if (s)
         put(s, n);
      end();
      free(s);
      break;
   }
   case POSITION: {
      int x = 0, y = 0, ok = c->win && pl_position(c->win, &x, &y);
      begin(POSITION);
      putu32(ok);
      putu32(x);
      putu32(y);
      end();
      break;
   }
   case RAISE: if (c->win) pl_raise(c->win); break;
   case LOWER: if (c->win) pl_lower(c->win); break;
   case CURSOR: {
      int k = i32();
      if (c->win)
         pl_cursor(c->win, k);
      break;
   }
   case WARP: {
      int x = i32(), y = i32();
      if (c->win)
         pl_warp(c->win, x, y);
      break;
   }
   case DISPLAYSIZE: {
      int w = 0, h = 0;
      pl_display_size(c->win, &w, &h);
      begin(DISPLAYSIZE);
      putu32(w);
      putu32(h);
      end();
      break;
   }
   case OVERLAY: {
      int x = i32(), y = i32(), w = i32(), h = i32();
      unsigned rgb = u32();
      if (c->win)
         pl_overlay(c->win, x, y, w, h, rgb, cv_scale(c->cv));
      break;
   }
   }
}

/* rescale: canvas c remade at a window's scale, its pixels kept. A
 * hidden canvas is made at scale 1, having no display; shown on one at
 * 2 its pixels would fill a quarter of the window. */
static void rescale(Canvas *c, int scale)
{
   size_t n = (size_t)c->w * c->h;
   unsigned *px = malloc(n * sizeof *px);
   void *cv = cv_new(c->w, c->h, scale, 0xffffff);
   sdlgc g = {0};
   if (!px || !cv)
      fatal("out of memory");
   g.drawop = 3;
   g.linewidth = 1;
   g.clipw = -1;
   cv_read(c->cv, 0, 0, c->w, c->h, 0xffffff, px);
   cv_write(cv, &g, 0, 0, c->w, c->h, px, NULL);
   cv_free(c->cv);
   c->cv = cv;
   free(px);
}

/* MAP gives a hidden canvas its window (canvas=normal) */
static void do_map(void)
{
   Canvas *c = canvas(u32());
   int x = i32(), y = i32(), state = i32(), resizable = u8();
   char *title = str(NULL);
   int scale = 1, ok = 1;
   if (!c->win) {
      c->win = pl_open(title, x, y, c->w, c->h, state, resizable, &scale);
      ok = c->win != NULL;
      if (ok && scale != cv_scale(c->cv))
         rescale(c, scale);
      if (ok) {
         pl_present(c->win, c->cv, c->w, c->h, 1);
         pl_state(c->win, state);
      }
   }
   free(title);
   begin(MAP);
   putu32(ok);
   end();
}

static Canvas *wincanvas(void *win)
{
   for (Canvas *c = canvases; c; c = c->next)
      if (c->win && c->win == win)
         return c;
   return NULL;
}

static void putevent(uint32_t id, const pl_event *e, int64_t code)
{
   putu32(id);
   putu32(e->kind);
   puti64(code);
   putu32(e->x);
   putu32(e->y);
   puti64(e->mods);
   puti64((int64_t)e->ms);
}

/* travelled sends an event for each whole step of d, and of what was left
 * over (*rest) if the direction is the same; returns how many */
static uint32_t travelled(Canvas *c, const pl_event *e, int d, int *rest, int back, int on)
{
   int64_t t = e->steps ? (int64_t)d * c->step : d, unit = (int64_t)c->step * PL_UNIT;
   uint32_t n;
   if (d == 0)
      return 0;
   if ((*rest < 0) == (d < 0))
      t += *rest;
   *rest = (int)(t % unit);
   t /= unit;
   n = (uint32_t)(t < 0 ? -t : t);
   for (uint32_t i = 0; i < n; i++)
      putevent(c->id, e, t < 0 ? back : on);
   return n;
}

/* client_gone: the client has closed the connection. While the server
 * waits for events in WAIT the client sends nothing (it reads the
 * reply first), so the socket becoming readable means it has gone. */
static int client_gone(void)
{
   struct pollfd p = { fd, POLLIN, 0 };
   char c;
   if (poll(&p, 1, 0) <= 0)
      return 0;
   if (p.revents & (POLLHUP | POLLERR))
      return 1;
   return (p.revents & POLLIN) && recv(fd, &c, 1, MSG_PEEK) == 0;
}

static void do_wait(void)
{
   int timeout = i32();
   pl_event e;
   uint32_t n = 0;
   present(0);
   begin(WAIT);
   putu32(0);				/* the count, set below */
   for (int waited = 0;; waited = 1) {
      while (pl_poll(&e)) {
         Canvas *c = wincanvas(e.win);
         if (!c)
            continue;			/* its window is gone */
         if (e.kind == PL_SCROLL) {
            if (c->step)
               n += travelled(c, &e, e.dy, &c->ry, 1, 2) + travelled(c, &e, e.dx, &c->rx, 3, 4);
            continue;
         }
         putevent(c->id, &e, e.code);
         n++;
      }
      if (n > 0 || waited || timeout == 0)
         break;
      /* wait in slices, so that a client gone while it waited (killed,
       * say, while waiting for an event) ends the server: else it
       * would wait for ever */
      for (int left = timeout;;) {
         int slice = left < 0 || left > 100 ? 100 : left;
         int due = pl_due();
         if (due == 0) {
            present(0);
            continue;
         }
         if (due > 0 && due < slice)
            slice = due;
         if (pl_wait(slice))
            break;
         if (client_gone())
            exit(0);
         if (left >= 0 && (left -= slice) <= 0)
            break;
      }
   }
   setu32(5, n);
   end();
}

static int serve(int argc, char **argv)
{
   (void)argc;
   (void)argv;
   int op;
   while (pace(), next(&op)) {
      switch (op) {
      case HELLO: {
         uint32_t v = u32();
         begin(HELLO);
         putu32(VERSION);
         putu32(v == VERSION);
         putu32(pl_display() != 0);
         end();
         break;
      }
      case CANVAS: do_canvas(); break;
      case FREE: do_free(); break;
      case RESIZE: do_resize(); break;
      case GC: do_gc(); break;
      case POINTS: case LINES: case FILLPOLY: case SEGMENTS:
      case RECTS: case FILLRECTS:
         draw(op);
         break;
      case ARCS: do_arcs(); break;
      case ERASE: do_erase(); break;
      case COPY: do_copy(); break;
      case WRITE: do_write(); break;
      case READ: do_read(); break;
      case COLOR: do_color(); break;
      case WAIT: do_wait(); break;
      case SHOW: present(u8()); break;
      case FONT: do_font(); break;
      case TEXT: do_text(); break;
      case WIDTH: do_width(); break;
      case TITLE: case GEOMETRY: case STATE: case RESIZABLE: case POSITION:
      case RAISE: case LOWER: case CURSOR: case WARP: case DISPLAYSIZE:
      case OVERLAY: case KEYREPEAT: case SCROLL:
      case SETCLIP: case GETCLIP:
         do_window(op);
         break;
      case MAP: do_map(); break;
      case ICON: do_icon(); break;
      case FREEGC: do_freegc(); break;
      case SCALE: do_scale(); break;
      case BEEP: pl_beep(i32()); break;
      case GLOBALMOUSE: {
         int x = 0, y = 0, ok = pl_global_mouse(&x, &y);
         begin(GLOBALMOUSE);
         putu32(ok);
         putu32(x);
         putu32(y);
         end();
         break;
      }
      default:
         fatal("unknown request");
      }
      switch (op) {
      case CANVAS: case RESIZE: case POINTS: case LINES: case FILLPOLY:
      case SEGMENTS: case RECTS: case FILLRECTS: case ARCS: case ERASE:
      case COPY: case WRITE: case TEXT: case OVERLAY: case MAP: case SCALE:
         unshown = 1;
      }
      if (msgpos != msglen)
         fatal("message too long");
   }
   while (canvases) {			/* the client has gone */
      Canvas *c = canvases;
      canvases = c->next;
      if (c->win)
         pl_close(c->win);
      cv_free(c->cv);
      free(c);
   }
   pl_shutdown();
   exit(0);
}

int main(int argc, char **argv)
{
   if (argc == 2 && strcmp(argv[1], "-version") == 0) {
      const char *d = gfx_describe();
      if (d == NULL) {
         fprintf(stderr, "gcon-graphics: the display system is not working\n");
         return 1;
      }
      printf("gcon-graphics protocol %d; %s\n", VERSION, d);
      return 0;
   }
   if (argc == 3 && strcmp(argv[1], "-fd") == 0) {
      fd = atoi(argv[2]);
      return pl_main(serve, argc, argv);
   }
   fprintf(stderr, "usage: gcon-graphics -fd n | -version\n");
   return 2;
}
