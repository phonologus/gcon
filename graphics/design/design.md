# gcon-graphics design notes

## Role

gcon-graphics is Gcon's display server. The decision and its reasons are
in Gcon's `design/design.md` ("Graphics: a separate display server"). In
brief: gcon-vm owns Icon's graphics semantics (the event queue as an Icon
list, `Event()`, polling, `&x`, `&y`, `&interval`, `WDelay`, window
and context values); the server owns windows, canvases, drawing and
raw events. Canvases live in the server, as in X11 and Plan 9's
`/dev/draw`, so `Pixel`, `CopyArea` and `drawop=reverse` work on
the server's pixels.

## Origin and what changes

Forked from icon-sdl (`sdl-graphics` at 3b5a888). There the code was a
library linked into iconx: `sdlgfx.h` is its plain-C interface to the
interpreter (the comments in `src/` still describe it that way), and
`plat.c`'s `pl_main` ran the interpreter on a second thread so SDL
could have the main thread. Here the "interpreter" thread becomes the
protocol reader: it decodes requests and calls the canvas and platform
functions, much as `rsdlwin.ri` did in iconx. The main-thread request
mechanism carries over unchanged.

The canvas layer stays as it is: its behaviour was compared with Icon's
X11 backend (icon-sdl's `sdl/tests/ref/`), and the protocol should not
need it to change.

## Protocol

Modelled on Plan 9's draw protocol (draw(3)): compact binary messages,
objects named by integer ids chosen by the client, drawing requests that
need no reply, and few messages that do. Rules carried from Gcon's
design:

- drawing requests are pipelined; gcon-vm flushes when it blocks, flushes
  explicitly, needs a reply, or exits;
- replies only where an answer is needed: `Pixel` (one per rectangle),
  opening windows and fonts, geometry queries;
- nothing that can fail in Icon terms is left to an asynchronous error;
  a failing pipelined request is a protocol error;
- font metrics and glyph advances come back when a font opens, so text
  width needs no round trip;
- image files are read and written by gcon-vm, which does GIF itself;
  the server encodes and decodes the other formats in memory (`ENCODE`,
  `DECODE`), and never opens the program's files;
- windows (canvases) and graphics contexts are separate objects, so
  `Clone` and `Couple` map onto them as onto X11's drawables and GCs;
- a version handshake comes first;
- events flow back unsolicited, in the X conventions `plat.c` already
  produces.

The transport is a socketpair inherited from gcon-vm (the server is its
child), or a named socket.

## Done (2026-11-26)

1. The protocol specification (`doc/internals/protocol.md` in Gcon's tree, version 2; events
   are fetched by the client with `WAIT` rather than sent unsolicited:
   see below), with fonts, text, window requests, icons and image
   files.
2. The protocol reader here, replacing `pl_main`'s interpreter thread.
3. icon-sdl's reference and window tests, driving the server through
   gcon-vm (`../vm/tests/ref.sh`, `window.sh`). The planned headless
   Go server for Gcon's tests went with Gcon's Go: hidden canvases
   (`../vm/tests/graphics.sh`) need no display.

## Events: fetched, not pushed (2026-11-26)

The plan was for events to flow back unsolicited. Version 1 has the
client fetch them instead: `WAIT(timeout)` shows what has changed,
waits for an event or the time-out, and replies with the events that
have arrived. Icon's model needs nothing more: the client wants events
only when the program asks for them (`Event`, `Pending`) or when it
polls while drawing, and in each case it is the client that is waiting.
So the reader stays one thread that only ever answers, the client never
has to read the socket asynchronously, and the order of replies is
simply the order of requests. Pushed events can be added later (a
second message direction) if a client needs them.

## Native display servers (Sean, 2026-11-28)

With the protocol in place, a display server no longer has to be
portable: each platform can have a light server of its own, built on
the platform's graphics, and `./build.sh --withX11`, `--withCocoa` and
so on choose which are built. The SDL3 + Blend2D server stays, as the
portable one (and the default) and as an oracle, until the native ones
have earned trust.

- **X11 first** (`x11/`): Xlib only, plain C. The protocol is X's
  model already (the GC function as drawop, X's line and fill styles,
  `XDrawImageString` for `write`, Icon's arcs), so the server is close
  to a transliteration, and its pixels are X's own: `vm/tests/ref.sh`
  compares with Arizona Icon's X11 images, which this server should
  match exactly but for fonts. It also runs under XWayland, and under
  XQuartz (and its `Xvfb`, for headless tests) on macOS.
- **Cocoa next**, drawing natively with Core Graphics and CoreText:
  graphics are the Mac's strong suit, so the Mac's server exploits it
  (antialiased, its own fonts) rather than imitating X, and X11 and
  Wayland are second-class in image quality.
- **Wayland later**: Wayland has no drawing API, only buffers, so a
  native Wayland server needs a rasterizer of its own (X's core
  semantics in C, drawing into shared memory).
- The native servers reuse `src/main.c` (the protocol reader) and
  `src/xcolors.c`, and supply the three layers of `src/sdlgfx.h`
  (`cv_*` canvases, `pl_*` windows and events, `ft_*` fonts), as the
  SDL server does with `canvas.c`, `plat.c` and the font files. The
  interface is already single-threaded underneath: only SDL's `pl_main`
  needs a second thread.
- Gcon's rule of libc only becomes, for display servers, libc and the
  platform's own graphics libraries, found when built (Xlib; AppKit,
  Core Graphics and CoreText). Nothing is vendored for them.
- Image files: PNG, JPEG, BMP and QOI are the server's (`ENCODE`,
  `DECODE`), and X11 has no codecs; until they move into gcon-vm (a
  vendored public-domain codec in C), the X11 server answers that it
  writes no such format and reads none. GIF, Icon's own, is the
  client's already.
- Icon 9.5's `Win` functions (`WinButton`, `WinOpenDialog`, ...; MS
  Windows only in 9.5, and used by nothing in Icon's tree, the IPL or
  `../icn`) are parked, perhaps out of scope (Sean, 2026-11-28): they
  stray into toolkit territory, and X11 and Wayland have no toolkit of
  their own.

### The Cocoa server (2026-11-28)

`cocoa/`: `ccanvas.c` and `cfont.c` in C (Core Graphics, CoreText,
ImageIO), `cplat.m` the only Objective-C (AppKit). As the SDL server,
the protocol reader runs on a thread of its own and AppKit has the main
thread: window requests run there (`dispatch_sync`), and events come
back through a queue the reader waits on. A canvas is a bitmap context
over pixels laid out as the SDL server's (0xFFRRGGBB, at the display's
backing scale for a window, 1 for a hidden canvas), so `canvas.c`'s
pixel operations carry over: copy, read, write, erase and the X GC
functions.

- Copy-mode drawing without a pattern, nearly all drawing, is Core
  Graphics's own, antialiased, and text CoreText's; any other drawop,
  `drawop=reverse` and patterns are drawn aliased into an A8 mask and
  combined pixel by pixel, as X does, so rubber-banding and stipples
  keep Icon's meaning. Against Arizona's X11 images
  (`vm/tests/ref/tolerance-cocoa`): bounds, colours, drawops, images and
  patterns exact; lines, shapes and clipcopy differ at antialiased
  edges (about 3%, 3% and 14% of pixels; clipcopy is dense with slanted
  lines); text in its fonts.
- A window shows its canvas as the contents of a layer it hosts: an
  image of the canvas, made on each showing that follows a change. The
  text cursor is a sublayer, removed by the next showing.
- **Showings are paced** (2026-12-02): at most one a frame (16 ms) per
  window, and none while the last is still on its way to the layer.
  Each is an image of the whole canvas at the backing scale, and the
  canvas's next drawing copies the bitmap the image shares: about 15 ms
  for an 1800 by 1100 window. gcon-vm's `WAttrib` polls for events, so
  shows, on every call, as iconx's does (where X's flush costs
  nothing); Sean's phwbi calls it per line of its status panel and per
  label of its tree, and its panes filled visibly, line by line, as
  under icon-sdl before its presents were made asynchronous
  (`icon-sdl/sdl/design.md`). A showing asked for sooner is deferred;
  `pl_due` (each platform's; only Cocoa's defers) says when it is due,
  and `main.c` presents it then, between requests or while `WAIT`
  waits, so a program that draws and then computes still sees its last
  drawing within a frame. 800 lines, each with a `WAttrib`, in an 1800
  by 1100 window: 12.5 s before, 0.49 s after (SDL's server 0.54,
  Cocoa's without the `WAttrib`s 0.16).
  Drawing that no show follows (a program that draws, then sleeps in
  `delay` or computes) is shown too (2026-12-12, found by gpxtest on
  Haiku): a drawing request marks the windows unshown, and `pace`
  presents them once no request has come for a frame (16 ms); `delay`
  sends gcon-vm's buffered requests before it sleeps. Before, only
  X11's server showed such drawing, and only once gcon-vm's buffer
  reached it.
- A program's own resizes are reported back by the window system, and
  SDL's on Haiku reports them late: `size=80,40` then `height=80`
  brought the 80x40 report after the program had drawn at 80x80, and
  gcon-vm, taking it for the user's, cut the canvas (gpxtest's first
  cell). gcon-vm keeps the last four sizes the program gave a window
  and drops a report of one it has since replaced, within 2 s
  (`stalesize`); a size the window manager imposes is none of them,
  and stands. The server could not tell: its main thread had not yet
  applied the program's second size when the first's report came.
- Fonts and their metrics are the SDL server's on macOS (the same
  families, through CoreText), so `vm/tests/graphics.std` holds.
- Images through ImageIO: PNG, JPEG, BMP (and reading what ImageIO
  reads); QOI is not among them.
- The first window makes the process a regular application (a Dock
  icon, a menu with Quit); hidden canvases alone do not. Command-Q is a
  close event for the key window, which the program decides on.
- An expose event follows a window's first showing: gcon-vm reports
  resizes only for a window that has been exposed.

### What ./build.sh builds (Sean, 2026-11-28)

The native servers are the default, the Mac's quality first, and the
SDL server is opt-in: heavyweight, and the only part of Gcon that needs
C++ and CMake. With no flags `./build.sh` probes for the platform's own
server: Cocoa on macOS (`cocoa/build.sh -check`), else X11 where Xlib
is found (`x11/build.sh -check`), else none, and Gcon is built without
graphics (an earlier build's `libexec/gcon-graphics` is removed, so
none runs by mistake). The SDL server is built only by `--withSDL`,
never alongside a native one unasked; where Arizona's exact pictures
matter on a Mac, `--withX11` builds the X11 server, for XQuartz. With
flags, exactly the servers named are built, the first being the
default.

The tests follow the server installed: `vm/tests/graphics.sh`, `ref.sh`
and `window.sh` test `libexec/gcon-graphics` (or `$GCONGRAPHICS`), and
choose the expected output and tolerances by its `-version` (X11:
`graphics-x11.std`, `ref/tolerance-x11`; Cocoa: `ref/tolerance-cocoa`;
SDL: the originals); without a server they say so and check nothing.
`iconx.sh` compares with icon-sdl's iconx, so it wants the SDL server
(`graphics/bin/gcon-graphics`) and skips without it.

### Image files move into gcon-vm; protocol version 3 (2026-11-28)

PNG, JPEG, BMP and QOI were the server's (`ENCODE`, `DECODE`): the SDL
server's through Blend2D, the Cocoa server's through ImageIO (no QOI),
and the X11 server had none. They are gcon-vm's now
(`vm/src/imgcodec.c`), as GIF always was: stb_image and
stb_image_write (vendored in `deps/stb`, pinned in `deps/deps.lock`,
public domain) for PNG, JPEG and BMP, and QOI written from its
specification. So every server has every format, and a server only
draws: the protocol is version 3, without `ENCODE` and `DECODE` (36 and
37 reserved), and the three servers lost their codec code (the Cocoa
server no longer links ImageIO).

- `ReadImage` tries GIF (Icon's reader), then decodes by the file's
  contents; alpha below half is transparent, as before, now straight
  rather than premultiplied (Icon's pixels have no alpha to blend).
- `WriteImage` chooses by the extension, as before: `png`, `jpg` or
  `jpeg`, `bmp`, `qoi` (any case), and any other as GIF. JPEG at
  quality 95, above stb's threshold for chroma subsampling, which
  smeared colour across the sharp edges Icon draws (a round trip of
  coloured rectangles differed by up to 172/256 at 90, 29/256 at 95).
- `vm/tests/graphics.icn` round-trips each format under each server:
  the lossless exactly; damaged files (truncated, bytes flipped) are
  refused or decoded without fault under ASan and UBSan.

### Our own rasterizer: the spike (2026-11-28)

Cocoa draws with Core Graphics, and X11 with X; Blend2D is in the SDL
server alone, which uses it only to fill coverage masks (the X way of
combining pixels, `canvas.c`'s `apply`, is our own C) and for text. So
a rasterizer of our own, in plain C, replaces Blend2D's mask filling:
for a Wayland server (Wayland has no drawing), for a headless server
(hidden canvases where there is no display: the X11 server needs an X
display even for those), and perhaps one day for the SDL server.

`raster/raster.c` (about 300 lines): a scanline filler through pixel
centres with half-open spans, so a centre on a top or left edge is in
and one on a bottom or right edge out (X's rule, with no tie-breaking
nudge); even-odd or nonzero. Strokes are the union of convex pieces,
each filled alone: a rectangle per segment, a mitre (or, under X's 11
degrees, a bevel) per join, projecting squares for square caps. Arcs
are flattened to polygons (finely enough for the scale), dashes cut
along the path as `canvas.c` cuts them.

`headless/` is the first server on it: `main.c`, `hcanvas.c` (the Cocoa
server's pixel layer with every shape through `raster.c`) and `hplat.c`
(no windows: opening one fails; no events). 88 KB, a C compiler alone.
Text is a placeholder: any font opens with `fixed`'s metrics and draws
nothing.

Against Arizona's X11 images (`vm/tests/ref.sh`), first time: bounds,
colours, drawops, images and patterns exact; clipcopy 2 pixels, lines
3, shapes 13 (the edges of a filled circle and a pie: X rasterizes arcs
exactly, we flatten them), against the SDL server's allowances of 30,
10 and 60; text differs, having no glyphs. Clean under ASan and UBSan.
`vm/tests/graphics.sh` differs only in font metrics.

Not wired into `./build.sh` yet. Open: text (bitmap fonts first: X's
public-domain `misc-fixed`, embedded; scalable ones would need a font
rasterizer and a font to ship), whether the headless server becomes the
fallback where there is no display, and the Wayland server.

### Text in the headless server: X's misc-fixed (2026-11-28)

Bitmap fonts first: X's misc-fixed, the fonts behind X's own `fixed`,
in the public domain. (Since 2026-12-31 all their characters are kept, not
Latin-1's alone: "The headless server's fonts", at the end.)
`deps/update.sh fixed [COMMIT]` fetches them from
xorg/font/misc-misc and keeps their Latin-1 glyphs (some 190 of each
font's 4000), still as BDF, in `deps/fixed` (18 fonts, 5x8 to 10x20
with the bold and oblique faces, 496 KB), pinned in `deps/deps.lock`.
`raster/bdf2c.sh` (awk) turns them into C tables when the server is
built; nothing generated is committed. The server is 221 KB with them.

`fixed` is 6x13, as X's; Icon's portable families take the nearest
size, with the B and O faces for bold and italic; a font's own name
(`7x13B`) opens it, as an X font name would; any other name fails.
Glyphs go through the mask like shapes, so drawops and patterns apply;
image text (`write` to a canvas) is X's `XDrawImageString`, the cell
filled with bg and the glyphs in fg, in copy mode whatever the drawop.

Against the reference, `fixed` has Arizona's metrics exactly; the other
families are Arizona's Lucida, Courier, Helvetica and Times there, so
text differs, and `graphics.sh` has its own expected output
(`graphics-headless.std`: the X11 server's but for two font lines).
`vm/tests/headless.sh` runs both; the tolerances
(`ref/tolerance-headless`) allow a few pixels at arc edges and any text.

### The headless server everywhere, as the fallback (Sean, 2026-11-28)

`./build.sh` always builds the headless server (a C compiler is all it
needs) as `libexec/gcon-graphics-headless`, never the default. gcon-vm
runs it where its default server has no display, or there is none, so
hidden canvases work on any machine: a filter that draws and writes
PNGs needs no screen. The question was whether a program that expects
a display should be left running: it is not, any more than under
Arizona without an X display, because a window still cannot be opened
there: `open` fails (a careful program stops with its own message), and
drawing on `&window` after it is run-time error 140. Only hidden
canvases change: they work instead of failing.

To know in time, before any canvas exists (a program's canvases cannot
be split between two servers: `CopyArea` would break), the protocol's
`HELLO` reply says whether the server has a display (version 4):
`pl_display` in each platform layer (X11: its display opens; Cocoa: a
screen; SDL: on macOS always, elsewhere `DISPLAY` or `WAYLAND_DISPLAY`,
without starting SDL, which would give a hidden canvas a Dock icon;
headless: never). gcon-vm (`gp_connect`) starts `$GCONGRAPHICS` as it
is (an explicit choice, and what the tests use); else the
`gcon-graphics` beside it, replaced by `gcon-graphics-headless` if it
reports no display; else the headless server if there is no default;
else `gcon-graphics` on `$PATH`. `vm/tests/headless.sh` checks the
fallback both ways (no default; the X11 server without `DISPLAY`).

### Scalable fonts: stb_truetype (Sean, 2026-11-28)

What matters (Sean): TrueType and CFF outlines, antialiased; Gcon is a
language with graphics, not a graphics engine, so no typographic layout
(no OpenType GSUB features, no shaping) and no hinting. FreeType was
weighed (every outline format: CFF2, Type 1, variable fonts; hinting;
fuzzed) and found too heavy; stb_truetype (deps/stb, one public-domain
file) reads TrueType and CFF (OpenType "OTTO") outlines, with kerning
from the kern table and GPOS pairs, and rasterizes them antialiased. It
does not read CFF2, variable fonts or Type 1, and is not hardened
against malformed fonts (the fonts are the system's).

`raster/rfont.c`: the misc-fixed bitmap fonts, and, where the server can
find the platform's fonts (`RFONT_LOOKUP`, with `../src/fontmac.c`'s
CoreText or `fontlinux.c`'s fontconfig, which give a file and a
PostScript name), outline fonts by stb_truetype: the face in a
collection by its PostScript name, the size the em in pixels, ascent
and descent the hhea table's rounded up, the maximum width over the
printable Latin-1 characters; a string's width its advances and kerning
rounded once; glyphs rendered at the canvas's scale, cached. Their
coverage goes into the mask, so text follows the gc's antialias as
shapes do. With a lookup every name goes to it, as the SDL server's
fonts did; without one (the headless server, which stays free of it and
of stb) the misc-fixed policy holds. A server built with the lookup on
macOS gives the SDL server's `graphics.std` exactly (the same fonts,
the same metrics, through stb instead of Blend2D), and renders a CFF
font (Source Sans 3) cleanly, kerned.

### The SDL server without Blend2D, on the system's SDL3 (Sean, 2026-11-28)

The SDL server now draws with `raster/` (`rcanvas.c`, with dirty
tracking and `cv_pixels` for `plat.c`, which shows the canvas as it
did; `rfont.c` with the lookup, `fontmac.c` or `fontlinux.c`), and
links the system's SDL3 (pkg-config's `sdl3`; fontconfig off macOS;
AppKit on macOS for `plat.c`'s `NSBeep`, which the static SDL used to
bring). Blend2D, AsmJit, the vendored SDL3 tarball, `CMakeLists.txt`,
`graphics/deps` and `canvas.c` are gone: no C++, no CMake. 4.2 MB to
281 KB. `--withSDL` needs SDL3's development files (`brew install
sdl3`; `linux-packages.txt`, `linux-packages-fedora.txt`).

Its pictures are the headless server's (aliased until the antialias
attribute): `ref.sh` gives 2, 3 and 13 pixels where Blend2D needed 30,
10 and 60 (`ref/tolerance` tightened to 6, 6, 20), and `graphics.std`
holds, the fonts and metrics the same. `iconx.sh` no longer requires
icon-sdl's pixels (Blend2D's): output, exit status and canvases must
match, and pixel differences are reported; and it knows colrpick,
where gcon follows Arizona's `display=` and icon-sdl does not.

### Arizona, not icon-sdl, as the oracle for graphics programs (Sean, 2026-11-28)

icon-sdl was the oracle because its iconx drew as gcon's SDL server
did; since the SDL server stopped using Blend2D it no longer does, and
gcon needs only Arizona and itself. `vm/tests/iconx.sh` becomes
`arizona.sh`: the graphics programs gcon ships run under gcon (with the
X11 server) and under Arizona's own iconx, built with its X11 graphics
from `../icon` in a private copy (`tools/arizona/build.sh`, cached; its
IPL translated by its own build), both on a private Xvfb, and their
output and exit status must match. All seven do, colrpick too (Arizona
passes `display=` as gcon now does, so no special case). Pictures are
not compared there (Arizona's iconx gives no canvases up); `ref.sh`
compares drawing with Arizona's images. `ppmcmp.c` went with the pixel
comparison; the servers' `ICONSDL_TEST_DUMP` hook stays, for comparing
runs by hand.

### The antialias attribute (Sean, 2026-11-28)

`antialias=on|off` is a context attribute of gcon's, like `linestyle`
(copied by `Clone`): on by default (the Mac's quality first),
`GCONANTIALIAS=off` making off the default for every program. The GC
carries it (protocol 5: a byte after fillstyle). It smooths shapes and
text drawn in copy mode without a pattern: the raster servers (SDL,
headless; text too, the glyphs' coverage going through the mask) blend
by coverage, the Cocoa server sets Core Graphics's own switch on its
native drawing; the X11 server ignores it, X's core drawing being
aliased. Other drawops and patterns are always aliased, X's way, so
that rubber-banding and stipples keep their meaning. No hinting (Sean).

`ref.sh` sets `GCONANTIALIAS=off`, so it measures every server's
fidelity to X: SDL and headless 2, 3 and 13 pixels; Cocoa, aliased by
Core Graphics, 707, 458 and 393 (`ref/tolerance-cocoa`). The default is
seen in `graphics.sh` (which unsets it) and the window tests, which pass
as they did. A sample of Sean's fonts (Adobe's CFF Garamond, Caslon,
Arno and Chaparral; Consolas, DejaVu and the 13 MB Cyberbit in
TrueType) rendered well antialiased and kerned; a Type 1 font was
refused cleanly, as stb_truetype does not read Type 1.

### The Wayland server (2026-11-28)

`wayland/wplat.c` is the platform layer (about 1300 lines) over
libwayland-client, with `../raster` for canvases and fonts (fontconfig
through `../src/fontlinux.c`), as the SDL server has. Libraries (Sean):
libwayland-client, xkbcommon (keys to X keysyms), wayland-cursor (themed
pointers), and libdecor where found at build time; `build.sh` generates
xdg-shell and xdg-decoration from the system's wayland-protocols with
wayland-scanner.

- **Showing a canvas**: two shared-memory XRGB8888 buffers (the
  canvas's 0xFFRRGGBB as it is), each with the device rectangle it lacks
  (the canvas's changes since it was last shown, joined); a free one is
  brought up to date, the overlay (text cursor) painted on, and
  committed at the canvas's scale (`ICONSDL_SCALE`, else the largest
  output's). With both at the compositor, the present waits for a
  release. Nothing is attached before the first configure, which also
  sends `EXPOSE` (gcon-vm reports `&resize` only once exposed).
- **Events** are read whenever the reader polls, waits, opens or
  presents, so pings are answered and buffers return while a program
  draws without reading events. One thread, as the X11 server.
- **Keys**: xkbcommon's keysym and character, as XLookupString gives
  them (its character, any of Unicode's, control and shift applied, else the keysym;
  modifiers alone nothing); repeated here, at the compositor's rate, as
  Wayland leaves repeating to clients. Scripted keys
  (`ICONSDL_TEST_EVENTS`) go through the compositor's keymap, else
  xkbcommon's default (a headless compositor may have no keyboard).
- **Decorations**: server-side through xdg-decoration where offered
  (KDE, sway); else libdecor's (GNOME draws none); `GCONLIBDECOR=off`
  for neither. libdecor's GTK plugin complains on stderr where the
  compositor has no seat (headless Weston), so `wayland.sh` points
  libdecor at its cairo plugin.
- **What Wayland withholds** is not done: placing a window, reading its
  position (`pl_position` fails, and so `WAttrib("pos")`: gcon-vm now
  fails the attribute where a server cannot say), raising, lowering,
  warping or reading the pointer outside the windows, the bell,
  the window's icon.
- **Default and fallback**: `./build.sh` on Linux builds Wayland's and
  X11's where their libraries are, Wayland's first; gcon-vm, finding
  the default without a display, tries `gcon-graphics-x11` (an X
  session, `ssh -X`) before the headless server.

Tested in a Debian 13 arm64 VM under Weston's headless backend
(`vm/tests/wayland.sh`): `graphics.sh` as the SDL server's off macOS
(`graphics-fontconfig.std`), `ref.sh` at the headless server's
tolerances (2, 3 and 13 pixels: the same rasterizer), the window tests
with libdecor and without; clean under ASan and UBSan. A screenshot
under Weston's pixman renderer showed libdecor's title bar and the
antialiased canvas. Not yet seen on a desktop compositor (GNOME, KDE)
or at a scale above 1.

### The font found (protocol 6, 2026-11-28)

`Font` and `WAttrib("font")` produce the font the server found, as
Arizona's do (its `alc_font` keeps the X font name `findfont` loaded),
not the name asked for: FONT's reply carries it (`ft_name`). The X11
server's is the X font name, Arizona's exactly; Cocoa's the font's full
name and size (`Times Roman,12`); the raster servers' a bitmap font's
own (`6x13`, matched ignoring case now: `parsefont` lowercases, so
`7x13B` had never been found), or for an outline font fontconfig's
family and style (`Unifont Regular,12`), else the name table's full
name (CoreText's lookup). Each is found again by `Font`, so a program
can save and restore a font; and a name that is no Icon font name (an X
font name, too long for `parsefont`) goes to the server as it is, as
Arizona's `tryfont`. `GCONFONTS=log` makes `main.c` report every FONT
and what it found, for the `Font(a) | Font(b)` that quietly fell back
(phwbi's, asking for `Unifont Regular`, which fontconfig had only by
family and style, and getting `mono`: Sean).

## Decision (Sean, 2026-12-15): a hidden canvas keeps its position

`pos`, `posx` and `posy` given a hidden canvas were accepted and
dropped, as iconx drops them ("can't set position on hidden windows":
Arizona's hidden canvas is a pixmap, with no window to place; the
Icon graphics book says such reads and writes fail). So a program that
opens its windows hidden, sizes and places them, then shows them, got
them centred (mstools' zone: its two windows, side by side as placed,
opened one over the other). Gcon's servers make a real window when a
hidden canvas is shown, and the map request has always carried a
position: `setgeometry` (`vm/src/graphics.c`) now keeps one given a
hidden canvas, and the window is shown there. Reading a hidden canvas's
position gives it, and fails if none was given (it gave a garbage
minimum integer). `doc/ref/graphics.md`'s `pos`, `posx`, `posy` say so
in their Gcon notes; `vm/tests/window/hiddenpos.gcn`.

Found with it, in the Cocoa server: showing a window as normal unzoomed
it if AppKit called it zoomed, and AppKit calls a window just opened at
a given place zoomed (the quirk `GWin`'s `zoomed` already guards
against), so every window opened at a position, hidden or not, was
shown a title bar's height (20 points) above it, and one restored from
maximal moved again. `pl_state` now unzooms only a window that was made
maximal and is zoomed by `GWin`'s test (a window that cannot be resized
never zooms). Checked by hand: a window opened at 200,300 reads 200,300
(was 200,280); maximal and back, resizable or not, returns there (was
200,260).

## Fixed (Sean, 2026-12-15): the Cocoa server's glyphs placed as the font says

Found in mstools' zone, whose transcript window draws a line in runs
of colour, PragmataPro Mono 16: a run `+r` came out with its glyphs
moved down, a lone `r` moved up, where in a longer string they sat on
the baseline. The canvases' contexts are flipped (y down) by the
transform, and the text matrix flips the glyphs back; but the glyphs'
positions within a CoreText line are not turned by the text matrix, so
a glyph the font moves vertically (PragmataPro's `plus` before a
letter, GPOS `0,149` up, as `hb-shape` shows) was moved the other way.
`ccanvas.c`'s `drawline` now draws a line in a space of its own at the
pen, y up as CoreText's, and puts the text matrix back (it is not part
of the graphics state). Checked by a probe with PragmataPro (not in the
tests: it is commercial); ref.sh's text is as before (its fonts move no
glyph).

With it, in v0.14.6 (Sean): the Cocoa server drew without OpenType
layout, as the raster servers do: contextual alternates and ligatures
off in each font (`cfont.c`'s `plain`), the ligature attribute 0.

**Reverted (Sean, 2026-12-15), the offset fix kept.** Sean: "MacOS
provides nice things that we should enjoy where we can. If parity with
Arizona is required, an X11, Wayland, or SDL3 build can be used." The
Cocoa server shapes text as CoreText does by default, ligatures,
contextual alternates and kerning; a program that wants text strictly
by cells (a code editor, a terminal) draws a character at a time.
`plain`, the ligature attribute and `tests/cocoa/ligature.gcn` are gone;
`drawline` stays, since a glyph placed against the font's offset is
wrong under any shaping.

Seen with v0.14.6 (Sean, on a Retina display): the image window's
status line in Menlo had "too much air" between its glyphs, tight again
in v0.14.7. Not reproduced here: the canvases dumped at scale 1 were
the same pixels under both. Likely cause, unconfirmed: `plain` replaced
each font by `CTFontCreateCopyWithAttributes` with new feature
settings, and a copy so made may lose a font's size-dependent tracking,
whose effect only shows at 2x. A change to how fonts are opened should
be looked at on a Retina display, not only by the tests.

## Decision (Sean, 2026-12-31): text in windows is Unicode

Until now each server read a string as Latin-1, a byte a character, so a
Gcon program could not draw `ŝ`. Decided:

- **In a Gcon program (`.gcn`) text in a window is UTF-8; in an Icon 9.5
  one (`.icn`, and gicon's) it is Latin-1**, as everywhere else Gcon and
  Icon part.
- **On the wire it is always valid UTF-8** (protocol 9). gcon-vm converts
  (`gp_text`), so no server knows of the two languages. A byte that is
  not UTF-8 is U+FFFD, as `uord` reads it: no guess at Latin-1.
- **A key's event is a character**, its string UTF-8.
- **On the Mac, Option composes** (Option-e, e gives `é`), as a Mac's
  user expects: Sean, unsure, but "not to break macOS expectations". So
  `&meta` is Command there (step 3, below).
- **X11 stays Xlib alone**: X's 16-bit core fonts, whatever they hold, no
  Xft. That server is there to match Arizona's.
- No Arabic or Indic shaping off macOS: it needs HarfBuzz or its like.

The order:

1. The meaning of strings, the protocol, Cocoa. **Built 2026-12-31**, below.
2. SDL (Haiku's server too) and Wayland: glyphs beyond 256, another font
   where one lacks a character, combining marks. **Built 2026-12-31**,
   below. The headless server too, later the same day.
3. Typing on Cocoa through macOS's text input (`NSTextInputClient`; decided
   2026-12-15 for mstools); the vidgets' text field, which cut by bytes.
   **Built 2026-12-31**, below.
4. Typing on the other servers. **Built 2026-12-31**, below. X11's fonts:
   **built 2026-12-31**, below. The headless server's:
   **built 2026-12-31**, below.

**Step 1.** `gp_text` for `TEXT` and `WIDTH`; CoreText does the rest,
other fonts included. The other servers' fonts are Latin-1 yet
(`ft_latin1`): `main.c` converts for them, `?` for each character beyond,
and step 2 takes that away. The keystroke queue holds characters, so
backspace erases a whole one. `read` from a window took each event's first
byte and echoed ASCII alone; it now takes and echoes the character, and
`reads(w, i)` still gives i bytes, the rest of a character kept for the
next read. All that is as it was for an Icon 9.5 program.

A string written in pieces that part a character (`writes(w, s[1])`, then
`s[2]`) shows two U+FFFD: each request is text by itself.

Tests: `vm/tests/utext.sh`, run by each server's own script: the widths,
the drawing, keys and backspace, and the same picture from UTF-8 under
Gcon and Latin-1 under Icon 9.5.

**Step 2: SDL and Wayland.** All in `raster/rfont.c`, which lays a line out
(`layout`) and measures or draws the result:

- **Characters are kept as they are met** (`find`), glyphs likewise, no
  longer tables of 256.
- **A fallback for each character the font lacks** (`font_fallback`):
  fontconfig's sorted list for the family (`fontlinux.c`), or CoreText's
  choice and then a few broad fonts (`fontmac.c`). `rfont.c` takes the
  first it can draw from: one stb cannot open, one whose glyph is empty and
  one of colour bitmaps are passed over.
- **Combining marks.** A letter and a mark become the font's own accented
  letter where it has it (`compose.h`, generated by
  `tools/mkcompose.sh` from the UCD); an accented letter it lacks is made
  of its parts, sooner than taken from another font. Any other mark is
  placed by ink: centred on the letter's, moved past what is above or below
  it already, by the font's own gap from the x-height; one through the
  letter stays where it is. `i` and `j` lose their dots. No GPOS anchors.
- **The area touched** now covers marks above the ascent (Cocoa's too).

Not done, by choice: shaping and right to left (needs HarfBuzz or its
like). Found on Haiku: its Noto CJK is a variable font with CFF2 outlines,
which stb_truetype does not read, so its Japanese was boxes; hence FreeType,
next.

Checked: macOS (SDL), Debian (Wayland under Weston, X11), Haiku (SDL, on
screen).

**FreeType off macOS (Sean, 2026-12-31: "a pretty ubiquitous library").**
`raster/rface.h` is what `rfont.c` asks of an outline font (a glyph for a
character, its advance, box, kerning and picture), and the platform's
lookup, which now names a font by `fontfile`: its file, its number in it
and a variable font's axes, not a PostScript name alone. Behind it:

- `rfaceft.c`, the system's FreeType, for the Wayland server and SDL off
  macOS: CFF2, variable fonts at the weight fontconfig gives (Noto CJK's
  default is Thin), Type 1. No hinting, so the measures are as they were
  (`graphics-fontconfig.std` holds). Kerning is still stb_truetype's code:
  FreeType reads the `kern` table, and many fonts have only GPOS.
- `rfacestb.c`, stb_truetype as before, for SDL on macOS.

It costs a user nothing at run time, fontconfig being built on it, and one
package to build (`libfreetype-dev`, which Debian's `libfontconfig-dev`
brings). The headless server still needs only a C compiler, and Cocoa has
CoreText, which does all this and shapes. **SDL on macOS stays on stb**
(Sean asked): that server is built only when named, and would need
Homebrew's FreeType and a search by PostScript name (`index` -1).

**Step 3: typing on Cocoa (2026-12-31).** The view is an
`NSTextInputClient`: a key that may give text goes to macOS's text input,
which answers with characters, with text still being composed, or with a
command, when the key is reported as before. Control characters, arrows and
the like, and keys with Control or Command, never go there.

- **`&meta`.** Option cannot both compose and be `&meta`, and a composed
  character must not carry it (vidgets' text field ignores meta keys). So
  `&meta` is Command, the Mac's own key for vib's meta-s; and still Option
  where nothing is composed: arrows, Return, the mouse.
  `ICONSDL_META=option` is the old way, `command` Command alone. Command
  used to report the bare letter.
- **Composed text** is drawn by the server over the text cursor where one
  shows, else at the window's bottom left, since a program that draws its
  own cursor (vidgets, zone) tells the server nothing of it. A click, a
  Command key or losing the focus ends it, typing what stands.
- **A held letter offers its accents**, the Mac's pop-up (Sean, who leans on
  it in every native window; it was first left off). The letter has gone to
  the program by then, so the accent picked is sent as a backspace and the
  character. macOS then repeats no letter, `j` included, so the canvas
  attribute `keyrepeat=on` (Gcon's own; protocol 10's `KEYREPEAT`) gives
  repeats and no pop-up, to be changed as the program runs: Zed does so,
  the pop-up in vi's insert mode and repeats in the others. Checked with
  real key events: pop-up shown, picked by its digit; repeats when on.
- **An Icon 9.5 program** gets a character beyond Latin-1 as an integer, X's
  Unicode keysym for it, 0x1000000 and the code point (it got the low byte,
  then for a day nothing).
- **`vtext.gcn`** counts its data by `&graphemes` (positions, `MaxChars`,
  backspace, clicks), joins a combining mark to the letter before it, and
  takes a uset as its mask. The IPL's own, `lib/ipl`, is as it was.
- Tests: `vm/tests/typing.gcn` (the text input's methods called by
  `text:` and `mark:` in `ICONSDL_TEST_EVENTS`), `vm/tests/textfield.gcn`.
  Checked once by hand with real key events on the U.S. layout (dead keys,
  Option-s, shortcuts); not yet with an input method.

**Step 4: typing on X11, Wayland and SDL (2026-12-31).** Each server uses
what its platform composes with, and all send a character as `KEYCHAR`:

- **X11**: an input context for each window (`XIM`, `Xutf8LookupString`),
  no new library. Every event goes by `XFilterEvent` first. The locale is the
  user's, else a UTF-8 one, since Xlib's compose table goes by it; if the
  input method `XMODIFIERS` names is not running, Xlib's own. What is being
  composed is the input method's to show (`XIMPreeditNothing`). With no
  input method at all, `XLookupString` as before and Unicode keysyms.
- **Wayland**: xkbcommon's compose tables, for dead keys and Compose. A
  sequence that is none gives nothing, as in X, but a key with no character
  (an arrow) still counts. Control's and Alt's keys compose nothing. Not
  done: `text-input-v3`, which Chinese and Japanese need.
- **SDL**: characters come from `SDL_EVENT_TEXT_INPUT`, other keys and
  Control's and `&meta`'s from the key events, as before. On macOS Option is
  still `&meta` (`SDL_HINT_MAC_OPTION_AS_ALT`), unless Command is.

Tests: `window/text.gcn`, every server; `deadkeys.sh`, run by `x11.sh` and
`wayland.sh` on a US International layout. By hand, real key events: X11
and SDL on Debian (xdotool: dead keys, AltGr, `ĉ`, `я`), SDL on Haiku
(ASCII, arrows, Alt, Control). Not tried: an input method anywhere, and a
real keyboard on Wayland, the headless Weston having none.

**X11's fonts (2026-12-31).** X's core fonts alone, as decided, in
`x11/xfont.c`. A string all Latin-1 goes as it always did, a byte a
character in the font Arizona would choose, so nothing drawn before has
changed. One with more is laid out a character at a time
(`x_layout`), each from the first of:

1. the same font under `iso10646-1` (its XLFD with the last two fields
   changed: Lucida Typewriter, Helvetica, Times, Courier and misc-fixed all
   have one);
2. the font's letter with a mark on it, by ink as in `rfont.c`, the mark
   the font's own if it has it, combining or spacing;
3. another `iso10646-1` bitmap font, the nearest by size, then weight, then
   cell, family and slant (`distance`);
4. `?`.

Fonts are opened as characters ask for them, and what was found is kept.
Scalable fonts are never tried: the X server renders all of one to open it.
Names with an average width of 0 are left out too: Xvfb lists a bold misc-fixed
so, whose glyphs for what it lacks are dotted boxes. `utext.h` is what
`rfont.c` and this share, and `main.c` no longer turns text into Latin-1 for
any server.

**The headless server's fonts (2026-12-31).** `deps/fixed` holds the 18
misc-fixed fonts as X has them, 41,000 glyphs, where it held the first 256
characters of each: 6 MB of BDF, half a megabyte compressed. Every glyph fills its font's
cell, so the tables are a list of characters and the rows (`bdf.h`;
`bdf2c.sh` stops if one does not), and the headless server is
1104 KB, from 233.

The layout written for X11 that morning moved to `raster/textline.c`, which
both now use: X's metrics give a glyph's ink, and here it is found in the
bitmap (`bdfmeasure`). A character a font lacks comes from the nearest of
the others by cell, then face: 6x13B borrows from 6x13. The SDL and Wayland
servers do the same where a program names one of these fonts.

Left out: the double-width Japanese and Korean ones (12x13ja, 18x18ja,
18x18ko), 3 MB more in each server and 13 MB of BDF; so `?` for those, for
Arabic, and beyond U+FFFF.

## Scrolling and the clipboard (agreed by Sean, 2027-01-01); protocol 11

Built the same day: scrolling, in the four servers with windows; the clipboard, in
all four (`vm/tests/window/clipboard.gcn`, `clipboard.sh`). X11 and Wayland stay
among Gcon's servers (Sean agreed, 2027-01-01): they do what the core protocol
offers, as a clipboard is; what needs the desktop's help (input methods on Wayland,
say) is a reason to use SDL's. The editor wants both (`editor/design/design.md`), and
`zone`. Sean scrolls with two fingers on a trackpad. Both are Gcon's alone: an
Icon 9.5 program, and gicon, have neither.

### Scrolling

**What arrives.** Two fingers on a trackpad, a ThinkPad's stick with its middle
button, and a wheel are one kind of event to a program. Cocoa and Wayland give a
distance in pixels, and say of a wheel that it is one; X gives clicks of buttons 4
to 7; SDL gives clicks, or parts of one. Every server drops them today. The
system has already turned the direction to the user's taste, and on a Mac the
glide after the fingers lift is more of the same events: both are to be kept as
they come.

**What a program sees.** Four events, as a mouse's are, with `&x`, `&y` the
pointer and the modifiers as ever:

    &scrollup  &scrolldown  &scrollleft  &scrollright      -11 to -14

Each is one step. How long a step is, the program says, by a canvas attribute:

    WAttrib(w, "scroll=18")     an event for each 18 pixels of travel
    WAttrib(w, "scroll=off")    none: as it opens

- **Off at first**, so that no program now written gets an event it does not know.
- **A program of lines** makes the step its line's height, and an event is a line.
  One that moves a picture makes it small.
- **A click of a wheel is three steps**, as it is three lines elsewhere.
- No event carries an amount, so the event list (three values to an event,
  `Pending`) stays as it is. The alternative, one event `&scroll` with its distance
  in two more keywords, has nowhere in that list to put it.

**In the protocol.** `SCROLL` (42): `u32 id, i32 step`; an event of kind 11, its
code 1 to 4. A server's platform layer gives the distance (`PL_SCROLL`, in pixels or
in steps), and the reader they share (`main.c`, `travelled`) makes whole steps of it,
the remainder kept until the direction changes. The step is the canvas's, with a
window or without.

**Cost.** Some 20 lines in each server, as much again in gcon-vm, the keywords.
Tested by `vm/tests/window/scroll.gcn` under each, and on X11 with a wheel's own
buttons (XTest). Wayland's own axis events have been compiled and not yet felt: the
headless Weston has no pointer.
In the editor an event moves the view a line, and the cursor only if it would leave
it, as Ctrl-E and Ctrl-Y. Those waiting are taken together before anything is drawn,
so a fast flick costs one page for each showing, 11 ms (50 rows by 160),
not one for each line: it cannot fall behind. That is inside a 60 Hz frame (16.7
ms) and not a 120 Hz one (8.3). If it looks rough, the rows that only moved can be
copied in the frame, and the new ones alone drawn; not before it is seen to be wanted.
It moves by whole lines, not by pixels: a grid of cells has nothing between.

### The clipboard

**What a program sees.** One function, in the manner of `Fg`:

    Clipboard(W)        the clipboard's text, as UTF-8; fails if it has none
    Clipboard(W, s)     s put there; fails if it cannot be

Text alone. Line ends are left as they come. It needs a window, for X's and
Wayland's clipboards belong to one; on a hidden canvas it fails.

**In the protocol.** `SETCLIP` (43) **reply**: `u32 id, str s`, and `GETCLIP` (44)
**reply**: `u32 id`, giving `i32 ok, str s`.

**Cost**, uneven:

| Server | Put | Get | Lines, about |
|---|---|---|---|
| Cocoa | `NSPasteboard` | the same | 20 |
| SDL | `SDL_SetClipboardText` | `SDL_GetClipboardText` | 10 |
| X11 | own `CLIPBOARD`, and answer whoever asks | ask, and wait for the owner | 150 |
| Wayland | a data source, and write to whoever asks | a pipe from the owner | 120 |

- On X and Wayland the text stays with the program that put it there: others ask it
  for the text each time, and it is gone when the program ends, unless the desktop
  keeps a copy. That is so of every program there.
- So the server must answer though its program computes, sleeps or waits for something
  else: the reader, before it waits for a request, calls `pl_serve`, which waits for
  the display too while the text is ours, and only then. X programs of old did not,
  and a busy one hung whoever pasted from it.
- There, getting is a wait for another program, which may be stuck: a second,
  then it fails. A program that asks for what it put there itself is answered
  from the server's own copy, with no wait.
- Large texts go in pieces on X (`INCR`), both ways.
- Wayland lets a window put or get only while it has the keys, and, to put, after
  a key or a press: always so when it is a key that asks.
- A put that Wayland refuses, it refuses without a word: the compositor tells the
  window with the keys of each new selection, and one not told of was refused.
- X's other selection (what is selected, put by the middle button) is left out.

**In the editor** (built): the register `+`, as vim's: `"+y`, `"+p`. And Command-C and
Command-V, which vi has no use for, Command-V in insert mode too, where the text
goes in whole. `y` and `p` alone stay the editor's own.

### Tests

`ICONSDL_TEST_EVENTS` gains `scroll:DX:DY:X:Y`, in pixels, for `window.sh` and the
editor's. Under it the Cocoa server uses a pasteboard of its own, so that no test
touches the user's; the others' too keep apart. Between programs it is tested by
`vm/tests/clipboard.sh`, which `x11.sh` and `wayland.sh` run: two of Gcon's, and one
with `xclip` or `wl-clipboard` where found. The headless Weston has no keyboard, so
Wayland's is under a headless Sway, `wtype` typing.

### Order

Scrolling first: it is small, the same everywhere, and wanted. Then the clipboard on
Cocoa and SDL, then X11, then Wayland.

## The pointer's motion, and a window closed while waited for (built 2027-01-01)

For the editor's pop-ups (approved by Sean, 2027-01-01). Every server sent the
pointer's motion already, and gcon-vm dropped it unless a button was down. With the
attribute `motion=on`, off unless asked for, it is the event `&motion` (-15), `&x` and
`&y` its place; of those waiting at the end of a window's list there is one, the last.
No change to the protocol. A `.icn` program has neither, as with `scroll`. Nothing tells
that the pointer has left the window. `vm/tests/window/motion.gcn`.

`wait` raised error 141 itself when the user closed a window it waited for, so that in
`link chan` the error came up in whichever task was running. Such a window is now ready,
as a file at its end is, and the error is the next `Event`'s, `Active`'s or `Pending`'s.
`vm/tests/window/waitclose.gcn`.
