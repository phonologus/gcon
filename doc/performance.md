# Performance

These are micro-benchmarks from `vm/tests/bench.sh`, which builds each
loop with both systems and reports wall-clock nanoseconds per
iteration, best of three. They were run on an Apple M5 with Apple clang
21 on 2026-11-26.

| benchmark | iconx (ns) | Gcon (ns) | Gcon / iconx |
|---|---:|---:|---:|
| empty loop | 7.4 | 3.8 | 0.52 |
| `*s` | 9.7 | 3.8 | 0.39 |
| `x + 407` | 14.8 | 4.2 | 0.28 |
| `L[3]` | 14.6 | 4.3 | 0.29 |
| `p()` | 15.5 | 9.4 | 0.61 |
| `q(1, 2)` | 30.6 | 13.7 | 0.45 |
| `s ? upto(c)` | 39.7 | 16.3 | 0.41 |
| `s ? find(s2)` | 38.5 | 21.2 | 0.55 |
| `move(1)` | 35.1 | 13.3 | 0.38 |
| `left("a", 10)` | 25.5 | 22.9 | 0.90 |
| `map(...)` | 27.3 | 23.0 | 0.84 |
| table insert and delete | 36.9 | 19.8 | 0.54 |
| `pop(push(L, 0))` | 27.1 | 14.3 | 0.53 |
| `@C`, a co-expression switch | 2,538 | 12.5 | 0.005 |
| `@(create 1)` | 17,636 | 41.5 | 0.002 |

Leaving out the co-expressions, the geometric mean is **0.49** of
iconx's time. iconx gives each co-expression its own C stack and
switches between them in assembly. Gcon's VM is not recursive, so a
co-expression is just a VM state, and a switch costs about as much as a
procedure call.

On a whole program, a signal-processing application (records in a big
list, field access in a tight loop) runs its main pass over 730,000
samples in 1,265 ms, against iconx's 2,710 ms (0.47). A built "hello,
world" starts in 6.6 ms, against iconx's 11.2.


## Gcon and Jcon

Jcon (Townsend and Proebsting, 1999) translates Icon to JVM bytecode,
so it gets a JIT compiler for free. These measurements were made on
2026-11-29 with the current Jcon (commit a50d4d8) on OpenJDK 25.0.5
(Temurin, HotSpot), against iconx and Gcon on the same Apple M5. Each
program's output was checked to be the same under all three. The
scripts, `vm/tests/bmark.sh` and `vm/tests/shootout.sh`, take any other
implementation of Icon with `-with NAME BUILD RUN` (the README's
"Benchmarks").

**Starting.** A built program that does nothing takes 1.8 ms under
iconx, 2.1 ms under Gcon and 42 ms under Jcon, which is the JVM
starting. At `bench.sh`'s default of two million iterations that
startup is about 21 ns of each of Jcon's iterations, so the
micro-benchmarks below use twenty million.

**Micro-benchmarks** (`bench.sh`'s loops, twenty million iterations,
ns per iteration, best of three):

| benchmark | iconx | Gcon | Jcon |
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

Once the JIT has compiled a loop, Jcon and Gcon are close: the
geometric means are 0.33 (Gcon) and 0.43 (Jcon) of iconx's time. Jcon
is fastest where the JIT can inline or remove work (`p()` is a call to
an empty procedure), and slowest at `map`, which Jcon does in plain
Java, and at lists.

Co-expressions are another matter. Jcon, like iconx, runs each
co-expression on a thread of its own. A switch, `@C`, takes 3,424 ns
(iconx 2,539, Gcon 12.5). `@(create 1)` takes about 84 µs, and only
about 8,000 of them can be made: a co-expression that never finishes
keeps its thread, and macOS allows 8,192 threads to a process, after
which Jcon stops with "Runtime malfunction: Java exception".

**Whole programs.** Jcon's own benchmarks, `vm/tests/bmark.sh` (the
programs are in `vm/tests/bmark`, under Jcon's notice; the first five
are Icon 9.3's), with their inputs enlarged so that each runs for a
fraction of a second: `concord` over 8 copies of its text, `deal -h
50000`, `ipxref` over 50 copies of Jcon's `tran/bytecode.icn`, `queens
-n12`, and `rsg` writing 125,000 poems. `tgrlink` and `geddump` are as
distributed. Wall-clock seconds, best of three, including starting:

| program | iconx | Gcon | Jcon |
|---|---:|---:|---:|
| concord | 0.810 | 0.358 | 0.381 |
| deal | 0.503 | 0.325 | 0.329 |
| ipxref | 1.792 | 0.368 | 0.355 |
| queens | 0.628 | 0.281 | 0.317 |
| rsg | 0.716 | 0.420 | 0.457 |
| tgrlink | 0.103 | 0.058 | 0.151 |
| geddump | 0.081 | 0.035 | 0.142 |

The geometric means are 0.45 (Gcon) and 0.65 (Jcon) of iconx's time;
Jcon's 42 ms of starting is most of its time on the last two. Wall-clock
time flatters Jcon a little: the JVM compiles and collects garbage on
other cores. `ipxref` takes Jcon 0.35 s but 0.98 s of processor time
(Gcon 0.37, iconx 1.76).

**Unicon.** Unicon 13.3 (a pre-release, commit 5c04845, built with
`./configure --disable-graphics` and Apple clang 21) joins the tables
below with `-with unicon 'unicon -s -o %o %s' '%o'`. Its programs run
on its own iconx, derived from Arizona's; it takes 16 ms to start one
that does nothing, against 4 ms for iconx and Gcon. Unicon seeds
`&random` from the clock, so `bmark.sh` gives deal and rsg `-s 0`, the
seed Icon starts at; every output is then the same.

**At Unicon's sizes.** `bmark.sh -unicon` runs Icon's five at the sizes
of Unicon 12's benchmark suite, with its inputs: concord over *Notes from
the Underground*, deal of 50,000 hands, ipxref over 96 copies of the
IPL's `sesrit.icn`, queens of 12, rsg of 50,000 poems. Unicon's own
suite times them inside one program, without starting one (under 1% of
these, for iconx and Gcon). Wall-clock seconds, best of three:

| program | iconx | Gcon | Jcon | Unicon |
|---|---:|---:|---:|---:|
| concord | 0.565 | 0.233 | 0.288 | 0.579 |
| deal | 0.491 | 0.321 | 0.326 | 0.382 |
| ipxref | 0.401 | 0.235 | 0.275 | 0.414 |
| queens | 0.624 | 0.277 | 0.316 | 0.455 |
| rsg | 0.288 | 0.169 | 0.230 | 0.280 |

**The Benchmarks Game.** `vm/tests/shootout.sh` runs nine of the
Computer Language Benchmarks Game's problems, written for Gcon in plain
Icon from the problems' descriptions (`vm/tests/shootout`). Each
program's output matches the one the Benchmarks Game publishes at its
checking size, and iconx's at these sizes, Unicon 12's (but
reverse-complement's input: fasta's output for 2,500,000). Wall-clock
seconds, best of three:

| program | iconx | Gcon | Jcon | Unicon | Object Icon |
|---|---:|---:|---:|---:|---:|
| binary-trees 14 | 0.360 | 0.201 | 0.210 | 0.473 | 0.422 |
| fannkuch-redux 9 | 0.682 | 0.258 | 0.295 | 0.480 | 0.457 |
| fasta 250,000 | 0.548 | 0.240 | 0.259 | 0.394 | 0.503 |
| k-nucleotide | 3.019 | 0.296 | 0.335 | 1.795 | 1.178 |
| mandelbrot 750 | 2.657 | 1.157 | 0.395 | 1.222 | 1.217 |
| n-body 100,000 | 0.753 | 0.403 | (differs) | 0.491 | 0.557 |
| pidigits 7,000 | 0.899 | 0.844 | 0.911 | 0.916 | 0.894 |
| reverse-complement | 0.712 | 0.097 | 0.567 | 0.746 | 38.420 |
| spectral-norm 300 | 0.528 | 0.231 | 0.159 | 0.306 | 0.443 |

**Object Icon** (github.com/agrellum/objecticon, commit c660f08,
built with `./configure ac_cv_prog_cc_c23=no` and GNU make 4.4) is in
the last column, by `-with oit` after sourcing its `paths.sh`. Object
Icon is a dialect of Icon's rather than Icon: these programs need two
lines before them there (`import io, util` and `$define sqrt
Math.sqrt`, `vm/tests/shootout/prelude/oit.prelude`), which the
script adds, and are otherwise the same. Its reverse-complement is
quadratic: it reads lines and appends each to a string, which iconx
does without copying (the line `read` allocates is adjacent to the
string), and Object Icon, it seems, does not. Icon's five (`bmark.sh`) are not run
on it: they use keywords it lacks (`&input`, `&pi`, ...), and its own
ports of them print otherwise than iconx.

Jcon's n-body drifts from the others' in the last printed place
(-0.169079860 for -0.169079859 after 100,000 steps), so it is not
timed. Jcon leads on mandelbrot and spectral-norm, loops of
floating-point arithmetic that the JIT compiles; Gcon on the rest.
pidigits found Gcon's large integers twice iconx's time, fixed
(`vm/design/design.md`, "Tuning: large objects and large integers").

This comparison found a weakness of Gcon's, since fixed:
concatenation copied both strings, so `s ||:= t` in a loop was
quadratic, where iconx extends `s` in place when it was the last
string made. `concord` took 2.931 s and `ipxref` 0.758 before the fix
(`vm/design/design.md`, "Tuning: concatenation, padding and integer
strings"), and calling a builtin was made cheaper since (the same
file, "Tuning: calling builtins", and the sections after it).
