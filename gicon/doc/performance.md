# Performance

gicon is compared here with Arizona's iconx, the reference
implementation of Icon 9.5, and with three other implementations of
Icon: Jcon, Unicon and Object Icon. Everything was measured on
2026-11-29, on an Apple M5 under macOS (Apple clang 21): wall-clock
times, the best of three. Every program's output was checked, so that
a time is only ever that of a right answer.

## The benchmarks

- **Micro-benchmarks** (`vm/tests/bench.sh`): loops of one operation
  each, built for iconx and gicon; nanoseconds per iteration.
- **Icon's own benchmarks** (`vm/tests/bmark.sh`): the five of Icon
  9.3's `tests/bench` (concord, deal, ipxref, queens, rsg) and two
  applications (tgrlink, geddump), as Jcon distributes them
  (`vm/tests/bmark`, under Jcon's notice), with their inputs enlarged
  for today's machines: concord over 8 copies of its text, deal of
  50,000 hands, ipxref over 50 copies of Jcon's `tran/bytecode.icn`,
  queens of 12, rsg writing 125,000 poems. With `-unicon`, the five at
  the sizes and on the inputs of Unicon 12's suite instead.
- **The Benchmarks Game** (`vm/tests/shootout.sh`): nine of the
  [Computer Language Benchmarks Game](https://benchmarksgame-team.pages.debian.net/benchmarksgame/)'s
  problems, written for gicon in plain Icon from the problems'
  descriptions (`vm/tests/shootout`), at Unicon 12's sizes (but
  reverse-complement's input: fasta's output for 2,500,000). Each
  program's output matches the one the Benchmarks Game publishes.

The two whole-program suites check every system's output against
iconx's, and take any other implementation of Icon with `-with`: the
README's "Benchmarks" says how to rerun them, and to add yours.

## gicon and iconx

**Micro-benchmarks** (`bench.sh`'s loops, twenty million iterations,
ns per iteration):

| benchmark | iconx | gicon | gicon / iconx |
|---|---:|---:|---:|
| empty loop | 6.8 | 1.4 | 0.21 |
| `*s` | 9.2 | 3.2 | 0.35 |
| `x + 407` | 14.2 | 3.3 | 0.23 |
| `L[3]` | 14.1 | 3.5 | 0.25 |
| `p()` | 15.1 | 5.8 | 0.38 |
| `q(1, 2)` | 30.0 | 9.4 | 0.31 |
| `s ? upto(c)` | 39.2 | 11.6 | 0.30 |
| `s ? find(s2)` | 38.9 | 11.2 | 0.29 |
| `move(1)` | 35.7 | 8.1 | 0.23 |
| `left("a", 10)` | 25.3 | 11.1 | 0.44 |
| `map(...)` | 26.4 | 16.8 | 0.63 |
| table insert and delete | 35.9 | 14.5 | 0.40 |
| `pop(push(L, 0))` | 26.5 | 10.2 | 0.38 |
| `pop(push(E, 0))`, E empty | 26.7 | 10.2 | 0.38 |
| `@C`, a co-expression switch | 2,609 | 12.1 | 0.005 |
| `@(create 1)` | 17,610 | 41.1 | 0.002 |

Leaving out the co-expressions, the geometric mean is **0.33** of
iconx's time (the co-expressions' rows are of two million iterations,
`bench.sh`'s default). iconx gives each co-expression its own C stack and
switches between them in assembly. gicon's VM is not recursive, so a
co-expression is just a VM state, and a switch costs about as much as a
procedure call.

**Whole programs:** over Icon's own benchmarks gicon takes **0.48** of
iconx's time, and over the Benchmarks Game's problems **0.35**
(measured on 2026-11-30, v0.8.0, as are the whole-program tables in
the sections below, beside each implementation; before v0.8.0's
flushing, below, they were 0.45 and 0.30). A
program that does nothing takes 1.8 ms under iconx and 2.1 ms under
gicon. On a real program, a signal-processing
application (records in a big list, field access in a tight loop), the
main pass over 730,000 samples took 1,265 ms against iconx's 2,710
(measured on 2026-11-26, before most of the tuning above).

**Output is flushed as iconx flushes it:** after every `write`,
`writes` and `stop`, a system call each, so a program's output is
never held back. Until v0.8.0 gicon wrote standard output in large
blocks, and output-heavy programs show the difference.
reverse-complement writes 416,671 lines of 60 bytes: it took 0.094 s
buffered and takes 0.334 s now, against iconx's 0.739 (in a run timed
phase by phase, writing took iconx 480 ms and buffered gicon 18; reading
and appending the lines, 400 against 90, since gicon appends in place).
fasta went from 0.187 s to 0.210 (iconx 0.556), and of Icon's own,
tgrlink from 0.055 to 0.074 and geddump from 0.032 to 0.040 (short
runs, mostly output); the programs that compute rather than write did
not change.

## gicon and Jcon

Jcon (Townsend and Proebsting, 1999) translates Icon to JVM bytecode,
so it gets a JIT compiler for free. Measured with the current Jcon
(commit a50d4d8) on OpenJDK 25.0.5 (Temurin, HotSpot): the scripts run
it where `JCONT` names its `jcont`. The micro-benchmarks below were
measured on 2026-11-29 (they do no output, so v0.8.0's flushing leaves
them as they were); the whole programs on 2026-11-30, with OpenJDK
25.0.5.1.

**Starting.** A program that does nothing takes 42 ms under Jcon,
which is the JVM starting. At `bench.sh`'s default of two million
iterations that is about 21 ns of each of Jcon's iterations, so these
micro-benchmarks use twenty million.

| benchmark | iconx | gicon | Jcon |
|---|---:|---:|---:|
| empty loop | 6.8 | 1.4 | 2.6 |
| `*s` | 9.2 | 3.2 | 2.9 |
| `x + 407` | 14.2 | 3.3 | 3.3 |
| `L[3]` | 14.1 | 3.5 | 12.3 |
| `p()` | 15.1 | 5.8 | 2.8 |
| `q(1, 2)` | 30.0 | 9.4 | 8.3 |
| `s ? upto(c)` | 39.2 | 11.6 | 9.2 |
| `s ? find(s2)` | 38.9 | 11.2 | 12.3 |
| `move(1)` | 35.7 | 8.1 | 8.9 |
| `left("a", 10)` | 25.3 | 11.1 | 10.3 |
| `map(...)` | 26.4 | 16.8 | 85.2 |
| table insert and delete | 35.9 | 14.5 | 15.3 |
| `pop(push(L, 0))` | 26.5 | 10.2 | 23.4 |
| `pop(push(E, 0))`, E empty | 26.7 | 10.2 | 20.5 |

The geometric means are 0.33 (gicon) and 0.43 (Jcon) of iconx's time.
Jcon is fastest where the JIT can inline or remove work (`p()` is a
call to an empty procedure, removed), and slowest at `map`, which Jcon
does in plain Java, and at lists.

**Co-expressions.** Jcon, like iconx, runs each co-expression on a
thread of its own. A switch, `@C`, takes 3,424 ns. `@(create 1)` takes
about 84 µs, and only about 8,000 of them can be made: a co-expression
that never finishes keeps its thread, and macOS allows 8,192 threads to
a process, after which Jcon stops with "Runtime malfunction: Java
exception".

**Icon's own benchmarks**, seconds, including starting:

| program | iconx | gicon | Jcon |
|---|---:|---:|---:|
| concord | 0.815 | 0.358 | 0.379 |
| deal | 0.488 | 0.323 | 0.321 |
| ipxref | 1.742 | 0.343 | 0.349 |
| queens | 0.622 | 0.282 | 0.317 |
| rsg | 0.708 | 0.421 | 0.448 |
| tgrlink | 0.097 | 0.073 | 0.153 |
| geddump | 0.076 | 0.040 | 0.140 |

At Unicon's sizes (`bmark.sh -unicon`): concord 0.286, deal 0.329,
ipxref 0.278, queens 0.319, rsg 0.232 (the Unicon section has iconx's
and gicon's). The geometric means are 0.48 (gicon) and 0.66 (Jcon) of
iconx's time; Jcon's 42 ms of starting is most of its time on the last
two. Wall-clock time flatters Jcon a little: the JVM compiles and
collects garbage on other cores. ipxref took Jcon 0.35 s but 0.98 s
of processor time (gicon 0.37, iconx 1.76; measured on 2026-11-29).

**The Benchmarks Game**, seconds:

| program | iconx | gicon | Jcon |
|---|---:|---:|---:|
| binary-trees 14 | 0.360 | 0.207 | 0.176 |
| fannkuch-redux 9 | 0.681 | 0.262 | 0.295 |
| fasta 250,000 | 0.545 | 0.213 | 0.259 |
| k-nucleotide | 3.019 | 0.256 | 0.333 |
| mandelbrot 750 | 2.633 | 0.614 | 0.363 |
| n-body 100,000 | 0.751 | 0.245 | (differs) |
| pidigits 7,000 | 0.898 | 0.832 | 0.902 |
| reverse-complement | 0.767 | 0.331 | 0.564 |
| spectral-norm 300 | 0.524 | 0.182 | 0.159 |

Over the eight Jcon runs, the geometric means are 0.35 (gicon) and 0.37
(Jcon) of iconx's time. Jcon leads on mandelbrot and spectral-norm,
loops of floating-point arithmetic that the JIT compiles, and on
binary-trees, allocation the JVM's collector is built for; gicon on the
rest. Jcon's n-body drifts from the others' in the last printed place
(-0.169079860 for -0.169079859 after 100,000 steps), so it is not
timed.

## gicon and Unicon

Unicon 13.3 (a pre-release, commit 5c04845), built with `./configure
--disable-graphics` and run with `-with unicon`. Its programs run on
its own iconx, derived from Arizona's. A program that does nothing
takes 16 ms to start, against 4 ms for iconx and for gicon (each run
through a shell here). Unicon seeds `&random` from the clock, so
`bmark.sh` gives deal and rsg `-s 0`, the seed Icon starts at; every
output is then the same.

**Icon's own benchmarks**, seconds, including starting:

| program | iconx | gicon | Unicon |
|---|---:|---:|---:|
| concord | 0.815 | 0.358 | 0.810 |
| deal | 0.488 | 0.323 | 0.379 |
| ipxref | 1.742 | 0.343 | 1.481 |
| queens | 0.622 | 0.282 | 0.450 |
| rsg | 0.708 | 0.421 | 0.683 |
| tgrlink | 0.097 | 0.073 | 0.092 |
| geddump | 0.076 | 0.040 | 0.135 |

**At Unicon's sizes** (`bmark.sh -unicon`: concord over Project
Gutenberg's *Notes from the Underground*, deal of 50,000 hands, ipxref
over 96 copies of the IPL's `sesrit.icn`, queens of 12, rsg of 50,000
poems; Unicon's own suite times these inside one program, without
starting one, under 1% of them for iconx and gicon):

| program | iconx | gicon | Unicon |
|---|---:|---:|---:|
| concord | 0.578 | 0.232 | 0.583 |
| deal | 0.498 | 0.325 | 0.383 |
| ipxref | 0.403 | 0.238 | 0.410 |
| queens | 0.627 | 0.279 | 0.451 |
| rsg | 0.288 | 0.175 | 0.282 |

**The Benchmarks Game**, seconds:

| program | iconx | gicon | Unicon |
|---|---:|---:|---:|
| binary-trees 14 | 0.360 | 0.207 | 0.454 |
| fannkuch-redux 9 | 0.681 | 0.262 | 0.480 |
| fasta 250,000 | 0.545 | 0.213 | 0.403 |
| k-nucleotide | 3.019 | 0.256 | 1.788 |
| mandelbrot 750 | 2.633 | 0.614 | 1.244 |
| n-body 100,000 | 0.751 | 0.245 | 0.483 |
| pidigits 7,000 | 0.898 | 0.832 | 0.936 |
| reverse-complement | 0.767 | 0.331 | 0.730 |
| spectral-norm 300 | 0.524 | 0.182 | 0.311 |

The geometric means, of iconx's time: Icon's own benchmarks, 0.48 (gicon)
and 0.96 (Unicon); at Unicon's sizes, 0.53 and 0.89; the Benchmarks
Game, 0.35 and 0.74.

## gicon and Object Icon

Object Icon (github.com/agrellum/objecticon, commit c660f08), built with
`./configure ac_cv_prog_cc_c23=no` and GNU make 4.4, and run with
`-with oit` after sourcing its `paths.sh`. Object Icon is a dialect of
Icon's rather than Icon: the Benchmarks Game's programs need two lines
before them there (`import io, util` and `$define sqrt Math.sqrt`,
`vm/tests/shootout/prelude/oit.prelude`), which `shootout.sh` adds, and
are otherwise the same. Icon's own benchmarks are not run on it: they
use keywords it lacks (`&input`, `&pi`, ...), and its own ports of them
print otherwise than iconx.

**The Benchmarks Game**, seconds:

| program | iconx | gicon | Object Icon |
|---|---:|---:|---:|
| binary-trees 14 | 0.358 | 0.207 | 0.419 |
| fannkuch-redux 9 | 0.682 | 0.268 | 0.460 |
| fasta 250,000 | 0.547 | 0.210 | 0.501 |
| k-nucleotide | 3.031 | 0.258 | 1.183 |
| mandelbrot 750 | 2.677 | 0.605 | 1.207 |
| n-body 100,000 | 0.750 | 0.246 | 0.558 |
| pidigits 7,000 | 0.900 | 0.835 | 0.891 |
| reverse-complement | | | not run (quadratic) |
| spectral-norm 300 | 0.528 | 0.180 | 0.438 |

Object Icon's reverse-complement is not run: it is quadratic, so its
time measures that alone (38.4 s when last timed, on 2026-11-29). It
reads lines and appends each to a string, which iconx does without
copying (the line `read` allocates is adjacent to the string), and
Object Icon, it seems, does not. Over the other eight, the geometric
means are 0.34 (gicon) and 0.73 (Object Icon) of iconx's time.

## What the comparisons found in gicon

Concatenation copied both strings, so `s ||:= t` in a loop was
quadratic, where iconx extends `s` in place when it was the last string
made: concord took 2.931 s and ipxref 0.758 before the fix
(Gcon's [vm/design/design.md](https://github.com/phonologus/gcon/blob/trunk/vm/design/design.md), "Tuning: concatenation, padding and integer
strings"). pidigits found gicon's large integers twice iconx's time
("Tuning: large objects and large integers"). And calling builtins and
procedures, scanning and counting loops were made cheaper ("Tuning:
calling builtins" and the sections after it).

The floating-point programs, where Jcon led most, found that real
arithmetic, and division and remainder of any kind, took the
interpreter's general path while integer `+`, `-`, `*` and comparison
had a fast one: with reals on it, mandelbrot went from 1.157 s to
0.619, n-body from 0.403 to 0.249, spectral-norm from 0.231 to 0.192
("Tuning: real arithmetic"). Jcon still leads on mandelbrot and
spectral-norm: the JIT compiles a loop of arithmetic to the machine's
own instructions, which an interpreter dispatching one operation at a
time cannot match.

None of the suites does much bit-twiddling, so reading binary data was
measured on its own: big- and little-endian integers decoded with `ord`,
`ishift` and `ior`, as Go's `encoding/binary` would. A left shift of a
small integer went through the large-integer code, allocating twice,
and the bitwise functions took the general path; and each `s[i]` of a
string variable made a substring variable only to read it, as iconx's
does. With the bitwise functions on the fast path and subscripts that
are only read made values (Gcon's [design notes](https://github.com/phonologus/gcon/blob/trunk/design/design.md), "The
compiler's optimisation"), the decoding went from 0.61 s to 0.33
(iconx 0.78), CRC-32 from 0.20 to 0.14, the IPL's `base64` and `bincvt`
from 1.01 to 0.74 (iconx 1.71); k-nucleotide, whose tables are read far
more than written, from 0.296 to 0.262.
