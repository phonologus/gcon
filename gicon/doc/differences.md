# Differences from Icon 9.5

gicon's language is Icon 9.5's. It differs in three places: graphics, a
few corners of how a program runs, and the toolchain.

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
- **Antialiasing**, gicon's `antialias` attribute, on by default except
  in the X11 server.
- **Held letters** offer their accents on macOS, as in other Mac programs;
  `WAttrib("keyrepeat=on")` has them repeat instead.
- **Not supported:** the colour forms `rgb:r/g/b` and `RGBi:...`.

## Running

- **`i to j by k` stops at the largest and smallest integers.** iconx
  adds without checking for overflow, and wraps round: `m - 2 to m`,
  with `m` the largest integer, runs on through the negative integers.
- **`iand`, `ior` and `ixor` of large integers are two's complement
  throughout.** iconx works in the larger operand's digits with no room
  for the sign, and is wrong where that digit's bits are all ones:
  `ixor(2^64 - 1, -1)` is 0 there, -2^64 in gicon (`icom`, `-x - 1`).
  Small integers, and `ishift`, are as in iconx.
- **Real literals are read exactly**, those below the smallest normal
  double too: iconx reads `1e-320` as `1.0`.

## The toolchain

- **There is no separate translator and linker** (icont), and nothing is
  written beside your sources. `gicon run` translates and runs a program;
  `gicon build` writes one executable file, which runs on the root's
  `gcon-vm` ([the built program](internals/program.md)).
- **Linking is from source.** `link name` finds `name.icn`, not
  `name.u1`; [where linked files are found](help/library.md) gives the
  search order. A file that declares `main` is passed over, as icont
  passes over a source file that was never translated.
- **Memory:** gicon has one collected heap, not iconx's regions.
  `&allocated` counts the bytes allocated since the program started;
  `&regions` gives iconx's initial sizes and `&storage` gives zeros.
  iconx's memory variables (`BLKSIZE`, `STRSIZE`, ...) have no effect,
  and there is no limit on co-expressions (`COEXPSIZE`).
- **`&version`** is `"gicon vX.Y.Z (Icon Language Version 9.5)"`: it names the implementation, as iconx's names Arizona's release.
- **What is shipped:** gicon replaces *using* Icon, not Arizona's whole
  distribution. `lib/ipl` holds the IPL's procedures and include files,
  the programs Arizona builds into its `bin` (`colrbook`, `colrpick`,
  `fontpick`, `palette`, `vib`, `wevents`, `xgamma`, all built into the
  root's `bin`) and the C functions (`link cfunc`, as
  `lib/libcfunc.so`). vib builds its prototypes with `gicon build`, as
  there is no icont. The rest of the IPL is in
  [Arizona's repository](https://github.com/gtownsend/icon).
