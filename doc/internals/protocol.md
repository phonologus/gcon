# The Gcon graphics protocol

Between a client (gcon-vm, which owns Icon's graphics semantics) and a
display server (gcon-graphics, which owns windows, canvases and drawing).
Modelled on Plan 9's draw(3): binary messages, objects named by ids the
client chooses, drawing requests without replies. The rules behind it
are in Gcon's design notes (`design/design.md`, "Graphics: a separate
display server", and `graphics/design/design.md`).

Another display server can take gcon-graphics's place: it speaks this
protocol on the socket it is given, and `GCONGRAPHICS` names it (`gcon
help environment`).

Version 11. Everything here is implemented unless marked *(later)*.

## Transport and framing

A stream socket: by default a socketpair, the client starting the
server as its child with the socket as a file descriptor named on the
command line (`gcon-graphics -fd N`).

Every message, either way, is

```
u32 length      bytes that follow (opcode and body)
u8  opcode
... body
```

Integers are little-endian: `u8`, `u32`, `i32`, `u64`, `i64`; `f64` is
an IEEE double. A string `str` is `u32 n` and n bytes (UTF-8 or bytes;
no terminator). A reply has the opcode of its request.

Requests are handled in order. Only those marked **reply** have one,
sent before the next request is read, so the client can pipeline every
other request and must read exactly one reply after each request that
has one. The client buffers requests and sends them when it needs a
reply, when it waits (`WAIT`), when it flushes, and when it exits.

A request that cannot be carried out (an unknown id, a malformed
message) is a protocol error: the server writes a message to its
standard error and exits. Everything that can fail in Icon terms is
either decided by the client or is a request with a reply.

## Objects

The client names objects with u32 ids, never 0, unique per kind while in
use:

- **canvas**: a picture in the server's memory (an RGBA image at an
  integer scale) and, unless hidden, the window that shows it. Icon's
  window state.
- **gc**: a graphics context, the drawing state a drawing request uses
  (colours, drawop, line and fill style, pattern, clipping). Icon's
  context holds more (font, dx, dy, leading, gamma); the client keeps
  that and sends the gc whenever the parts the server uses change.
- **font**: an opened font.

## Requests

### Connection

`HELLO` (0) **reply**: `u32 version`. Reply: `u32 version` (the
server's), `u32 ok` (1 if it speaks the client's version), `u32 display`
(1 if it can show windows: the X11 server's display opens, the Cocoa
server has a screen; 0 for the headless server). First on every
connection. A client that finds no display where it wanted one may use
another server instead: gcon-vm runs the headless one, so that hidden
canvases work. This is version 11 (version 10 lacked `SCROLL`, `SETCLIP`, `GETCLIP` and `NOP`; version 9 lacked `KEYREPEAT`; version 8's `TEXT` and `WIDTH` took Latin-1; version 7 lacked `SCALE`; version 6 lacked `FREEGC`; version 5 lacked `found` in `FONT`'s
reply; version 4 lacked `antialias` in `GC`;
version 3 lacked `display`; version 2
had `ENCODE` and `DECODE`, the server's image files, which are now the
client's; version 1 lacked `ICON`).

### Canvases and windows

`CANVAS` (1) **reply**: `u32 id, i32 x, i32 y, i32 w, i32 h, u32 bg,
i32 state, u32 resizable, str title`. Makes a canvas of w × h logical
pixels filled with bg (0xRRGGBB) and, unless state is hidden, a window
showing it. x, y: the window's position, or `NOPOS` (-2147483648) for
the system's choice. state: 0 normal, 1 iconic, 2 maximal, 3 hidden.
Reply: `i32 ok, i32 scale` (the canvas's pixels per logical pixel).

`FREE` (2): `u32 id`. Closes the canvas's window and frees the canvas.

`RESIZE` (3): `u32 id, i32 w, i32 h, u32 bg`. Gives the canvas a new
size, keeping what fits and filling the rest with bg.

### Windows

Each names a canvas; on a hidden canvas (no window) they do nothing,
and those with replies answer as for a window that cannot.

`TITLE` (22): `u32 id, str title`.

`GEOMETRY` (23): `u32 id, i32 x, i32 y, i32 w, i32 h`. Moves the window
(x, y may be `NOPOS`) and, unless w is 0, resizes it. The canvas is
resized separately (`RESIZE`).

`STATE` (24): `u32 id, i32 state` (as `CANVAS`). Hidden withdraws the
window, keeping it for a later state (gcon-vm sends it for `canvas=hidden`);
every server must take it down.

`MAP` (25) **reply**: `u32 id, i32 x, i32 y, i32 state, u8 resizable,
str title`. Gives a hidden canvas a window (the canvas keeps its scale).
Reply: `i32 ok`.

`RESIZABLE` (26): `u32 id, u8 on`.

`POSITION` (27) **reply**: `u32 id`. Reply: `i32 ok, i32 x, i32 y`.

`RAISE` (28), `LOWER` (29): `u32 id`.

`CURSOR` (30): `u32 id, i32 shape` (SDL's system cursors, as
`sdlgfx.h`'s `PLC_*`).

`WARP` (31): `u32 id, i32 x, i32 y`: moves the pointer.

`BEEP` (32): `i32 volume` (no canvas).

`DISPLAYSIZE` (33) **reply**: `u32 id`. Reply: `i32 w, i32 h`.

`GLOBALMOUSE` (34) **reply**: no body. Reply: `i32 ok, i32 x, i32 y`,
the pointer on the screen.

`OVERLAY` (35): `u32 id, i32 x, y, w, h, u32 rgb`: shows a rectangle
over the window without drawing it on the canvas (the text cursor);
the next showing of that area removes it.

### Graphics contexts

`GC` (4): `u32 id, u32 fg, u32 bg, u8 drawop, u8 reverse, i32
linewidth, u8 linestyle, u8 fillstyle, u8 antialias, i32 clipx, i32
clipy, i32 clipw, i32 cliph, i32 patw, i32 path, u8 pattern[patw *
path]`. Defines or redefines gc id. drawop is X's GC function (0 clear
... 15 set; 3 copy); reverse: drawop=reverse (xor with fg ^ bg).
linestyle 0 solid, 1 dashed, 2 striped; fillstyle 0 solid, 2 masked, 3
textured. antialias 1: shapes and text drawn in copy mode without a
pattern are smoothed where the server can (gcon's `antialias`
attribute); the other drawops and patterns keep X's covered-or-not
pixels, and a server that cannot (X11's) ignores it. clipw < 0: no
clipping. Pattern cells nonzero where set; patw 0: none.

`FREEGC` (39): `u32 id`. Frees gc id, defined by `GC`: gcon-vm sends it
when it frees the context, once no window value holds it.

### Drawing

Each names a canvas and a gc; coordinates are logical pixels, origin top
left. None has a reply.

`POINTS` (5), `LINES` (6) (a polyline), `FILLPOLY` (7): `u32 canvas,
u32 gc, u32 n, i32 xy[2n]`.

`SEGMENTS` (8): `u32 canvas, u32 gc, u32 n, i32 xyxy[4n]`.

`RECTS` (9), `FILLRECTS` (10): `u32 canvas, u32 gc, u32 n, i32
xywh[4n]`.

`ARCS` (11): `u32 canvas, u32 gc, u8 fill, u32 n`, then n times `i32 x,
y, w, h, f64 start, f64 extent` (radians, as Icon's).

`ERASE` (12): `u32 canvas, u32 gc, i32 x, y, w, h`: fill with the gc's
bg.

`COPY` (13): `u32 src, u32 dst, u32 gc, i32 x, y, w, h, x2, y2`.

`SCALE` (40): `u32 src, u32 dst, u32 gc, i32 x, y, w, h, x2, y2, w2,
h2`. Draws the region x, y, w, h of src into the region x2, y2, w2, h2
of dst, scaled (`ScaleArea`, Gcon's): each axis area-averaged where it
shrinks, bilinear between pixel centres where it grows (the edge
pixels held), exact where unchanged. Source pixels off src read as
the gc's bg. Only the destination's pixels on dst are computed. Done in
the protocol reader, by `cv_read` and `cv_write`, so every server
scales alike.

`WRITE` (14): `u32 canvas, u32 gc, i32 x, y, w, h, u32 px[w*h], u8
opaque[w*h]`: pixels 0xRRGGBB, drawn where opaque is nonzero.

### Reading

`READ` (15) **reply**: `u32 canvas, i32 x, y, w, h, u32 bg`. Reply:
`u32 px[w*h]`, 0xRRGGBB; pixels outside the canvas read as bg.

### Colours

`COLOR` (16) **reply**: `str name`. An X colour name. Reply: `i32 ok,
i32 r, i32 g, i32 b` (8 bits each). Icon's own colour grammar is
the client's; the server knows only X's names.

### Showing and events

`WAIT` (17) **reply**: `i32 timeout` (milliseconds; -1 for ever).
Shows what has changed on every canvas's window, then waits until an
event arrives or the time-out passes (0: does not wait), and replies
with the events that have arrived: `u32 n`, then n times `u32 canvas,
i32 kind, i64 code, i32 x, i32 y, i64 mods, u64 ms`. Kinds, as the
platform layer gives them (X conventions): 1 a key giving a character
(code, its code point), 2 a key giving an X keysym (code), 3 button press (code 1, 2,
3), 4 button release, 5 motion (code: button mask), 6 resize (x, y the
new size), 7 move (x, y the new position), 8 expose, 9 state (code 0
normal, 1 iconic, 2 maximal), 10 close (the user closed the window),
11 scrolled a step (code 1 up, 2 down, 3 left, 4 right), if `SCROLL` asked.
mods: X modifier masks. ms: the time in milliseconds. If the client
closes the connection while the server waits (killed while waiting for
an event, say), the server exits. Any request ends the wait, as the
time-out does: the reply comes at once, perhaps with no events, and the
request is then done.

`NOP` (45): nothing. A client waiting for a file or a process as well as
for events watches the socket and them together; if one of them is first
it sends `NOP`, then reads `WAIT`'s reply. If the two cross, the reply was
on its way and `NOP` does nothing. No event is lost.

The client sends `WAIT 0` periodically while a program draws without
pausing, so windows are shown and events collected.

`SHOW` (18): `u8 full`. Shows what has changed (everything if full)
without collecting events: `WFlush`, `WSync`.

### Fonts and text

`FONT` (19) **reply**: `u32 id, str family, u8 bold, u8 italic, i32
size`. Opens a font: family is one of Icon's portable families (`mono`,
`typewriter`, `sans`, `serif`), X's default `fixed`, or a name the
platform's font lookup knows (or, size 0, a name that is no Icon font
name: an X font name); size in pixels. Reply: `i32 ok, i32 ascent, i32
descent, i32 maxwidth, str found`: found names the font the server
found, as `Font` and `WAttrib("font")` report it, and as a later FONT
finds it again (an X font name, `Menlo Regular,12`, `6x13`).

`TEXT` (20): `u32 canvas, u32 gc, u32 font, i32 x, i32 y, u8 image, str
s`. Draws s with its baseline at y. s is always valid UTF-8, here and in
`WIDTH`: the client converts an Icon 9.5 program's Latin-1, and gives
U+FFFD for each byte that is not UTF-8. A server draws `?`, or a box,
for a character none of its fonts holds. image 1: the
text's cell is first filled with the gc's bg (X's XDrawImageString, for
`write` to a window); 0: only the glyphs (`DrawString`).

`WIDTH` (21) **reply**: `u32 font, str s`. Reply: `i32 width`, of s as
`TEXT` would draw it (shaped, so not always the sum of its characters'
widths).

### Image files and icons

Image files are the client's entirely: it reads and writes them, and
encodes and decodes them (GIF, PNG, JPEG, BMP and QOI), with `READ` and
`WRITE` for the pixels. A server only draws. Numbers 36 and 37 are
reserved: version 2's `ENCODE` and `DECODE`, by which the server
encoded and decoded the formats other than GIF.

`SCROLL` (42): `u32 id, i32 step`. Scrolling over the canvas's window gives an
event (kind 11) for each step pixels; 0, as it opens: none. It holds for the
canvas, with a window or without. The server keeps what is short of a step until
the direction changes; a wheel's click is three steps.

`SETCLIP` (43) **reply**: `u32 id, str s`. Puts s, UTF-8, on the system's
clipboard. Reply: `u32 ok`. `GETCLIP` (44) **reply**: `u32 id`. Reply: `u32 ok,
str s`, the text there; ok 0 if there is none. Both are 0 for a canvas without a
window.

`KEYREPEAT` (41): `u32 id, u8 on`. on 1: a letter held down in the window
repeats; 0, as it opens: where the system offers a held letter's accents
instead (macOS), it may, the one picked sent as a backspace and the
character. Servers elsewhere ignore it.

`ICON` (38): `u32 canvas, i32 w, i32 h, u32 px[w*h]`, 0xAARRGGBB. Makes
the image the canvas's window's icon (on macOS, the application's Dock
icon); nothing for a canvas without a window.
