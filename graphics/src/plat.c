/*
 * plat.c -- the platform layer of Icon's SDL graphics backend: SDL3
 * windows and events. (icon-sdl fork; MIT licence, see LICENSE.md.)
 *
 * Threading. macOS requires window and event calls on the process's main
 * thread, but Icon 9.5 runs each co-expression on its own pthread
 * (src/common/rswitch.c), and any of them may open windows or wait for
 * events. So pl_main() runs the interpreter on a new thread and keeps the
 * main thread for SDL:
 *
 *   - until the first window opens, the main thread just waits on a
 *     condition variable for requests: programs that use no graphics
 *     never start SDL;
 *   - the first request initialises SDL; from then on the main thread
 *     waits in SDL_WaitEvent, and requests arrive as SDL user events
 *     (SDL_RunOnMainThread does not wake SDL_WaitEvent on macOS);
 *   - SDL events are translated here (characters, X keysyms, X modifier
 *     masks, millisecond times) and queued; the interpreter drains the
 *     queue into Icon's event lists (rsdlwin.ri), and redraws on expose
 *     happen here without involving it.
 *
 * Icon threads strictly alternate, so at most one request is ever in
 * flight, and a canvas is never touched by two threads at once: while
 * the main thread presents a canvas, the Icon thread waits for it.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <pthread.h>
#include <sys/resource.h>
#include <unistd.h>
#include <SDL3/SDL.h>
#include "sdlgfx.h"

#ifdef __APPLE__
#include <objc/runtime.h>
#include <objc/message.h>
extern void NSBeep(void);		/* AppKit */
#else
#include <dlfcn.h>
#endif

/* X modifier masks, as in sdlwin.h */
#define X_SHIFT   (1L << 0)
#define X_CONTROL (1L << 2)
#define X_MOD1    (1L << 3)

typedef struct Win {
   SDL_Window *sw;
   SDL_Renderer *r;
   SDL_Texture *tex;
   SDL_WindowID id;
   int tw, th;				/* texture size (device pixels) */
   int vw, vh;				/* shown part (device pixels) */
   struct Win *next;

   /*
    * Asynchronous presenting (guarded by pmu): the interpreter copies
    * changed rows of the canvas into the staging buffer and posts one
    * request; the main thread uploads the pending rectangle and renders.
    */
   unsigned char *st;			/* staging copy of the canvas */
   long ststride;
   int sw_, sh_;			/* staging size (device pixels) */
   int pend[4];				/* pending rectangle; pend[0] < 0: none */
   int pvw, pvh;			/* part to show, from the interpreter */
   int posted;				/* a present request is queued */
   int closing;
   } Win;

static pthread_mutex_t pmu = PTHREAD_MUTEX_INITIALIZER;

static Win *wins;			/* main thread only */

/* the mice of a test's scrolling: in pixels, and by clicks */
#define SCRIPTED	0xFFFFFF01u
#define SCRIPTEDWHEEL	0xFFFFFF02u

/* ---------- requests to the main thread ---------- */

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static void (*req_fn)(void *);		/* pending request (before SDL) */
static void *req_arg;
static int req_done;
static int sdl_up;			/* SDL initialised (main thread loop) */
static Uint32 ev_call, ev_async;

/* Post fn(arg) to the main thread without waiting (SDL must be up). */
static void post_main(void (*fn)(void *), void *arg)
{
   SDL_Event e;
   memset(&e, 0, sizeof e);
   e.type = ev_async;
   e.user.data1 = (void *)fn;
   e.user.data2 = arg;
   SDL_PushEvent(&e);
}

static void call_main(void (*fn)(void *), void *arg)
{
   pthread_mutex_lock(&mu);
   req_done = 0;
   if (!sdl_up) {
      req_fn = fn;
      req_arg = arg;
      pthread_cond_broadcast(&cv);
   }
   else {
      SDL_Event e;
      memset(&e, 0, sizeof e);
      e.type = ev_call;
      e.user.data1 = (void *)fn;
      e.user.data2 = arg;
      SDL_PushEvent(&e);
   }
   while (!req_done)
      pthread_cond_wait(&cv, &mu);
   pthread_mutex_unlock(&mu);
}

static void finish_call(void)
{
   pthread_mutex_lock(&mu);
   req_done = 1;
   pthread_cond_broadcast(&cv);
   pthread_mutex_unlock(&mu);
}

/* ---------- the event queue (main thread -> interpreter) ---------- */

#define QSIZE 1024
static pl_event q[QSIZE];
static int qhead, qn;
static pthread_cond_t qcv = PTHREAD_COND_INITIALIZER;

static void enqueue(pl_event *e)
{
   pthread_mutex_lock(&mu);
   if (qn < QSIZE) {
      q[(qhead + qn) % QSIZE] = *e;
      qn++;
   }
   pthread_cond_broadcast(&qcv);
   pthread_mutex_unlock(&mu);
}

int pl_poll(pl_event *e)
{
   int ok = 0;
   pthread_mutex_lock(&mu);
   if (qn > 0) {
      *e = q[qhead];
      qhead = (qhead + 1) % QSIZE;
      qn--;
      ok = 1;
   }
   pthread_mutex_unlock(&mu);
   return ok;
}

int pl_wait(int timeout_ms)
{
   int ok;
   pthread_mutex_lock(&mu);
   if (timeout_ms < 0)
      while (qn == 0)
         pthread_cond_wait(&qcv, &mu);
   else if (qn == 0) {
      struct timespec ts;
      clock_gettime(CLOCK_REALTIME, &ts);
      ts.tv_sec += timeout_ms / 1000;
      ts.tv_nsec += (long)(timeout_ms % 1000) * 1000000;
      if (ts.tv_nsec >= 1000000000) { ts.tv_sec++; ts.tv_nsec -= 1000000000; }
      pthread_cond_timedwait(&qcv, &mu, &ts);
   }
   ok = qn > 0;
   pthread_mutex_unlock(&mu);
   return ok;
}

/* ---------- translating SDL events ---------- */

static Win *find(SDL_WindowID id)
{
   for (Win *w = wins; w; w = w->next)
      if (w->id == id)
         return w;
   return NULL;
}

static int meta_is_command = -1;	/* &meta: Option (default) or Command */

static long xmods(SDL_Keymod m)
{
   long x = 0;
   if (meta_is_command < 0) {
      const char *s = getenv("ICONSDL_META");
      meta_is_command = s && !SDL_strcasecmp(s, "command");
   }
   if (m & SDL_KMOD_SHIFT) x |= X_SHIFT;
   if (m & SDL_KMOD_CTRL) x |= X_CONTROL;
   if (m & (meta_is_command ? SDL_KMOD_GUI : SDL_KMOD_ALT)) x |= X_MOD1;
   return x;
}

/* X keysyms for keys that produce no character (X11/keysymdef.h). */
static long keysym(SDL_Keycode k)
{
   switch (k) {
   case SDLK_LEFT: return 0xFF51;
   case SDLK_UP: return 0xFF52;
   case SDLK_RIGHT: return 0xFF53;
   case SDLK_DOWN: return 0xFF54;
   case SDLK_PAGEUP: return 0xFF55;
   case SDLK_PAGEDOWN: return 0xFF56;
   case SDLK_END: return 0xFF57;
   case SDLK_HOME: return 0xFF50;
   case SDLK_INSERT: return 0xFF63;
   case SDLK_PRINTSCREEN: return 0xFF61;
   case SDLK_PAUSE: return 0xFF13;
   case SDLK_SCROLLLOCK: return 0xFF14;
   case SDLK_HELP: return 0xFF6A;
   case SDLK_MENU: return 0xFF67;
   case SDLK_F1: return 0xFFBE;  case SDLK_F2: return 0xFFBF;
   case SDLK_F3: return 0xFFC0;  case SDLK_F4: return 0xFFC1;
   case SDLK_F5: return 0xFFC2;  case SDLK_F6: return 0xFFC3;
   case SDLK_F7: return 0xFFC4;  case SDLK_F8: return 0xFFC5;
   case SDLK_F9: return 0xFFC6;  case SDLK_F10: return 0xFFC7;
   case SDLK_F11: return 0xFFC8; case SDLK_F12: return 0xFFC9;
   default: return 0;
   }
}

static int composing;		/* an input method has text not yet done: the keys are its */
static int reported;		/* the key down was reported as such: its text, if any, is not */
static SDL_Keymod downmods;	/* the modifiers it was pressed with */

/* the character this layout gives a key with shift (and caps lock), or 0 */
static long plainchar(SDL_Scancode sc, SDL_Keymod m)
{
   SDL_Keycode k = SDL_GetKeyFromScancode(sc, m & (SDL_KMOD_SHIFT | SDL_KMOD_CAPS), false);
   return k >= 32 && k <= 0x10FFFF && k != 127 ? (long)k : 0;
}

/* text typed: a key's character, or what dead keys or an input method
 * composed, each character a key's event */
static void typed(SDL_TextInputEvent *te)
{
   pl_event e;
   float fx, fy;
   const char *s = te->text;
   Win *w = find(te->windowID);
   composing = 0;
   if (!w || !s || reported)
      return;
   memset(&e, 0, sizeof e);
   e.win = w;
   e.kind = PL_KEYCHAR;
   SDL_GetMouseState(&fx, &fy);
   e.x = (int)fx;
   e.y = (int)fy;
   e.mods = xmods(downmods) & X_SHIFT;
   e.ms = (unsigned long)(te->timestamp / 1000000);
   while ((e.code = pl_rune(&s)) != 0)
      if (e.code >= 32 && e.code != 127)
         enqueue(&e);
}

/*
 * A key press as X's XLookupString would report it: a character (with
 * shift and control applied) or, for other keys, a keysym. Modifier keys
 * alone report nothing, nor do keys that give text, which comes by itself
 * (typed), unless Control or &meta is held.
 */
static void key(SDL_KeyboardEvent *ke)
{
   pl_event e;
   SDL_Keymod m = ke->mod;
   float fx, fy;
   Win *w = find(ke->windowID);
   long ch = -1, ks = 0;

   reported = 0;
   downmods = m;
   if (!w || composing)
      return;
   switch (ke->key) {
   case SDLK_RETURN: case SDLK_KP_ENTER: ch = '\r'; break;
   case SDLK_TAB: ch = '\t'; break;
   case SDLK_BACKSPACE: ch = '\b'; break;
   case SDLK_ESCAPE: ch = 033; break;
   case SDLK_DELETE: ch = 0177; break;
   default:
      if ((ks = keysym(ke->key)) != 0)
         break;
      if (SDL_TextInputActive(w->sw) && !(m & SDL_KMOD_CTRL) && !(xmods(m) & X_MOD1))
         return;
      if ((ch = plainchar(ke->scancode, m)) == 0)
         return;				/* modifier or unknown key */
      reported = 1;
      if (m & SDL_KMOD_CTRL) {
         if (ch >= '@' && ch <= '_') ch -= '@';
         else if (ch >= 'a' && ch <= 'z') ch -= 'a' - 1;
         else if (ch == ' ') ch = 0;
      }
   }
   memset(&e, 0, sizeof e);
   e.win = w;
   e.kind = ks ? PL_KEYSYM : PL_KEYCHAR;
   e.code = ks ? ks : ch;
   SDL_GetMouseState(&fx, &fy);
   e.x = (int)fx;
   e.y = (int)fy;
   e.mods = xmods(m);
   e.ms = (unsigned long)(ke->timestamp / 1000000);
   enqueue(&e);
}

static void render(Win *w)
{
   SDL_FRect src;
   if (!w->tex)
      return;
   src.x = 0; src.y = 0; src.w = (float)w->vw; src.h = (float)w->vh;
   SDL_RenderClear(w->r);
   SDL_RenderTexture(w->r, w->tex, &src, NULL);
   SDL_RenderPresent(w->r);
}

static void handle(SDL_Event *se)
{
   pl_event e;
   Win *w;

   if (se->type == ev_call) {
      ((void (*)(void *))se->user.data1)(se->user.data2);
      finish_call();
      return;
   }
   if (se->type == ev_async) {
      ((void (*)(void *))se->user.data1)(se->user.data2);
      return;
   }
   memset(&e, 0, sizeof e);
   switch (se->type) {
   case SDL_EVENT_KEY_DOWN:
      key(&se->key);
      return;
   case SDL_EVENT_KEY_UP:
      reported = 0;
      downmods = 0;
      return;
   case SDL_EVENT_TEXT_INPUT:
      typed(&se->text);
      return;
   case SDL_EVENT_TEXT_EDITING:
      composing = se->edit.text && se->edit.text[0];
      return;
   case SDL_EVENT_WINDOW_FOCUS_LOST:
      composing = 0;
      return;
   case SDL_EVENT_MOUSE_BUTTON_DOWN:
   case SDL_EVENT_MOUSE_BUTTON_UP:
      if (!(w = find(se->button.windowID))) return;
      if (se->button.button > 3) return;
      e.kind = se->type == SDL_EVENT_MOUSE_BUTTON_DOWN ? PL_PRESS : PL_RELEASE;
      e.code = se->button.button == SDL_BUTTON_LEFT ? 1 :
               se->button.button == SDL_BUTTON_MIDDLE ? 2 : 3;
      e.x = (int)se->button.x; e.y = (int)se->button.y;
      e.ms = (unsigned long)(se->button.timestamp / 1000000);
      break;
   case SDL_EVENT_MOUSE_WHEEL: {
      /* in clicks, or parts of one; on macOS a trackpad's are tenths of its points */
      float f = PL_CLICK * PL_UNIT;
      if (!(w = find(se->wheel.windowID))) return;
      e.kind = PL_SCROLL;
      e.steps = 1;
#ifdef __APPLE__
      e.steps = 0;
      f = 10 * PL_UNIT;
#endif
      if (se->wheel.which == SCRIPTED) {
         e.steps = 0;
         f = PL_UNIT;
      }
      else if (se->wheel.which == SCRIPTEDWHEEL) {
         e.steps = 1;
         f = PL_CLICK * PL_UNIT;
      }
      e.dx = (int)(se->wheel.x * f);
      e.dy = (int)(-se->wheel.y * f);
      e.x = (int)se->wheel.mouse_x; e.y = (int)se->wheel.mouse_y;
      e.ms = (unsigned long)(se->wheel.timestamp / 1000000);
      break;
   }
   case SDL_EVENT_MOUSE_MOTION:
      if (!(w = find(se->motion.windowID))) return;
      e.kind = PL_MOTION;
      e.code = (int)se->motion.state;
      e.x = (int)se->motion.x; e.y = (int)se->motion.y;
      e.ms = (unsigned long)(se->motion.timestamp / 1000000);
      break;
   case SDL_EVENT_WINDOW_RESIZED:
      if (!(w = find(se->window.windowID))) return;
      e.kind = PL_RESIZE;
      e.x = se->window.data1; e.y = se->window.data2;
      break;
   case SDL_EVENT_WINDOW_MOVED:
      if (!(w = find(se->window.windowID))) return;
      e.kind = PL_MOVE;
      e.x = se->window.data1; e.y = se->window.data2;
      break;
   case SDL_EVENT_WINDOW_EXPOSED:
      if (!(w = find(se->window.windowID))) return;
      render(w);
      e.kind = PL_EXPOSE;
      break;
   case SDL_EVENT_WINDOW_MINIMIZED:
   case SDL_EVENT_WINDOW_MAXIMIZED:
   case SDL_EVENT_WINDOW_RESTORED:
      if (!(w = find(se->window.windowID))) return;
      e.kind = PL_STATE;
      e.code = se->type == SDL_EVENT_WINDOW_MINIMIZED ? PL_ICONIC :
               se->type == SDL_EVENT_WINDOW_MAXIMIZED ? PL_MAXIMAL : PL_NORMAL;
      break;
   case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
      if (!(w = find(se->window.windowID))) return;
      e.kind = PL_CLOSE;
      break;
   case SDL_EVENT_QUIT:			/* Command-Q: like closing a window */
      if (!(w = wins)) return;
      e.kind = PL_CLOSE;
      break;
   default:
      return;
   }
   e.win = w;
   e.mods = xmods(SDL_GetModState());
   enqueue(&e);
}

/* ---------- the main thread ---------- */

typedef struct { int (*f)(int, char **); int argc; char **argv; } Start;

static void *interp(void *p)
{
   Start *s = p;
   exit(s->f(s->argc, s->argv));		/* Icon exits from here */
   return NULL;
}

static void init_sdl(void *unused)
{
   (void)unused;
   SDL_SetHint(SDL_HINT_MAC_BACKGROUND_APP, "0");
   (void)xmods(0);
   /* Option is &meta, composing nothing, unless Command is */
   SDL_SetHint(SDL_HINT_MAC_OPTION_AS_ALT, meta_is_command ? "none" : "both");
   if (SDL_Init(SDL_INIT_VIDEO)) {
      ev_call = SDL_RegisterEvents(2);
      ev_async = ev_call + 1;
      sdl_up = 1;
   }
}

/*
 * pl_main() - run f(argc, argv) (the interpreter) on a new thread with a
 * stack as large as the main thread's, and serve it from this thread.
 */
/*
 * Shutting down. The interpreter exits by calling exit() on its own
 * thread, which runs the libraries' exit handlers (Mesa's, libdecor's,
 * ...) while the main thread may still be inside SDL: under Wayland that
 * crashed. So before exit(), Icon's c_exit() calls pl_shutdown(), which
 * asks the main thread to close the windows, shut SDL down and stop
 * using it. (The atexit handler covers exits that bypass c_exit; it may
 * run after handlers that libraries registered later.)
 */
static volatile int sdl_down;

static void shutdown_cb(void *unused)
{
   (void)unused;
   while (wins) {
      Win *w = wins;
      wins = w->next;
      if (w->tex) SDL_DestroyTexture(w->tex);
      SDL_DestroyRenderer(w->r);
      SDL_DestroyWindow(w->sw);
   }
   SDL_Quit();
   sdl_down = 1;
}

void pl_shutdown(void)
{
   if (sdl_up && !sdl_down && !SDL_IsMainThread())
      call_main(shutdown_cb, NULL);
}

static void at_exit(void)
{
   pl_shutdown();
}

int pl_main(int (*f)(int, char **), int argc, char **argv)
{
   static Start s;
   pthread_t t;
   pthread_attr_t at;
   struct rlimit rl;
   size_t stack = 8 << 20;

   if (getrlimit(RLIMIT_STACK, &rl) == 0) {
      if (rl.rlim_cur == RLIM_INFINITY) stack = 64 << 20;
      else if ((uintmax_t)rl.rlim_cur > stack)	/* rlim_t: signed on FreeBSD */
         stack = (size_t)rl.rlim_cur;
   }
   s.f = f; s.argc = argc; s.argv = argv;
   atexit(at_exit);			/* runs before the libraries' handlers */
   pthread_attr_init(&at);
   pthread_attr_setstacksize(&at, stack);
   if (pthread_create(&t, &at, interp, &s) != 0)
      return f(argc, argv);			/* no thread: no windows either */

   /* phase 1: no SDL until the first request */
   pthread_mutex_lock(&mu);
   while (!sdl_up) {
      while (!req_fn)
         pthread_cond_wait(&cv, &mu);
      void (*fn)(void *) = req_fn;
      void *arg = req_arg;
      req_fn = NULL;
      pthread_mutex_unlock(&mu);
      if (!sdl_up && fn != init_sdl)
         init_sdl(NULL);
      fn(arg);
      pthread_mutex_lock(&mu);
      req_done = 1;
      pthread_cond_broadcast(&cv);
   }
   pthread_mutex_unlock(&mu);

   /* phase 2: SDL's event loop, until the interpreter exits */
   while (!sdl_down) {
      SDL_Event e;
      if (SDL_WaitEvent(&e))
         handle(&e);
   }
   for (;;)				/* SDL is shut down: wait for exit() */
      pause();
}

/* ---------- scripted input, for tests ---------- */

/*
 * If ICONSDL_TEST_EVENTS is set when the first window opens, its
 * space-separated items are pushed into SDL's event queue as if typed or
 * clicked in that window, and so go through the same translation:
 *
 *   key:NAME          a key press; NAME as SDL_GetKeyFromName knows it
 *                     ("a", "Return", "Left", "F1"), optionally prefixed
 *                     by shift+, ctrl+, alt+ or cmd+
 *   down:B:X:Y        mouse button B (1 left, 2 middle, 3 right) pressed
 *   up:B:X:Y          and released
 *   move:B:X:Y        pointer moved with button B held (0: none)
 *   scroll:DX:DY:X:Y  scrolled right and down by so many pixels, at X, Y
 *   wheel:DX:DY:X:Y   the same by a wheel's clicks
 *   close             the window's close box
 *   text:STRING       text (UTF-8), as an input method gives it
 */
static void pushtext(SDL_WindowID id, const char *s)
{
   SDL_Event e;
   memset(&e, 0, sizeof e);
   e.type = SDL_EVENT_TEXT_INPUT;
   e.text.windowID = id;
   e.text.timestamp = SDL_GetTicksNS();
   e.text.text = SDL_strdup(s);		/* not freed: a test's */
   SDL_PushEvent(&e);
}

static void inject(SDL_WindowID id, const char *script)
{
   char *s = SDL_strdup(script), *save = NULL;
   for (char *t = SDL_strtok_r(s, " ", &save); t; t = SDL_strtok_r(NULL, " ", &save)) {
      SDL_Event e;
      pl_event s;
      int b = 0, x = 0, y = 0;
      memset(&e, 0, sizeof e);
      memset(&s, 0, sizeof s);
      e.common.timestamp = SDL_GetTicksNS();
      if (!strncmp(t, "key:", 4)) {
         char *name = t + 4;
         SDL_Keymod m = 0;
         for (;;) {
            if (!strncmp(name, "shift+", 6)) { m |= SDL_KMOD_LSHIFT; name += 6; }
            else if (!strncmp(name, "ctrl+", 5)) { m |= SDL_KMOD_LCTRL; name += 5; }
            else if (!strncmp(name, "alt+", 4)) { m |= SDL_KMOD_LALT; name += 4; }
            else if (!strncmp(name, "cmd+", 4)) { m |= SDL_KMOD_LGUI; name += 4; }
            else break;
         }
         e.type = SDL_EVENT_KEY_DOWN;
         e.key.windowID = id;
         e.key.key = SDL_GetKeyFromName(name);
         e.key.scancode = SDL_GetScancodeFromKey(e.key.key, NULL);
         e.key.mod = m;
         e.key.down = true;
         /* the text SDL gives after it */
         if (!SDL_strchr(name, ' ') && name[0] && !(m & ~SDL_KMOD_SHIFT)
             && (!name[1] || !SDL_strcasecmp(name, "Space"))) {
            long c = plainchar(e.key.scancode, m);
            if (c) {
               char u[8] = "", *end = SDL_UCS4ToUTF8((Uint32)c, u);
               *end = '\0';
               SDL_PushEvent(&e);
               pushtext(id, u);
               continue;
            }
         }
      }
      else if (!strncmp(t, "text:", 5)) {
         pushtext(id, t + 5);
         continue;
      }
      else if (sscanf(t, "down:%d:%d:%d", &b, &x, &y) == 3 ||
               sscanf(t, "up:%d:%d:%d", &b, &x, &y) == 3) {
         e.type = t[0] == 'd' ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
         e.button.windowID = id;
         e.button.button = b == 1 ? SDL_BUTTON_LEFT : b == 2 ? SDL_BUTTON_MIDDLE : SDL_BUTTON_RIGHT;
         e.button.down = t[0] == 'd';
         e.button.x = (float)x; e.button.y = (float)y;
      }
      else if (sscanf(t, "move:%d:%d:%d", &b, &x, &y) == 3) {
         e.type = SDL_EVENT_MOUSE_MOTION;
         e.motion.windowID = id;
         e.motion.state = b ? SDL_BUTTON_MASK(b == 1 ? SDL_BUTTON_LEFT :
            b == 2 ? SDL_BUTTON_MIDDLE : SDL_BUTTON_RIGHT) : 0;
         e.motion.x = (float)x; e.motion.y = (float)y;
      }
      else if (pl_scripted(t, &s)) {
         float f = s.steps ? PL_CLICK * PL_UNIT : PL_UNIT;
         e.type = SDL_EVENT_MOUSE_WHEEL;
         e.wheel.windowID = id;
         e.wheel.which = s.steps ? SCRIPTEDWHEEL : SCRIPTED;
         e.wheel.x = (float)s.dx / f; e.wheel.y = -(float)s.dy / f;
         e.wheel.mouse_x = (float)s.x; e.wheel.mouse_y = (float)s.y;
      }
      else if (!strcmp(t, "close")) {
         e.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
         e.window.windowID = id;
      }
      else
         continue;
      SDL_PushEvent(&e);
   }
   SDL_free(s);
}

/* ---------- window requests (run on the main thread) ---------- */

typedef struct {
   const char *title;
   int x, y, w, h, state, resizable;
   int scale;
   Win *win;
   } OpenReq;

static void open_cb(void *p)
{
   OpenReq *o = p;
   Win *w;
   SDL_WindowFlags fl = SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN;
   float d;

   if (!sdl_up)
      return;
   if (o->resizable) fl |= SDL_WINDOW_RESIZABLE;
   w = calloc(1, sizeof *w);
   if (!w) return;
   w->sw = SDL_CreateWindow(o->title, o->w, o->h, fl);
   if (!w->sw) { free(w); return; }
   w->r = SDL_CreateRenderer(w->sw, NULL);
   if (!w->r) { SDL_DestroyWindow(w->sw); free(w); return; }
   w->id = SDL_GetWindowID(w->sw);
   w->pend[0] = -1;
   if (o->x != INT_MIN && o->y != INT_MIN)
      SDL_SetWindowPosition(w->sw, o->x, o->y);
   d = SDL_GetWindowPixelDensity(w->sw);
   o->scale = d >= 1.5f ? (int)(d + 0.5f) : 1;
   if (getenv("ICONSDL_SCALE"))
      o->scale = atoi(getenv("ICONSDL_SCALE")) > 0 ? atoi(getenv("ICONSDL_SCALE")) : 1;
   w->next = wins;
   wins = w;
   o->win = w;
   {
      /* where an input method shows what is being composed, and its choices */
      SDL_Rect at = { 4, o->h > 20 ? o->h - 20 : 0, 1, 16 };
      SDL_SetTextInputArea(w->sw, &at, 0);
      SDL_StartTextInput(w->sw);
   }
   {
      static int injected = 0;
      const char *script = getenv("ICONSDL_TEST_EVENTS");
      if (script && !injected) {
         injected = 1;
         inject(w->id, script);
      }
   }
}

void *pl_open(const char *title, int x, int y, int w, int h, int state,
   int resizable, int *scale)
{
   OpenReq o;
   o.title = title; o.x = x; o.y = y; o.w = w; o.h = h;
   o.state = state; o.resizable = resizable; o.scale = 1; o.win = NULL;
   call_main(open_cb, &o);
   *scale = o.scale;
   return o.win;
}

static void free_win(void *p)
{
   Win *w = p;
   free(w->st);
   free(w);
}

static void close_cb(void *p)
{
   Win *w = p, **pp;
   for (pp = &wins; *pp; pp = &(*pp)->next)
      if (*pp == w) { *pp = w->next; break; }
   if (w->tex) SDL_DestroyTexture(w->tex);
   SDL_DestroyRenderer(w->r);
   SDL_DestroyWindow(w->sw);
   pthread_mutex_lock(&pmu);
   w->closing = 1;
   pthread_mutex_unlock(&pmu);
   /* a present request may still be queued behind us: free after it */
   post_main(free_win, w);
}

void pl_close(void *win)
{
   if (win)
      call_main(close_cb, win);
}

/* Main thread: upload what is pending and show it. */
static void present_async(void *p)
{
   Win *w = p;
   SDL_Rect rect;

   pthread_mutex_lock(&pmu);
   w->posted = 0;
   if (w->closing || !w->st) {
      pthread_mutex_unlock(&pmu);
      return;
   }
   if (w->tex && (w->tw != w->sw_ || w->th != w->sh_)) {
      SDL_DestroyTexture(w->tex);
      w->tex = NULL;
   }
   if (!w->tex) {
      w->tex = SDL_CreateTexture(w->r, SDL_PIXELFORMAT_ARGB8888,
                                 SDL_TEXTUREACCESS_STREAMING, w->sw_, w->sh_);
      if (!w->tex) {
         pthread_mutex_unlock(&pmu);
         return;
      }
      SDL_SetTextureScaleMode(w->tex, SDL_SCALEMODE_NEAREST);
      w->tw = w->sw_; w->th = w->sh_;
      w->pend[0] = 0; w->pend[1] = 0; w->pend[2] = w->sw_; w->pend[3] = w->sh_;
   }
   if (w->pend[0] >= 0 && w->pend[2] > w->pend[0] && w->pend[3] > w->pend[1]) {
      rect.x = w->pend[0]; rect.y = w->pend[1];
      rect.w = w->pend[2] - w->pend[0]; rect.h = w->pend[3] - w->pend[1];
      SDL_UpdateTexture(w->tex, &rect, w->st + w->pend[1] * w->ststride + w->pend[0] * 4,
                        (int)w->ststride);
   }
   w->pend[0] = -1;
   w->vw = w->pvw;
   w->vh = w->pvh;
   pthread_mutex_unlock(&pmu);
   render(w);
}

/*
 * Show the canvas's changes in the window, whose logical size is lw x lh
 * (the canvas may be larger), without waiting: the changed rows are
 * copied to the staging buffer and the main thread shows them when it
 * can. Repeated calls before then merge into one update.
 */
/* presents are never deferred here */
int pl_due(void) { return -1; }

void pl_present(void *win, void *canvas, int lw, int lh, int full)
{
   Win *w = win;
   unsigned char *px;
   long stride;
   int pw, ph, r[4], s;

   if (!w || !canvas)
      return;
   if (!cv_take_dirty(canvas, r) && !full)
      return;
   cv_pixels(canvas, &px, &stride, &pw, &ph);
   s = cv_scale(canvas);
   pthread_mutex_lock(&pmu);
   if (!w->st || w->sw_ != pw || w->sh_ != ph) {
      unsigned char *n = realloc(w->st, (size_t)pw * ph * 4);
      if (!n) {
         pthread_mutex_unlock(&pmu);
         return;
      }
      w->st = n;
      w->ststride = (long)pw * 4;
      w->sw_ = pw;
      w->sh_ = ph;
      full = 1;
      w->pend[0] = -1;
   }
   if (full) {
      r[0] = 0; r[1] = 0; r[2] = pw; r[3] = ph;
   }
   for (int y = r[1]; y < r[3]; y++)
      memcpy(w->st + y * w->ststride + r[0] * 4, px + y * stride + r[0] * 4,
             (size_t)(r[2] - r[0]) * 4);
   if (w->pend[0] < 0)
      memcpy(w->pend, r, sizeof r);
   else {
      if (r[0] < w->pend[0]) w->pend[0] = r[0];
      if (r[1] < w->pend[1]) w->pend[1] = r[1];
      if (r[2] > w->pend[2]) w->pend[2] = r[2];
      if (r[3] > w->pend[3]) w->pend[3] = r[3];
   }
   w->pvw = lw * s < pw ? lw * s : pw;
   w->pvh = lh * s < ph ? lh * s : ph;
   if (!w->posted) {
      w->posted = 1;
      post_main(present_async, w);
   }
   pthread_mutex_unlock(&pmu);
}

typedef struct { Win *w; int op; int a, b, c, d; const char *s; } WinReq;

enum { R_SHOW, R_TITLE, R_GEOM, R_GETPOS, R_STATE, R_RESIZABLE, R_RAISE,
   R_CURSOR, R_WARP, R_DISPLAY, R_BEEP, R_MOUSE, R_LOWER };

/*
 * What SDL cannot do: lower a window behind the others, and beep. On
 * macOS, Cocoa through the Objective-C runtime (plain C calls); under
 * X11, Xlib, found at run time in the libX11 SDL itself loads, so nothing
 * extra is linked. Wayland allows neither: nothing happens.
 */
#ifdef __APPLE__
static void native_lower(Win *w)
{
   void *nsw = SDL_GetPointerProperty(SDL_GetWindowProperties(w->sw),
      SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, NULL);
   if (nsw)
      ((void (*)(void *, SEL, void *))objc_msgSend)(nsw, sel_registerName("orderBack:"), NULL);
}

static void native_beep(Win *w, int volume)
{
   (void)w;
   (void)volume;
   NSBeep();
}
#else
static void *x11fn(const char *name)
{
   static void *lib;
   if (!lib)
      lib = dlopen("libX11.so.6", RTLD_NOW | RTLD_LOCAL);
   return lib ? dlsym(lib, name) : NULL;
}

static void *x11display(Win *w, long *xwin)
{
   SDL_PropertiesID p;
   if (!w) {
      Win *any = wins;
      if (!any) return NULL;
      w = any;
   }
   p = SDL_GetWindowProperties(w->sw);
   if (xwin)
      *xwin = (long)SDL_GetNumberProperty(p, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0);
   return SDL_GetPointerProperty(p, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, NULL);
}

static void native_lower(Win *w)
{
   long xw = 0;
   void *d = x11display(w, &xw);
   int (*lower)(void *, unsigned long) = (int (*)(void *, unsigned long))x11fn("XLowerWindow");
   int (*flush)(void *) = (int (*)(void *))x11fn("XFlush");
   if (d && xw && lower && flush) {
      lower(d, (unsigned long)xw);
      flush(d);
   }
}

static void native_beep(Win *w, int volume)
{
   void *d = x11display(w, NULL);
   int (*bell)(void *, int) = (int (*)(void *, int))x11fn("XBell");
   int (*flush)(void *) = (int (*)(void *))x11fn("XFlush");
   if (d && bell && flush) {
      bell(d, volume);
      flush(d);
   }
}
#endif

static SDL_Cursor *cursors[SDL_SYSTEM_CURSOR_COUNT];

static void win_cb(void *p)
{
   WinReq *q = p;
   Win *w = q->w;
   switch (q->op) {
   case R_SHOW:
      SDL_ShowWindow(w->sw);
      SDL_SyncWindow(w->sw);
      break;
   case R_TITLE:
      SDL_SetWindowTitle(w->sw, q->s);
      break;
   case R_GEOM:
      if (q->a != INT_MIN && q->b != INT_MIN)
         SDL_SetWindowPosition(w->sw, q->a, q->b);
      if (q->c > 0 && q->d > 0)
         SDL_SetWindowSize(w->sw, q->c, q->d);
      SDL_SyncWindow(w->sw);
      break;
   case R_GETPOS:
      SDL_GetWindowPosition(w->sw, &q->a, &q->b);
      break;
   case R_STATE:
      if (q->a == PL_HIDDEN) SDL_HideWindow(w->sw);
      else {
         SDL_ShowWindow(w->sw);
         if (q->a == PL_ICONIC) SDL_MinimizeWindow(w->sw);
         else if (q->a == PL_MAXIMAL) SDL_MaximizeWindow(w->sw);
         else SDL_RestoreWindow(w->sw);
      }
      SDL_SyncWindow(w->sw);
      break;
   case R_RESIZABLE:
      SDL_SetWindowResizable(w->sw, q->a != 0);
      break;
   case R_RAISE:
      SDL_RaiseWindow(w->sw);
      break;
   case R_CURSOR:
      if (q->a >= 0 && q->a < SDL_SYSTEM_CURSOR_COUNT) {
         if (!cursors[q->a])
            cursors[q->a] = SDL_CreateSystemCursor((SDL_SystemCursor)q->a);
         if (cursors[q->a])
            SDL_SetCursor(cursors[q->a]);
      }
      break;
   case R_WARP:
      SDL_WarpMouseInWindow(w->sw, (float)q->a, (float)q->b);
      break;
   case R_DISPLAY: {
      SDL_Rect r;
      SDL_DisplayID id = w ? SDL_GetDisplayForWindow(w->sw) : SDL_GetPrimaryDisplay();
      if (SDL_GetDisplayBounds(id, &r)) { q->a = r.w; q->b = r.h; }
      break;
      }
   case R_BEEP:
      native_beep(w, q->a);
      break;
   case R_LOWER:
      native_lower(w);
      break;
   case R_MOUSE: {
      float fx, fy;
      SDL_GetGlobalMouseState(&fx, &fy);
      q->a = (int)fx; q->b = (int)fy;
      break;
      }
   }
}

static void winreq(void *win, int op, int a, int b, int c, int d, const char *s, WinReq *out)
{
   WinReq q;
   q.w = win; q.op = op; q.a = a; q.b = b; q.c = c; q.d = d; q.s = s;
   call_main(win_cb, &q);
   if (out) *out = q;
}

void pl_show(void *win) { if (win) winreq(win, R_SHOW, 0, 0, 0, 0, NULL, NULL); }
void pl_title(void *win, const char *s) { if (win) winreq(win, R_TITLE, 0, 0, 0, 0, s, NULL); }
void pl_geometry(void *win, int x, int y, int w, int h)
{
   if (win) winreq(win, R_GEOM, x, y, w, h, NULL, NULL);
}
int pl_position(void *win, int *x, int *y)
{
   WinReq q;
   if (!win) return 0;
   winreq(win, R_GETPOS, 0, 0, 0, 0, NULL, &q);
   *x = q.a; *y = q.b;
   return 1;
}
void pl_state(void *win, int state) { if (win) winreq(win, R_STATE, state, 0, 0, 0, NULL, NULL); }
void pl_resizable(void *win, int on) { if (win) winreq(win, R_RESIZABLE, on, 0, 0, 0, NULL, NULL); }
void pl_raise(void *win) { if (win) winreq(win, R_RAISE, 0, 0, 0, 0, NULL, NULL); }
static void cursor_async(void *p)
{
   int c = (int)(intptr_t)p;
   if (c >= 0 && c < SDL_SYSTEM_CURSOR_COUNT) {
      if (!cursors[c])
         cursors[c] = SDL_CreateSystemCursor((SDL_SystemCursor)c);
      if (cursors[c])
         SDL_SetCursor(cursors[c]);
   }
}

/* Pointer shape changes need no answer: don't wait for them. */
/* keys always repeat here */
void pl_keyrepeat(void *win, int on) { (void)win; (void)on; }

/* the clipboard; for a scripted test, one of its own */
typedef struct { const char *put; char *got; int ok; } ClipReq;

static void clip_cb(void *p)
{
   static char *own;
   ClipReq *c = p;
   const char *s = getenv("ICONSDL_TEST_EVENTS");
   if (s && *s) {
      if (c->put) {
         free(own);
         own = strdup(c->put);
         c->ok = own != NULL;
      }
      else
         c->got = own ? strdup(own) : NULL;
   }
   else if (c->put)
      c->ok = SDL_SetClipboardText(c->put);
   else if (SDL_HasClipboardText()) {
      char *t = SDL_GetClipboardText();
      c->got = t ? strdup(t) : NULL;
      SDL_free(t);
   }
}

void pl_serve(int fd) { (void)fd; }	/* SDL's own thread does */

int pl_setclip(void *win, const char *s, size_t n)
{
   ClipReq c = { s, NULL, 0 };
   (void)win; (void)n;			/* s ends in a null */
   call_main(clip_cb, &c);
   return c.ok;
}

char *pl_getclip(void *win, size_t *n)
{
   ClipReq c = { NULL, NULL, 0 };
   (void)win;
   call_main(clip_cb, &c);
   *n = c.got ? strlen(c.got) : 0;
   return c.got;
}

void pl_cursor(void *win, int cursor)
{
   if (win && sdl_up)
      post_main(cursor_async, (void *)(intptr_t)cursor);
}
void pl_warp(void *win, int x, int y) { if (win) winreq(win, R_WARP, x, y, 0, 0, NULL, NULL); }
void pl_beep(int volume) { if (sdl_up) winreq(NULL, R_BEEP, volume, 0, 0, 0, NULL, NULL); }
void pl_lower(void *win) { if (win) winreq(win, R_LOWER, 0, 0, 0, 0, NULL, NULL); }

typedef struct { Win *w; const unsigned int *px; int iw, ih; } IconReq;

static void icon_cb(void *p)
{
   IconReq *q = p;
   SDL_Surface *s = SDL_CreateSurfaceFrom(q->iw, q->ih, SDL_PIXELFORMAT_ARGB8888,
      (void *)q->px, q->iw * 4);
   if (s) {
      SDL_SetWindowIcon(q->w->sw, s);
      SDL_DestroySurface(s);
   }
}

void pl_icon(void *win, const unsigned int *px, int iw, int ih)
{
   IconReq q;
   if (!win || !px || iw <= 0 || ih <= 0)
      return;
   q.w = win; q.px = px; q.iw = iw; q.ih = ih;
   call_main(icon_cb, &q);
}

/*
 * The text cursor: drawn into the staging copy only, as X draws it on the
 * window but not in the backing pixmap. Marking the area changed in the
 * canvas afterwards (cv_dirty) restores it at the next present.
 */
void pl_overlay(void *win, int x, int y, int w, int h, unsigned int rgb, int s)
{
   Win *wn = win;
   int r[4];
   if (!wn || w <= 0 || h <= 0)
      return;
   pthread_mutex_lock(&pmu);
   if (!wn->st) {
      pthread_mutex_unlock(&pmu);
      return;
   }
   r[0] = x * s; r[1] = y * s; r[2] = (x + w) * s; r[3] = (y + h) * s;
   if (r[0] < 0) r[0] = 0;
   if (r[1] < 0) r[1] = 0;
   if (r[2] > wn->sw_) r[2] = wn->sw_;
   if (r[3] > wn->sh_) r[3] = wn->sh_;
   for (int yy = r[1]; yy < r[3]; yy++) {
      unsigned int *p = (unsigned int *)(wn->st + yy * wn->ststride);
      for (int xx = r[0]; xx < r[2]; xx++)
         p[xx] = 0xFF000000u | rgb;
   }
   if (r[2] > r[0] && r[3] > r[1]) {
      if (wn->pend[0] < 0)
         memcpy(wn->pend, r, sizeof r);
      else {
         if (r[0] < wn->pend[0]) wn->pend[0] = r[0];
         if (r[1] < wn->pend[1]) wn->pend[1] = r[1];
         if (r[2] > wn->pend[2]) wn->pend[2] = r[2];
         if (r[3] > wn->pend[3]) wn->pend[3] = r[3];
      }
      if (!wn->posted) {
         wn->posted = 1;
         post_main(present_async, wn);
      }
   }
   pthread_mutex_unlock(&pmu);
}
void pl_display_size(void *win, int *w, int *h)
{
   WinReq q;
   winreq(win, R_DISPLAY, 0, 0, 0, 0, NULL, &q);
   *w = q.a; *h = q.b;
}
int pl_global_mouse(int *x, int *y)
{
   WinReq q;
   if (!sdl_up) return 0;
   winreq(NULL, R_MOUSE, 0, 0, 0, 0, NULL, &q);
   *x = q.a; *y = q.b;
   return 1;
}

/* Whether there is a display, without starting SDL (which would make the
 * process an application with a Dock icon on macOS, for hidden canvases
 * too): macOS and Haiku always have one (SDL draws their own windows);
 * elsewhere SDL needs X or Wayland. */
int pl_display(void)
{
#if defined(__APPLE__) || defined(__HAIKU__)
   return 1;
#else
   const char *x = getenv("DISPLAY"), *w = getenv("WAYLAND_DISPLAY");
   return (x && *x) || (w && *w);
#endif
}
