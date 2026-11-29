/*
 * webplat.c -- the web display server's platform layer: its windows are
 * in a web browser (graphics/design/design.md, "The web server"). The
 * drawing is gcon's own rasterizer's (../raster), as the headless
 * server's; this layer keeps a shadow of each window's pixels and serves
 * them, on its own thread, to a page (page.html) on the loopback
 * address, which sends back the events. MIT licence, see ../LICENSE.md.
 */
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE
#define _DARWIN_C_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "sdlgfx.h"

extern char **environ;

#include "page.inc"			/* static const char page_html[] */

/* ---------- windows ---------- */

typedef struct Win {
   uint32_t id;
   int w, h;				/* logical size: the shadow's */
   uint32_t *shadow;			/* w * h, 0xRRGGBB */
   void *cv;				/* the canvas last presented */
   char *title;
   int cursor, visible;
   int announce;			/* the page must be told its size, title ... */
   int closed, gone;			/* closed; and the page told */
   int dirty, d[4];			/* the changed area: x0 y0 x1 y1 */
   int ov, o[4];			/* the overlay's rectangle, if shown */
   int px, py;				/* the pointer, as the page last said */
} Win;

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t evcond = PTHREAD_COND_INITIALIZER;
static Win **wins;
static int nwins, capwins;
static uint32_t nextid = 1;
static int exiting, everything;	/* the program has ended; send all */
static int paged, exitsent;		/* a page has asked for frames; told of the end */
static int wake[2] = { -1, -1 };	/* wakes the HTTP thread: something changed */

static void changed(void)
{
   char c = 1;
   if (wake[1] >= 0 && write(wake[1], &c, 1) < 0) {
      /* the pipe is full: the thread will look anyway */
   }
}

static void spread(Win *w, int x0, int y0, int x1, int y1)
{
   if (x0 < 0) x0 = 0;
   if (y0 < 0) y0 = 0;
   if (x1 > w->w) x1 = w->w;
   if (y1 > w->h) y1 = w->h;
   if (x0 >= x1 || y0 >= y1)
      return;
   if (!w->dirty) {
      w->d[0] = x0; w->d[1] = y0; w->d[2] = x1; w->d[3] = y1;
      w->dirty = 1;
      return;
   }
   if (x0 < w->d[0]) w->d[0] = x0;
   if (y0 < w->d[1]) w->d[1] = y0;
   if (x1 > w->d[2]) w->d[2] = x1;
   if (y1 > w->d[3]) w->d[3] = y1;
}

/* copy the canvas's area into the shadow (under mu) */
static void refresh(Win *w, int x0, int y0, int x1, int y1)
{
   unsigned char *p;
   long stride;
   int pw, ph;
   if (!w->cv || !w->shadow)
      return;
   cv_pixels(w->cv, &p, &stride, &pw, &ph);
   if (x1 > pw) x1 = pw;
   if (y1 > ph) y1 = ph;
   if (x1 > w->w) x1 = w->w;
   if (y1 > w->h) y1 = w->h;
   for (int y = y0 < 0 ? 0 : y0; y < y1; y++) {
      const uint32_t *s = (const uint32_t *)(p + (size_t)y * stride);
      for (int x = x0 < 0 ? 0 : x0; x < x1; x++)
         w->shadow[(size_t)y * w->w + x] = s[x] & 0xFFFFFF;
   }
   spread(w, x0, y0, x1, y1);
}

/* ---------- events ---------- */

enum { QMAX = 4096 };
static pl_event q[QMAX];
static int qhead, qtail;		/* under mu */

static unsigned long now_ms(void)
{
   struct timespec t;
   clock_gettime(CLOCK_MONOTONIC, &t);
   return (unsigned long)t.tv_sec * 1000 + (unsigned long)t.tv_nsec / 1000000;
}

/* enqueue (under mu) */
static void enqueue(const pl_event *e)
{
   int next = (qtail + 1) % QMAX;
   if (next == qhead)
      return;				/* full: dropped */
   q[qtail] = *e;
   if (!q[qtail].ms)
      q[qtail].ms = now_ms();
   qtail = next;
   pthread_cond_broadcast(&evcond);
}

int pl_poll(pl_event *e)
{
   int r = 0;
   pthread_mutex_lock(&mu);
   if (qhead != qtail) {
      *e = q[qhead];
      qhead = (qhead + 1) % QMAX;
      r = 1;
   }
   pthread_mutex_unlock(&mu);
   return r;
}

int pl_wait(int timeout_ms)
{
   int r;
   pthread_mutex_lock(&mu);
   if (qhead == qtail && timeout_ms != 0) {
      if (timeout_ms < 0)
         pthread_cond_wait(&evcond, &mu);
      else {
         struct timespec t;
         clock_gettime(CLOCK_REALTIME, &t);
         t.tv_sec += timeout_ms / 1000;
         t.tv_nsec += (long)(timeout_ms % 1000) * 1000000;
         if (t.tv_nsec >= 1000000000) {
            t.tv_sec++;
            t.tv_nsec -= 1000000000;
         }
         pthread_cond_timedwait(&evcond, &mu, &t);
      }
   }
   r = qhead != qtail;
   pthread_mutex_unlock(&mu);
   return r;
}

/* ---------- scripted input, for tests ---------- */

/*
 * ICONSDL_TEST_EVENTS, as the other servers read it (../src/plat.c):
 * when the first window opens, its items are queued as if typed or
 * clicked in that window, translated as the page translates a key
 * (page.html): on a US keyboard.
 *
 *   key:NAME          NAME a key ("a", "1", "Return", "Left", "F1"),
 *                     optionally after shift+, ctrl+, alt+ or cmd+
 *   down:B:X:Y        mouse button B pressed at X, Y
 *   up:B:X:Y          and released
 *   move:B:X:Y        pointer moved with button B held (0: none)
 *   close             the window's close box
 */
static const struct { const char *name; long ch, sym; } named[] = {
   { "Return", 13, 0 }, { "Enter", 13, 0 }, { "Tab", 9, 0 }, { "Escape", 27, 0 },
   { "BackSpace", 8, 0 }, { "Backspace", 8, 0 }, { "Delete", 127, 0 },
   { "space", ' ', 0 }, { "Space", ' ', 0 },
   { "Home", 0, 0xff50 }, { "Left", 0, 0xff51 }, { "Up", 0, 0xff52 },
   { "Right", 0, 0xff53 }, { "Down", 0, 0xff54 }, { "Prior", 0, 0xff55 },
   { "PageUp", 0, 0xff55 }, { "Next", 0, 0xff56 }, { "PageDown", 0, 0xff56 },
   { "End", 0, 0xff57 }, { "Insert", 0, 0xff63 },
};

static void inject_key(Win *w, const char *name)
{
   static const char unshifted[] = "1234567890-=[]\\;',./`", shifted[] = "!@#$%^&*()_+{}|:\"<>?~";
   long mods = 0, ch = 0, sym = 0;
   pl_event e;
   for (;;) {
      if (!strncmp(name, "shift+", 6)) { mods |= 1; name += 6; }
      else if (!strncmp(name, "ctrl+", 5)) { mods |= 4; name += 5; }
      else if (!strncmp(name, "alt+", 4) || !strncmp(name, "cmd+", 4)) { mods |= 8; name += 4; }
      else break;
   }
   if (strlen(name) == 1) {
      ch = (unsigned char)name[0];
      if (mods & 1) {
         const char *k = strchr(unshifted, (int)ch);
         if (ch >= 'a' && ch <= 'z')
            ch -= 'a' - 'A';
         else if (k)
            ch = (unsigned char)shifted[k - unshifted];
      }
      if ((mods & 4) && ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')))
         ch &= 0x1f;
   }
   else if (name[0] == 'F' && atoi(name + 1) >= 1 && atoi(name + 1) <= 35)
      sym = 0xffbe + atoi(name + 1) - 1;
   else {
      size_t i;
      for (i = 0; i < sizeof named / sizeof named[0]; i++)
         if (!strcmp(name, named[i].name)) {
            ch = named[i].ch;
            sym = named[i].sym;
            break;
         }
      if (i == sizeof named / sizeof named[0])
         return;
   }
   memset(&e, 0, sizeof e);
   e.win = w;
   e.kind = ch ? PL_KEYCHAR : PL_KEYSYM;
   e.code = ch ? ch : sym;
   e.x = w->px;
   e.y = w->py;
   e.mods = mods;
   enqueue(&e);
}

/* inject (under mu) */
static void inject(Win *w, const char *script)
{
   char *s = strdup(script), *save = NULL;
   if (!s)
      return;
   for (char *t = strtok_r(s, " ", &save); t; t = strtok_r(NULL, " ", &save)) {
      pl_event e;
      int b = 0, x = 0, y = 0;
      memset(&e, 0, sizeof e);
      e.win = w;
      if (!strncmp(t, "key:", 4)) {
         inject_key(w, t + 4);
         continue;
      }
      else if (sscanf(t, "down:%d:%d:%d", &b, &x, &y) == 3 || sscanf(t, "up:%d:%d:%d", &b, &x, &y) == 3) {
         e.kind = t[0] == 'd' ? PL_PRESS : PL_RELEASE;
         e.code = b == 1 ? 1 : b == 2 ? 2 : 3;
      }
      else if (sscanf(t, "move:%d:%d:%d", &b, &x, &y) == 3) {
         e.kind = PL_MOTION;
         e.code = b == 0 ? 0 : b == 1 ? 1 : b == 2 ? 2 : 4;
      }
      else if (!strcmp(t, "close"))
         e.kind = PL_CLOSE;
      else
         continue;
      e.x = w->px = x;
      e.y = w->py = y;
      enqueue(&e);
   }
   free(s);
}

/* ---------- the page's address ---------- */

static int lsock = -1;
static char secret[33];
static char url[128];
static int opened;			/* the page has been offered */

/* offer the page (under mu): open it in the browser, print its address
 * or write it to a file, as GCONWEB says */
static void offer(void)
{
   const char *how = getenv("GCONWEB");
   if (opened)
      return;
   opened = 1;
   if (how && !strcmp(how, "off"))
      return;
   if (how && !strcmp(how, "print")) {
      fprintf(stderr, "gcon-graphics-web: %s\n", url);
      return;
   }
   if (how && !strncmp(how, "file:", 5)) {
      FILE *f = fopen(how + 5, "w");
      if (f) {
         fprintf(f, "%s\n", url);
         fclose(f);
      }
      return;
   }
#ifdef __APPLE__
   char *argv[] = { "open", url, NULL };
#else
   char *argv[] = { "xdg-open", url, NULL };
#endif
   posix_spawn_file_actions_t fa;
   pid_t pid;
   posix_spawn_file_actions_init(&fa);
   posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
   posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
   if (posix_spawnp(&pid, argv[0], &fa, NULL, argv, environ) != 0)
      fprintf(stderr, "gcon-graphics-web: open %s in a browser\n", url);
   posix_spawn_file_actions_destroy(&fa);
}

/* ---------- windows: the platform layer ---------- */

void *pl_open(const char *title, int x, int y, int w, int h, int state,
   int resizable, int *scale)
{
   Win *win;
   const char *script;
   (void)x; (void)y; (void)resizable;
   *scale = 1;
   if (!(win = calloc(1, sizeof *win)))
      return NULL;
   pthread_mutex_lock(&mu);
   win->id = nextid++;
   win->w = w > 0 ? w : 1;
   win->h = h > 0 ? h : 1;
   win->shadow = calloc((size_t)win->w * win->h, sizeof *win->shadow);
   win->title = strdup(title ? title : "");
   win->visible = state != PL_HIDDEN;
   win->announce = 1;
   if (nwins == capwins) {
      Win **n = realloc(wins, (size_t)(capwins = capwins ? 2 * capwins : 8) * sizeof *wins);
      if (!n) {
         pthread_mutex_unlock(&mu);
         free(win);
         return NULL;
      }
      wins = n;
   }
   wins[nwins++] = win;
   if (nwins == 1 && (script = getenv("ICONSDL_TEST_EVENTS")) && *script)
      inject(win, script);
   offer();
   pthread_mutex_unlock(&mu);
   changed();
   return win;
}

void pl_close(void *win)
{
   Win *w = win;
   if (!w)
      return;
   pthread_mutex_lock(&mu);
   w->closed = 1;
   pthread_mutex_unlock(&mu);
   changed();
}

void pl_show(void *win)
{
   Win *w = win;
   if (!w)
      return;
   pthread_mutex_lock(&mu);
   if (!w->visible) {
      w->visible = 1;
      w->announce = 1;
   }
   pthread_mutex_unlock(&mu);
   changed();
}

void pl_present(void *win, void *canvas, int lw, int lh, int full)
{
   Win *w = win;
   int r[4], pw, ph;
   unsigned char *p;
   long stride;
   (void)lw; (void)lh;
   if (!w || !canvas)
      return;
   pthread_mutex_lock(&mu);
   cv_pixels(canvas, &p, &stride, &pw, &ph);
   if (w->cv != canvas || pw != w->w || ph != w->h) {
      uint32_t *s = calloc((size_t)pw * ph, sizeof *s);
      if (s) {
         free(w->shadow);
         w->shadow = s;
         w->w = pw;
         w->h = ph;
         w->announce = 1;
      }
      full = 1;
   }
   w->cv = canvas;
   if (cv_take_dirty(canvas, r))
      refresh(w, r[0], r[1], r[2], r[3]);
   if (full)
      refresh(w, 0, 0, w->w, w->h);
   if (w->ov) {				/* the overlay goes */
      w->ov = 0;
      refresh(w, w->o[0], w->o[1], w->o[2], w->o[3]);
   }
   pthread_mutex_unlock(&mu);
   changed();
}

void pl_overlay(void *win, int x, int y, int w_, int h, unsigned int rgb, int scale)
{
   Win *w = win;
   (void)scale;
   if (!w)
      return;
   pthread_mutex_lock(&mu);
   if (w->ov)
      refresh(w, w->o[0], w->o[1], w->o[2], w->o[3]);
   w->o[0] = x < 0 ? 0 : x;
   w->o[1] = y < 0 ? 0 : y;
   w->o[2] = x + w_ > w->w ? w->w : x + w_;
   w->o[3] = y + h > w->h ? w->h : y + h;
   if (w->o[0] < w->o[2] && w->o[1] < w->o[3] && w->shadow) {
      for (int j = w->o[1]; j < w->o[3]; j++)
         for (int i = w->o[0]; i < w->o[2]; i++)
            w->shadow[(size_t)j * w->w + i] = rgb & 0xFFFFFF;
      w->ov = 1;
      spread(w, w->o[0], w->o[1], w->o[2], w->o[3]);
   }
   pthread_mutex_unlock(&mu);
   changed();
}

void pl_title(void *win, const char *s)
{
   Win *w = win;
   if (!w)
      return;
   pthread_mutex_lock(&mu);
   free(w->title);
   w->title = strdup(s ? s : "");
   w->announce = 1;
   pthread_mutex_unlock(&mu);
   changed();
}

void pl_cursor(void *win, int cursor)
{
   Win *w = win;
   if (!w)
      return;
   pthread_mutex_lock(&mu);
   w->cursor = cursor;
   w->announce = 1;
   pthread_mutex_unlock(&mu);
   changed();
}

void pl_state(void *win, int state)
{
   Win *w = win;
   if (!w)
      return;
   pthread_mutex_lock(&mu);
   w->visible = state != PL_HIDDEN && state != PL_ICONIC;
   w->announce = 1;
   pthread_mutex_unlock(&mu);
   changed();
}

/* The page places the windows: it has no screen to put them on. The
 * size changes through the canvas (pl_present). */
void pl_geometry(void *win, int x, int y, int w, int h) { (void)win; (void)x; (void)y; (void)w; (void)h; }
int pl_position(void *win, int *x, int *y) { (void)win; *x = *y = 0; return 0; }
void pl_resizable(void *win, int on) { (void)win; (void)on; }
void pl_raise(void *win) { (void)win; }
void pl_lower(void *win) { (void)win; }
void pl_warp(void *win, int x, int y) { (void)win; (void)x; (void)y; }
void pl_beep(int volume) { (void)volume; }
void pl_icon(void *win, const unsigned int *px, int w, int h) { (void)win; (void)px; (void)w; (void)h; }
void pl_display_size(void *win, int *w, int *h) { (void)win; *w = 1920; *h = 1080; }
int pl_global_mouse(int *x, int *y) { *x = *y = 0; return 0; }
int pl_display(void) { return 1; }
const char *gfx_describe(void) { return "web (gcon's rasterizer, in a browser)"; }

/* ---------- the HTTP server ---------- */

typedef struct {
   char *b;
   size_t n, cap;
} Buf;

static void bput(Buf *b, const void *p, size_t n)
{
   if (b->n + n > b->cap) {
      size_t cap = b->cap ? 2 * b->cap : 4096;
      while (cap < b->n + n)
         cap *= 2;
      char *nb = realloc(b->b, cap);
      if (!nb)
         return;
      b->b = nb;
      b->cap = cap;
   }
   memcpy(b->b + b->n, p, n);
   b->n += n;
}

static void bu32(Buf *b, uint32_t v)
{
   unsigned char c[4] = { v & 0xFF, v >> 8 & 0xFF, v >> 16 & 0xFF, v >> 24 & 0xFF };
   bput(b, c, 4);
}

enum { IWINDOW = 1, IPIXELS = 2, ICLOSE = 3, IEXIT = 4 };

/* pending (under mu): whether there is anything to send */
static int pending(void)
{
   if (exiting || everything)
      return 1;
   for (int i = 0; i < nwins; i++) {
      Win *w = wins[i];
      if (!w->gone && (w->announce || w->dirty || w->closed))
         return 1;
   }
   return 0;
}

/* frames (under mu): what has changed, as the page reads it, and the
 * changes taken */
static void frames(Buf *b)
{
   uint32_t count = 0;
   bu32(b, 0);
   for (int i = 0; i < nwins; i++) {
      Win *w = wins[i];
      if (w->gone)
         continue;
      if (w->closed) {
         bu32(b, ICLOSE);
         bu32(b, w->id);
         w->gone = 1;
         count++;
         continue;
      }
      if (everything) {
         w->announce = 1;
         spread(w, 0, 0, w->w, w->h);
      }
      if (w->announce) {
         size_t tn = strlen(w->title);
         bu32(b, IWINDOW);
         bu32(b, w->id);
         bu32(b, (uint32_t)w->w);
         bu32(b, (uint32_t)w->h);
         bu32(b, (uint32_t)w->visible);
         bu32(b, (uint32_t)w->cursor);
         bu32(b, (uint32_t)tn);
         bput(b, w->title, tn);
         bput(b, "\0\0\0", (4 - tn % 4) % 4);
         w->announce = 0;
         count++;
      }
      if (w->dirty && w->shadow) {
         int x0 = w->d[0], y0 = w->d[1], x1 = w->d[2], y1 = w->d[3];
         bu32(b, IPIXELS);
         bu32(b, w->id);
         bu32(b, (uint32_t)x0);
         bu32(b, (uint32_t)y0);
         bu32(b, (uint32_t)(x1 - x0));
         bu32(b, (uint32_t)(y1 - y0));
         for (int y = y0; y < y1; y++)
            for (int x = x0; x < x1; x++)
               bu32(b, w->shadow[(size_t)y * w->w + x]);
         w->dirty = 0;
         count++;
      }
   }
   everything = 0;
   if (exiting) {
      bu32(b, IEXIT);
      exitsent = 1;
      count++;
   }
   b->b[0] = count & 0xFF;
   b->b[1] = count >> 8 & 0xFF;
   b->b[2] = count >> 16 & 0xFF;
   b->b[3] = count >> 24 & 0xFF;
}

/* events (under mu): the page's lines, "window kind code x y mods" */
static void events(const char *s, size_t n)
{
   char *t = malloc(n + 1), *save = NULL;
   if (!t)
      return;
   memcpy(t, s, n);
   t[n] = 0;
   for (char *line = strtok_r(t, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
      unsigned long id;
      int kind, x, y;
      long code, mods;
      pl_event e;
      if (sscanf(line, "%lu %d %ld %d %d %ld", &id, &kind, &code, &x, &y, &mods) != 6)
         continue;
      if (kind < PL_KEYCHAR || kind > PL_CLOSE)
         continue;
      memset(&e, 0, sizeof e);
      for (int i = 0; i < nwins; i++)
         if (wins[i]->id == id && !wins[i]->closed)
            e.win = wins[i];
      if (!e.win)
         continue;
      e.kind = kind;
      e.code = code;
      e.x = x;
      e.y = y;
      e.mods = mods;
      if (kind != PL_KEYCHAR && kind != PL_KEYSYM) {
         ((Win *)e.win)->px = x;
         ((Win *)e.win)->py = y;
      }
      enqueue(&e);
   }
   free(t);
}

static void writeall(int fd, const void *p, size_t n)
{
   const char *c = p;
   while (n > 0) {
      ssize_t k = write(fd, c, n);
      if (k < 0 && errno == EINTR)
         continue;
      if (k <= 0)
         return;
      c += k;
      n -= (size_t)k;
   }
}

static void reply(int fd, const char *status, const char *type, const void *body, size_t n)
{
   char h[256];
   int k = snprintf(h, sizeof h,
      "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
      "Cache-Control: no-store\r\nConnection: close\r\n\r\n", status, type, n);
   writeall(fd, h, (size_t)k);
   if (n)
      writeall(fd, body, n);
}

static void sendframes(int fd)
{
   Buf b = { 0 };
   pthread_mutex_lock(&mu);
   frames(&b);
   pthread_mutex_unlock(&mu);
   reply(fd, "200 OK", "application/octet-stream", b.b, b.n);
   free(b.b);
}

/* sendpage: the page, with every window as it is now in place of its
 * "<!-- frames -->" (base64, in window.initialFrames), drawn as the
 * page loads; it then asks only for what changes */
static void sendpage(int fd)
{
   static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
   static const char mark[] = "<!-- frames -->";
   const char *at = strstr(page_html, mark);
   Buf f = { 0 }, out = { 0 };
   pthread_mutex_lock(&mu);
   everything = 1;
   paged = 1;
   frames(&f);
   pthread_mutex_unlock(&mu);
   if (!at) {
      reply(fd, "200 OK", "text/html; charset=utf-8", page_html, sizeof page_html - 1);
      free(f.b);
      return;
   }
   bput(&out, page_html, (size_t)(at - page_html));
   bput(&out, "<script>window.initialFrames = \"", 32);
   for (size_t i = 0; i < f.n; i += 3) {
      unsigned v = (unsigned char)f.b[i] << 16;
      char q[4];
      if (i + 1 < f.n) v |= (unsigned char)f.b[i + 1] << 8;
      if (i + 2 < f.n) v |= (unsigned char)f.b[i + 2];
      q[0] = b64[v >> 18 & 63];
      q[1] = b64[v >> 12 & 63];
      q[2] = i + 1 < f.n ? b64[v >> 6 & 63] : '=';
      q[3] = i + 2 < f.n ? b64[v & 63] : '=';
      bput(&out, q, 4);
   }
   bput(&out, "\";</script>", 11);
   at += sizeof mark - 1;
   bput(&out, at, strlen(at));
   reply(fd, "200 OK", "text/html; charset=utf-8", out.b, out.n);
   free(f.b);
   free(out.b);
}

/* a connection being read, or parked: a long poll for frames */
typedef struct {
   int fd;
   char *req;
   size_t n;
   int parked;
   unsigned long deadline;
} Conn;

enum { MAXCONN = 64, REQMAX = 1 << 20 };
static Conn conns[MAXCONN];
static int nconns;
static char hostport[64];		/* host:port, the page's address's */

static void drop(int i)
{
   close(conns[i].fd);
   free(conns[i].req);
   conns[i] = conns[--nconns];
}

/* header: a request header's value, or NULL */
static const char *header(const char *req, const char *name, size_t *len)
{
   size_t n = strlen(name);
   for (const char *p = strstr(req, "\r\n"); p && p[2] != '\r'; p = strstr(p + 2, "\r\n")) {
      if (!strncasecmp(p + 2, name, n) && p[2 + n] == ':') {
         const char *v = p + 3 + n, *e;
         while (*v == ' ')
            v++;
         e = strstr(v, "\r\n");
         *len = e ? (size_t)(e - v) : strlen(v);
         return v;
      }
   }
   return NULL;
}

/* hostok: whether a request's Host names this server: by the host it
 * listens on, or a loopback name, on any port (a port forwarded by ssh
 * -L may be another). Against DNS rebinding, where a page of another
 * site reaches the loopback address under that site's own name. */
static char listenhost[64];
static int hostok(const char *h, size_t n)
{
   const char *colon = NULL;
   size_t hn;
   for (size_t i = 0; i < n; i++)
      if (h[i] == ':')
         colon = h + i;
   if (n > 0 && h[0] == '[') {		/* [::1]:port */
      const char *e = memchr(h, ']', n);
      colon = e && (size_t)(e + 1 - h) < n && e[1] == ':' ? e + 1 : NULL;
   }
   hn = colon ? (size_t)(colon - h) : n;
   static const char *const names[] = { "127.0.0.1", "localhost", "[::1]" };
   for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
      if (hn == strlen(names[i]) && !strncasecmp(h, names[i], hn))
         return 1;
   return hn == strlen(listenhost) && !strncmp(h, listenhost, hn);
}

/* request i is whole: answer it, or park it (a long poll); 1 if it is
 * done with */
static int handle(int i)
{
   Conn *c = &conns[i];
   char method[8], path[256];
   const char *host, *body;
   size_t hlen, blen = 0, slen = strlen(secret);
   if (sscanf(c->req, "%7s %255s", method, path) != 2) {
      reply(c->fd, "400 Bad Request", "text/plain", "", 0);
      return 1;
   }
   host = header(c->req, "Host", &hlen);
   if (!host || !hostok(host, hlen)) {
      reply(c->fd, "403 Forbidden", "text/plain", "", 0);
      return 1;
   }
   if (path[0] != '/' || strncmp(path + 1, secret, slen) || path[1 + slen] != '/') {
      reply(c->fd, "404 Not Found", "text/plain", "", 0);
      return 1;
   }
   const char *rest = path + 2 + slen;
   if (!strcmp(method, "GET") && !strcmp(rest, "")) {
      sendpage(c->fd);
      return 1;
   }
   if (!strcmp(method, "GET") && (!strcmp(rest, "frames") || !strcmp(rest, "frames?all"))) {
      int now;
      pthread_mutex_lock(&mu);
      paged = 1;
      if (!strcmp(rest, "frames?all"))
         everything = 1;
      now = pending();
      pthread_mutex_unlock(&mu);
      if (now) {
         sendframes(c->fd);
         return 1;
      }
      for (int j = 0; j < nconns; j++)	/* one page at a time: the newest */
         if (j != i && conns[j].parked) {
            sendframes(conns[j].fd);
            conns[j].parked = -1;	/* dropped below */
         }
      c->parked = 1;
      c->deadline = now_ms() + 20000;
      return 0;
   }
   if (!strcmp(method, "POST") && !strcmp(rest, "events")) {
      body = strstr(c->req, "\r\n\r\n");
      if (body) {
         body += 4;
         blen = c->n - (size_t)(body - c->req);
         pthread_mutex_lock(&mu);
         events(body, blen);
         pthread_mutex_unlock(&mu);
      }
      reply(c->fd, "204 No Content", "text/plain", "", 0);
      return 1;
   }
   reply(c->fd, "404 Not Found", "text/plain", "", 0);
   return 1;
}

/* whether request i has all arrived: its headers, and the body
 * Content-Length says */
static int whole(int i)
{
   Conn *c = &conns[i];
   const char *e = strstr(c->req, "\r\n\r\n"), *v;
   size_t len, want = 0;
   if (!e)
      return 0;
   if ((v = header(c->req, "Content-Length", &len)))
      want = strtoul(v, NULL, 10);
   return c->n >= (size_t)(e + 4 - c->req) + want;
}

static void *serve_http(void *arg)
{
   (void)arg;
   for (;;) {
      struct pollfd p[MAXCONN + 2];
      int n = 0, timeout = -1;
      unsigned long now = now_ms();
      p[n++] = (struct pollfd){ lsock, POLLIN, 0 };
      p[n++] = (struct pollfd){ wake[0], POLLIN, 0 };
      for (int i = 0; i < nconns; i++) {
         p[n++] = (struct pollfd){ conns[i].fd, POLLIN, 0 };
         if (conns[i].parked) {
            int left = conns[i].deadline > now ? (int)(conns[i].deadline - now) : 0;
            if (timeout < 0 || left < timeout)
               timeout = left;
         }
      }
      if (poll(p, (nfds_t)n, timeout) < 0 && errno != EINTR)
         return NULL;
      if (p[1].revents & POLLIN) {
         char c[64];
         if (read(wake[0], c, sizeof c) < 0) {
            /* nothing */
         }
      }
      /* the connections: a request arriving, or a parked one's answer due */
      int k = nconns;
      for (int i = k - 1; i >= 0; i--) {
         Conn *c = &conns[i];
         if (c->parked == -1) {
            drop(i);
            continue;
         }
         if (c->parked) {
            int due;
            pthread_mutex_lock(&mu);
            due = pending();
            pthread_mutex_unlock(&mu);
            if (due || now_ms() >= c->deadline || (p[2 + i].revents & (POLLIN | POLLHUP | POLLERR))) {
               sendframes(c->fd);
               drop(i);
            }
            continue;
         }
         if (!(p[2 + i].revents & (POLLIN | POLLHUP | POLLERR)))
            continue;
         char buf[8192];
         ssize_t r = read(c->fd, buf, sizeof buf);
         if (r <= 0 || c->n + (size_t)r > REQMAX) {
            drop(i);
            continue;
         }
         char *nr = realloc(c->req, c->n + (size_t)r + 1);
         if (!nr) {
            drop(i);
            continue;
         }
         c->req = nr;
         memcpy(c->req + c->n, buf, (size_t)r);
         c->n += (size_t)r;
         c->req[c->n] = 0;
         if (whole(i) && handle(i))
            drop(i);
      }
      if (p[0].revents & POLLIN) {
         int fd = accept(lsock, NULL, NULL);
         if (fd >= 0) {
            if (nconns == MAXCONN)
               close(fd);
            else
               conns[nconns++] = (Conn){ fd, NULL, 0, 0, 0 };
         }
      }
   }
}

/* listen on GCONWEBADDR (default 127.0.0.1:0, a free port) */
static int listen_on(void)
{
   const char *a = getenv("GCONWEBADDR");
   char host[64] = "127.0.0.1";
   int port = 0;
   struct sockaddr_in sa;
   socklen_t sl = sizeof sa;
   if (a && *a) {
      const char *colon = strrchr(a, ':');
      if (!colon || (size_t)(colon - a) >= sizeof host) {
         fprintf(stderr, "gcon-graphics-web: GCONWEBADDR is host:port, not %s\n", a);
         return -1;
      }
      memcpy(host, a, (size_t)(colon - a));
      host[colon - a] = 0;
      port = atoi(colon + 1);
   }
   memset(&sa, 0, sizeof sa);
   sa.sin_family = AF_INET;
   sa.sin_port = htons((uint16_t)port);
   if (inet_pton(AF_INET, host, &sa.sin_addr) != 1) {
      fprintf(stderr, "gcon-graphics-web: GCONWEBADDR: %s is not an IPv4 address\n", host);
      return -1;
   }
   if ((lsock = socket(AF_INET, SOCK_STREAM, 0)) < 0)
      return -1;
   int one = 1;
   setsockopt(lsock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
   if (bind(lsock, (struct sockaddr *)&sa, sizeof sa) < 0 || listen(lsock, 16) < 0 ||
       getsockname(lsock, (struct sockaddr *)&sa, &sl) < 0) {
      fprintf(stderr, "gcon-graphics-web: cannot listen on %s:%d: %s\n", host, port, strerror(errno));
      return -1;
   }
   snprintf(hostport, sizeof hostport, "%s:%d", host, ntohs(sa.sin_port));
   snprintf(listenhost, sizeof listenhost, "%s", host);
   return 0;
}

static void make_secret(void)
{
   unsigned char r[16];
   int fd = open("/dev/urandom", O_RDONLY);
   if (fd < 0 || read(fd, r, sizeof r) != (ssize_t)sizeof r) {
      fprintf(stderr, "gcon-graphics-web: no /dev/urandom\n");
      exit(1);
   }
   close(fd);
   for (int i = 0; i < 16; i++)
      snprintf(secret + 2 * i, 3, "%02x", r[i]);
}

int pl_main(int (*f)(int, char **), int argc, char **argv)
{
   pthread_t t;
   signal(SIGPIPE, SIG_IGN);
   make_secret();
   if (listen_on() < 0 || pipe(wake) < 0)
      exit(1);
   fcntl(wake[0], F_SETFL, O_NONBLOCK);
   fcntl(wake[1], F_SETFL, O_NONBLOCK);
   snprintf(url, sizeof url, "http://%s/%s/", hostport, secret);
   if (pthread_create(&t, NULL, serve_http, NULL) != 0)
      exit(1);
   return f(argc, argv);
}

/* At the end, tell the page, if one has asked for frames: wait up to a
 * second for it to take the news (frames sends it). */
void pl_shutdown(void)
{
   pthread_mutex_lock(&mu);
   exiting = 1;
   pthread_mutex_unlock(&mu);
   changed();
   for (int i = 0; i < 100; i++) {
      int done;
      pthread_mutex_lock(&mu);
      done = !paged || exitsent;
      pthread_mutex_unlock(&mu);
      if (done)
         break;
      struct timespec ts = { 0, 10 * 1000000 };
      nanosleep(&ts, NULL);
   }
}
