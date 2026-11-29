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
(Temurin, HotSpot), against iconx and Gcon v0.6.1 on the same
Apple M5. Each program's output was checked to be the same under all
three.

**Starting.** A built program that does nothing takes 1.8 ms under
iconx, 2.1 ms under Gcon and 42 ms under Jcon, which is the JVM
starting. At `bench.sh`'s default of two million iterations that
startup is about 21 ns of each of Jcon's iterations, so the
micro-benchmarks below use twenty million.

**Micro-benchmarks** (`bench.sh`'s loops, twenty million iterations,
ns per iteration, best of three):

| benchmark | iconx | Gcon | Jcon |
|---|---:|---:|---:|
| empty loop | 6.7 | 2.1 | 2.6 |
| `*s` | 9.1 | 3.6 | 2.8 |
| `x + 407` | 14.2 | 3.7 | 3.2 |
| `L[3]` | 14.2 | 3.9 | 12.1 |
| `p()` | 15.1 | 8.7 | 2.6 |
| `q(1, 2)` | 30.0 | 12.3 | 8.2 |
| `s ? upto(c)` | 39.2 | 15.7 | 9.1 |
| `s ? find(s2)` | 38.9 | 18.9 | 12.3 |
| `move(1)` | 35.4 | 11.9 | 8.9 |
| `left("a", 10)` | 25.2 | 20.4 | 10.3 |
| `map(...)` | 26.5 | 18.8 | 83.8 |
| table insert and delete | 36.4 | 17.7 | 15.3 |
| `pop(push(L, 0))` | 26.6 | 13.2 | 23.5 |
| `pop(push(E, 0))`, E empty | 26.5 | 13.4 | 20.3 |

Once the JIT has compiled a loop, Jcon and Gcon are level: the
geometric means are 0.44 (Gcon) and 0.43 (Jcon) of iconx's time. Jcon
is fastest where the JIT can inline or remove work (`p()` is a call to
an empty procedure), and slowest at `map`, which Jcon does in plain
Java, and at lists.

Co-expressions are another matter. Jcon, like iconx, runs each
co-expression on a thread of its own. A switch, `@C`, takes 3,424 ns
(iconx 2,539, Gcon 12.5). `@(create 1)` takes about 84 µs, and only
about 8,000 of them can be made: a co-expression that never finishes
keeps its thread, and macOS allows 8,192 threads to a process, after
which Jcon stops with "Runtime malfunction: Java exception".

**Whole programs.** Jcon's own benchmarks (`bmark` in its sources;
the first five are Icon 9.3's), with their inputs enlarged so that
each runs for a fraction of a second: `concord` over 8 copies of its
text, `deal -h 50000`, `ipxref` over 50 copies of Jcon's
`tran/bytecode.icn`, `queens -n12`, and `rsg` writing 125,000 poems.
`tgrlink` and `geddump` are as distributed. Wall-clock seconds, best of
three, including starting:

| program | iconx | Gcon | Jcon |
|---|---:|---:|---:|
| concord | 0.823 | 2.931 | 0.392 |
| deal | 0.505 | 0.470 | 0.333 |
| ipxref | 1.783 | 0.758 | 0.354 |
| queens | 0.629 | 0.293 | 0.319 |
| rsg | 0.720 | 0.497 | 0.456 |
| tgrlink | 0.101 | 0.064 | 0.152 |
| geddump | 0.082 | 0.036 | 0.143 |

Wall-clock time flatters Jcon: the JVM compiles and collects garbage
on other cores. `ipxref` takes Jcon 0.35 s but 0.98 s of processor
time (Gcon 0.77, iconx 1.76); `rsg` 0.45 s and 0.51.

`concord` shows a weakness of Gcon's: it builds its strings with
`s ||:= t` in a loop. iconx appends `t` in place when `s` is the last
string it allocated, so each step costs the length of `t`. Gcon copies
both, so each step costs the length of `s`, and the loop is quadratic.
On the distributed input `concord` takes 0.02 s under each system,
but at 8 copies Gcon takes 3.6 times as long as iconx.
