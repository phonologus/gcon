# Gcon

> **New to Gcon? Start with the [Introduction to Gcon](doc/intro.md).**
> If you know Icon 9.5 you will feel right at home; it shows what Gcon
> adds, in examples you can run: text read by code point and by
> grapheme, usets, classic scanning and reversal that keep accents,
> flags and emoji whole.
> Once built, `gcon doc intro` opens it in your browser.

Gcon is a dialect of the [Icon](https://www.cs.arizona.edu/icon/)
programming language, version 9.5. If you know Icon 9.5 you will feel
right at home, but Gcon adds a few things of its own to the language.
It is written in C: a translator, a virtual machine and several
graphics display servers. One script builds everything for your
platform, and there is no `make Configure` step. Gcon:

- **Runs Icon 9.5 programs** as they are: `gcon build` and `gcon run`
  take a `.icn` program whole and compile it as Icon 9.5. They give
  iconx's output on Icon's own test suite (but where Gcon follows the
  book of the language over icont: [Differences from Icon
  9.5](doc/icon95.md)), and the Icon Program
  Library runs, graphics included.
- **Runs two and a half to three and a half times as fast** as iconx:
  Icon's and Jcon's benchmark programs in 0.42 of its time, the
  Benchmarks Game's problems in 0.29, and co-expressions hundreds of
  times faster
  ([Performance](doc/performance.md)).
- **Draws natively:** Cocoa on macOS, Wayland and X11 elsewhere, a
  portable SDL3 server, and a headless one for pictures without a screen.
- **Adds a few things of its own:** Gcon source, a file named `.gcn`,
  has usets, the Unicode counterpart of csets, written `$'...'`. Given
  a uset, the string scanning functions read the subject as UTF-8. A
  handful of new built-ins support them, and `link unicode` adds the
  Unicode character classes ([Strings and Unicode](doc/unicode.md)). A
  name beginning with `_` is private to its file
  ([Differences from Icon 9.5](doc/icon95.md)).
- **Comes with modern tools:** one `gcon` command that runs, builds,
  formats and checks programs, serves as a language server, and carries
  its own manual and documentation.
- **Builds pure Icon too:** `./build.sh --gicon` builds gicon from
  the same tree, an implementation of Icon 9.5 exactly, for `.icn`
  files, with Gcon's runtime, display servers and tools and Icon's
  own help and documentation. Gcon's
  [editor support](doc/editors.md) (Zed, VS Code, any language-server
  client) serves both languages.

```
$ cat hello.gcn
procedure main()
   local s
   s := "H" || uchar(233) || "llo, 世界!"
   write(s, " is ", *s, " bytes. The characters are:")
   with &codepoints do every writes("<", !s, "> ")
   write()
end
$ gcon run hello.gcn
Héllo, 世界! is 15 bytes. The characters are:
<H> <é> <l> <l> <o> <,> < > <世> <界> <!>
```

## Quick start

You need a C compiler. For graphics, `./build.sh` builds the platform's
own display servers: on macOS the Cocoa one, which needs nothing more;
elsewhere the Wayland and X11 ones, where their libraries are installed
(on Debian and Ubuntu, `libwayland-dev wayland-protocols
libxkbcommon-dev libfontconfig-dev libfreetype-dev` for Wayland, and `libx11-dev` for
X11; `libX11-devel` on Fedora). gcon-vm uses Wayland's where there is a
compositor, else X11's. Without either, everything but windowing works:
programs can still draw non-interactively on hidden canvases.

```sh
git clone https://github.com/phonologus/gcon
cd gcon
./build.sh                          # builds into the checkout; no network
export PATH=$PWD/bin:$PATH          # the only set-up needed
gcon run hello.gcn
```

- On **macOS**, install the Xcode Command Line Tools.
- `./build.sh --withX11` builds the X11 server instead (on macOS under
  XQuartz), for Arizona Icon's exact pictures; `--withSDL` the portable
  SDL3 server, which needs SDL3's development files (`brew install sdl3`;
  on Linux, the packages are listed in `graphics/linux-packages.txt` for
  Debian and Ubuntu, `graphics/linux-packages-fedora.txt` for Fedora).
  [Graphics](doc/graphics.md) says more.

```sh
gcon run prog.gcn [args]            # translate and run; nothing is written
gcon build prog.gcn                 # write ./prog, a runnable program
gcon fmt -w *.gcn                   # format sources in place
gcon vet prog.gcn                   # report likely mistakes
gcon lsp                            # language server, for your editor
gcon help [command | topic]         # the manual
gcon doc [name]                     # the documentation, in your browser
```

## Documentation

`gcon doc` opens the documentation of the Gcon you have built in your
browser, and `gcon help` is the manual of the commands. The same pages
are here, in [doc](doc/index.md):

- [Introduction to Gcon](doc/intro.md) (`gcon doc intro`)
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
vm/tests/shootout.sh -list        # their names, and what each exercises
vm/tests/shootout.sh binarytrees  # one of them
```

Each program's output is checked against Arizona iconx's, by checksum,
and then timed: wall-clock seconds, the best of three. Besides Gcon,
the scripts run iconx where they find it (`ICONBIN` naming a directory
holding `icont` and `iconx`, or a clone of
[Arizona's sources](https://github.com/gtownsend/icon) beside this one,
which they build), and Jcon where `JCONT` names its `jcont`.

### Adding your implementation

To time another implementation of Icon beside these, name its compiler
after `-with`, then the test:

```sh
vm/tests/shootout.sh -with unicon binarytrees
```

The script builds and runs `binarytrees.icn` with each system, checks
each one's output, and adds a column for the new system, named after
its compiler:

```
program          iconx s    gcon s  unicon s gcon/iconx unicon/iconx
binarytrees        0.358     0.195     0.454      0.55      1.27
```

Leave out the test to run them all. Flags the compiler needs go in
quotes with it (`-with 'unicon -s'`), and a compiler that is not on
your `PATH` is given by its path (`-with ~/unicon/bin/unicon`). It is
expected to build a program it can run as icont does,
from `-o PROGRAM FILE.icn`, as Unicon's, Jcon's and Gcon's do (`-with 'gcon build'`);
the scripts' headers say how to describe one that builds otherwise.
`-with` may be given more than once, and `-no NAME` leaves out one of
the defaults (`-no gcon`, say). A system that cannot build a program,
or whose output differs, gets a `-` and a message saying why. All of
this works for `bmark.sh` too. Object Icon's `oit` works as well, once
its `paths.sh` is sourced: `shootout.sh` adds the two lines its dialect
needs, and `bmark.sh`, whose programs use keywords it lacks, leaves it
out.

Current results, including Jcon on
OpenJDK 25, Unicon 13.3 and Object Icon, are in [Performance](doc/performance.md)
(`gcon doc performance`).

## Licence

Gcon is under the MIT licence; see [LICENSE](LICENSE). The Icon Program
Library's files ported to Gcon, in `lib/gcon` and `progs`, are in the
public domain ([NOTICE](NOTICE)). The display servers'
vendored fonts and stb_truetype (`deps/fixed`, `deps/stb`) are in the
public domain, and the Unicode Character Database in `deps/unicode` is under the Unicode
License v3 (`deps/unicode/LICENSE`). The benchmarks in `vm/tests/bmark` are
Jcon's, under its notice (`vm/tests/bmark/COPYRIGHT`), and two public-domain
inputs of Unicon's suite (`vm/tests/bmark/README`).
