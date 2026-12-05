# Performance

Gcon is compared here with Arizona's iconx, the reference
implementation of Icon 9.5, and with three other implementations of
Icon: Jcon, Unicon and Object Icon. Everything was measured on
2026-12-05, with Gcon v0.11.0, on an Apple M5 under macOS (Apple clang
21), unless a paragraph gives another date: wall-clock times, the best
of three. Every program's output was checked, so that a time is only
ever that of a right answer.

## The benchmarks

- **Micro-benchmarks** (`vm/tests/bench.sh`): loops of one operation
  each, built for iconx and Gcon; nanoseconds per iteration.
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
  problems, written for Gcon in plain Icon from the problems'
  descriptions (`vm/tests/shootout`), at Unicon 12's sizes (but
  reverse-complement's input: fasta's output for 2,500,000). Each
  program's output matches the one the Benchmarks Game publishes.

The two whole-program suites check every system's output against
iconx's, and take any other implementation of Icon with `-with`: the
README's "Benchmarks" says how to rerun them, and to add yours. Their
programs are plain Icon 9.5, `.icn` files, which Gcon builds as they
are (through `gcon cvt`, in memory).

## Gcon and iconx

**Micro-benchmarks** (`bench.sh`'s loops, twenty million iterations,
ns per iteration):

| benchmark | iconx | Gcon | Gcon / iconx |
|---|---:|---:|---:|
| empty loop | 6.8 | 1.5 | 0.22 |
| `*s` | 9.2 | 3.5 | 0.38 |
| `x + 407` | 14.2 | 3.0 | 0.21 |
| `L[3]` | 14.0 | 3.1 | 0.22 |
| `p()` | 14.9 | 6.2 | 0.42 |
| `q(1, 2)` | 30.1 | 9.4 | 0.31 |
| `s ? upto(c)` | 39.2 | 13.9 | 0.35 |
| `s ? find(s2)` | 38.9 | 12.9 | 0.33 |
| `move(1)` | 35.3 | 9.8 | 0.28 |
| `left("a", 10)` | 25.2 | 10.8 | 0.43 |
| `map(...)` | 26.5 | 16.4 | 0.62 |
| table insert and delete | 35.8 | 16.7 | 0.47 |
| `pop(push(L, 0))` | 26.5 | 10.7 | 0.40 |
| `pop(push(E, 0))`, E empty | 26.5 | 10.7 | 0.40 |
| `@C`, a co-expression switch | 2,560 | 10.9 | 0.004 |
| `@(create 1)` | 17,418 | 33.6 | 0.002 |

Leaving out the co-expressions, the geometric mean is **0.35** of
iconx's time (the co-expressions' rows are of two million iterations,
`bench.sh`'s default). iconx gives each co-expression its own C stack and
switches between them in assembly. Gcon's VM is not recursive, so a
co-expression is just a VM state, and a switch costs about as much as a
procedure call.

The loops of single operations were 0.33 of iconx's time on
2026-11-29. Two things since have cost them a little while whole
programs got faster (below): the steps of v0.10.0, which the scanning
functions consult (`upto`, `find`, `move`: 11.6, 11.2 and 8.1 ns
then), and v0.11.0's quickening, whose guards a call of a procedure
pays (`p()`: 5.7 ns under v0.10.0's VM, 6.2 now).

**Whole programs:** over Icon's own benchmarks Gcon takes **0.42** of
iconx's time, and over the Benchmarks Game's problems **0.29** (on
2026-11-30, with v0.8.0, 0.48 and 0.35). A program that does nothing
takes 1.8 ms under iconx and 2.1 ms under Gcon (measured on
2026-11-30). On a real program, a signal-processing application
(records in a big list, field access in a tight loop), the main pass
over 730,000 samples took 1,265 ms against iconx's 2,710 (measured on
2026-11-26, before most of the tuning above).

**Output is flushed as iconx flushes it:** after every `write`,
`writes` and `stop`, a system call each, so a program's output is
never held back. Until v0.8.0 Gcon wrote standard output in large
blocks, and output-heavy programs show the difference.
reverse-complement writes 416,671 lines of 60 bytes: it took 0.094 s
buffered and 0.334 s flushed, against iconx's 0.739 (on 2026-11-30;
in a run timed
phase by phase, writing took iconx 480 ms and buffered Gcon 18; reading
and appending the lines, 400 against 90, since Gcon appends in place).
fasta went from 0.187 s to 0.210 (iconx 0.556), and of Icon's own,
tgrlink from 0.055 to 0.074 and geddump from 0.032 to 0.040 (short
runs, mostly output); the programs that compute rather than write did
not change. Buffering stays refused: a program's output must appear
when iconx's would.

## Gcon v0.11.0 against v0.10.0

v0.11.0's interpreter specialises its instructions as they run
(quickening: an operator site that has seen integers, or strings, or
one record type, takes a fast path behind a guard), dispatches by tail
calls where the compiler allows, reads fields and list elements
without a general dereference, keeps a table element's entry, and
compares and concatenates strings on a fast path. The same programs,
built once, timed under v0.10.0's gcon-vm and v0.11.0's
(`vm/tests/vmbench.sh`), seconds:

| program | v0.10.0 | v0.11.0 | v0.11.0 / v0.10.0 |
|---|---:|---:|---:|
| concord | 0.376 | 0.335 | 0.89 |
| deal | 0.305 | 0.310 | 1.02 |
| ipxref | 0.314 | 0.241 | 0.77 |
| queens | 0.274 | 0.221 | 0.81 |
| rsg | 0.432 | 0.348 | 0.81 |
| tgrlink | 0.071 | 0.070 | 0.98 |
| geddump | 0.040 | 0.038 | 0.95 |
| binary-trees | 0.187 | 0.168 | 0.90 |
| fannkuch-redux | 0.277 | 0.210 | 0.76 |
| fasta | 0.214 | 0.183 | 0.85 |
| k-nucleotide | 0.255 | 0.228 | 0.89 |
| mandelbrot | 0.621 | 0.412 | 0.66 |
| n-body | 0.249 | 0.180 | 0.72 |
| pidigits | 0.805 | 0.805 | 1.00 |
| reverse-complement | 0.332 | 0.328 | 0.99 |
| spectral-norm | 0.185 | 0.129 | 0.70 |

The geometric means are 0.89 over Icon's own and 0.82 over the
Benchmarks Game. Loops of arithmetic gain most; pidigits is all large
integers, and reverse-complement all reading and writing, which the
interpreter does not touch. With `GCONVMQUICK=off` (the quickening
unused, the rest of v0.11.0's work in place) they take 0.88 to 1.04
of v0.10.0's time. A troff-like macro expander in Gcon
(`vm/tests/macro.sh`, 4 MB of input) went from 0.320 s to 0.284
under `&bytes` and from 0.433 s to 0.348 under `&codepoints`: UTF-8
now costs it 1.22 times the bytes' time, where it cost 1.35.

## Gcon and Jcon

Jcon (Townsend and Proebsting, 1999) translates Icon to JVM bytecode,
so it gets a JIT compiler for free. Measured with the current Jcon
(commit a50d4d8) on OpenJDK 25.0.5.1 (Temurin, HotSpot): the scripts
run it where `JCONT` names its `jcont`.

**Starting.** A program that does nothing takes 42 ms under Jcon,
which is the JVM starting (measured on 2026-11-29). At `bench.sh`'s
default of two million iterations that is about 21 ns of each of
Jcon's iterations, so these micro-benchmarks use twenty million.

| benchmark | iconx | Gcon | Jcon |
|---|---:|---:|---:|
| empty loop | 6.8 | 1.5 | 2.6 |
| `*s` | 9.2 | 3.5 | 2.9 |
| `x + 407` | 14.2 | 3.0 | 3.3 |
| `L[3]` | 14.0 | 3.1 | 12.3 |
| `p()` | 14.9 | 6.2 | 2.7 |
| `q(1, 2)` | 30.1 | 9.4 | 8.4 |
| `s ? upto(c)` | 39.2 | 13.9 | 9.2 |
| `s ? find(s2)` | 38.9 | 12.9 | 12.3 |
| `move(1)` | 35.3 | 9.8 | 8.9 |
| `left("a", 10)` | 25.2 | 10.8 | 10.3 |
| `map(...)` | 26.5 | 16.4 | 83.3 |
| table insert and delete | 35.8 | 16.7 | 15.1 |
| `pop(push(L, 0))` | 26.5 | 10.7 | 23.2 |
| `pop(push(E, 0))`, E empty | 26.5 | 10.7 | 20.4 |

The geometric means are 0.35 (Gcon) and 0.43 (Jcon) of iconx's time.
Jcon is fastest where the JIT can inline or remove work (`p()` is a
call to an empty procedure, removed), and slowest at `map`, which Jcon
does in plain Java, and at lists.

**Co-expressions.** Jcon, like iconx, runs each co-expression on a
thread of its own. A switch, `@C`, takes 3,424 ns. `@(create 1)` takes
about 84 µs, and only about 8,000 of them can be made: a co-expression
that never finishes keeps its thread, and macOS allows 8,192 threads to
a process, after which Jcon stops with "Runtime malfunction: Java
exception" (measured on 2026-11-29).

**Icon's own benchmarks**, seconds, including starting:

| program | iconx | Gcon | Jcon |
|---|---:|---:|---:|
| concord | 0.811 | 0.340 | 0.386 |
| deal | 0.497 | 0.311 | 0.324 |
| ipxref | 1.765 | 0.240 | 0.362 |
| queens | 0.623 | 0.223 | 0.318 |
| rsg | 0.712 | 0.347 | 0.447 |
| tgrlink | 0.098 | 0.069 | 0.150 |
| geddump | 0.076 | 0.038 | 0.140 |

At Unicon's sizes (`bmark.sh -unicon`): concord 0.291, deal 0.326,
ipxref 0.293, queens 0.318, rsg 0.231 (the Unicon section has iconx's
and Gcon's). The geometric means are 0.42 (Gcon) and 0.67 (Jcon) of
iconx's time; at Unicon's sizes, 0.44 and 0.63. Gcon is the faster on
every program; Jcon's 42 ms of starting is most of its time on the
last two. Wall-clock time flatters Jcon a little: the JVM compiles and
collects garbage on other cores. ipxref took Jcon 0.35 s but 0.98 s
of processor time (Gcon 0.37, iconx 1.76; measured on 2026-11-29).

**The Benchmarks Game**, seconds:

| program | iconx | Gcon | Jcon |
|---|---:|---:|---:|
| binary-trees 14 | 0.359 | 0.166 | 0.180 |
| fannkuch-redux 9 | 0.678 | 0.209 | 0.330 |
| fasta 250,000 | 0.548 | 0.181 | 0.253 |
| k-nucleotide | 3.033 | 0.227 | 0.341 |
| mandelbrot 750 | 2.683 | 0.412 | 0.363 |
| n-body 100,000 | 0.752 | 0.182 | (differs) |
| pidigits 7,000 | 0.901 | 0.805 | 0.906 |
| reverse-complement | 0.730 | 0.327 | 0.572 |
| spectral-norm 300 | 0.559 | 0.138 | 0.162 |

Over the eight Jcon runs, the geometric means are 0.29 (Gcon) and 0.38
(Jcon) of iconx's time. Jcon leads only on mandelbrot, a loop of
floating-point arithmetic that the JIT compiles; on 2026-11-30 it led
on spectral-norm and binary-trees too, which v0.11.0's interpreter
took. Jcon's n-body drifts from the others' in the last printed place
(-0.169079860 for -0.169079859 after 100,000 steps), so it is not
timed.

## Gcon and Unicon

Unicon 13.3 (a pre-release, commit 5c04845), built with `./configure
--disable-graphics` and run with `-with unicon`. Its programs run on
its own iconx, derived from Arizona's. A program that does nothing
takes 16 ms to start, against 4 ms for iconx and for Gcon (each run
through a shell here; measured on 2026-11-29). Unicon seeds `&random`
from the clock, so `bmark.sh` gives deal and rsg `-s 0`, the seed Icon
starts at; every output is then the same.

**Icon's own benchmarks**, seconds, including starting:

| program | iconx | Gcon | Unicon |
|---|---:|---:|---:|
| concord | 0.811 | 0.340 | 0.808 |
| deal | 0.497 | 0.311 | 0.383 |
| ipxref | 1.765 | 0.240 | 1.500 |
| queens | 0.623 | 0.223 | 0.451 |
| rsg | 0.712 | 0.347 | 0.683 |
| tgrlink | 0.098 | 0.069 | 0.094 |
| geddump | 0.076 | 0.038 | 0.135 |

**At Unicon's sizes** (`bmark.sh -unicon`: concord over Project
Gutenberg's *Notes from the Underground*, deal of 50,000 hands, ipxref
over 96 copies of the IPL's `sesrit.icn`, queens of 12, rsg of 50,000
poems; Unicon's own suite times these inside one program, without
starting one, under 1% of them for iconx and Gcon):

| program | iconx | Gcon | Unicon |
|---|---:|---:|---:|
| concord | 0.575 | 0.213 | 0.582 |
| deal | 0.500 | 0.309 | 0.381 |
| ipxref | 0.402 | 0.164 | 0.415 |
| queens | 0.623 | 0.222 | 0.453 |
| rsg | 0.286 | 0.143 | 0.282 |

**The Benchmarks Game**, seconds:

| program | iconx | Gcon | Unicon |
|---|---:|---:|---:|
| binary-trees 14 | 0.359 | 0.166 | 0.456 |
| fannkuch-redux 9 | 0.678 | 0.209 | 0.469 |
| fasta 250,000 | 0.548 | 0.181 | 0.395 |
| k-nucleotide | 3.033 | 0.227 | 1.794 |
| mandelbrot 750 | 2.683 | 0.412 | 1.232 |
| n-body 100,000 | 0.752 | 0.182 | 0.486 |
| pidigits 7,000 | 0.901 | 0.805 | 0.917 |
| reverse-complement | 0.730 | 0.327 | 0.756 |
| spectral-norm 300 | 0.559 | 0.138 | 0.307 |

The geometric means, of iconx's time: Icon's own benchmarks, 0.42 (Gcon)
and 0.96 (Unicon); at Unicon's sizes, 0.44 and 0.89; the Benchmarks
Game, 0.29 and 0.74.

## Gcon and Object Icon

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

| program | iconx | Gcon | Object Icon |
|---|---:|---:|---:|
| binary-trees 14 | 0.359 | 0.166 | 0.419 |
| fannkuch-redux 9 | 0.678 | 0.209 | 0.457 |
| fasta 250,000 | 0.548 | 0.181 | 0.503 |
| k-nucleotide | 3.033 | 0.227 | 1.184 |
| mandelbrot 750 | 2.683 | 0.412 | 1.216 |
| n-body 100,000 | 0.752 | 0.182 | 0.555 |
| pidigits 7,000 | 0.901 | 0.805 | 0.891 |
| reverse-complement | 0.730 | 0.327 | 38.242 |
| spectral-norm 300 | 0.559 | 0.138 | 0.460 |

Object Icon's reverse-complement is quadratic, so its time measures
that alone, and it is left out of the mean. It reads lines and appends
each to a string, which iconx does without copying (the line `read`
allocates is adjacent to the string), and Object Icon, it seems, does
not. Over the other eight, the geometric means are 0.27 (Gcon) and
0.73 (Object Icon) of iconx's time.

## What the comparisons found in Gcon

Concatenation copied both strings, so `s ||:= t` in a loop was
quadratic, where iconx extends `s` in place when it was the last string
made: concord took 2.931 s and ipxref 0.758 before the fix
(`vm/design/design.md`, "Tuning: concatenation, padding and integer
strings"). pidigits found Gcon's large integers twice iconx's time
("Tuning: large objects and large integers"). And calling builtins and
procedures, scanning and counting loops were made cheaper ("Tuning:
calling builtins" and the sections after it).

The floating-point programs, where Jcon led most, found that real
arithmetic, and division and remainder of any kind, took the
interpreter's general path while integer `+`, `-`, `*` and comparison
had a fast one: with reals on it, mandelbrot went from 1.157 s to
0.619, n-body from 0.403 to 0.249, spectral-norm from 0.231 to 0.192
("Tuning: real arithmetic"). Quickening (v0.11.0) took spectral-norm
from Jcon, but Jcon still leads on mandelbrot: the JIT compiles a loop
of arithmetic to the machine's own instructions, which an interpreter
dispatching one operation at a time cannot match.

None of the suites does much bit-twiddling, so reading binary data was
measured on its own: big- and little-endian integers decoded with `ord`,
`ishift` and `ior`, as Go's `encoding/binary` would. A left shift of a
small integer went through the large-integer code, allocating twice,
and the bitwise functions took the general path; and each `s[i]` of a
string variable made a substring variable only to read it, as iconx's
does. With the bitwise functions on the fast path and subscripts that
are only read made values (`design/design.md`, "The
compiler's optimisation"), the decoding went from 0.61 s to 0.33
(iconx 0.78), CRC-32 from 0.20 to 0.14, the IPL's `base64` and `bincvt`
from 1.01 to 0.74 (iconx 1.71); k-nucleotide, whose tables are read far
more than written, from 0.296 to 0.262.
