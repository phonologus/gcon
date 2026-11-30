# Differences from Icon 9.5

Gcon's language is Icon 9.5's. A file that says `link unicode` adds
Gcon's Unicode support, for that file alone:

- usets, written `u'...'`, with ranges and the escapes `\u` and `\U`,
  after Go's (`u'a..z'`, `u'caf\u00e9'`), and the keyword `&uset`
- four built-ins: `uchar`, `uord`, `uset` and `uvalid`
- `uclass`, the Unicode character classes

[Strings and Unicode](unicode.md) describes them. Without the link, a
file is exactly 9.5's: the four names are ordinary identifiers (an
undeclared one is a local), `u'...'` and `&uset` are errors, as they
are in 9.5, and `proc("uset")` fails. Strings and csets are 9.5's
everywhere, their literals and images included: `"\u00e9"` is the
letters `u00e9`, `'a..z'` the members `.`, `a` and `z`, and
`image("café")` is `"caf\xc3\xa9"`, as under iconx. `gcon vet -icon95`
reports any use of Gcon's additions, for code that must also run under
Arizona Icon.

The other differences are in graphics, which no longer uses X11
([Graphics](graphics.md)), in how a program runs, and in the toolchain.

## Running

- **Output is buffered.** iconx flushes a file after every `write`,
  `writes` and `stop`; Gcon writes its output in large blocks, as C's
  stdio and Go's `bufio` do. It flushes standard output before reading
  standard input (so a prompt appears before the program waits for its
  answer) and before writing to `&errout` (so the two come out in the
  order they were written), when the program calls `flush`, and when it
  ends. A program whose output is watched as it runs, a log followed
  with `tail -f` or read line by line from a pipe, shows it in blocks
  unless it calls `flush`; output not yet written is lost if the
  program is killed outright. It is much of why Gcon is fast at output:
  writing a quarter of a million lines takes iconx a system call each
  ([Performance](performance.md)).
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
- **`&version`** is `"Icon Version 9.5 (Gcon)"`, and `&features`
  includes `SDL graphics` in place of `X Windows`.
- **What is shipped:** Gcon replaces *using* Icon, not Arizona's whole
  distribution. `lib/ipl` holds the IPL's procedures and include files,
  the programs Arizona builds into its `bin` (`colrbook`, `colrpick`,
  `fontpick`, `palette`, `vib`, `wevents`, `xgamma`, all built into the
  root's `bin`) and the C functions (`link cfunc`, as
  `lib/libcfunc.so`). The rest of the IPL is in
  [Arizona's repository](https://github.com/gtownsend/icon).
