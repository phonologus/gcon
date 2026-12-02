# Differences from Icon 9.5

Gcon's language is Icon 9.5's. It differs in four places: an opt-in
Unicode extension, graphics, a few corners of how a program runs, and
the toolchain.

## Unicode, by `link gcon` and `link unicode`

A file that says `link gcon` gets Gcon's Unicode support, for that
file alone ([Strings and Unicode](unicode.md)):

- **usets**, sets of Unicode characters, written `$'...'`. A uset
  literal may hold ranges, `$'a..z'`, and code points as `\[hex]`:
  `$'caf\[e9]\[1f600]'`.
- **`$"..."` strings**, ordinary strings whose literal also takes
  `\[hex]`: `$"caf\[e9]"`.
- **The keyword `&uset`**, every Unicode character.
- **`with p do e`**, which reads strings within e by the step p, and
  the steps `&bytes` and `&codepoints` ([with](ref/control.md#with-expr1-do-expr2));
  `with` is a reserved word.
- **Built-ins:** `uchar`, `uord`, `uset`, `uvalid` and `uimage`, and
  the step over one character, `uend` and `ustart`, with `ufull` and `umember`;
  the procedures `ureverse`, `uleft`, `uright`, `ucenter`, `umap`,
  `udetab` and `uentab`, by character;
  with `link unicode`, which gives all of this too, `uclass` (the
  Unicode character classes).

Without the link, a file is exactly 9.5's:

- Those names, `with` among them, are ordinary identifiers (an undeclared one is a
  local), and `proc("uset")` fails.
- `$'...'`, `$"..."` and `&uset` are errors, as they are in 9.5.

Strings and csets are 9.5's everywhere, with or without the link, their
literals and images included: `"\u00e9"` is the letters `u00e9`,
`'a..z'` the members `.`, `a` and `z`, and `image("café")` is
`"caf\xc3\xa9"`, as under iconx.

`gcon vet -icon95` reports any use of these additions, for code that
must also run under Arizona Icon.

## Graphics

Icon's graphics are drawn by a separate display server, native to the
platform: Cocoa on macOS, Wayland or X11 elsewhere, or a headless one
where there is no display ([Graphics](graphics.md)). The X11 server
draws with X's own requests, as Arizona Icon does. What a program can
see:

- **The preprocessor defines `_GCON_GRAPHICS`, not `_X_WINDOW_SYSTEM`**,
  and `&features` includes `Gcon graphics` in place of `X Windows`, so
  programs that test for X take their portable path. Keys are still
  reported as X keysyms.
- **More image formats:** PNG, JPEG, BMP and QOI as well as GIF.
- **Antialiasing**, Gcon's `antialias` attribute, on by default except
  in the X11 server.
- **Not supported:** the colour forms `rgb:r/g/b` and `RGBi:...`.

## Running

- **`i to j by k` stops at the largest and smallest integers.** iconx
  adds without checking for overflow, and wraps round: `m - 2 to m`,
  with `m` the largest integer, runs on through the negative integers.
- **`iand`, `ior` and `ixor` of large integers are two's complement
  throughout.** iconx works in the larger operand's digits with no room
  for the sign, and is wrong where that digit's bits are all ones:
  `ixor(2^64 - 1, -1)` is 0 there, -2^64 in Gcon (`icom`, `-x - 1`).
  Small integers, and `ishift`, are as in iconx.
- **Real literals are read exactly**, those below the smallest normal
  double too: iconx reads `1e-320` as `1.0`.

## The toolchain

- **There is no separate translator and linker** (icont), and nothing is
  written beside your sources. `gcon run` translates and runs a program;
  `gcon build` writes one executable file, which runs on the root's
  `gcon-vm` ([the built program](internals/program.md)).
- **Linking is from source.** `link name` finds `name.icn`, not
  `name.u1`; [where linked files are found](help/library.md) gives the
  search order. A file that declares `main` is passed over, as icont
  passes over a source file that was never translated.
- **Memory:** Gcon has one collected heap, not iconx's regions.
  `&allocated` counts the bytes allocated since the program started;
  `&regions` gives iconx's initial sizes and `&storage` gives zeros.
  iconx's memory variables (`BLKSIZE`, `STRSIZE`, ...) have no effect,
  and there is no limit on co-expressions (`COEXPSIZE`).
- **`&version`** is `"Icon Version 9.5 (Gcon)"`.
- **What is shipped:** Gcon replaces *using* Icon, not Arizona's whole
  distribution. `lib/ipl` holds the IPL's procedures and include files,
  the programs Arizona builds into its `bin` (`colrbook`, `colrpick`,
  `fontpick`, `palette`, `vib`, `wevents`, `xgamma`, all built into the
  root's `bin`) and the C functions (`link cfunc`, as
  `lib/libcfunc.so`). The rest of the IPL is in
  [Arizona's repository](https://github.com/gtownsend/icon).
