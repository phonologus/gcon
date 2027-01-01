# Graphics

The graphics functions, keywords and window attributes. Their entries
are the text of *Graphics Programming in Icon*, by Ralph E. Griswold,
Clinton L. Jeffery and Gregg M. Townsend (Appendixes E, F and G), which
its authors placed in the public domain, with **Icon 9.5:** and
**Gcon:** paragraphs where Icon 9.5 or Gcon differs, as in the rest of
the [reference](index.md). The book lists no errors for the graphics
functions; the tables of errors here are Gcon's, which raises iconx's.
[Graphics](../graphics.md) describes Gcon's display server, fonts and
images; the IPL's `graphics` module (`link graphics`) adds procedures
on top of these, such as `WOpen`.

The book explains its notation so:

For graphics procedures, the type notation is extended in several ways.
The following identifiers have meanings as indicated:

| Identifier | Type | Meaning |
|---|---|---|
| x, y | integer | coordinate location |
| w, h | integer | width and height |
| theta | real | angle (measured in radians) |
| alpha | real | angle (measured in radians) |
| k | string or integer | color specification |

Either or both of w and h can be negative to indicate a rectangle that
extends leftward or upward from its given coordinates. A color
specification is either an integer obtained from NewColor() or a string
having one of these forms:

```
[lightness] [saturation] [hue[ish]] hue
red,green,blue
#hexdigits
system-dependent-color-name
```

Any window argument named W can be omitted, in which case the subject
window, &window, is used. Note that this is not the same as a default
argument: to use the subject window, the argument is omitted entirely,
not replaced by a null argument.

The notation "......" in an argument list indicates that additional
argument sets can be provided, producing the same effect as multiple
calls. The optional window argument, W, is not repeated in these
additional argument sets.

**Gcon:** a drawing function produces the window. The errors common to
all: 140 if there is no window (&window is &null and none is given);
142 if the window has been closed; 145 for an attribute that does not
exist; 146 if a function that takes coordinates in groups is given an
incomplete group. Coordinates are pixels from (0, 0) at the top left,
relative to the window's dx and dy; the three numbers of
"red,green,blue" are from 0 to 65535. (WinButton(), WinColorDialog()
and the other Win functions of Icon 9.5 on Windows are not provided.)

## Opening a window

`open(s, "g", attribute, ...)` opens a window labelled `s`, with the
attributes given as strings `"name=value"`; mode `"x"` is the same. It
does not set `&window` (the IPL's `WOpen` does). A window with
`canvas=hidden` is never shown, and needs no display: the examples below
use one.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=100,80") | stop("no window")
   write(image(w), " ", type(w), " ", WAttrib(w, "size"))
   close(w)
end
```

Output:

```
window_1:1(demo) window 100,80
```

## Window attributes

Window attributes describe and control various characteristics of a
window. Some attributes are fixed and can only be read; others can be
set only when the window is opened. Most can be changed at any time.

There are two classes of attributes: canvas attributes and graphics
context attributes. In general, canvas attributes relate to aspects of
the window itself, while graphics context attributes affect drawing
operations. Alternate graphics contexts, each with its own set of
graphics context attributes, are created by Clone(). Canvas attributes,
however, are shared by all clones of a window.

Initial attribute settings can be passed as arguments to WOpen() or
Clone(). For an existing window, attributes can be read or written by
calling WAttrib(). In case of duplicate attributes, the last one
applies. Specific procedures also exist for reading or writing certain
attributes; these are noted in the See also sections of the individual
attribute descriptions.

In the tables that follow, the letter R indicates attributes that can
be read by WAttrib() and the letter W indicates attributes that can be
written - either initially or by calling WAttrib(). Writable graphics
context attributes also can be set by Clone().

**Gcon:** initial settings can be given to `open(s, "g", ...)` as they
are to WOpen().

### Canvas attributes

The following attributes are associated with a canvas and shared by all
windows that reference that canvas.

| Usage | Canvas Attribute | Interpretation |
|---|---|---|
| R, W | label | window label (title) |
| R, W | pos, posx, posy | window position on screen |
| R, W | resize | user resizing flag |
| R, W | size, height, width | window size, in pixels |
| R, W | rows, columns | window size, in characters |
| W | image | initial canvas contents |
| R, W | canvas | window visibility state |
| W | iconpos | icon position |
| R, W | iconlabel | icon label |
| R, W | iconimage | icon image |
| R, W | echo | character echoing flag |
| R, W | cursor | text cursor visibility flag |
| R, W | x, y | cursor location, in pixels |
| R, W | row, col | cursor location, in characters |
| R, W | pointer | pointer (mouse) shape |
| R, W | pointerx, pointery | pointer location, in pixels |
| R, W | pointerrow, pointercol | pointer location, in characters |
| R, W | display | device on which the window appears |
| R | depth | display depth, in bits |
| R | displayheight | display height, in pixels |
| R | displaywidth | display width, in pixels |

### Graphics context attributes

The following attributes are associated with graphics contexts.

| Usage | Graphics Attribute | Interpretation |
|---|---|---|
| R, W | fg | foreground color |
| R, W | bg | background color |
| R, W | reverse | color reversal flag |
| R, W | drawop | drawing operation |
| R, W | gamma | color correction factor |
| R, W | font | text font |
| R | fheight, fwidth | maximum character size |
| R | ascent, descent | dimensions from baseline |
| R, W | leading | vertical advancement |
| R, W | linewidth | line width |
| R, W | linestyle | line style |
| R, W | fillstyle | fill style |
| R, W | pattern | fill pattern |
| R, W | clipx, clipy | clipping rectangle position |
| R, W | clipw, cliph | clipping rectangle extent |
| R, W | dx, dy | output translation |

**Icon 9.5:** there are also windowlabel (the label, as label), geometry
(size and position together, "wxh+x+y"), lines (as rows), iconic (sets
canvas), visual (read only: the display's visual), and ceol (a flag,
"on" or "off"); and drawop takes, besides "copy" and "reverse", the X
operations "and", "andInverted", "andReverse", "clear",
"copyInverted", "equiv", "invert", "nand", "noop", "nor", "or",
"orInverted", "orReverse", "set" and "xor". **Gcon:** antialias, a
graphics context attribute, is "on"
(the default; `GCONANTIALIAS=off` makes it "off") to smooth the edges of
shapes and text drawn in copy mode without a pattern, where the display
server can, and "off" for X's covered-or-not pixels; and
[keyrepeat](#keyrepeat), [motion](#motion) and [scroll](#scroll), canvas attributes.

### ascent

```
ascent                                  text font ascent
```

The read-only graphics context attribute ascent gives the distance, in pixels, that the current text font extends above the baseline.

**See also:** descent and fheight

### bg

```
bg                                      background color
```

The graphics context attribute bg specifies current background color.

**Initial value:** "white"

**See also:** fg, drawop, gamma, reverse, and Bg()

### canvas

```
canvas                                  window visibility
```

The canvas attribute canvas specifies the window visibility.

**Values:** "hidden", "iconic", "normal", "maximal"

**Initial value:** "normal"

**See also:** Lower() and Raise()

### cliph

```
cliph                                   height of clipping region
```

The graphics context attribute cliph specifies the height of the clipping region.

**Initial value:** &null (clipping disabled)

**See also:** clipw, clipx, clipy, and Clip()

### clipw

```
clipw                                   width of clipping region
```

The graphics context attribute clipw specifies the width of the clipping region.

**Initial value:** &null (clipping disabled)

**See also:** cliph, clipx, clipy, and Clip()

### clipx

```
clipx                                   x-coordinate of clipping region
```

The graphics context attribute clipx specifies the left edge of the clipping region.

**Initial value:** &null (clipping disabled)

**See also:** cliph, clipw, clipy, and Clip()

### clipy

```
clipy                                   y-coordinate of clipping region
```

The graphics context attribute clipy specifies the top edge of the clipping region.

**Initial value:** &null (clipping disabled)

**See also:** cliph, clipw, clipx, and Clip()

### col

```
col                                     text cursor column
```

The canvas attribute col specifies the horizontal position of the text cursor, measured in characters.

**See also:** cursor, row, x, and y

### columns

```
columns                                 window width in characters
```

The canvas attribute columns specifies the number of text columns available using the current font.

**Initial value:** 80

**See also:** rows and width

### cursor

```
cursor                                  text cursor visibility flag
```

The canvas attribute cursor specifies whether the text cursor is actually visible on the screen. The text cursor appears only when the program is blocked waiting for input.

**Values:** "on", "off"

**Initial value:** "off"

**See also:** col, echo, row, x, and y

### depth

```
depth                                   number of bits per pixel
```

The read-only canvas attribute depth gives the number of bits allocated to each pixel by the graphics system.

### descent

```
descent                                 text font descent
```

The read-only graphics context attribute descent gives the distance, in pixels, that the current text font extends below the baseline.

**See also:** ascent and fheight

### display

```
display                                 name of display screen
```

The canvas attribute display specifies the particular monitor on which the window appears. It cannot be changed after the window is opened.

### displayheight

```
displayheight                           height of display screen
```

The read-only canvas attribute displayheight gives the height in pixels of the display screen on which the window is placed.

**See also:** displaywidth

### displaywidth

```
displaywidth                            width of display screen
```

The read-only canvas attribute displaywidth gives the width in pixels of the display screen on which the window is placed.

**See also:** displayheight

### drawop

```
drawop                                  drawing mode
```

The graphics context attribute drawop specifies the way in which newly drawn pixels are combined with the pixels that are already in a window.

**Values:** "copy", "reverse"

**Initial value:** "copy"

**See also:** bg, fg, and reverse

### dx

```
dx                                      horizontal translation
```

The graphics context attribute dx specifies a horizontal offset that is added to the x value of every coordinate pair before interpretation.

**Initial value:** 0

**See also:** dy

### dy

```
dy                                      vertical translation
```

The graphics context attribute dy specifies a vertical offset that is added to the y value of every coordinate pair before interpretation.

**Initial value:** 0

**See also:** dx

### echo

```
echo                                    character echoing flag
```

The canvas attribute echo specifies whether keyboard characters read by WRead() and WReads() are echoed in the window. When echoing is enabled, the characters are echoed at the text cursor position.

**Values:** "on", "off"

**Initial value:** "on"

**See also:** cursor, WRead(), and WReads()

### fg

```
fg                                      foreground color
```

The graphics context attribute fg specifies the current foreground color.

**Initial value:** "black"

**See also:** bg, drawop, gamma, reverse, and Fg()

### fheight

```
fheight                                 text font height
```

The read-only graphics context attribute fheight gives the overall height of the current text font.

**See also:** ascent, descent, fwidth, and leading

### fillstyle

```
fillstyle                               area filling style
```

The graphics context attribute fillstyle specifies whether a pattern is to be used when drawing. The fill style affects lines and text as well as solid figures. The pattern itself is set by the pattern attribute.

**Values:** "solid", "textured", "masked"

**Initial value:** "solid"

**See also:** linestyle and pattern

### font

```
font                                    text font name
```

The graphics context attribute font specifies the current text font.

**Initial value:** "fixed"

**See also:** Font()

### fwidth

```
fwidth                                  text font width
```

The read-only graphics context attribute fwidth gives the width of the widest character of the current text font.

**See also:** fheight

### gamma

```
gamma                                   color correction factor
```

The graphics context attribute gamma specifies the amount of color correction applied when converting between Icon color specifications and those of the underlying graphics system. A value of 1.0 results in no color correction. Larger values produce lighter, less saturated colors.

**Values:** real values greater than zero

**Initial value:** system dependent

**See also:** fg and bg

### height

```
height                                  window height in pixels
```

The canvas attribute height specifies the height of the window.

**Initial value:** enough for 12 lines of text

**See also:** rows, size, and width

### iconimage

```
iconimage                               window image when iconified
```

The canvas attribute iconimage names a file containing an image to be used as the representation of the window when iconified.

**Initial value:** ""

**See also:** iconlabel, iconpos, and image

### iconlabel

```
iconlabel                               window label when iconified
```

The canvas attribute iconlabel specifies a label to be used as the representation of the window when iconified.

**Initial value:** initial value of label attribute

**See also:** iconimage, iconpos, and label

### iconpos

```
iconpos                                 window position when iconified
```

The write-only canvas attribute iconpos specifies the location of the iconified window as a string containing comma-separated x- and y-coordinates.

**See also:** iconimage and iconlabel

### image

```
image                                   source of window contents
```

The write-only canvas attribute image names a file containing an image to be used as the initial contents of a window when it is opened.

**See also:** iconimage

### keyrepeat

```
keyrepeat                               held letters repeat
```

**Gcon:** the canvas attribute keyrepeat says what a letter held down does on macOS under the Cocoa server. "off", the pop-up of its accents is offered, as in other Mac programs, and it does not repeat; the accent picked arrives as a backspace ("\b") and the accented letter. "on", it repeats, as suits a program whose letters are commands. It can be changed at any time: an editor may set it on for its commands and off while text is typed. Elsewhere held keys repeat whatever it says.

**Values:** "on", "off"

**Initial value:** "off"

### label

```
label                                   window label
```

The canvas attribute label specifies a title used to identify the window.

**Initial value:** ""

**See also:** iconlabel

### leading

```
leading                                 text line advancement
```

The graphics context attribute leading specifies the vertical spacing of successive lines of text written in a window.

**Initial value:** font height

**See also:** fheight

### linestyle

```
linestyle                               line style
```

The graphics context attribute linestyle specifies the form of drawn lines.

**Values:** "solid", "dashed", "striped"

**Initial value:** "solid"

**See also:** fillstyle and linewidth

### linewidth

```
linewidth                               line width
```

The graphics context attribute linewidth specifies the width of drawn lines.

**Initial value:** 1

**See also:** linestyle

### motion

```
motion                                  events as the pointer moves
```

**Gcon:** the canvas attribute motion says whether the event &motion is given when the pointer moves over the window with no button down. With a button down its motion is &ldrag, &mdrag or &rdrag, as always. Motions that wait to be read are one, the last, so that a program is never behind the pointer. Nothing tells that the pointer has left the window.

**Values:** "on", "off"

**Initial value:** "off"

**See also:** &motion, pointerx and pointery

### pattern

```
pattern                                 filling pattern specification
```

The graphics context attribute pattern specifies the particular pattern to be used for drawing when the fillstyle attribute is set to "textured" or "masked".

**Values:** "black", "verydark", "darkgray", "gray", "lightgray", "verylight", "white", "vertical", "diagonal", "horizontal", "grid", "trellis", "checkers", "grains", "scales", "waves", "width,#hexdigits"

**Initial value:** "black"

**See also:** fillstyle and Pattern()

### pointer

```
pointer                                 shape of mouse indicator
```

The canvas attribute pointer specifies the shape of the figure that represents the mouse position.

**Values:** system dependent

**Initial value:** system dependent

**See also:** pointercol, pointerrow, pointerx, and pointery

### pointercol

```
pointercol                              mouse location column
```

The canvas attribute pointercol gives the horizontal position of the mouse in terms of text columns.

**See also:** pointer, pointerrow, pointerx, and pointery

### pointerrow

```
pointerrow                              mouse location row
```

The canvas attribute pointerrow gives the vertical position of the mouse in terms of text lines.

**See also:** pointer, pointercol, pointerx, and pointery

### pointerx

```
pointerx                                mouse location x-coordinate
```

The canvas attribute pointerx specifies the horizontal position of the mouse in pixels.

**See also:** pointer, pointercol, pointerrow, and pointery

### pointery

```
pointery                                mouse location y-coordinate
```

The canvas attribute pointery specifies the vertical position of the mouse in pixels.

**See also:** pointer, pointercol, pointerrow, and pointerx

### pos

```
pos                                     position of window on display screen
```

The canvas attribute pos specifies the window position as a string containing comma-separated x- and y-coordinates. Attempts to read or write the position fail if the canvas is hidden.

**Gcon:** a hidden canvas keeps a position given it, and the window is shown there (`canvas=normal`); reading it gives that position, and fails only if none was given. (Arizona's Icon accepts the position and ignores it: its hidden canvas has no window to place.)

**See also:** posx and posy

### posx

```
posx                                    x-coordinate of window position
```

The canvas attribute posx specifies the horizontal window position. Attempts to read or write the position fail if the canvas is hidden.

**Gcon:** a hidden canvas keeps a position given it, and the window is shown there (`canvas=normal`); reading it gives that position, and fails only if none was given. (Arizona's Icon accepts the position and ignores it: its hidden canvas has no window to place.)

**See also:** pos and posy

### posy

```
posy                                    y-coordinate of window position
```

The canvas attribute posy specifies the vertical window position. Attempts to read or write the position fail if the canvas is hidden.

**Gcon:** a hidden canvas keeps a position given it, and the window is shown there (`canvas=normal`); reading it gives that position, and fails only if none was given. (Arizona's Icon accepts the position and ignores it: its hidden canvas has no window to place.)

**See also:** pos and posx

### resize

```
resize                                  user resizing flag
```

The canvas attribute resize specifies whether the user is allowed to resize the window by interaction with the graphics system.

**Values:** "on", "off"

**Initial value:** "off"

### reverse

```
reverse                                 color reversal flag
```

The graphics context attribute reverse interchanges the foreground and background colors when it is changed from "off" to "on" or from "on" to "off".

**Values:** "on", "off"

**Initial value:** "off"

**See also:** bg, fg, and drawop

### row

```
row                                     text cursor row
```

The canvas attribute row specifies the vertical position of the text cursor, measured in characters.

**See also:** col, cursor, x, and y

### rows

```
rows                                    window height in characters
```

The canvas attribute rows specifies the number of text lines available using the current font.

**Initial value:** 12

**See also:** columns and height

### scroll

```
scroll                                  scrolling events, and their step
```

**Gcon:** the canvas attribute scroll says how many pixels of scrolling, by two fingers on a trackpad or by a wheel, make one event: &scrollup, &scrolldown, &scrollleft or &scrollright. A program that shows lines sets it to a line's height, and an event is a line; one that moves a picture sets it small. A click of a wheel is three steps, whatever their length. The direction is as the user has set it in the system, and on macOS the glide after the fingers are lifted is more of the same events. Several can be waiting: a program that draws much for each does well to take them all first ([Pending](#pending)). "off", there are none.

**Values:** integers from 1 to 10000, "off"

**Initial value:** "off"

**See also:** [&scrolldown](#scrolldown)

### size

```
size                                    window size in pixels
```

The canvas attribute size specifies the window size as a string containing comma-separated width and height values.

**Initial value:** enough for 12 lines of 80-column text

**See also:** columns, height, rows, and width

### width

```
width                                   window width in pixels
```

The canvas attribute width specifies the width of the window.

**Initial value:** enough for 80 columns of text

**See also:** columns, height, and size

### x

```
x                                       text cursor x-coordinate
```

The canvas attribute x specifies the horizontal position of the text cursor, measured in pixels.

**See also:** col, cursor, row, and y

### y

```
y                                       text cursor y-coordinate
```

The canvas attribute y specifies the vertical position of the text cursor, measured in pixels.

**See also:** col, cursor, row, and x

## Active

```
Active() : W                            produce active window
```

Active() returns a window that has one or more events pending, waiting if necessary. Successive calls avoid window starvation by checking the open windows in a different order each time. Active() fails if no window is open.

```gcon
procedure main()
   w := Active()
   write("an event in ", image(w))
end
```

This example is only translated: it waits for the user.

**See also:** [Pending()](#pending)

## Alert

```
Alert(W) : W                            alert user
```

Alert() produces a beep or other signal to attract attention.

| Error | |
|---|---|
| 101 | i not integer |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   write(image(Alert(w)))
end
```

Output:

```
window_1:1(demo)
```

## Bg

```
Bg(W, k1) : k2                          set or query background color
```

Bg() returns the background color. If k1 is supplied, the color is first set to that specification; failure occurs if the request cannot be satisfied. Setting the background color does not change the appearance of the window, but subsequent drawing operations that use the background color are affected.

| Error | |
|---|---|
| 103 | k1 not string |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   write(Bg(w), " ", Bg(w, "light blue"), " ", Bg(w, "no such colour") | "no")
end
```

Output:

```
white light blue no
```

**See also:** [EraseArea()](#erasearea), [Fg()](#fg), and [FreeColor()](#freecolor)

## Clip

```
Clip(W, x, y, w, h) : W                 set clipping rectangle
```

Clip() sets the clipping region to the specified rectangle; subsequent output extending outside its bounds is discarded. If Clip() is called with no arguments, clipping is disabled and the entire canvas is writable.

| Default | |
|---|---|
| `w, h` | to edge of window |

| Error | |
|---|---|
| 101 | a coordinate not integer |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=50,50", "fg=red")
   Clip(w, 0, 0, 10, 10)
   FillRectangle(w)
   write(Pixel(w, 5, 5, 1, 1), " ", Pixel(w, 20, 20, 1, 1))
   Clip(w)
   write(image(WAttrib(w, "clipw")))
end
```

Output:

```
65535,0,0 65535,65535,65535
&null
```

## Clipboard

```
Clipboard(W, s1) : s2                   the system's clipboard
```

Clipboard() produces the text on the system's clipboard, as UTF-8; if s1 is supplied, that is put there first, and is what is produced. It fails if there is no text there, if s1 cannot be put there, or if W is hidden: a clipboard is reached through a window. What in s1 is not UTF-8 is put as U+FFFD. Line ends are left as they are found. Under X11 and Wayland the text goes with the program that put it, unless the desktop keeps a copy; and under Wayland only the window with the keyboard can use the clipboard, and put text there only once a key or button has been pressed in it. A Gcon addition, not in Icon 9.5.

| Error | |
|---|---|
| 103 | s1 not string |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   write(Clipboard(w, "text") | "a hidden canvas has no clipboard")
end
```

Output:

```
a hidden canvas has no clipboard
```

**See also:** [Event()](#event)

## Clone

```
Clone(W1, W2, s1, s2, ..., sn) : W3     create new context
```

Clone() produces a new window value that combines the canvas of W1 with a new graphics context. The new graphics attributes are copied from W2 and modified by the arguments of Clone(). If W2 is omitted, graphics attributes are copied from W1. If W1 is omitted, the subject window is cloned. Invalid arguments produce failure or a run-time error as in WAttrib().

| Errors | |
|---|---|
| 109 | s1, s2, ..., sn not string |
| 145 | an attribute does not exist |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=50,50")
   c := Clone(w, "fg=red")
   FillRectangle(c, 0, 0, 10, 10)
   write(image(c), " ", Fg(c), " ", Fg(w), " ", Pixel(w, 5, 5, 1, 1))
end
```

Output:

```
window_1:2(demo) red black 65535,0,0
```

**See also:** [Couple()](#couple), SubWindow(), and [WAttrib()](#wattrib)

## Color

```
Color(W, i, k1, ......) : k2            set or query mutable color
```

Color() returns the setting of mutable color i if k1 is omitted. If k1 is supplied, color i is changed as specified, with an immediate effect on any visible pixels of that color. Additional index and color pairs may be supplied to set multiple entries with one call. Color() fails if a color specification is invalid.

| Errors | |
|---|---|
| 101 | i not integer |
| 103 | k1 not string |

**Gcon:** Gcon has no mutable colors (as an X server with true color has none), so Color() fails.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   write(Color(w, 1) | "no mutable colours")
end
```

Output:

```
no mutable colours
```

**See also:** [NewColor()](#newcolor)

## ColorValue

```
ColorValue(W, k) : s                    translate color to canonical form
```

ColorValue() interprets the color k and returns a string of three commaseparated integer values denoting the color's red, green, and blue components. ColorValue() fails if k is not a valid color specification.

| Error | |
|---|---|
| 103 | k not string |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   write(ColorValue(w, "red"), " ", ColorValue(w, "#00ff00"), " ", ColorValue(w, "light blue"))
   write(ColorValue(w, "no such colour") | "no")
end
```

Output:

```
65535,0,0 0,65535,0 21845,21845,65535
no
```

## CopyArea

```
CopyArea(W1, W2, x1, y1, w, h, x2, y2) : W1  copy rectangle
```

CopyArea() copies a rectangular region (x1, y1, w, h) of window W1 to location (x2, y2) on window W2. If W2 is omitted, W1 is used as both source and destination. If W1 is omitted, the subject window is used.

| Defaults | |
|---|---|
| `x1, y1` | upper-left pixel |
| `w, h` | to edge of window |
| `x2, y2` | upper-left pixel |

| Error | |
|---|---|
| 101 | a coordinate not integer |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=60,60", "fg=red")
   FillRectangle(w, 0, 0, 4, 4)
   CopyArea(w, 0, 0, 4, 4, 50, 50)
   write(Pixel(w, 51, 51, 1, 1))
end
```

Output:

```
65535,0,0
```

## Couple

```
Couple(W1, W2) : W3                     couple canvas and context
```

Couple() produces a new window value that binds the canvas of W1 with the graphics context of W2. Both arguments are required.

| Error | |
|---|---|
| 140 | W1 or W2 not window |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=50,50")
   red := Clone(w, "fg=red")
   k := Couple(w, red)
   FillRectangle(k, 0, 0, 5, 5)
   write(Pixel(w, 2, 2, 1, 1))
end
```

Output:

```
65535,0,0
```

**See also:** [Clone()](#clone) and [WAttrib()](#wattrib)

## DrawArc

```
DrawArc(W, x, y, w, h, theta, alpha, ......) : W  draw arc
```

DrawArc() draws an arc of the ellipse inscribed in the rectangle specified by (x, y, w, h). The arc begins at angle theta and extends by an angle alpha.

| Defaults | |
|---|---|
| `x, y` | upper-left pixel |
| `w, h` | to edge of window |
| `theta` | 0 |
| `alpha` | 2π |

| Errors | |
|---|---|
| 101 | a coordinate not integer |
| 102 | an angle not number |
| 146 | a group is incomplete |

```gcon
procedure main()
   # a wide line: an antialiased one-pixel line only nearly covers a pixel
   w := open("demo", "g", "canvas=hidden", "size=50,50", "fg=red", "linewidth=3")
   DrawArc(w, 10, 10, 20, 20)
   write(Pixel(w, 30, 20, 1, 1), " ", Pixel(w, 20, 20, 1, 1))
end
```

Output:

```
65535,0,0 65535,65535,65535
```

**See also:** [DrawCircle()](#drawcircle) and [FillArc()](#fillarc)

## DrawCircle

```
DrawCircle(W, x, y, r, theta, alpha, ......) : W  draw circle
```

DrawCircle() draws an arc or circle of radius r centered at (x,y). theta is the starting angle, and alpha is the extent of the arc.

| Defaults | |
|---|---|
| `theta` | 0 |
| `alpha` | 2π |

| Errors | |
|---|---|
| 101 | a coordinate not integer |
| 102 | the radius or an angle not number |
| 146 | a group is incomplete |

```gcon
procedure main()
   # a wide line: an antialiased one-pixel line only nearly covers a pixel
   w := open("demo", "g", "canvas=hidden", "size=50,50", "fg=red", "linewidth=3")
   DrawCircle(w, 25, 25, 10)
   write(Pixel(w, 35, 25, 1, 1), " ", Pixel(w, 25, 25, 1, 1))
end
```

Output:

```
65535,0,0 65535,65535,65535
```

**See also:** [DrawArc()](#drawarc) and [FillCircle()](#fillcircle)

## DrawCurve

```
DrawCurve(W, x1, y1, x2, y2, ..., xn, yn) : W  draw curve
```

DrawCurve() draws a smooth curve through the points given as arguments. If the first and last point are the same, the curve is smooth and closed through that point.

| Errors | |
|---|---|
| 101 | a coordinate not integer |
| 146 | a point is incomplete |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=50,50", "fg=red", "linewidth=3")
   DrawCurve(w, 5, 25, 25, 5, 45, 25)
   write(Pixel(w, 25, 5, 1, 1))
end
```

Output:

```
65535,0,0
```

**See also:** [DrawLine()](#drawline) and [DrawPolygon()](#drawpolygon)

## DrawImage

```
DrawImage(W, x, y, s) : i               draw rectangular figure
```

DrawImage() draws an arbitrarily complex figure in a rectangular area at (x,y). s has one of these forms:

| Form | Image |
|---|---|
| "width,palette,data" | character-per-pixel image |
| "width,#hexdigits" | bi-level image |
| "width,~hexdigits" | transparent bi-level image |

DrawImage() normally returns the null value, but if some colors cannot be allocated, it returns the number of colors that cannot be allocated.

| Default | |
|---|---|
| `x, y` | upper-left pixel |

| Errors | |
|---|---|
| 101 | x or y not integer |
| 103 | s not string |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=20,20")
   DrawImage(w, 0, 0, "3,g16,0F0F0F0F0")
   write(Pixel(w, 0, 0, 1, 1), " ", Pixel(w, 1, 0, 1, 1))
end
```

Output:

```
0,0,0 65535,65535,65535
```

**See also:** [Pattern()](#pattern) and [ReadImage()](#readimage)

## DrawLine

```
DrawLine(W, x1, y1, x2, y2, ..., xn, yn) : W  draw line
```

DrawLine() draws line segments connecting a list of points in succession.

| Errors | |
|---|---|
| 101 | a coordinate not integer |
| 146 | a point is incomplete |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=50,50", "fg=blue")
   DrawLine(w, 0, 30, 49, 30)
   write(Pixel(w, 25, 30, 1, 1), " ", Pixel(w, 25, 31, 1, 1))
end
```

Output:

```
0,0,65535 65535,65535,65535
```

**See also:** [DrawCurve()](#drawcurve), [DrawPolygon()](#drawpolygon), and [DrawSegment()](#drawsegment)

## DrawPoint

```
DrawPoint(W, x, y, ......) : W          draw point
```

DrawPoint() draws a point at each coordinate location given.

| Errors | |
|---|---|
| 101 | a coordinate not integer |
| 146 | a point is incomplete |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=20,20")
   DrawPoint(w, 5, 5, 6, 6)
   write(Pixel(w, 5, 5, 1, 1), " ", Pixel(w, 7, 7, 1, 1))
end
```

Output:

```
0,0,0 65535,65535,65535
```

## DrawPolygon

```
DrawPolygon(W, x1, y1, ..., xn, yn) : W  draw polygon
```

DrawPolygon() draws the outline of a polygon formed by connecting the given points in order, with x1,y1 following xn,yn.

| Errors | |
|---|---|
| 101 | a coordinate not integer |
| 146 | a point is incomplete |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=50,50", "fg=red")
   DrawPolygon(w, 10, 10, 40, 10, 25, 40)
   write(Pixel(w, 25, 10, 1, 1), " ", Pixel(w, 25, 20, 1, 1))
end
```

Output:

```
65535,0,0 65535,65535,65535
```

**See also:** [DrawCurve()](#drawcurve), [DrawLine()](#drawline), and [FillPolygon()](#fillpolygon)

## DrawRectangle

```
DrawRectangle(W, x, y, w, h, ......) : W  draw rectangle
```

DrawRectangle() draws the outline of the rectangle with corners at (x,y) and (x+w,y+h).

| Defaults | |
|---|---|
| `x, y` | upper-left pixel |
| `w, h` | to edge of window |

| Errors | |
|---|---|
| 101 | a coordinate not integer |
| 146 | a group is incomplete |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=50,50", "fg=red")
   DrawRectangle(w, 20, 20, 10, 10)
   write(Pixel(w, 20, 25, 1, 1), " ", Pixel(w, 25, 25, 1, 1))
end
```

Output:

```
65535,0,0 65535,65535,65535
```

**See also:** [FillRectangle()](#fillrectangle)

## DrawSegment

```
DrawSegment(W, x1, y1, x2, y2, ......) : W  draw line segment
```

DrawSegment() draws a line between two points. Additional pairs of coordinates may be supplied to draw additional, disconnected segments.

| Errors | |
|---|---|
| 101 | a coordinate not integer |
| 146 | a group is incomplete |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=20,20")
   DrawSegment(w, 0, 0, 10, 0, 0, 5, 10, 5)
   write(Pixel(w, 5, 0, 1, 1), " ", Pixel(w, 5, 5, 1, 1), " ", Pixel(w, 5, 3, 1, 1))
end
```

Output:

```
0,0,0 0,0,0 65535,65535,65535
```

**See also:** [DrawLine()](#drawline)

## DrawString

```
DrawString(W, x, y, s, ......) : W      draw text
```

DrawString() draws a string of characters without altering the location of the text cursor. The integer x specifies the left edge of the first character, and y specifies the baseline.

| Errors | |
|---|---|
| 101 | a coordinate not integer |
| 103 | s not string |
| 146 | a group is incomplete |

**Gcon:** in a Gcon program s is UTF-8 (a byte that is not is drawn as U+FFFD); in an Icon 9.5 program (`.icn`) it is Latin-1. Which characters can be drawn is the [display server's](../graphics.md) matter.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=60,30")
   DrawString(w, 5, 20, "Hi")
   n := 0
   every Pixel(w, 0, 0, 60, 30) ~== "65535,65535,65535" do n +:= 1
   write(n > 0 & "drawn")
end
```

Output:

```
drawn
```

**See also:** [TextWidth](#textwidth), [Font](#font).

## EraseArea

```
EraseArea(W, x, y, w, h, ......) : W    clear rectangular area
```

EraseArea() fills a rectangular area with the background color.

| Defaults | |
|---|---|
| `x, y` | upper-left pixel |
| `w, h` | to edge of window |

| Error | |
|---|---|
| 101 | a coordinate not integer |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=20,20", "fg=red")
   FillRectangle(w)
   EraseArea(w, 0, 0, 10, 10)
   write(Pixel(w, 5, 5, 1, 1), " ", Pixel(w, 15, 15, 1, 1))
end
```

Output:

```
65535,65535,65535 65535,0,0
```

**See also:** [FillRectangle()](#fillrectangle)

## Event

```
Event(W) : a                            return next window event
```

Event() returns the next event from a window, waiting if necessary. The keywords &x, &y, &row, &col, &interval, &control, &shift, and &meta are set as side effects of calling Event().

| Error | |
|---|---|
| 143 | the event queue is malformed (as by [Pending()](#pending)) |

**Gcon:** an event is a key's character, as a string of that character (UTF-8, so `é` is two bytes; in an Icon 9.5 program one Latin-1 byte), or an integer: a key that has no character (an X keysym; in an Icon 9.5 program also a character beyond Latin-1, as 16r1000000 and its code point) or a mouse event (&lpress, &ldrag, &resize, ...), scrolling among them if the window asks for it ([scroll](#scroll)).

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   Pending(w, &lpress, 30, 40)
   write(Event(w), " ", &x, " ", &y)
end
```

Output:

```
-1 30 40
```

**See also:** [Active()](#active), Enqueue(), [Pending()](#pending), WRead(), and WReads()

## Fg

```
Fg(W, k1) : k2                          set or query foreground color
```

Fg() returns the foreground color. If k1 is supplied, the color is first set to that specification; failure occurs if the request cannot be satisfied. Setting the foreground color does not change the appearance of the window, but subsequent drawing operations are affected.

| Error | |
|---|---|
| 103 | k1 not string |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   write(Fg(w), " ", Fg(w, "red"), " ", Fg(w, "#00f"), " ", Fg(w, "no such colour") | "no")
end
```

Output:

```
black red #00f no
```

**See also:** [Bg()](#bg), [FreeColor()](#freecolor), and Shade()

## FillArc

```
FillArc(W, x, y, w, h, theta, alpha, ......) : W  draw filled arc
```

FillArc() draws a filled arc of the ellipse inscribed in the rectangle specified by (x, y, w, h). The arc begins at angle theta and extends by an angle alpha.

| Defaults | |
|---|---|
| `x, y` | upper-left pixel |
| `w, h` | to edge of window |
| `theta` | 0 |
| `alpha` | 2π |

| Errors | |
|---|---|
| 101 | a coordinate not integer |
| 102 | an angle not number |
| 146 | a group is incomplete |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=50,50", "fg=red")
   FillArc(w, 10, 10, 20, 20)
   write(Pixel(w, 20, 20, 1, 1), " ", Pixel(w, 45, 45, 1, 1))
end
```

Output:

```
65535,0,0 65535,65535,65535
```

**See also:** [DrawArc()](#drawarc) and [FillCircle()](#fillcircle)

## FillCircle

```
FillCircle(W, x, y, r, theta, alpha, ......) : W  draw filled circle
```

FillCircle() draws a filled arc or circle of radius r centered at (x,y). theta is the starting angle, and alpha is the extent of the arc.

| Defaults | |
|---|---|
| `theta` | 0 |
| `alpha` | 2π |

| Errors | |
|---|---|
| 101 | a coordinate not integer |
| 102 | the radius or an angle not number |
| 146 | a group is incomplete |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=50,50", "fg=red")
   FillCircle(w, 25, 25, 5)
   write(Pixel(w, 25, 25, 1, 1), " ", Pixel(w, 32, 25, 1, 1))
end
```

Output:

```
65535,0,0 65535,65535,65535
```

**See also:** [DrawCircle()](#drawcircle) and [FillArc()](#fillarc)

## FillPolygon

```
FillPolygon(W, x1, y1, x2, y2, ..., xn, yn) : W  draw filled polygon
```

FillPolygon() draws and fills the polygon formed by connecting the given points in order, with x1,y1 following xn,yn.

| Errors | |
|---|---|
| 101 | a coordinate not integer |
| 146 | a point is incomplete |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=40,40", "fg=red")
   FillPolygon(w, 10, 10, 30, 10, 20, 30)
   write(Pixel(w, 20, 15, 1, 1), " ", Pixel(w, 11, 29, 1, 1))
end
```

Output:

```
65535,0,0 65535,65535,65535
```

**See also:** [DrawPolygon()](#drawpolygon)

## FillRectangle

```
FillRectangle(W, x, y, w, h, ......) : W  draw filled rectangle
```

FillRectangle() draws a filled rectangle.

| Defaults | |
|---|---|
| `x, y` | upper-left pixel |
| `w, h` | to edge of window |

| Errors | |
|---|---|
| 101 | a coordinate not integer |
| 146 | a group is incomplete |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=30,30", "fg=red")
   FillRectangle(w, 10, 10, 5, 5)
   write(Pixel(w, 12, 12, 1, 1), " ", Pixel(w, 20, 20, 1, 1))
end
```

Output:

```
65535,0,0 65535,65535,65535
```

**See also:** [DrawRectangle()](#drawrectangle) and [EraseArea()](#erasearea)

## Font

```
Font(W, s1) : s2                        set or query text font
```

Font() returns the text font. If s1 is supplied, the font is first set to that specification; failure occurs if the request cannot be satisfied.

| Error | |
|---|---|
| 103 | s1 not string |

**Gcon:** a font is a family and options, `"family,size"` or with `bold` and `italic`: the portable families are `mono`, `typewriter`, `sans` and `serif`, and `fixed` is the default. A family may also be one of the display server's own fonts: its family, full name, or family and style (`"Unifont Regular,12"`). What Font() produces is the font the display server found, as it names it (so `WAttrib("font")`): an X font name under X11, as Arizona Icon's, `"Menlo Regular,12"` from the Cocoa server, `"DejaVu Sans Mono Book,12"` from fontconfig's, a bitmap font's name (`"6x13"`) from the headless server. Font() accepts that name again. `GCONFONTS=log` makes the server report every font asked for and found.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   f := Font(w, "mono,12") # the font found, as the server names it
   write(if Font(w, f) == f then "the same font again" else "another")
   write(Font(w, "no such font") | "no such font: Font fails")
end
```

Output:

```
the same font again
no such font: Font fails
```

**See also:** [TextWidth](#textwidth), [DrawString](#drawstring).

## FreeColor

```
FreeColor(W, k, ......) : W             free color
```

FreeColor() informs the graphics system that the color k no longer appears in the window. This may allow the system to reclaim some resources. Unpredictable results can occur if the color is still present in the window.

| Error | |
|---|---|
| 103 | k not string |

**Gcon:** Gcon allocates no colors, so FreeColor() frees nothing.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   write(image(FreeColor(w, "red")))
end
```

Output:

```
window_1:1(demo)
```

**See also:** [Bg()](#bg), [Fg()](#fg), and [NewColor()](#newcolor)

## GotoRC

```
GotoRC(W, i1, i2) : W                   move text cursor to row and column
```

GotoRC() sets the text cursor position to row i1 and column i2, where the character position in the upper-left corner of the window is 1,1 and calculations are based on the current font attributes.

| Default | |
|---|---|
| `i1, i2` | 1,1 |

| Error | |
|---|---|
| 101 | i1 or i2 not integer |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   GotoRC(w, 2, 3)
   write(WAttrib(w, "row"), " ", WAttrib(w, "col"))
end
```

Output:

```
2 3
```

**See also:** [GotoXY()](#gotoxy)

## GotoXY

```
GotoXY(W, x, y) : W                     move text cursor to coordinate position
```

GotoXY() sets the text cursor position to the specified coordinate position.

| Default | |
|---|---|
| `x, y` | 0,0 |

| Error | |
|---|---|
| 101 | x or y not integer |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   GotoXY(w, 5, 6)
   write(WAttrib(w, "x"), " ", WAttrib(w, "y"))
end
```

Output:

```
5 6
```

**See also:** [GotoRC()](#gotorc)

## Lower

```
Lower(W) : W                            lower window to bottom of window stack
```

Lower() sets a window to be "below" all other windows, causing it to become obscured by windows that overlap it.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   write(image(Lower(w)))
end
```

Output:

```
window_1:1(demo)
```

**See also:** [Raise()](#raise)

## NewColor

```
NewColor(W, k) : i                      allocate mutable color
```

NewColor() allocates a changeable entry in the color map and returns a small negative integer that serves as a handle to this entry. If k is supplied, the color map entry is initialized to that color. NewColor() fails if no mutable entry is available.

**Gcon:** Gcon has no mutable colors, so NewColor() fails.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   write(NewColor(w, "red") | "no mutable colours")
end
```

Output:

```
no mutable colours
```

**See also:** [Color()](#color) and [FreeColor()](#freecolor)

## PaletteChars

```
PaletteChars(W, s1) : s2                return characters of color palette
```

PaletteChars() returns the string of characters that index the colors of palette s1.

| Default | |
|---|---|
| `s1` | "c1" |

| Error | |
|---|---|
| 103 | s1 not string |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   write(PaletteChars(w, "g16"))
end
```

Output:

```
0123456789ABCDEF
```

**See also:** [PaletteColor()](#palettecolor), PaletteGrays(), and [PaletteKey()](#palettekey)

## PaletteColor

```
PaletteColor(W, s1, s2) : s3            return color from palette
```

PaletteColor() returns the color indexed by character s2 in palette s1. The result is in the form produced by ColorValue().

| Default | |
|---|---|
| `s1` | "c1" |

| Errors | |
|---|---|
| 103 | s1 or s2 not string |
| 205 | s2 not one character |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   write(PaletteColor(w, "g16", "0"), " ", PaletteColor(w, "g16", "F"))
end
```

Output:

```
0,0,0 65535,65535,65535
```

**See also:** [ColorValue()](#colorvalue), [PaletteChars()](#palettechars), PaletteGrays(), and [PaletteKey()](#palettekey)

## PaletteKey

```
PaletteKey(W, s1, k) : s2               return character of closest color in palette
```

PaletteKey() returns the character indexing the color of palette s1 that is closest to the color k.

| Default | |
|---|---|
| `s1` | "c1" |

| Error | |
|---|---|
| 103 | s1 not string |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   write(PaletteKey(w, "g16", "white"), " ", PaletteKey(w, "g16", "black"))
end
```

Output:

```
F 0
```

**See also:** [PaletteChars()](#palettechars), PaletteGrays(), and [PaletteColor()](#palettecolor)

## Pattern

```
Pattern(W, s) : W                       set fill pattern
```

Pattern() sets a pattern to be used for drawing when the fill style is set to "masked" or "textured". s can be a known pattern name or a specification of the form "width,#data" where the data is given by hexadecimal digits. Pattern() fails in the case of a bad specification or unknown name.

| Error | |
|---|---|
| 103 | s not string |

**Gcon:** the pattern names are black, verydark, darkgray, gray, lightgray, verylight, white, vertical, diagonal, horizontal, grid, trellis, checkers, grains, scales and waves.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   Pattern(w, "checkers")
   write(WAttrib(w, "pattern"))
end
```

Output:

```
checkers
```

**See also:** [DrawImage()](#drawimage)

## Pending

```
Pending(W) : L                          produce event list
```

Pending() returns the list that holds the pending events of a window. If no events are pending, this list is empty.

| Error | |
|---|---|
| 141 | W not window open for events |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   write(*Pending(w))
   Pending(w, "a", 1, 2)
   write(*Pending(w), " ", image(Event(w)))
end
```

Output:

```
0
3 "a"
```

**See also:** Enqueue() and [Event()](#event)

## Pixel

```
Pixel(W, x, y, w, h) : k1, k2, ..., kn  generate pixel values
```

Pixel() generates the colors of the pixels in the given rectangle, left to right, top to bottom.

| Defaults | |
|---|---|
| `x, y` | upper-left pixel |
| `w, h` | to edge of window |

| Error | |
|---|---|
| 101 | a coordinate not integer |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=10,10", "fg=red")
   DrawPoint(w, 1, 0)
   every writes(Pixel(w, 0, 0, 2, 1), " ")
   write()
end
```

Output:

```
65535,65535,65535 65535,0,0 
```

## QueryPointer

```
QueryPointer(W) : x, y                  produce mouse position
```

**Icon 9.5:** QueryPointer(W) generates the mouse pointer's x and y,
relative to W (or, with no window, to the screen). It is not in the
graphics book, which describes an earlier Icon.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   every writes(type(QueryPointer(w)), " ")
   write()
end
```

Output:

```
integer integer 
```

## Raise

```
Raise(W) : W                            raise window to top of window stack
```

Raise() sets a window to be "above" all other windows, so that it is not obscured by any other window.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   write(image(Raise(w)))
end
```

Output:

```
window_1:1(demo)
```

**See also:** [Lower()](#lower)

## ReadImage

```
ReadImage(W, s1, x, y, s2) : i          load image file
```

ReadImage() loads an image from file s1, placing its upper-left corner at x,y. If a palette s2 is supplied, the colors of the image are mapped to those of the palette. ReadImage() fails if it cannot read an image from file s1. It normally returns the null value, but if some colors cannot be allocated, it returns the number of colors that cannot be allocated.

| Default | |
|---|---|
| `x, y` | upper-left pixel |

| Errors | |
|---|---|
| 101 | x or y not integer |
| 103 | s1 or s2 not string |

**Gcon:** the file may be GIF, PNG, JPEG, BMP or QOI. A PNG or JPEG is
turned upright as its EXIF orientation says (a camera's photograph,
stored as the sensor saw it): its size is the turned one, so a
photograph taken upright reads upright. The same for an `image=`
attribute.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=10,10", "fg=red")
   FillRectangle(w)
   WriteImage(w, "/tmp/gcon-doc-image.png")
   EraseArea(w)
   ReadImage(w, "/tmp/gcon-doc-image.png")
   write(Pixel(w, 5, 5, 1, 1))
   remove("/tmp/gcon-doc-image.png")
   write(ReadImage(w, "/no/such/file.gif") | "cannot read")
end
```

Output:

```
65535,0,0
cannot read
```

**See also:** [DrawImage()](#drawimage) and [WriteImage()](#writeimage)

## ScaleArea

```
ScaleArea(W1, W2, x1, y1, w1, h1, x2, y2, w2, h2) : W1  copy rectangle, scaled
```

ScaleArea() copies a rectangular region (x1, y1, w1, h1) of window W1
to the region (x2, y2, w2, h2) of window W2, scaled to fit: averaged
over the area where it shrinks, blended between the nearest pixels
(bilinear) where it grows, exact where its size is unchanged. If W2
is omitted, W1 is used as both source and destination. If W1 is
omitted, the subject window is used. Pixels of the source off W1's
canvas count as W2's background colour. A Gcon addition, not in
Icon 9.5: to show an image larger than the window, zoomed and
scrolled, read it once into a hidden canvas (`ReadImage`) and copy
the part in view.

| Defaults | |
|---|---|
| `x1, y1` | upper-left pixel |
| `w1, h1` | to edge of W1 |
| `x2, y2` | upper-left pixel |
| `w2, h2` | to edge of W2 |

| Error | |
|---|---|
| 101 | a coordinate not integer |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=60,60", "bg=black", "gamma=1")
   v := open("view", "g", "canvas=hidden", "size=20,20", "gamma=1")
   Fg(w, "white")
   FillRectangle(w, 0, 0, 31, 60)
   ScaleArea(w, v, 0, 0, 60, 60, 0, 0, 20, 20)
   every write(Pixel(v, 9, 0, 3, 1))
end
```

Output:

```
65535,65535,65535
21845,21845,21845
0,0,0
```

**See also:** [CopyArea()](#copyarea), [ToneArea()](#tonearea)

## TextWidth

```
TextWidth(W, s) : i                     return width of text string
```

TextWidth() returns the width of string s, in pixels, as drawn using the current font.

| Error | |
|---|---|
| 103 | s not string |

**Gcon:** s is read as [DrawString()](#drawstring) reads it.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   write(TextWidth(w, ""), " ", TextWidth(w, "ii") <= TextWidth(w, "iiii") & "wider")
end
```

Output:

```
0 wider
```

**See also:** [DrawString()](#drawstring)

## ToneArea

```
ToneArea(W, x, y, w, h, s) : W                 correct tone of area
```

ToneArea() corrects the tone of a rectangular region of window W in
place, as s specifies: words separated by blanks or commas, applied
in this order:

| Word | |
|---|---|
| `channel=r`, `g`, `b` or `gray` | that channel alone (gray: the luma, 0.299 r + 0.587 g + 0.114 b), shown as gray |
| `black=n`, `white=n` | levels: n from 0 to 255, black below white; values below black become 0 and above white 255, those between spread across the whole range |
| `gamma=f` | each level v of 0 to 1 becomes v^(1/f): f above 1 lightens the middle tones, below 1 darkens them |
| `invert` | each level v becomes 255 - v |

A Gcon addition, not in Icon 9.5: to read a photograph of a
manuscript, faded ink brought up by its red channel and levels, say.
It reads the region's pixels and writes them back, so on a large image
tone the scaled view (`ScaleArea`), not the whole.

| Defaults | |
|---|---|
| `x, y` | upper-left pixel |
| `w, h` | to edge of window |

| Error | |
|---|---|
| 101 | a coordinate not integer |
| 103 | s not string, or missing |
| 205 | s not a tone specification |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=20,20", "gamma=1")
   Fg(w, "#ff8000")
   FillRectangle(w, 0, 0, 20, 20)
   ToneArea(w, 0, 0, 10, 20, "invert")
   ToneArea(w, 10, 0, 10, 20, "channel=g, gamma=2")
   every write(Pixel(w, 9, 0, 2, 1))
end
```

Output:

```
0,32639,65535
46517,46517,46517
```

**See also:** [ScaleArea()](#scalearea), [Pixel()](#pixel)

## Uncouple

```
Uncouple(W) : W                         uncouple window
```

Uncouple() frees the window W. If no other bindings to the same canvas exist, the window is closed.

| Error | |
|---|---|
| 140 | W not window |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   k := Couple(w, Clone(w))
   write(image(Uncouple(k)))
end
```

Output:

```
window_1:2(demo)
```

**See also:** [Clone()](#clone), [Couple()](#couple), and WClose()

## WAttrib

```
WAttrib(W, s1, s2, ..., sn) : a1, a2, ..., an  set or query attributes
```

WAttrib() sets and generates window attribute values. Each string of the form name=value sets a value. A string with just a name is an inquiry. First, any requested values are set. Then, WAttrib() generates the values of all referenced attributes. Each value has the data type appropriate to the attribute it represents. WAttrib() ignores illegal values, producing no result; if all values are illegal, WAttrib() fails.

| Errors | |
|---|---|
| 109 | s1, s2, ..., sn not string |
| 145 | an attribute does not exist |

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=100,80")
   write(WAttrib(w, "size"), " ", WAttrib(w, "fg=green", "fg"))
   every writes(WAttrib(w, "width", "height"), " ")
   write()
end
```

Output:

```
100,80 green
100 80 
```

## WDefault

```
WDefault(W, s1, s2) : s3                get default value from environment
```

WDefault() returns the value of option s2 for the program named s1 as registered with the graphics system. If no such value is available, or if the system provides no registry, WDefault() fails.

| Error | |
|---|---|
| 103 | s1 or s2 not string |

**Gcon:** there are no such defaults (X resources) here, so WDefault() fails.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   write(WDefault(w, "prog", "font") | "no default")
end
```

Output:

```
no default
```

## WFlush

```
WFlush(W) : W                           flush pending output to window
```

WFlush() forces the execution of any window commands that have been buffered internally and not yet executed.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   write(image(WFlush(w)))
end
```

Output:

```
window_1:1(demo)
```

**See also:** [flush()](files.md#flush), WClose(), WDelay(), and [WSync()](#wsync)

## WriteImage

```
WriteImage(W, s, x, y, w, h) : W        write image to file
```

WriteImage() writes an image of the rectangular area (x,y,w,h) to the file s. It fails if s cannot be written or if the specified area, after clipping by the window's edges, has a width or height of zero. The file is normally written in GIF format, but some forms of file names may select different formats on some graphics systems.

| Defaults | |
|---|---|
| `x, y` | upper-left pixel |
| `w, h` | to edge of window |

| Errors | |
|---|---|
| 101 | a coordinate not integer |
| 103 | s not string |

**Gcon:** the format is the one the name's extension says: .png, .jpg, .bmp or .qoi, and GIF otherwise.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "size=10,10")
   write(image(WriteImage(w, "/tmp/gcon-doc-write.gif")))
   remove("/tmp/gcon-doc-write.gif")
end
```

Output:

```
window_1:1(demo)
```

**See also:** [ReadImage()](#readimage)

## WSync

```
WSync(W) : W                            synchronize with server
```

WSync() synchronizes the program with the graphics server on a clientserver graphics system, returning after all pending output has been processed. On systems that maintain synchronization at all times, WSync() has no effect.

| Error | |
|---|---|
| 140 | W not window |

**Gcon:** WSync() waits until Gcon's display server has carried out everything asked of it for W.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   write(image(WSync(w)))
end
```

Output:

```
window_1:1(demo)
```

**See also:** [WFlush()](#wflush)

## &col

```
&col : i                                mouse column
```

The value of &col is normally the column location of the mouse at the time of the last received window event. If a window is open, &col also can be changed by assignment, which affects &x, or as a side effect of assignment to &x.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "font=mono,12")
   Pending(w, &lpress, 0, 0)
   Event(w)
   write(&col)
end
```

Output:

```
1
```

**See also:** [&x](#x), [&row](#row).

## &control

```
&control : n                            state of control key during window event
```

The value of &control is the null value if the control key was depressed at the time of the last received window event; otherwise, a reference to &control fails.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   Pending(w, &lpress, 65536 + 1, 1)
   Event(w)
   write(&control & "control held")
end
```

Output:

```
control held
```

**See also:** [&meta](#meta), [&shift](#shift).

## &interval

```
&interval : i                           elapsed time between window events
```

The value of &interval is the time, in milliseconds, between the last received window event and the previous event in that window. &interval is zero if this information is not available.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   Pending(w, &lpress, 1, 1 + 3 * 65536)
   Event(w)
   write(&interval)
end
```

Output:

```
3
```

## &ldrag

```
&ldrag : i                              left-button drag event
```

The value of &ldrag is the integer that represents the event of dragging the mouse with the left button depressed.

**Icon 9.5:** its value is -7.

```gcon
procedure main()
   write(&ldrag)
end
```

Output:

```
-7
```

**See also:** [&lpress](#lpress), [Event](#event).

## &lpress

```
&lpress : i                             left-button press event
```

The value of &lpress is the integer that represents the event of pressing the left mouse button.

**Icon 9.5:** its value is -1.

```gcon
procedure main()
   write(&lpress)
end
```

Output:

```
-1
```

**See also:** [&lrelease](#lrelease), [Event](#event).

## &lrelease

```
&lrelease : i                           left-button release event
```

The value of &lrelease is the integer that represents the event of releasing the left mouse button.

**Icon 9.5:** its value is -4.

```gcon
procedure main()
   write(&lrelease)
end
```

Output:

```
-4
```

## &mdrag

```
&mdrag : i                              middle-button drag event
```

The value of &mdrag is the integer that represents the event of dragging the mouse with the middle button depressed.

**Icon 9.5:** its value is -8.

```gcon
procedure main()
   write(&mdrag)
end
```

Output:

```
-8
```

## &meta

```
&meta : n                               state of meta key during window event
```

The value of &meta is the null value if the meta key was depressed at the time of the last received window event; otherwise, a reference to &meta fails.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   Pending(w, &lpress, 1, 1)
   Event(w)
   write((&meta & "meta held") | "no meta")
end
```

Output:

```
no meta
```

**See also:** [&control](#control), [&shift](#shift).

## &motion

```
&motion : i                             pointer motion event
```

**Gcon:** the value of &motion is the integer that represents the event of the pointer's moving with no button down. Such events come only to a window whose [motion](#motion) attribute is "on". &x and &y are where the pointer is.

```gcon
procedure main()
   write(&motion)
end
```

Output:

```
-15
```

**See also:** [&ldrag](#ldrag), [Event](#event).

## &mpress

```
&mpress : i                             middle-button press event
```

The value of &mpress is the integer that represents the event of pressing the middle mouse button.

**Icon 9.5:** its value is -2.

```gcon
procedure main()
   write(&mpress)
end
```

Output:

```
-2
```

## &mrelease

```
&mrelease : i                           middle-button release event
```

The value of &mrelease is the integer that represents the event of releasing the middle mouse button.

**Icon 9.5:** its value is -5.

```gcon
procedure main()
   write(&mrelease)
end
```

Output:

```
-5
```

## &rdrag

```
&rdrag : i                              right-button drag event
```

The value of &rdrag is the integer that represents the event of dragging the mouse with the right button depressed.

**Icon 9.5:** its value is -9.

```gcon
procedure main()
   write(&rdrag)
end
```

Output:

```
-9
```

## &resize

```
&resize : i                             window resize event
```

The value of &resize is the integer that represents a window resizing event.

**Icon 9.5:** its value is -10.

```gcon
procedure main()
   write(&resize)
end
```

Output:

```
-10
```

## &row

```
&row : i                                mouse row location
```

The value of &row is normally the row location of the mouse at the time of the last received window event. If a window is open, &row also can be changed by assignment, which affects &y, or as a side effect of assignment to &y.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden", "font=mono,12")
   Pending(w, &lpress, 30, 30)
   Event(w)
   write(&row)
end
```

Output:

```
3
```

**See also:** [&y](#y), [&col](#col).

## &rpress

```
&rpress : i                             right-button press event
```

The value of &rpress is the integer that represents the event of pressing the right mouse button.

**Icon 9.5:** its value is -3.

```gcon
procedure main()
   write(&rpress)
end
```

Output:

```
-3
```

## &rrelease

```
&rrelease : i                           right-button release event
```

The value of &rrelease is the integer that represents the event of releasing the right mouse button.

**Icon 9.5:** its value is -6.

```gcon
procedure main()
   write(&rrelease)
end
```

Output:

```
-6
```

## &scrolldown

```
&scrolldown : i                        scrolling event
```

**Gcon:** the value of &scrolldown is the integer that represents the event of scrolling down by one step: two fingers on a trackpad, or a wheel. Such events come only to a window whose [scroll](#scroll) attribute says how long a step is. &x and &y are where the pointer is.

```gcon
procedure main()
   write(&scrolldown)
end
```

Output:

```
-12
```

**See also:** [&scrollleft](#scrollleft), [&scrollright](#scrollright), [&scrollup](#scrollup), [Event](#event).

## &scrollleft

```
&scrollleft : i                        scrolling event
```

**Gcon:** the value of &scrollleft is the integer that represents the event of scrolling to the left by one step: two fingers on a trackpad, or a wheel. Such events come only to a window whose [scroll](#scroll) attribute says how long a step is. &x and &y are where the pointer is.

```gcon
procedure main()
   write(&scrollleft)
end
```

Output:

```
-13
```

**See also:** [&scrolldown](#scrolldown), [&scrollright](#scrollright), [&scrollup](#scrollup), [Event](#event).

## &scrollright

```
&scrollright : i                       scrolling event
```

**Gcon:** the value of &scrollright is the integer that represents the event of scrolling to the right by one step: two fingers on a trackpad, or a wheel. Such events come only to a window whose [scroll](#scroll) attribute says how long a step is. &x and &y are where the pointer is.

```gcon
procedure main()
   write(&scrollright)
end
```

Output:

```
-14
```

**See also:** [&scrolldown](#scrolldown), [&scrollleft](#scrollleft), [&scrollup](#scrollup), [Event](#event).

## &scrollup

```
&scrollup : i                          scrolling event
```

**Gcon:** the value of &scrollup is the integer that represents the event of scrolling up by one step: two fingers on a trackpad, or a wheel. Such events come only to a window whose [scroll](#scroll) attribute says how long a step is. &x and &y are where the pointer is.

```gcon
procedure main()
   write(&scrollup)
end
```

Output:

```
-11
```

**See also:** [&scrolldown](#scrolldown), [&scrollleft](#scrollleft), [&scrollright](#scrollright), [Event](#event).

## &shift

```
&shift : n                              state of shift key during window event
```

The value of &shift is the null value if the shift key was depressed at the time of the last received window event; otherwise, a reference to &shift fails.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   Pending(w, &lpress, 1, 1)
   Event(w)
   write((&shift & "shift held") | "no shift")
end
```

Output:

```
no shift
```

**See also:** [&control](#control), [&meta](#meta).

## &window

```
&window : W                             subject window
```

The value of &window is the subject window, the default window for most graphics procedures. It may be changed by assignment. If there is no subject window, &window is null.

**Gcon:** open() does not set &window (as in Icon 9.5); assign to it, or use the IPL's WOpen().

```gcon
procedure main()
   write(image(&window))
   &window := open("demo", "g", "canvas=hidden")
   write(image(Fg()))
end
```

Output:

```
&null
"black"
```

## &x

```
&x : i                                  mouse x-coordinate
```

The value of &x is normally the x-coordinate of the mouse at the time of the last received window event. If a window is open, &x also can be changed by assignment, which affects &col, or as a side effect of assignment to &col.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   Pending(w, &lpress, 30, 40)
   Event(w)
   write(&x, " ", &y)
end
```

Output:

```
30 40
```

**See also:** [&y](#y), [&col](#col).

## &y

```
&y : i                                  mouse y-coordinate
```

The value of &y is normally the y-coordinate of the mouse at the time of the last received window event. If a window is open, &y also can be changed by assignment, which affects &row, or as a side effect of assignment to &row.

```gcon
procedure main()
   w := open("demo", "g", "canvas=hidden")
   Pending(w, "a", 5, 7)
   Event(w)
   write(&y)
end
```

Output:

```
7
```

**See also:** [&x](#x), [&row](#row).

