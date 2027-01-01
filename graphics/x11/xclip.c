/*
 * xclip.c -- the X11 display server's clipboard (sdlgfx.h's pl_setclip and
 * pl_getclip), by X's selections (ICCCM, section 2). MIT licence, see
 * ../LICENSE.md.
 *
 * X has no clipboard: the program that copied keeps the text, as the owner of
 * the selection CLIPBOARD, and hands it to each that asks, from clip_event,
 * as the server waits for events. So it is gone when the program ends, unless
 * the desktop has taken a copy. What is long goes in pieces, either way
 * (INCR). X's other selection, PRIMARY (what is selected, put by the middle
 * button), is left alone.
 *
 * The server reads the display's events only as a program waits for its own,
 * or draws; so while the text is ours, pl_serve answers askers whatever else
 * the program does.
 *
 * The owner, and the asker, is a window of its own, never shown, so that the
 * text outlives the window it was copied in.
 */
#define _DEFAULT_SOURCE
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <X11/Xatom.h>
#include "x11.h"

enum { PATIENCE = 1000 };		/* ms to wait for an owner's next word */

static Window cw;
static Atom clipboard, targets, multiple, timestamp, incr, utf8, utf8mime, text, atompair, here;
static char *own;			/* what was put, while it is the clipboard's */
static size_t ownn;
static Time since;

/* a long text on its way to an asker, a piece each time it takes one */
typedef struct Send {
   Window w;
   Atom prop, type;
   char *s;
   size_t n, at;
   struct Send *next;
} Send;
static Send *sends;

/* An asker's window can be gone at any time, which is no error of ours. */
static int quiet(Display *d, XErrorEvent *e) { (void)d; (void)e; return 0; }
static int (*loud)(Display *, XErrorEvent *);
static void hush(void)
{
   XSync(xdpy, False);
   loud = XSetErrorHandler(quiet);
}
static void unhush(void)
{
   XSync(xdpy, False);
   XSetErrorHandler(loud);
}

static int ready(void)
{
   const char *s = getenv("ICONSDL_TEST_EVENTS");
   if (cw)
      return 1;
   if (!xdpy)
      return 0;
   /* a scripted test's is apart, the user's left alone */
   clipboard = XInternAtom(xdpy, s && *s ? "GCON_TEST_CLIPBOARD" : "CLIPBOARD", False);
   targets = XInternAtom(xdpy, "TARGETS", False);
   multiple = XInternAtom(xdpy, "MULTIPLE", False);
   timestamp = XInternAtom(xdpy, "TIMESTAMP", False);
   incr = XInternAtom(xdpy, "INCR", False);
   utf8 = XInternAtom(xdpy, "UTF8_STRING", False);
   utf8mime = XInternAtom(xdpy, "text/plain;charset=utf-8", False);
   text = XInternAtom(xdpy, "TEXT", False);
   atompair = XInternAtom(xdpy, "ATOM_PAIR", False);
   here = XInternAtom(xdpy, "GCON_CLIPBOARD", False);
   cw = XCreateSimpleWindow(xdpy, xroot, 0, 0, 1, 1, 0, 0, 0);
   XSelectInput(xdpy, cw, PropertyChangeMask);
   return 1;
}

/* the most to put in a property at once */
static size_t piece(void)
{
   long n = XExtendedMaxRequestSize(xdpy);
   if (n == 0)
      n = XMaxRequestSize(xdpy);
   n = n * 4 - 1024;
   return n > 262144 ? 262144 : (size_t)n;
}

/* latin1 is s, UTF-8, in X's STRING, ? for what that has not; fromlatin1 the
 * other way; both from malloc, NULL if there is no room */
static char *latin1(const char *s, size_t n, size_t *k)
{
   char *r = malloc(n + 1);
   *k = 0;
   for (size_t i = 0; r && i < n;) {
      unsigned char c = (unsigned char)s[i++];
      if (c >= 0xC2 && c <= 0xC3 && i < n)
         c = (unsigned char)(c << 6 | (s[i++] & 0x3F));
      else if (c >= 0x80) {
         while (i < n && (s[i] & 0xC0) == 0x80)
            i++;
         c = '?';
      }
      r[(*k)++] = (char)c;
   }
   return r;
}

static char *fromlatin1(const char *s, size_t n, size_t *k)
{
   char *r = malloc(2 * n + 1);
   *k = 0;
   for (size_t i = 0; r && i < n; i++) {
      unsigned char c = (unsigned char)s[i];
      if (c >= 0x80) {
         r[(*k)++] = (char)(0xC0 | c >> 6);
         c = 0x80 | (c & 0x3F);
      }
      r[(*k)++] = (char)c;
   }
   return r;
}

/* ---------- giving ---------- */

/* give puts the text, as target, in the asker's property; 0 if it cannot */
static int give(Window w, Atom target, Atom prop)
{
   if (target == targets) {
      Atom a[] = { targets, multiple, timestamp, utf8, utf8mime, text, XA_STRING };
      XChangeProperty(xdpy, w, prop, XA_ATOM, 32, PropModeReplace, (unsigned char *)a, sizeof a / sizeof a[0]);
      return 1;
   }
   if (target == timestamp) {
      long t = (long)since;
      XChangeProperty(xdpy, w, prop, XA_INTEGER, 32, PropModeReplace, (unsigned char *)&t, 1);
      return 1;
   }
   if (target != utf8 && target != utf8mime && target != text && target != XA_STRING)
      return 0;
   size_t n = ownn;
   char *s = target == XA_STRING ? latin1(own, ownn, &n) : malloc(ownn + 1);
   Atom type = target == text ? utf8 : target;
   if (!s)
      return 0;
   if (target != XA_STRING)
      memcpy(s, own, n);
   if (n <= piece()) {
      XChangeProperty(xdpy, w, prop, type, 8, PropModeReplace, (unsigned char *)s, (int)n);
      free(s);
      return 1;
   }
   Send *p = calloc(1, sizeof *p);
   if (!p) {
      free(s);
      return 0;
   }
   p->w = w;
   p->prop = prop;
   p->type = type;
   p->s = s;
   p->n = n;
   p->next = sends;
   sends = p;
   long size = (long)n;
   XSelectInput(xdpy, w, PropertyChangeMask | StructureNotifyMask);
   XChangeProperty(xdpy, w, prop, incr, 32, PropModeReplace, (unsigned char *)&size, 1);
   return 1;
}

static void asked(XSelectionRequestEvent *r)
{
   XEvent a;
   Atom prop = r->property == None ? r->target : r->property;	/* as an old client asks */
   int ok = 0;
   memset(&a, 0, sizeof a);
   hush();
   if (own && r->selection == clipboard && (r->time == CurrentTime || r->time >= since)) {
      if (r->target == multiple) {
         /* pairs, a target and a property; those refused are made None */
         Atom type;
         int fmt;
         unsigned long n = 0, left;
         unsigned char *v = NULL;
         if (r->property != None && XGetWindowProperty(xdpy, r->requestor, prop, 0, 256, False, atompair,
               &type, &fmt, &n, &left, &v) == Success && v && fmt == 32) {
            Atom *p = (Atom *)v;
            for (unsigned long i = 0; i + 1 < n; i += 2)
               if (p[i] == multiple || !give(r->requestor, p[i], p[i + 1]))
                  p[i + 1] = None;
            XChangeProperty(xdpy, r->requestor, prop, atompair, 32, PropModeReplace, v, (int)n);
            ok = 1;
         }
         if (v)
            XFree(v);
      }
      else
         ok = give(r->requestor, r->target, prop);
   }
   a.xselection.type = SelectionNotify;
   a.xselection.display = xdpy;
   a.xselection.requestor = r->requestor;
   a.xselection.selection = r->selection;
   a.xselection.target = r->target;
   a.xselection.property = ok ? prop : None;
   a.xselection.time = r->time;
   XSendEvent(xdpy, r->requestor, False, 0, &a);
   unhush();
}

/* the asker has taken a piece (or is gone): the next, and an empty one last */
static void taken(Window w, Atom prop, int gone)
{
   int more = gone;
   for (Send **p = &sends; *p;) {
      Send *s = *p;
      int over = gone;
      if (s->w != w || (!gone && s->prop != prop)) {
         more |= s->w == w;
         p = &s->next;
         continue;
      }
      if (!gone) {
         size_t k = s->n - s->at, most = piece();
         if (k > most)
            k = most;
         hush();
         XChangeProperty(xdpy, w, s->prop, s->type, 8, PropModeReplace, (unsigned char *)s->s + s->at, (int)k);
         unhush();
         s->at += k;
         over = k == 0;
      }
      if (over) {
         *p = s->next;
         free(s->s);
         free(s);
      }
      else {
         more = 1;
         p = &s->next;
      }
   }
   if (!more) {
      hush();
      XSelectInput(xdpy, w, 0);
      unhush();
   }
}

int clip_event(XEvent *e)
{
   if (!cw)
      return 0;
   if (e->type == SelectionRequest && e->xselectionrequest.owner == cw)
      asked(&e->xselectionrequest);
   else if (e->type == SelectionClear && e->xselectionclear.window == cw) {
      if (XGetSelectionOwner(xdpy, clipboard) != cw) {	/* not taken back since */
         free(own);
         own = NULL;
      }
   }
   else if (e->type == PropertyNotify && e->xproperty.state == PropertyDelete && sends)
      taken(e->xproperty.window, e->xproperty.atom, 0);
   else if (e->type == DestroyNotify && sends)
      taken(e->xdestroywindow.window, None, 1);
   else
      return e->xany.window == cw;
   return 1;
}

int clip_serving(void) { return own || sends; }

int pl_setclip(void *win, const char *s, size_t n)
{
   XEvent e;
   char *t;
   (void)win;
   if (!ready() || !(t = malloc(n + 1)))
      return 0;
   memcpy(t, s, n);
   while (XCheckTypedWindowEvent(xdpy, cw, PropertyNotify, &e))
      ;					/* an older time would be refused */
   /* the time now, which only an event tells: nothing added to a property */
   XChangeProperty(xdpy, cw, here, XA_STRING, 8, PropModeAppend, (unsigned char *)"", 0);
   XWindowEvent(xdpy, cw, PropertyChangeMask, &e);
   since = e.xproperty.time;
   XSetSelectionOwner(xdpy, clipboard, cw, since);
   if (XGetSelectionOwner(xdpy, clipboard) != cw) {
      free(t);
      return 0;
   }
   free(own);
   own = t;
   ownn = n;
   return 1;
}

/* ---------- getting ---------- */

static long ms(void)
{
   struct timespec t;
   clock_gettime(CLOCK_MONOTONIC, &t);
   return t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* await the next event of a type for our window; 0 if none comes in time.
 * Others stay in Xlib's queue, for the server's loop. */
static int await(int type, XEvent *e)
{
   long until = ms() + PATIENCE, left;
   while (!XCheckTypedWindowEvent(xdpy, cw, type, e)) {
      struct pollfd p = { ConnectionNumber(xdpy), POLLIN, 0 };
      if ((left = until - ms()) <= 0)
         return 0;
      poll(&p, 1, (int)left);
   }
   return 1;
}

/* property adds what is in ours to *s, of *n bytes, deleting it: the owner's
 * sign to go on. Its type, None if it is not there. */
static Atom property(char **s, size_t *n, size_t *k)
{
   Atom type = None;
   int fmt = 0;
   unsigned long got = 0, left = 0;
   unsigned char *v = NULL;
   *k = 0;
   if (XGetWindowProperty(xdpy, cw, here, 0, 0x1FFFFFFF, True, AnyPropertyType, &type, &fmt, &got, &left, &v) != Success)
      return None;
   if (fmt == 8 && got > 0) {
      char *t = realloc(*s, *n + got);
      if (t) {
         memcpy(t + *n, v, got);
         *s = t;
         *n += got;
         *k = got;
      }
   }
   if (v)
      XFree(v);
   return type;
}

/* fetch asks the owner for the text as target; NULL if it will not, or stops */
static char *fetch(Atom target, size_t *n)
{
   XEvent e;
   Atom type;
   size_t k;
   char *s = malloc(1);
   *n = 0;
   while (XCheckTypedWindowEvent(xdpy, cw, SelectionNotify, &e))
      ;					/* an answer that came too late */
   XDeleteProperty(xdpy, cw, here);
   XConvertSelection(xdpy, clipboard, target, here, cw, CurrentTime);
   do
      if (!s || !await(SelectionNotify, &e)) {
         free(s);
         return NULL;
      }
   while (e.xselection.target != target);
   if (e.xselection.property == None || (type = property(&s, n, &k)) == None) {
      free(s);
      return NULL;
   }
   if (type != incr)
      return s;
   for (;;) {
      if (!await(PropertyNotify, &e)) {
         free(s);
         return NULL;
      }
      if (e.xproperty.atom != here || e.xproperty.state != PropertyNewValue
          || property(&s, n, &k) == None)
         continue;			/* ours, or one already read */
      if (k == 0)
         return s;
   }
}

char *pl_getclip(void *win, size_t *n)
{
   char *s, *t;
   size_t k;
   (void)win;
   *n = 0;
   if (!ready())
      return NULL;
   Window o = XGetSelectionOwner(xdpy, clipboard);
   if (o == None)
      return NULL;
   if (o == cw && own) {		/* no need to ask ourselves */
      if ((s = malloc(ownn + 1)) != NULL) {
         memcpy(s, own, ownn);
         *n = ownn;
      }
      return s;
   }
   if ((s = fetch(utf8, n)) != NULL)
      return s;
   if (!(t = fetch(XA_STRING, &k)))
      return NULL;
   s = fromlatin1(t, k, n);
   free(t);
   return s;
}
