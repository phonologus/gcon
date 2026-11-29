# Gcon

Gcon is an implementation of the [Icon](https://www.cs.arizona.edu/icon/)
programming language, version 9.5, written in C. It has a translator,
a virtual machine and a graphics display server. One script builds the
lot, and there is no `make Configure` step. Compared with Arizona's
icont/iconx, it:

- **Runs Icon 9.5 programs unchanged.** They give iconx's output on Icon's
  own test suite, and the Icon Program Library runs, graphics included.
- **Runs two to three times as fast** as iconx: Icon's and Jcon's benchmark
  programs in 0.45 of its time, the Benchmarks Game's problems in 0.36,
  and co-expressions hundreds of times faster
  ([Performance](doc/performance.md)).
- **Draws natively:** Cocoa on macOS, Wayland and X11 elsewhere, a
  portable SDL3 server, and a headless one for pictures without a screen.
- **Keeps Icon 9.5's strings and csets,** which are bytes, and adds
  usets for UTF-8 text, kept apart from them
  ([Strings and Unicode](doc/unicode.md)).
- **Comes with modern tools:** one `gcon` command that runs, builds,
  formats and checks programs, serves as a language server, and carries
  its own manual and documentation.

```
$ cat hello.icn
procedure main()
   write("h", uchar(233), "llo, wörld: ", *"wörld", " bytes")
end
$ gcon run hello.icn
héllo, wörld: 6 bytes
```

## Quick start

You need a C compiler. For windows, `./build.sh` builds the platform's
own display servers: on macOS the Cocoa one, which needs nothing more;
elsewhere the Wayland and X11 ones, where their libraries are installed
(on Debian and Ubuntu, `libwayland-dev wayland-protocols
libxkbcommon-dev libfontconfig-dev` for Wayland, and `libx11-dev` for
X11; `libX11-devel` on Fedora). gcon-vm uses Wayland's where there is a
compositor, else X11's. Without either, everything but windows works,
drawing on hidden canvases included.

```sh
git clone https://github.com/phonologus/gcon
cd gcon
./build.sh                          # builds into the checkout; no network
export PATH=$PWD/bin:$PATH          # the only set-up needed
gcon run hello.icn
```

- On **macOS**, install the Xcode Command Line Tools.
- `./build.sh --withX11` builds the X11 server instead (on macOS under
  XQuartz), for Arizona Icon's exact pictures; `--withSDL` the portable
  SDL3 server, which needs SDL3's development files (`brew install sdl3`;
  on Linux, the packages are listed in `graphics/linux-packages.txt` for
  Debian and Ubuntu, `graphics/linux-packages-fedora.txt` for Fedora).
  [Graphics](doc/graphics.md) says more.

```sh
gcon run prog.icn [args]            # translate and run; nothing is written
gcon build prog.icn                 # write ./prog, a runnable program
gcon fmt -w *.icn                   # format sources in place
gcon vet prog.icn                   # report likely mistakes
gcon lsp                            # language server, for your editor
gcon help [command | topic]         # the manual
gcon doc [name]                     # the documentation, in your browser
```

## Documentation

`gcon doc` opens the documentation of the Gcon you have built in your
browser, and `gcon help` is the manual of the commands. The same pages
are here, in [doc](doc/index.md):

- [Getting started](doc/start.md) and [editors](doc/editors.md)
- [Differences from Icon 9.5](doc/icon95.md),
  [strings and Unicode](doc/unicode.md), [graphics](doc/graphics.md)
- [Performance](doc/performance.md) and
  [how Gcon is checked](doc/checking.md)
- [Internals](doc/internals/index.md): the built program, the
  instructions, the virtual machine, C functions and the graphics
  protocol

Working on Gcon itself: [design/development.md](design/development.md)
(building, testing, releases) and [design/design.md](design/design.md)
(the decisions and their reasons).

## Benchmarks

Two suites come with Gcon for comparing implementations of Icon like
for like. Their programs are plain Icon 9.5, one file each; every
output is checked; and any implementation can be added to the table.

- `vm/tests/bmark.sh`: Icon's own five benchmarks (concord, deal,
  ipxref, queens, rsg, from Icon 9.3's `tests/bench` by way of Jcon) and
  two applications from Jcon, at sizes for today's machines; with
  `-unicon`, the five at the sizes and on the inputs of Unicon's suite.
- `vm/tests/shootout.sh`: nine problems of the
  [Computer Language Benchmarks Game](https://benchmarksgame-team.pages.debian.net/benchmarksgame/),
  written for Gcon from the problems' descriptions, each one's output
  matching the one the Benchmarks Game publishes.

### Running them

From the top of the checkout (they need a C compiler, and build Gcon
themselves):

```sh
vm/tests/bmark.sh                 # Icon's five and two of Jcon's programs
vm/tests/bmark.sh -unicon         # Icon's five at Unicon's sizes, on its inputs
vm/tests/shootout.sh              # the nine Benchmarks Game problems
vm/tests/shootout.sh binarytrees  # one of them
```

Each program's output is checked against Arizona iconx's, by checksum,
and then timed: wall-clock seconds, the best of three. Besides Gcon,
the scripts run iconx where they find it (`ICONBIN` naming a directory
holding `icont` and `iconx`, or a clone of
[Arizona's sources](https://github.com/gtownsend/icon) beside this one,
which they build), and Jcon where `JCONT` names its `jcont`.

### Adding your implementation

Give `-with` a name for your implementation's column and two commands:
how it builds a program, and how it runs one. Each program comes as a
single source file, and the scripts fill in two placeholders: `%s`, the
source file, and `%o`, the program to build and then run. Unicon, for
example, builds `prog` from `prog.icn` with `unicon -s -o prog
prog.icn`, and the result runs as `prog`; so, with `unicon` on your
`PATH`, type the placeholders as they are, in single quotes:

```sh
vm/tests/shootout.sh -with unicon 'unicon -s -o %o %s' '%o' binarytrees
```

For binary-trees the script then builds and runs, in a directory of its
own:

```sh
unicon -s -o ./binarytrees.unicon binarytrees.icn
./binarytrees.unicon 14
```

and the table has a column for it:

```
program          iconx s    gcon s  unicon s gcon/iconx unicon/iconx
binarytrees        0.358     0.200     0.457      0.56      1.28
```

The same works for `bmark.sh`. `-with` may be given more than once, and
`-no NAME` leaves out one of the defaults (`-no gcon`, say). A system
that cannot build a program, or whose output differs, gets a `-` and a
message saying why. The results so far, with Jcon on OpenJDK 25 and
Unicon 13.3, are in [Performance](doc/performance.md)
(`gcon doc performance`).

## Licence

Gcon is under the MIT licence; see [LICENSE](LICENSE). The Icon Program
Library in `lib/ipl` is in the public domain; [NOTICE](NOTICE)
reproduces the copyright notices on the card bitmaps in
`lib/ipl/gprocs/cardbits.icn`, as a precaution. The display servers'
vendored fonts and stb_truetype (`deps/fixed`, `deps/stb`) are in the
public domain, and the Unicode Character Database in `deps/unicode` is under the Unicode
License v3 (`deps/unicode/LICENSE`). The benchmarks in `vm/tests/bmark` are
Jcon's, under its notice (`vm/tests/bmark/COPYRIGHT`), and two public-domain
inputs of Unicon's suite (`vm/tests/bmark/README`).
