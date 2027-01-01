# Differences from Icon 9.5

Gcon is a dialect of Icon 9.5. If you know Icon 9.5 you will feel
right at home, but Gcon adds a few things of its own to the
language: Unicode, and names private to a file. Gcon source is a
`.gcn` file. Gcon also builds and runs whole programs of Icon 9.5,
`.icn` files, compiled as Icon 9.5 as they are written
([Icon 9.5 programs](#icon-95-programs)); for Icon 9.5 exactly,
`./build.sh --gicon` builds gicon, an implementation of Icon 9.5
alone, from the same tree. Beyond the language Gcon
differs in graphics, a few corners of how a program runs, and the
toolchain.

## Icon 9.5 programs

`gcon build prog.icn` and `gcon run prog.icn` build a program of
Icon 9.5: `prog.icn`, the files it links (`.icn` files first, in
the current directory, then on `IPATH`, then the Icon Program
Library the root ships, `lib/ipl`, as it is; then Gcon's library, its
ports of the IPL's
files among them) and the files they `$include`. Each file is
compiled in its own language, by its suffix, as it is written: in
a `.icn` file `with` is an identifier, Gcon's built-ins and
keywords are not names, and a name beginning `_` is as any other.
Errors, `&file`, `&line` and tracebacks name the source as it is.
A program whose main file is a `.icn` file sees nothing of Gcon's as
it runs: `function()` and string invocation find none of Gcon's
functions, and Gcon's run-time errors have no text.
`_X_WINDOW_SYSTEM` is never defined: a program runs as on an Icon
built without X11. A Gcon program may link a `.icn` file too, where
no `.gcn` file of the name is found ([where linked files are
found](help/library.md)).
Gcon's tools read a `.icn` file as Icon 9.5 too: `gcon fmt` formats
it, `gcon vet` vets it, and `gcon lsp` edits it, offering none of
Gcon's names.

## Unicode

Gcon has Unicode support ([Strings and Unicode](unicode.md)):

- **usets**, sets of Unicode characters, written `$'...'`. A uset
  literal may hold ranges, `$'a..z'`, and code points as `\[hex]`:
  `$'caf\[e9]\[1f600]'`.
- **`$"..."` strings**, ordinary strings whose literal also takes
  `\[hex]`: `$"caf\[e9]"`.
- **The keyword `&uset`**, every Unicode character.
- **`with p do e`**, which reads strings within e by the step p, and
  the steps `&bytes`, `&codepoints` and `&graphemes` ([`with`](ref/control.md#with-expr1-do-expr2));
  `with` is a reserved word.
- **Built-ins:** `uchar`, `uord`, `uset`, `uvalid` and `uimage`, and
  the step over one character, `unext` and `uprev`, and over one grapheme,
  `gnext` and `gprev`, with `ufull` and `umember`; `uwidth`, the width in
  terminal columns;
  with `link unicode`, `uclass` (the
  Unicode character classes).

A 9.5 program is almost always a Gcon program as it is, named `.gcn`.
The exceptions are `with`, a reserved word, and an undeclared local
named as one of these built-ins, which in Gcon is the built-in.

Strings and csets are 9.5's, their
literals and images included: `"\u00e9"` is the letters `u00e9`,
`'a..z'` the members `.`, `a` and `z`, and `image("café")` is
`"caf\xc3\xa9"`, as under iconx.

`gcon vet -icon95` reports any use of these additions, for code that
must also run under Arizona Icon or icon95.

## Names across files

Icon 9.5 has one namespace: every procedure, record and global of
every file of a program is a name in every other, and `global x` in
two files is one variable `x`, which they share. Gcon keeps that,
with one difference:

- **A name beginning with `_` is private to its file.** A procedure
  or global named `_helper` is a name only in the file that declares
  it; another file may have its own `_helper`, and neither sees the
  other's (nor does `proc("_helper")`). Records are never private:
  a record's name is its values' type.

Two files that declare the same global, neither linking the other,
may share it by accident; `gcon vet` warns of that.

## The process

- **The keyword `&pid`**, the process id of the running program, an
  integer, constant through the run ([&pid](ref/keywords.md#pid)).
  Icon 9.5 has no way to know it.

- **Processes both read and written**, `open(s, "pb")`, an error in Icon
  9.5: writing never waits, `close(f, "w")` ends the process's input
  alone, [arrived](ref/files.md#arrived) reads what has come so far, and
  [kill](ref/files.md#kill) ends it ([open](ref/files.md#open)).
- **The terminal held open for its keys**, `open("/dev/tty", "k", s)`, an
  error in Icon 9.5, and put back however the program ends
  ([open](ref/files.md#open)); its size, [ttysize](ref/files.md#ttysize).
- **Waiting for several things at once**, files, processes and windows,
  whichever is ready first: [wait](ref/files.md#wait).
- **Tasks and channels**, Go's, by `link chan`
  ([Tasks and channels](chan.md)). Under them are the function
  `switch(C)`, which goes from one co-expression to another without
  activating it ([switch](ref/system.md#switch)), and the keyword
  `&elapsed`, the real time of the run in milliseconds
  ([&elapsed](ref/keywords.md#elapsed)).

## Digests

- **The function `sha256(s)`**, the SHA-256 digest of the bytes of `s`
  as 64 lower-case hex digits ([sha256](ref/strings.md#sha256)): to
  check that a file is the one expected.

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
- **More image formats:** PNG, JPEG, BMP and QOI as well as GIF; a PNG
  or JPEG turned upright as its EXIF orientation says.
- **Antialiasing**, Gcon's `antialias` attribute, on by default except
  in the X11 server.
- **Images scaled and toned:** the functions `ScaleArea`, `CopyArea` to
  a destination of another size, and `ToneArea`, an area's tone
  corrected (a channel alone, levels, gamma, invert): to read a large
  photograph zoomed and scrolled ([ScaleArea](ref/graphics.md#scalearea),
  [ToneArea](ref/graphics.md#tonearea)). Icon 9.5 has no means to do
  either.
- **Not supported:** the colour forms `rgb:r/g/b` and `RGBi:...`.

## Where the book and icont differ

Icon 9.5 is defined by its book, *The Icon Programming Language*, third
edition, with the 9.5 release notes; icont, Arizona's implementation,
differs from the book in a few corners. Gcon follows the book there, in
`.gcn` and `.icn` files alike; gicon follows icont. `gcon vet` warns of
each of these in a `.icn` file, where a program may count on icont's
reading.

- **`x[i+:j]` starts at position i and is j long**, and `x[i-:j]` is the
  j characters (or values) to the left of i, as the book's Chapter 4
  says; a section that would run past either end fails. icont adds `i`
  and `j` as numbers first, so `"abc"[-3+:5]` is `"a"` there and fails
  in Gcon, and `"abc"[0+:1]` is `"abc"` there and fails in Gcon
  ([x1\[i1+:i2\]](ref/operators.md#x1i1i2-1)).
- **`()` and `{}` are expressions whose value is `&null`**, wherever
  they are. icont takes them for an omitted expression in four places:
  `[()]` is an empty list there and a list of one `&null` in Gcon;
  `f(())` passes no argument there and one in Gcon; `if e1 then e2 else
  {}` fails there when `e1` fails, and produces `&null` in Gcon; and
  `{}(e1, e2)` produces `e2` there and is run-time error 106 in Gcon.
- **A backslash before a character that is not an escape gives that
  character.** icont's table also reads `\8` and `\9` as `\b` and `\t`,
  and the capitals `\B`, `\D`, `\E`, `\F`, `\L`, `\N`, `\R`, `\T` and
  `\V` as the lower-case escapes; in Gcon `"\N"` is `"N"`, as the book's
  list of escapes has it.
- **`end` may follow the last expression on its line**, as the book's
  grammar allows: `procedure main(); write(1) end` is a program. icont
  wants a `;` or a newline before `end`.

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
- **Linking is from source.** `link name` finds `name.gcn`, not
  `name.u1`; [where linked files are found](help/library.md) gives the
  search order. A file that declares `main` is passed over, as icont
  passes over a source file that was never translated.
- **Memory:** Gcon has one collected heap, not iconx's regions.
  `&allocated` counts the bytes allocated since the program started;
  `&regions` gives iconx's initial sizes and `&storage` gives zeros.
  iconx's memory variables (`BLKSIZE`, `STRSIZE`, ...) have no effect,
  and there is no limit on co-expressions (`COEXPSIZE`).
- **`&version`** is `"Gcon vX.Y.Z (Icon Language Version 9.5)"`: it names the implementation, as iconx's names Arizona's release.
- **What is shipped:** Gcon replaces *using* Icon, not Arizona's whole
  distribution. Its library, `lib/gcon`, holds the IPL's files that
  Gcon's programs need, ported to Gcon ([the IPL, ported](ipl/index.md)),
  besides its own. The programs Arizona builds into its `bin`
  (`colrbook`, `colrpick`, `fontpick`, `palette`, `vib`, `wevents`,
  `xgamma`) are ported to Gcon, in `progs`, and built into the root's
  `bin`; `vib` writes Gcon (`.gcn` files, and builds its prototypes
  with `gcon build`). The IPL itself, as Arizona ships it, is in
  `lib/ipl`, its C functions (`link cfunc`) built into
  `lib/libcfunc.so`: its procedures and include files, and the
  sources of those programs, which `gcon build` builds as they are.
  The rest (its other programs, packages and data) is in [Arizona's
  repository](https://github.com/gtownsend/icon).
