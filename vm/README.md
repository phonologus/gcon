# gcon-vm

The virtual machine for Gcon, in C. Gcon translates Icon 9.5 programs
to its bytecode; this VM runs that bytecode. It is the counterpart of
iconx to Gcon's icont.

**Status: running programs.** `gcon-vm prog args...` runs a program Gcon
has built (`gcon build`), with iconx's results on Gcon's program tests
and Icon's own suite; `gcon-vm -dis prog` lists one (`gcon dis` calls
it). Memory is managed by a precise mark-and-sweep collector. It has
every Icon 9.5 function, including `loadfunc`: C functions written to
9.5's `icall.h` (`include/icall.h`) recompile unchanged. Graphics goes
to Gcon's display server (`../graphics`). See
[design/design.md](design/design.md) for why the VM is in C and how it is
built.

## Building

    ./build.sh

needs only a C compiler (C11, with the computed-goto extension that GCC
and Clang provide), and leaves `bin/gcon-vm`. `$CC` and `$CFLAGS` are
used if set.

## Using it with Gcon

gcon-vm is part of Gcon, and Gcon's `build.sh` installs it in the
root's `libexec`. To install it in another root:

    tools/install.sh [gcon-root]

copies `bin/gcon-vm` to that root's `libexec` (by default this
checkout's), where `gcon run`, and so every program Gcon builds, finds
it and hands programs to it. `GCONVM` overrides the choice (a path to a
gcon-vm); `gcon env` shows it. gcon-vm can also be run directly on a
built program:

    gcon-vm [-progname name] program [argument ...]

## Testing

The tests need Gcon (built from this checkout, `..`, or `$GCON`) and
the Icon sources beside the checkout (`../../icon`); building gcon-vm
needs neither.

    tests/programs.sh

runs Gcon's program tests (`tests/programs`, expected results recorded
from iconx).

    tests/conformance.sh

runs Icon's own suite (`../../icon/tests/general`) as its `Test-icon`
does and compares with iconx's output; `tests/conformance.txt` lists
the tests that pass.

    tests/expected.sh

runs the reference tests and the IPL's programs (`../icon/tests/general`,
`../icon/ipl/progs`) and compares output, messages and exit status with
their recorded runs in `tests/expected/` (recorded from Gcon's Go VM
while it was the reference; see `tests/expected/README`).

    tests/damage.sh tests/programs/arith.gcn

checks every truncation and every changed byte of a built program:
gcon-vm, built with the address and undefined-behaviour sanitizers,
must report each exactly as the root's gcon-vm does.

    tests/loadfunc.sh

builds `tests/argext.c` against `include/icall.h` into a library, loads
and calls its functions through `loadfunc` and compares with
`tests/loadfunc.std`, and with iconx's run of the same program and
library where iconx is found.

    tests/graphics.sh

draws on a hidden canvas through the display server and compares with
`tests/graphics.std`.

    tests/window.sh

opens real windows (briefly; it needs a display), with keystrokes and
clicks scripted through the display server, and compares each
program's output with the expected (`tests/window/`).

    tests/ref.sh

runs icon-sdl's reference drawing programs and compares their images
with unmodified Icon's under X11 (`tests/ref/expected`), within each
server's tolerances (`tests/ref/tolerance`, `tolerance-x11`, ...).

    tests/arizona.sh [prog.gcn|prog.icn ...]

runs graphics programs (by default the ones Gcon ships, `../progs`, each
beside the Arizona original it names)
under Gcon (with its X11 server) and under Arizona Icon's own iconx,
built with X11 from `../icon` (`../tools/arizona/build.sh`), on a
private Xvfb, and compares their output and exit status; without
Arizona's tree or Xlib it does nothing.
`tests/bench.sh` times micro-benchmarks on gcon-vm and iconx, and
`tests/strbench.sh` string and cset operations on a 1,000-byte subject,
and `tests/bmark.sh` whole programs, Jcon's benchmarks (`tests/bmark`,
under Jcon's notice), with iconx and Jcon (`JCONT`) where found, checking
their output against `tests/bmark/sums`, recorded from iconx; `-unicon`
runs Icon's five at the sizes and with the inputs of Unicon's suite.
`tests/shootout.sh` runs nine Benchmarks Game problems written for Gcon
(`tests/shootout`), checked against the outputs the Benchmarks Game
publishes (`sums.ref`) and iconx's (`sums`), timed beside iconx and Jcon.
Both take any other implementation with `-with NAME BUILD RUN` and drop
a default with `-no NAME` (`tests/benchlib.sh`, which they share).

`src/gen_tables.c` holds the names of Gcon's operations and built-ins;
it was generated from the Go reference and is maintained by hand.
`src/unicode.c`, which characters are printable (for images), is
generated from the Unicode Character Database by `tools/mkunicode.sh
VERSION` (with `tools/mkunicode.c`), run when moving to a new Unicode
version.

## Licence

MIT; see [LICENSE](LICENSE). Code taken from the reference
implementation of Icon (public domain) is marked where it is used.
