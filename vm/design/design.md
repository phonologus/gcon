# gcon-vm design

gcon-vm runs Gcon's bytecode. Gcon (Go) is the toolchain: it translates
Icon to bytecode, writes built programs, formats, serves the language
server; gcon-vm (C) executes. gcon-graphics (C) is the display server.
C builds stay out of the Go repository.

## Decision (2026-11-25): the VM in C

Gcon's Go VM reached 1.6 times iconx's time over `micro.icn` (from 3.5),
beating iconx on loops, integer arithmetic, comparison and co-expression
switching, but the rest of the gap was structural, and closing it meant
working against Go's runtime: values as tagged structs needed `unsafe`;
every store of a value (which holds a pointer) into a frame, list or
table pays a write barrier while the collector marks; frames that may
outlive a call must be on the heap; dispatch is a `switch`, with bounds
checks; allocation goes through the collector rather than a bump
pointer. See Gcon's `design/design.md` ("Decision: the VM in C") for the
stock-take.

Extending iconx instead was considered and set aside. iconx switches
co-expressions through POSIX threads and semaphores (`rswitch.c`), and
its interpreter recurses on the C stack, so fast co-expressions would
need per-architecture stack-switching assembly; and its strings are byte
runs and its csets 256-bit maps throughout a 26,000-line runtime, so
Gcon's Unicode semantics would mean surgery across most of it. Gcon's
VM design (Proebsting's translation, a non-recursive interpreter) gives
cheap co-expressions by construction, and its semantics are done and
tested (84 of 89 reference tests, 247 of 275 IPL programs identical to
iconx), so gcon-vm ports that design.

**Evidence** (`experiments/spike`, Apple M-series, `cc -O2`): the loops
of Gcon's `experiments/valuerep`, with the same instructions and frame
layout, and a procedure call with frames on a stack:

| loop | C, computed goto | C, switch | Go, same design |
|---|---|---|---|
| `x := i + 407` | 2.1 ns | 2.3 | 3.7 |
| `v := L[3]` | 2.7 | 3.1 | 5.2 |
| `r := r + 1.5` | 3.8 | 3.8 | 4.0 |
| call `q(i, n)` | 3.5 | 3.4 | 7.4 |

C is about twice as fast where dispatch and stores dominate (the real
loop is bound by the floating-point add's latency in both); computed
goto gains about 10% over a switch. The Go VM's own call costs 45 ns:
most of the difference from 7.4 is design (heap frames, generality),
which gcon-vm avoids as below.

## Plan

- **Input.** Gcon's built-program format (`gcon/internal/vm/encode.go`,
  `design/design.md` "The built program's format"): versioned, sectioned,
  checksummed, with builtins by name. gcon-vm's loader checks it as
  `vm.Decode` does. Gcon passes a program to gcon-vm (`gcon run`
  translates then hands the bytecode over; a built program's header runs
  gcon-vm), found in `$GCONROOT/libexec`.
- **Values.** 16-byte tagged structs: a kind, flags and a 48-bit field
  (a string's length, an index), and a word (an integer, a real, a
  pointer). Kinds as Gcon's `valuecore.go`, variables included, so a
  number, a substring or a variable allocates nothing.
- **Frames and co-expressions.** Icon's generators are resumed in last-in
  first-out order, so a suspended procedure's frame stays on the stack
  below its caller's later frames, as in iconx; each co-expression has
  its own stack, and since the interpreter never recurses in C,
  switching co-expressions is switching the current stack.
- **Memory.** A precise collector: the roots are the co-expression
  stacks, globals, statics and constants, all known. Start with mark and
  sweep over size-classed blocks and a bump-allocated string region;
  measure before refining.
- **Dispatch.** Computed goto, with a switch for compilers without it.
- **Built-in functions.** Ported from Gcon's Go VM, keeping its Unicode
  semantics (units, csets with code-point ranges; revised 2026-11-27 to
  byte strings, 9.5 csets, usets and the `u` functions, Gcon's
  `design/design.md`, "Strings and Unicode"); large integers and
  real formatting from iconx's public-domain sources where they fit.
- **Graphics.** A client of gcon-graphics' protocol.
- **Testing.** Gcon's program tests, the reference conformance tests and
  the differential test against iconx, and the Go VM as a second oracle:
  both VMs run the same built file. The Go VM remains the reference
  until gcon-vm passes everything.

## The loader (2026-11-25)

`src/load.c` reads Gcon's built-program format, format version 1, as
Gcon's `vm.Decode` and `vm.Validate` do: the same reads in the same
order, the same checks, and the same messages, so gcon-vm and Gcon
report a damaged file identically. It is a transliteration, by design:
as in Gcon, a decoder records its first error and every later read
returns zero, so the code reads straight through and checks once.

- **Where the program is.** A built program (a `#!` file in which a
  line holding `[gcon program follows]` is followed by the magic), or a
  file that is just the encoded program (starting with the magic), the
  form in which `gcon run` will hand over bytecode it has translated.
- **What it makes.** A `Program` close to Gcon's: procedures with their
  instructions (one struct per instruction, fields as Gcon's `Instr`),
  record types, constants, globals with their names and initial values,
  main, the invocable set and the build information. Constants are
  values in the 16-byte layout planned above (a header holding kind,
  flags and a 48-bit field; a word); strings point into the file's
  bytes, which stay loaded. Translating instructions to the form the
  interpreter dispatches on is the interpreter's business, done when it
  exists.
- **Builtins** stay references (a kind and a name), checked against the
  names Gcon knows, so an unknown one is refused at load as Gcon refuses
  it. The names are generated from Gcon's sources
  (`tools/gentables.sh`, through a `go run -overlay` that adds a command
  to Gcon's module without changing Gcon). When gcon-vm has its own
  builtins, the check becomes "names gcon-vm implements".
- **Messages** are buffers with a length, not C strings: they quote
  names from the file, which can hold any bytes, NUL included. (The
  damage test found this: a builtin name with a NUL in it.)

**Listing.** `gcon-vm -dis` writes exactly what `gcon dis` writes, so the
two can be compared byte for byte. That needs Gcon's images of
constants, which the VM needs anyway for `image()`, `string()` and
`write()`: `src/image.c` ports Gcon's `quote` (a string's bytes as iconx
escapes them; in a uset's image, printable code points as themselves,
others as `\u` or `\U`), cset images (named csets, members, or ranges past 256 members),
`rtos` (C's `%.10g`, which Go's `'g'` with precision 10 matches), and
large integers (digits, or `integer(~10^n)` from iconx's estimate).
Printability is Go's `strconv.IsPrint`, as a generated table of the
non-printable ranges (741 ranges, Unicode 17.0.0): Gcon's images follow
the Unicode tables of the Go that built it, so the table is regenerated
with the builtin names.

**Tests.** `tests/dis.sh` (retired with the Go) built programs with the Go Gcon and compared
its listings with gcon-vm's: 483 programs (the reference tests, the IPL programs, Gcon's
program tests, the samples in `icn/`, and `tests/values.icn`, whose
constants exercise every image case) were identical. `tests/damage.sh`
compares every truncation of a built program and every byte changed
two ways; after a change it makes the checksum right again, so the
change reaches the decoder's other checks and the validator instead of
stopping at the checksum, and some variants are valid programs whose
listings are compared. Over `tests/values.icn` and `icn/bbox.icn`,
21,597 variants give identical output, messages and exit status, with
gcon-vm built with the address and undefined-behaviour sanitizers; the
messages cover every check in the decoder and most in the validator.

## Planned (2026-11-25): `loadfunc`, revisit when the VM runs

Gcon does not provide `loadfunc` (error 121) because Gcon is pure Go,
without cgo. gcon-vm is C and can `dlopen`, so it can bring `loadfunc`
back. Take this up once the interpreter runs and the builtins are in.

- **Interface: source compatibility with 9.5's `icall.h`**
  (`icon/ipl/cfuncs`), not binary compatibility. A C function is
  `int f(int argc, descriptor *argv)`, returning 0 (success, result in
  `argv[0]`), -1 (failure) or an error number. gcon-vm ships its own
  `icall.h` and provides the callbacks its macros use (`cnv_int`,
  `cnv_real`, `cnv_str`, `cnv_c_str`, `getdbl`, `alcstr`, `alcreal`,
  `alcfile`). A shim converts arguments to iconx-style descriptors and
  converts the result back, so existing `cfuncs` code recompiles
  unchanged. Libraries built for iconx are not loaded: they depend on
  iconx's block layouts, and matching those would tie gcon-vm's value
  representation to iconx's.
- **To decide then:** the unit of a string a C function returns (bytes,
  or by content as a literal's); whether the shim copies strings (so C
  code holding pointers cannot be hurt by the collector, a hazard iconx
  ignores); external values (`T_External`, with their function lists)
  as a new kind.
- **The two VMs differ** until gcon-vm replaces the Go VM: under the Go
  VM `loadfunc` stays error 121. No format change is needed: `loadfunc`
  is already one of Gcon's function names.
- **Gains:** the IPL programs that need C functions (`htget`,
  `weblinks`) can run, and native bindings can be added without growing
  the VM.

## The interpreter (2026-11-25)

gcon-vm runs programs: `gcon-vm prog args...` loads a built program,
links it and runs it, with `&progname` the name it was given, as
iconx's is the icode file's. The run-time system is a port of Gcon's Go
VM (`internal/vm`), file for file, keeping its semantics exactly: the
Go VM is the reference, and the tests compare the two.

| Gcon (Go)                         | gcon-vm (C)        |
|-----------------------------------|--------------------|
| vm.go, coexpr.go, errors.go       | `src/interp.c`     |
| value.go, valuecore.go, substr.go | `src/conv.c`       |
| ops.go, invoke.go, random.go      | `src/ops.c`, `src/num.c` |
| bigint.go (math/big)              | `src/big.c`        |
| cset.go                           | `src/cset.c`       |
| structs.go, record.go             | `src/struct.c`     |
| scan.go                           | `src/scan.c`       |
| strfuncs.go                       | `src/strfn.c`      |
| file.go, kbd.go                   | `src/file.c`       |
| trace.go, names.go, keywords.go   | `src/trace.c`, `src/builtins.c` |

- **Values** are the 16-byte layout above. Strings keep their unit and
  ASCII flag in the header's flags, their length in its 48-bit field;
  list elements and record fields as variables are the structure and
  an index, so subscripting allocates nothing.
- **Frames and control** are as in the Go VM: frames chained by caller;
  a suspended procedure is a frame held in a temporary of its caller; a
  co-expression is a chain of frames, and switching co-expressions
  switches the running chain. Frames are recycled when they return
  (below, "Tuning").
- **Run-time errors** unwind by `longjmp` to the loop's caller, which
  converts the error to failure at the failing instruction if `&error`
  allows (as the Go VM's `recover` does), or reports it with iconx's
  message and traceback.
- **Builtins** are resolved by name at link time, from tables each
  source file registers; generators are structs with a `next` function,
  and builtins that restore `&pos` when resumed (`tab`, `move`, `=s`)
  keep the old position in the handle, allocating nothing.
- **Large integers** (`src/big.c`): sign and magnitude in base 2^32
  digits, as iconx's, with Knuth's division; every result normalised,
  so a large integer is never equal to a small one. Conversions to and
  from reals follow iconx digit by digit, as Gcon's do.
- **Files** are buffered by gcon-vm itself on file descriptors (so a
  read from a terminal returns what is there). One difference from
  Gcon: at exit, gcon-vm waits for the commands of pipes still open for
  writing, so their output is complete when it ends; Gcon waits only
  when it relays their output, and iconx never waits. Each `write`,
  `writes` and `stop` flushes its file, as iconx's `fflush` (fsys.r,
  `Finish`): buffering across writes is faster (a quarter of the macro
  benchmark's time under &bytes, most of revcomp's), and refused for
  conformance with Arizona (Sean, 2026-12-05, as before).
  `reads(f, n)` allocates its result once, at its exact size: the
  buffer's bytes are copied whole and the rest is read straight into
  the string, sized for a regular file by what is left of it (`fstat`);
  a pipe or terminal is read into a malloc'd scratch block grown by
  `realloc`, then copied once. A 64 MB file read in 500000-byte pieces
  allocates 64 MB in all. `readrunes` decodes the buffer in place and
  copies whole runs.
- **Memory** is managed by the collector (below, "The collector").

**Tests.** `tests/programs.sh` runs Gcon's program tests (expected
output, exit status and standard error recorded from iconx) built, as
Gcon's own tests run them: all 93 pass. `tests/vs-go.sh` runs programs
on both VMs from the same built file and compares output, messages and
exit status: the 89 reference tests Gcon builds are identical.
`tests/bench.sh` times Gcon's VM micro-benchmarks on both.

**First measurements** (Apple M-series, `cc -O2`, no tuning, ns per
iteration, Go VM then gcon-vm): empty loop 6.6 / 4.8, `x + 407` 11.3 /
7.6, `p()` 26.0 / 17.9, `q(1, 2)` 50.8 / 27.5, `L[3]` 19.7 / 11.8,
`insert(T, 5) & delete(T, 5)` 106.5 / 29.4, `left("a", 10)` 66.5 / 49.1,
`map(...)` 48.5 / 62.0. Faster on all but `map` before any tuning, and
without a collector's costs, which will change these.

**The IPL** (`tests/vs-go.sh ../icon/ipl/progs`, each run limited to
ten seconds): 260 programs identical on both VMs; 3 nondeterministic
(their two Go runs differ); 9 that run past the limit on the Go VM
(most wait on input that never ends a loop); 2 Gcon does not build.
One, `envelope`, differs only in timing: it writes to a pipe into
`lpr`, whose message gcon-vm waits for before exiting and Gcon does
not. A program that seeds `&random` from the clock (`ilib`, through
the IPL's `randomize`) is caught as nondeterministic only when its two
Go runs fall in different seconds.

**Co-expressions** (`tests/bench.sh`, ns per operation, iconx / Go VM /
gcon-vm): `@C` round trip 2,659 / 42.3 / 24.5; `@(create 1)` 17,488 /
150.7 / 77.9. Over the other fourteen micro-benchmarks gcon-vm's
geometric mean is about 0.82 of iconx's time and 0.65 of the Go VM's,
before tuning and without a collector; `left` (1.7 times iconx) and
`map` (2.1) are the outliers.

## The collector (2026-11-25)

`src/gc.c`: precise mark and sweep, as planned above ("Memory").

- **Safe points.** A collection runs only at the top of the
  interpreter's loop, between instructions. There no C code holds a
  heap pointer the roots do not, so builtins allocate freely (their
  temporaries are simply garbage afterwards) and nothing on the C
  stack need be found. Allocation sets a flag when the threshold is
  passed; the loop tests it.
- **Roots** are all known: the globals, the constants, the running
  frame and co-expression and `&main` (frames reach their callers;
  suspended frames, co-expressions and generators are reached through
  the values that hold them), a few fields of the VM (`&subject`, the
  scratch arguments, the error values, the files, `map`'s table), and
  statics registered with `gcroot` (the predefined csets).
- **The heap** is 1 MB chunks, aligned, each holding blocks of one size
  class (16 bytes to 512 KB, half a chunk), and larger objects in chunks
  of their own.
  A hash of megabyte addresses finds the chunk of any pointer, so a
  pointer into the middle of an object (a substring's bytes, a
  variable that is a local of a frame, a generator over a table)
  finds and keeps the whole object; a pointer outside the heap (a
  constant's bytes in the loaded file, a C string) is ignored. Every
  block has a type, from which the collector knows how to trace it;
  generators (and `map`'s table) carry their own mark function. Marking
  uses an explicit stack, so deep structures do not recurse in C.
- **Sweeping** makes each chunk's mark bitmap its allocation bitmap,
  64 blocks a word, up to the highest word ever allocated from, and
  frees dead large objects; no dead block is touched. Allocation takes
  the lowest free bit of the current word (count trailing zeros), then
  the chunk's next words, then the next chunk of the class with room,
  then a new chunk ("Tuning: the sweep", 2026-12-01; until then dead
  blocks went on per-class free lists). The next collection comes when
  as much has been allocated as was live after this one, and at least
  16 MB.
- **Constants** stay outside the heap, but a cset constant's cached
  string is in it, so marking a constant cset traces its fields.
- **Testing.** `GCONVMSTRESS=n` collects at the first safe point after
  every n allocations and poisons freed blocks, so that a missing root
  shows up as wrong output or a crash: the program and reference tests
  pass with `n` = 1, also with ASan and UBSan (which see each chunk as
  one allocation, so the poisoning stands in for them inside the
  heap). `GCONVMDEBUG=gc` reports each collection.

**Measured.** A loop making two million strings, lists and table
entries runs in 20 MB (291 KB live at each collection). With a
co-expression made and activated in each iteration as well, everything
stays live: `create` copies the procedure's locals, including the
variable holding the previous co-expression, so each keeps the one
before reachable. The Go VM keeps the same chain (2.8 GB); gcon-vm
finishes in 0.9 s and 2.2 GB; iconx fails at once ("cannot create
thread"). Copying only the locals a co-expression's body uses would
break such chains; that is the compiler's to decide (Gcon), and is
observable only through `variable` and `display` in the body, which
would then not find the locals left out.

The micro-benchmarks barely move: `@(create 1)` goes from 77.9 to
47.8 ns (memory is reused rather than touched fresh), the rest within a
few per cent.

## Tuning (2026-11-26)

Four changes, measured one at a time with `tests/bench.sh`:

- **Strings are built in the heap** (`SB` in `src/vm.h`): the buffer
  becomes the string, uncopied, which is safe because the collector
  runs only between instructions. String bytes are allocated unzeroed
  (`gcraw`), and a result's ASCII flag is passed on when already known
  (`mkstrf`) rather than found by scanning. `left`, `right` and
  `center` write one-byte characters straight into a block of the
  result's size; `map` with a byte table likewise.
- **Link-time optimisation** (`-flto`): the small functions that every
  operation calls across files (`deref`, `cvstr`, `strval`, the ASCII
  test) are inlined. `left` went from 1.7 times iconx's time to parity
  with these first two.
- **Frames are recycled, not stacked.** A frame per co-expression stack
  in the strict sense does not fit Gcon's code: a suspended generator's
  frame must stay while its caller goes on calling, and iconx reclaims
  the stack above abandoned generators when a bounded expression ends
  (its mark and unmark), which Gcon's instructions do not record (an
  abandoned generator's handle is simply overwritten). So `while x :=
  gen()` would leave a dead frame on the stack per iteration. What a
  stack gives, cheap last-in first-out allocation of memory still in
  the cache, comes instead from recycling: a frame that returns or
  fails without ever having suspended goes on a free list by its number
  of slots, and the next call of that size reuses it at once. Nothing
  else can refer to it: arguments are dereferenced, `return`
  dereferences locals and substrings of them (`return s[2]`, as
  iconx's `retderef`, 2026-12-16; before, a substring of a local
  escaped, and recycling still checks for it), co-expressions copy
  values, and what a co-expression transmits or returns is
  dereferenced by the same rule (a global stays a variable: `(@c) :=
  10` assigns it, as in iconx). Frames that have suspended are left
  to the collector. A collection
  forgets the free lists (the sweep frees those frames). Allocation
  finds a block's chunk by masking its address (each chunk begins with
  a pointer to its header), and frames are initialised directly, not
  zeroed first. Under `GCONVMSTRESS` a returned frame is poisoned
  instead of recycled, so that any later use shows: the tests pass so,
  under ASan and UBSan (the collector may still trace a stale
  reference to one, from the scratch arguments or an old temporary,
  and skips it; none is read).
- **Computed goto**: each handler dispatches the next instruction
  itself; a switch is used where the compiler lacks the extension
  (`-DGCONVM_SWITCH` forces it; the tests pass both ways).

| benchmark | iconx | gcon-vm before | after | after / iconx |
|---|---:|---:|---:|---:|
| empty loop | 7.4 | 3.3 | 2.8 | 0.38 |
| `*"abcde"` | 10.1 | 5.8 | 4.2 | 0.41 |
| `upto` | 40.6 | 43.6 | 39.0 | 0.96 |
| `find` | 39.7 | 42.0 | 37.6 | 0.95 |
| `x + 407` | 15.3 | 6.9 | 6.0 | 0.39 |
| `p()` | 15.8 | 17.4 | 9.6 | 0.61 |
| `q(1, 2)` | 31.1 | 22.0 | 15.8 | 0.51 |
| `L[3]` | 15.0 | 11.0 | 9.5 | 0.63 |
| `left("a", 10)` | 26.2 | 49.7 | 25.2 | 0.96 |
| `map(...)` | 27.7 | 62.5 | 25.5 | 0.92 |
| `move(1)` | 36.1 | 28.5 | 25.0 | 0.69 |
| table insert/delete | 37.3 | 25.8 | 24.1 | 0.65 |
| `pop(push(L, 0))` | 27.9 | 19.6 | 17.8 | 0.64 |
| same, empty list | 27.9 | 21.6 | 18.7 | 0.67 |
| `@C` | 2615 | 17.8 | 14.7 | 0.006 |
| `@(create 1)` | 17522 | 47.8 | 41.9 | 0.002 |

(ns per iteration; "before" is the collector's commit.) gcon-vm is now
faster than iconx on every one; the geometric mean over the first
fourteen is about 0.64 of iconx's time, and 0.51 of the Go VM's.
`upto` and `find` are nearest parity: the cost there is the call and
the generator, which a later pass can take on.

## Running from Gcon (2026-11-26)

`gcon run` hands programs to gcon-vm (Gcon's `design/design.md`,
"Decision: gcon run uses gcon-vm"): a built program by `exec`ing
`gcon-vm program args...`; source by translating it, writing the
encoded program to a file deleted at once, and `exec`ing `gcon-vm
-progname name -fd N args...`, the descriptor itself, so no `/dev/fd`
(Haiku has none; 2026-12-11), so that `&progname` is what the Go
VM gives the source. Gcon finds gcon-vm through `$GCONVM`, or in its
root's `libexec`, where `tools/install.sh` puts it; with neither, or
`GCONVM=go`, the Go Gcon used its Go VM (both gone with the Go). The loader accepts either a built file
(the shell header, the marker, the encoding) or the bare encoding.

Gcon's `TestExecVM` runs all its program tests from source through the
hand-over, when `GCONVM` names a gcon-vm: all 94 pass. A built
program's header runs gcon-vm directly (the gcon-vm of the building
Gcon's root, unless `GCONVM`, `GCON` or a `gcon` beside the program says
otherwise), without starting `gcon`: hello world starts in 6.6 ms, of
which gcon-vm is 4.2, against 11.2 for icont's output on iconx.

## Tuning on a real program (2026-11-26)

A private signal-processing application, on an input of 732,410
samples, is the first whole-program benchmark: it times its
initialisation (reading the file into a list of records) and its main
pass, both before its window opens, so it runs headless.
Its inner code is records in a global list, almost every statement of
the form `mem[a].f := mem[b].g`. Profiled with macOS `sample` on a `-g
-fno-omit-frame-pointer` build; each change measured alone, A/B.

- **Field lookup remembered.** A field operator (one per field name,
  shared by every use of it) compared the name with each of the record
  type's field names, by `memcmp`, at every `r.f`: about a fifth of the
  time. It now keeps the field's index in each record type, by type
  number (record types are fixed at load), filled on first use
  (`fieldindex`). Main pass 2,400 to 1,890 ms.
- **`deref` inline.** It was a call for every operand, though most
  values are not variables; now `vm.h` tests for a variable inline and
  reads a `KRef` there, calling `derefvar` for the rest. 1,890 to
  1,710 ms, and initialisation 238 to 205 ms.
- **Fast paths for `L[i]` and `r.f`**, beside the integer ones in
  `operint`: a list with an integer subscript, and a record with the
  field, are done in the loop without the scratch buffer, the call
  through the builtin, or `mustint`; anything else falls back to
  `o_index` and `fieldfn`, so errors and the other cases are unchanged.
  1,710 to 1,270 ms.
- **`:=:` and `<->` by flag**: `OpAssign` compared the operator's name
  with two `strcmp`s on every assignment with an operator; `mkasgn` now
  sets `swap`. Within noise here, but free. (An inline `assignvar` fast
  path was tried too: no measurable gain, so not kept.)

| (ms) | iconx | gcon-vm before | after | after / iconx |
|---|---:|---:|---:|---:|
| initialisation | 320 | 245 | 202 | 0.63 |
| main pass | 2,710 | 2,400 | 1,265 | 0.47 |

Output is identical on a small and the large input, also under the
address and undefined-behaviour sanitizers. What is left is spread over
the loop itself (operand fetch and dispatch, `operint`), the collector
(about a tenth: 23 collections as the heap grows to some 285 MB of
records, each tracing it all) and frame set-up in `newframe`.

## Tuning: string scanning, `find` and `upto` (2026-11-26)

The micro-benchmarks `"abcde" ? upto('d')` and `"abcde" ? find("de")`
were the nearest to iconx (0.96 and 0.95). Profiled, about two fifths
of the time was allocation and collection, and not chiefly the
generators': `?` allocated a scanning environment on entry and another
on each exchange.

- **Scanning environments in place.** A saved environment is held only
  in its scan's temporary (co-expressions copy locals, never
  temporaries), so `scanswap` exchanges it with the current one in
  place, and `scanenter` reuses the block the same scan's previous run
  left in its temporary (that run has ended when the scan is entered
  again). Entering a scan in a loop allocates nothing after the first
  time. Gcon's Go VM avoids the allocation by packing the environment
  into the value; gcon-vm's 48-bit count has no room for a length and a
  position.
- **A replaced generator reused** (`newgen`): a call of a builtin
  generator overwrites its handle's slot, the only reference to the
  generator there, so the call passes that generator to the builtin
  (`vm.spare`), which reuses it if it is of the same kind (the same
  `next` function). `find` and `upto` use it. A generator that ends by
  failing has its handle cleared; keeping the last of those for reuse
  too, and using `newgen` for `to` and `!x`, made no measurable
  difference (`every` loops of them), so it was not kept.
- **`upto` on one-byte characters**: for an ASCII subject, or bytes
  against a cset of bytes, the test is a bit lookup in the loop rather
  than a call of `matchat` per character.

30 million `"abcde" ? upto('d')` went from 1.04 s to 0.47 s; without
the generator reuse, 0.64 s. `tests/bench.sh` after (ns per
iteration):

| benchmark | iconx | Go VM | gcon-vm | / iconx |
|---|---:|---:|---:|---:|
| empty loop | 7.6 | 6.9 | 2.9 | 0.38 |
| `*"abcde"` | 10.0 | 10.4 | 3.9 | 0.39 |
| `upto` | 40.3 | 49.6 | 17.0 | 0.42 |
| `find` | 39.6 | 45.3 | 21.8 | 0.55 |
| `x + 407` | 15.1 | 10.9 | 4.5 | 0.30 |
| `p()` | 15.7 | 24.9 | 9.6 | 0.61 |
| `q(1, 2)` | 31.6 | 46.7 | 14.1 | 0.45 |
| `L[3]` | 14.9 | 18.7 | 4.5 | 0.30 |
| `left("a", 10)` | 26.4 | 58.8 | 23.1 | 0.88 |
| `map(...)` | 27.6 | 44.5 | 23.5 | 0.85 |
| `move(1)` | 36.6 | 33.1 | 13.6 | 0.37 |
| table insert/delete | 37.3 | 99.0 | 20.9 | 0.56 |
| `pop(push(L, 0))` | 27.5 | 28.8 | 14.9 | 0.54 |
| same, empty list | 27.6 | 29.4 | 15.3 | 0.56 |
| `@C` | 2570 | 25.3 | 12.8 | 0.005 |
| `@(create 1)` | 17385 | 121.2 | 41.0 | 0.002 |

(These include the changes from that application: `L[3]` and `x + 407` gained from the
inline `deref` and subscript fast path.) The geometric mean over the
first fourteen is now about 0.48 of iconx's time. `left` and `map` are
the nearest to parity.

## loadfunc (2026-11-26)

As planned (above): `loadfunc(file, name)` loads a C function written to
Icon 9.5's `icall.h`, and existing code recompiles unchanged. The IPL's
`ipl/cfuncs` (eleven files, 29 functions) build against gcon-vm's
`include/icall.h`, which is 9.5's file as it is (public domain), and
`tests/cfuncs.sh` runs them: the same library, loaded by iconx, gives
the same output except for an iconx bug (below). Gcon resolves
`loadfunc` as a function it lacks; gcon-vm resolves any such reference
by name to its own functions first, so no format change was needed. On
Gcon's Go VM it stays error 121. `function()` now generates `loadfunc` on
gcon-vm, as on iconx, so the two IPL programs that list the functions
(`gftrace`, `ifncsgen`) differ from the Go VM there by that one
function.

- **loadfunc** follows iconx's `fload.r`: the library's handle is kept
  for the next call with the same file name; `dlsym` is tried again with
  an underscore; a missing library or function writes iconx's
  diagnostic (`loadfunc("f","n"): ` and `dlerror()`) to `&errout` and
  raises error 216. The result is a function (`image` gives `function
  name`; `args` gives -1, as iconx's variadic built-ins), a new one each
  time.
- **Calls** convert the arguments to descriptors in iconx's layout
  (`icall.h`'s), with `argv[0]` &null, and treat the status as iconx's
  glue does: 0 returns `argv[0]`, -1 fails, n raises error n with
  `argv[0]` as the offending value unless it is &null. A result gcon-vm
  cannot represent is error 123.
- **Memory: an arena per call, results copied.** Everything made for a
  call (string copies, real, file, list and large-integer blocks, and
  what C allocates with `alcstr`, `alcreal`, `alcfile`) is in an arena
  freed when the call returns, after the result is converted and copied
  into the heap. C code never holds a pointer into gcon-vm's heap, so the
  collector cannot hurt it (iconx's hazard does not arise), and a
  string argument is a NUL-terminated copy, so `StringVal`'s read of the
  byte past the end is safe. A pointer C keeps from one call to the next
  is invalid, as it is in iconx after a collection.
- **Strings from C** take the unit their contents give them, as a
  literal's: ASCII, else text if valid UTF-8, else bytes (so a 9.5
  function giving Latin-1 behaves as in 9.5).
- **Large integers** are passed as iconx's bignum blocks (half-word
  digits, most significant first: gcon-vm's digits reversed), and
  converted back (`lgconv` works).
- **Values C cannot take apart** (csets, records, lists, sets, tables,
  procedures, co-expressions) are passed as blocks with iconx's type
  codes, so `IconType` is right, and convert back to the values they
  stand for. A list's block begins as iconx's list block, so `ListLen`
  reads its size, and `cpslots` (iconx's, which `ilists.c` uses) gives
  its elements.
- **Files** are lent as stdio streams on a duplicate of the descriptor,
  closed after the call, with iconx's status bits (read, write, pipe);
  gcon-vm's own buffered output is written first, and C's stdout and
  stderr are flushed after. Input gcon-vm has read ahead stays in its
  buffer, unseen by C (so `fpoll` cannot see it). A file C makes
  (`RetFile`, as `tconnect` does) becomes a gcon-vm file on its
  descriptor.
- **External values** are a new kind, `KExternal`, appended after the
  kinds Gcon shares (it never appears in a built program). The block is
  iconx's (`alcexternal`: title, size, serial number from 1, function
  list, data), in gcon-vm's heap, which never moves it. `type`, `image`,
  `copy` and sorting call the block's `extlname`, `extlimage`,
  `extlcopy` and `extlcmp`, with iconx's defaults: "external";
  `name_id(words)`; the value itself; by name, then serial number.
  Externals sort after records, as iconx's. One difference: iconx's
  default image of an external with no data comes out garbled
  (`externalxstr_` for `external_1(0)` in `tests/cfuncs.sh`: it formats
  into a string it has just allocated, in a region the name's string
  overlaps); gcon-vm gives the intended `external_1(0)`.
- **Exporting the callbacks.** A library built as `icall.h`'s are
  leaves the callbacks unresolved (`mklib.sh`: on macOS `-bundle
  -undefined ...`, elsewhere `-shared`), so the executable exports them:
  they are marked used and visible, which keeps them through `-flto`, and
  `build.sh` links with `-rdynamic` on ELF systems (macOS exports an
  executable's symbols already). Tested on macOS only so far.
- **Not provided:** `internal.c`'s `peek` and `spy` read memory at
  iconx's addresses and mean nothing here (they load, and do what their
  code does with gcon-vm's descriptors). `cfunc.icn`'s `pathload` finds
  the library through `$FPATH`; iconx appends its own directory to
  `$FPATH`, so the library built with iconx is found by default. Gcon
  does not yet ship the built library or `cfunc.icn`, so a program that
  `link cfunc`s needs both made (as `tests/cfuncs.sh` does) and `$FPATH`
  set.

Fixed (2026-12-06): `icall.h`'s `ArgExternal` compares the block's
`funcs` field. Icon 9.5's read `funclist`, which no block has, so no C
function using the macro compiled, in Arizona's distribution too (none
of the IPL's does; found answering Carl Sturtivant on the Icon list).
The header is otherwise 9.5's, and says so. With `cfuncs.sh` gone
(step 4), `tests/loadfunc.sh` tests `loadfunc`: `tests/argext.c`, our
own, built against the header and called by `tests/loadfunc.gcn`, plain
Icon 9.5, so iconx runs the same program on the same library and gives
the same output. icon95 has the same fix (its b9aab43).

## Graphics, first part (2026-11-26)

Gcon's design puts graphics in a separate display server (Gcon's
`design/design.md`, "Graphics: a separate display server"); with the VM
now in C, gcon-vm takes the part that design gives "gconx": it owns
Icon's graphics semantics, and gcon-graphics (icon-sdl's SDL3 + Blend2D
backend) owns windows, canvases and drawing, behind the protocol in
Gcon's `doc/internals/protocol.md`. Of the reasons for the split, only
"gcon stays pure Go" has gone; gcon-vm still builds with nothing but a
C compiler (the server needs C++, CMake and SDL3), the macOS main-thread
rule stays in the server, a server crash cannot corrupt the
interpreter, and remote display stays possible.

- **`src/graphics.c`** is iconx's device-independent layer (fwindow.r,
  rwindow.r, rcolor.r) and icon-sdl's backend (rsdlwin.ri,
  rsdlrsc.ri), ported, with protocol requests where icon-sdl called its
  canvas and platform layers. Window states, contexts and bindings are
  iconx's (`wstate`, `wcontext`, `wbinding`), so `Clone` and `Couple`
  share canvases and contexts as there. A window is a `File` whose
  `gfx` is its binding (`type` "window", `image` "window_n:m(label)").
  Colours are allocated as icon-sdl's are, X's way (16-bit X colours
  remembered per device colour, the first name per X colour), so
  `Pixel` and `Fg` answer as the X backend does.
- **`src/gfxproto.c`** starts the server on the first graphics request
  (`$GCONGRAPHICS`, else gcon-graphics beside gcon-vm, else on `$PATH`),
  as a child on a socketpair, and buffers requests: they go when a reply
  is needed, when the program waits or flushes, and at exit, when
  closing the socket makes the server close the windows and exit.
- **gcs** are sent lazily: each context has a server gc, and a drawing
  request sends the gc first only if the drawing state differs from
  what was last sent; a call that draws with a variant (CopyArea's copy
  mode) uses a scratch gc.
- **Events** are fetched (`WAIT`), as the protocol has it: `Event`,
  `Pending` and `wattrib` ask, and while a program draws without
  pausing, every 64th drawing request checks whether 100 ms have passed
  since windows were last shown, and if so shows them and collects
  events (iconx's `pollevent`, which runs every few hundred
  instructions in any graphics build; here non-graphics programs pay
  nothing). Events go onto each window's Icon list in iconx's encoding
  (`qevent`), which programs see and may change through `Pending`.
- **Keywords.** Gcon now compiles the graphics keywords as keyword
  operations; Gcon's Go VM fails them, as an Icon without graphics
  does. Here `&x`, `&y`, `&row`, `&col` and `&interval` are variables
  (`VGraphics`) with iconx's side effects (`&x` sets `&col` ...), error
  140 before any event; `&window` accepts a window or &null.
- `open` takes attributes (its arity is -3 here, as in a graphics
  iconx), and `&features` now includes "dynamic loading", "external
  values" and "graphics".

**Done in this part:** open and close, the attributes (all of
`wattrib`'s, but `image=` and `iconimage=`, which wait for images),
colours (names, phrases, X names, hex, gamma), fonts and `TextWidth`,
lines, points, segments, rectangles, polygons, arcs and circles,
`DrawString`, `EraseArea`, `CopyArea`, `Pixel`, patterns, `Clip`,
`Clone`, `Couple`, `Uncouple`, `Event`, `Pending`, `WAttrib`, `WFlush`,
`WSync`, `Raise`, `Lower`, `Alert`, `GotoRC`, `GotoXY`, `QueryPointer`,
`ColorValue`, `WDefault`, and mutable colours as icon-sdl has them (not
supported). A real vidget application opens its window and lays out its
vidgets.
**Still to do:** `DrawImage`, `DrawCurve`, the palette functions,
`ReadImage`/`WriteImage` (image files), `write` and `read` on a
window, the text cursor, icons.

**Tests.** `tests/graphics.sh` runs `tests/graphics.icn` on a hidden
canvas (no display needed): attributes, colours, fonts, drawing read
back with `Pixel`, patterns, `Clone`, the event list's encoding through
`Pending` and `Event`, keywords, errors. Against Gcon's Go VM
(`tests/vs-go.sh`) three reference tests now differ, all through
`&features` (`env`, `features`, `prepro`: the last two also check that
each feature has a predefined preprocessor symbol, which Gcon does not
yet define), and Gcon's program test `keywords` expects the graphics
keywords to fail, as without graphics.

**A correction to the comparisons.** `tests/vs-go.sh` ran its
reference programs with `gcon run`, which, since gcon-vm was installed
in Gcon's root, handed them to that gcon-vm rather than the Go VM; the
"identical to the Go VM" counts since then compared gcon-vm with its
installed self. It now sets `GCONVM=go`; rerun so, the reference tests
are identical but for the three above. In the IPL, 257 programs are
identical and four differ, all as expected: `envelope` (its pipe, as
before), `gftrace` and `ifncsgen` (`function()` now generates the
graphics functions, as a graphics iconx's does) and `irunerr` (which
lists the error texts, now with 140 to 147).

## Retiring Gcon's Go VM, step 1: recorded runs (2026-11-26)

Sean's decision: Gcon's Go VM is to be retired, Gcon + gcon-vm being the
sole implementation, since keeping two implementations of the semantics
now forks behaviour at every new feature (`loadfunc`, graphics,
`&features`). The steps: (1) record the Go VM's runs as expected
results; (2) `gcon run` always uses gcon-vm, and Gcon's tests that run
programs use it; (3) split Gcon's `internal/vm` into the program format,
which the compiler needs, and the interpreter, which goes; (4) the
consequences: predefined symbols for gcon-vm's features, Gcon's
`keywords` test, the READMEs and design notes.

Step 1: `tests/expected.sh` runs the reference tests and the IPL's
programs and compares each with its recorded run (`tests/expected/`),
taking the place of `tests/vs-go.sh`. Recorded from the Go VM, each
program run twice: 351 recorded, 23 skipped (11 not built, 9 too slow,
3 nondeterministic). Reading the recordings and the programs then
moved 33 more to skipped: three whose output carries the machine (host
name, user, environment: they must not be committed either) and 30
whose output depends on the clock (dates in their output, `randomize`,
`saytime`), which two runs a second apart cannot reveal. Four are
recorded from gcon-vm by decision (`tests/expected/ACCEPTED`: graphics
functions and errors, and `&features`). Result: 318 pass, 56 skipped.

## Graphics: keystrokes, and write and read on a window (2026-11-26)

Sean found that a vidget application ignored every key. The server
delivered keystrokes correctly; gcon-vm made each one's string with
`mkstr`, which keeps a pointer, to a `char` on the C stack, so by the
time the program looked the string held whatever the stack held next
("\e" for "a", say), and `case e of { "v": ... }` never matched. It is
copied now (`strcopy`). And Gcon did not predefine `_X_WINDOW_SYSTEM`,
under which the IPL's `keysyms.icn` names the special keys (such as
`Key_Home`): its events use X keysyms, so it does now, and `&features`
includes "X Windows". (Not as icon-sdl does it, as was first written
here; and since replaced by icon-sdl's way: see "Graphics: the IPL's
programs" below.)

Testing this against icon-sdl's window tests found that `write` and
`read` on a window, listed above as still to do, had never been
written: `write(w, ...)` raised error 213 and `read(w)` error 212. They
are now iconx's, ported from rwindow.r (`wputstr`, `wgetstrg`,
`wlongread`, `wgetche`) and icon-sdl's rsdlwin.ri (`wputc`, `xdis`):
text drawn at the text position with its background, return, newline
(with scrolling, and clearing to the end of the line under `ceol`),
tab, and backspace taking back the last character typed; reading
echoes (under `echo`) and takes back a character on backspace.

**Tests.** `tests/window.sh` runs real windows (briefly; it needs a
display) with keystrokes and clicks scripted through the server's
`ICONSDL_TEST_EVENTS`, comparing each program's output with the
expected: icon-sdl's window tests (`close`, `coexp`, `events`,
`window`, and `misc` without its window icons, which need
`WriteImage`), whose expected output is iconx's, and `read` and `keys`
(keystrokes matched as a vidget application matches them). With the old `mkstr` it
fails, as it should.

**Still to do (then):** `DrawImage`, `DrawCurve`, the palette functions,
`ReadImage`/`WriteImage` (image files), icons.

## Graphics: images, palettes and curves (2026-11-26)

The last of Icon 9.5's graphics functions (but the MS Windows ones):
`DrawImage` and the palettes (`PaletteChars`, `PaletteColor`,
`PaletteKey`), `ReadImage` and `WriteImage`, `DrawCurve`, and the
`image=` and `iconimage=` attributes. They are Icon's own code: the
palettes are rcolor.r's (`src/palette.c`, generated from it but for
`palnum`, which takes a C string), GIF files rimage.r's (`src/gif.c`,
which reads through `fmemopen` and writes through `open_memstream`,
and is given the pixels rsdlwin.ri's `capture` gives), the curve
rwindow.r's `genCurve`; `strimage`, `blimage`, `capture` and the
image attributes follow icon-sdl's rsdlwin.ri. GIF is the client's
entirely; the server draws pixels (`WRITE`), reads them (`READ`), and
encodes and decodes PNG, JPEG, BMP and QOI with Blend2D (`ENCODE`,
`DECODE`), never opening the program's files; `ICON` gives a window
its icon (protocol version 2). The graphics functions now have
iconx's arities for `args()` (they had none, so 0); the catalogue
had `Couple`'s wrong (-1 for 2).

**Tests.** Compared with icon-sdl's iconx on a program using each
(palette names and colours, keys, bilevel and palette images, curves,
GIF and PNG written and read back, `image=`): identical output, and
byte-identical GIF and PNG files. `tests/ref.sh` runs icon-sdl's
reference programs, whose expected images are unmodified Arizona
Icon's under X11: all within the tolerances icon-sdl's backend has
(`images`, the palettes and `DrawImage`, identical to X11), as are
icon-sdl's own numbers. icon-sdl's whole `misc` window test (window
icons) passes. `ifncsgen` (what `function()` generates) is identical
to icon-sdl's iconx but for Gcon's own five functions.

## Graphics: the IPL's programs (2026-11-26)

Every program of the IPL's `gprogs` (177) and `gpacks` (65) was run
under Gcon and under icon-sdl's iconx, the same SDL3 + Blend2D
backend, with the same time limit and no input, and their output, exit
status and every canvas compared pixel for pixel. The canvases come
from a test hook in both servers (`ICONSDL_TEST_DUMP`, graphics'
`src/canvas.c`), so no screen is read. Where the two differed, iconx
was run again: a program whose two iconx runs differ (`randomize`,
animation, timing) says nothing about Gcon.

It found six Gcon bugs, fixed: `Uncouple` closed the window for every
binding of its canvas; open's mode `"x"` was not a window;
`QueryPointer` returned a list instead of generating x and y, and
needed a window; `Active` always failed; `write` to a window drew its
arguments as one run (iconx draws each); and a traceback's field
reference said `field` where iconx names the field. Since then every
deterministic program matches iconx exactly, but two.

Those two, `vib/dlog` and `tiger/tgrmap`, follow from how Gcon names
the keys: it predefines `_X_WINDOW_SYSTEM` (its keys are X keysyms,
which the IPL's `keysyms.icn` names under it), so the vidgets ask for
X font names (`viface.icn`) and `tgrmap` takes the X keypad keys.
icon-sdl instead predefines `_SDL_GRAPHICS` ("SDL graphics" in
`&features`) and changes three IPL files: `keysyms.icn` names the
keys under a new `_X_KEYSYMS`, defined by either symbol, and
`vtext.icn` and `tgrmap.icn` test `_X_KEYSYMS`.

**Decision (Sean, 2026-11-26): `_SDL_GRAPHICS`, as icon-sdl.** Gcon's
backend is a different beast from Icon's X11 one, so it should not
claim to be X. Gcon predefines `_SDL_GRAPHICS` ("SDL graphics" in
`&features`) and carries icon-sdl's changes in its own lightly
modified IPL: `tools/ipl/patch.sh` makes them (`gincl/keysyms.icn`,
`gprocs/vtext.icn`; `tgrmap` is in `gpacks`, which Gcon does not
ship), run by `tools/ipl/update.sh` after each refresh, and stops if
upstream has changed a line it replaces; `lib/ipl/UPSTREAM` lists the
patched files. Arizona Icon is feature-complete, so this should cost
little. `features` and `preproc` are back to their first recordings.
`kwds` (Icon's suite) does not know "SDL graphics" as an optional
feature; icon-sdl changes it, and `tests/conformance.sh` makes the same
change to its copy (checked, as `patch.sh`'s changes are). With this,
`dlog` and `tgrmap` (icon-sdl's) match iconx too: every deterministic
program of `gprogs` and `gpacks` does.

**Decision (Sean, 2026-11-30): `_GCON_GRAPHICS`.** The SDL name dates
from when Gcon drew only with icon-sdl's SDL backend; it now has a
native server per platform (Cocoa, Wayland, X11) and a headless one,
SDL only when named. The symbol is `_GCON_GRAPHICS` ("Gcon graphics" in
`&features`), whichever server draws; `patch.sh` and `conformance.sh`
make icon-sdl's changes under that name.

## What Gcon ships of the IPL (2026-11-26)

**Decision (Sean): Gcon is a replacement for using Icon, not a copy
of its distribution.** It ships the IPL's library (`procs`, `gprocs`,
`incl`, `gincl`), the programs Arizona's `ipl/BuildBin` builds into its
`bin` (`colrbook`, `colrpick`, `fontpick`, `palette`, `wevents`,
`xgamma`, and `vib`, the interface builder), and the C functions
Arizona builds into its `bin` (`cfuncs`, as `libcfunc.so`): whatever
it takes to build them. The rest (the other programs and packages,
data and documents) is of historical and educational interest, and in
Arizona Icon's repository, where Gcon's tests read it.

`tools/ipl/update.sh` copies them into `lib/ipl` and makes
`procs/cfunc.icn`, the C functions' Icon interface, with the IPL's own
`cfuncs/mkfunc.sh`. `build.sh` builds the programs into the root's
`bin` with Gcon, and the C functions into the root's `lib/libcfunc.so`
against Gcon's `icall.h`; gcon-vm appends the root's `lib` to `FPATH`,
where `cfunc.icn`'s `pathload` finds the library, as iconx appends its
own `bin`; with it Icon's own `cfuncs` and `extlvals` tests pass
(86 of the suite's 89 now). `tests/iconx.sh` compares the shipped programs with
icon-sdl's iconx, pixel for pixel: all seven the same.

Testing them found that the display server, waiting for events for a
client that was killed while it waited, never noticed and ran for
ever; it now looks at the connection while it waits, and exits.

## Image files (2026-11-28)

gcon-vm reads and writes every image file itself (`imgcodec.c`), not
only GIF: PNG, JPEG and BMP through stb_image and stb_image_write
(`../deps/stb`, public domain, checked against `../deps/deps.lock` by
`build.sh`, which adds `-I../deps/stb`; compiled in that one file, with
its warnings silenced there), and QOI written from its specification.
They were the display server's; now a server only draws, whichever it
is (protocol version 3; `../graphics/design/design.md`, "Image files
move into gcon-vm"). `WriteImage` reads the region's pixels with `READ`
(`getpixels`) only for those formats; GIF keeps its own path
(`capture`). gcon-vm is 474 KB with them, from 388 KB.

## Programs without graphics: gcon -nographics (Sean, 2026-11-28)

`gcon build -nographics` and `gcon run -nographics` (a flag of the
build commands, as Go's are) make a program as Icon built without
graphics, for a filter or a server, whatever display servers the root
has. Arizona's model, without `Graphics`: `_GRAPHICS` is not
predefined (`fsys.r`'s `"g"` mode fails; `keyword.r`'s graphics
keywords are its `keyword{0}` arms, which fail; the graphics functions
of `fwindow.r` do not exist). Where Arizona can only find out at run
time, gcon says so as soon as it can: the graphics library's
directories (`lib/ipl/gprocs`, `gincl`) leave the search paths, so
`link graphics` is an error when the program is translated.

- The translator: the predefined symbols lack `_GRAPHICS` and
  `_GCON_GRAPHICS` (`driver.c`, the last two), and the graphics built-ins
  (`builtin.inc`'s graphics flag; `open` is not one: only its mode is)
  are not declared (`sema_graphics`), so a name like `DrawLine` is an
  undeclared local and calling it is run-time error 106, as in Arizona.
- The built program records it in its build information, the
  `predefined` symbols of its `info` section: gcon-vm sets `nographics`
  when they lack `_GRAPHICS` (a whole symbol: not `_GCON_GRAPHICS`), and
  then registers no graphics functions (so `proc` and string invocation
  find none), registers the graphics keywords as failing (`k_none`),
  fails `open` for a window, and leaves "graphics" and "Gcon graphics"
  out of `&features`. A program without the section has graphics.
- `vm/tests/nographics.sh` builds and runs `tests/nographics.icn` both
  ways, with no display server to start, and checks the `link`.

## Tuning: concatenation, padding and integer strings (2026-11-29)

Jcon's benchmark `concord` (measured for the comparison in
`doc/performance.md`) took Gcon 3.6 times iconx's time on 8 copies of
its input, and more as the input grew: `concat` allocated a block and
copied both strings, so `s ||:= t` in a loop cost the length of `s`
each time, quadratic over the loop. iconx's `cater` (`ocat.r`) has two
cases that avoid it: strings already adjacent need no copy, and when
`x` ends at the string region's free pointer, `y` is copied there and
`x` grows in place.

Gcon's heap is blocks of size classes, not one region, so `concat`
keeps the free tail of the block that holds the last result it
allocated (`strfree`, `strend` in `src/conv.c`; `gcrawcap` reports a
block's whole size). A string ending at `strfree` is extended in place,
and only concat writes there, so another string that ends at the same
place (`a || "x"`, then `a || "y"`) finds the tail moved and is copied.
When the last result has outgrown its block, the new block has room
for half as much again, so a loop of appends costs amortised time; any
other result is allocated at its size, as before. Adjacent strings are
joined without copying only when they lie in the same heap block
(`gc_sameblock`): a string is kept alive by the block its start is in,
so one that ran into the next block would not keep that alive. The
collector frees and reuses blocks, so each collection forgets the tail
(`concat_forget`).

`concord` on 8 copies: 2.931 s before, 0.435 s after (iconx 0.811);
on 50 copies 16.5 s (iconx 33.7), concord's own work being quadratic.

Two smaller costs found beside it. `cvstr` made an integer's string
with `snprintf`: `string(10)` took 35.0 ns, now 12.4 with digits
written by hand (`fmtint`). `left`, `right`, `center` and `repl` filled
a one-byte pad by doubling copies (five `memcpy` calls for ten bytes):
a `memset` now, `left("a", 10)` from 20.7 to 16.1 ns, of which 11 is
the call itself. Tests: `tests/programs/concat.icn` and `strconv.icn`,
recorded from iconx.

## Tuning: calling builtins (2026-11-29)

A call of a short builtin cost more than the builtin: `left(s, 1)`
took 11.1 ns, of which the loop is 2. Profiled (`sample`, on a build
with `-g`), the time went to the interpreter's `OpCall` (the general
case, tested in turn for procedures, records, `p ! x`, generators,
restoring and variable-taking builtins), `scratchargs` (a quarter),
`padargs`, and `cvstr` and `cvnum` called out of line for arguments
that were already a string and an integer. Four changes:

- `muststr` and `mustint` are inline in `src/vm.h` for an argument of
  the type already, calling `muststr_` and `mustint_` otherwise.
- `scratchargs` is inlined into its callers, and indexes a table of
  the four operand bases by the operand's kind instead of `get`'s
  switch; growing the buffer is out of line (`growscratch`).
- A builtin is *plain* (`setplain`, at start-up) when it is a function,
  not a generator, does not restore, and takes no variables. `OpCall`
  calls a plain builtin first, before the general case: dereference
  the arguments, adjust them, call.
- `padargs` (of `left`, `right` and `center`) is inlined.

`left(s, 1)` 11.1 to 6.4 ns, `left("a", 10)` 16.1 to 11.4 (20.7 before
the padding change above), `abs(1)` 7.4 to 6.1, `p()` (a procedure, so
only `scratchargs`) 8.9 to 8.1. A builtin's call now costs about 4 ns
over the loop.

## Tuning: prepending in place (Sean, 2026-11-29)

`s := t || s` in a loop was quadratic, in iconx too: its free pointer
only lets a string grow at its end. Programs build backwards less
naturally for it. `concat` now keeps the used part of its last block,
`[strlo, strfree)` of `[strbase, strend)`, and a result that begins at
`strlo` is extended backwards into the free head. Room is made in the
direction a result grows, once it has outgrown its block (half as much
again, after it or before it); every other result is allocated at its
size, at the block's start, so programs that never prepend pay
nothing. Strings stay a pointer and a length: the room belongs to the
block, not to a string, since many strings share a block's bytes (the
reason Tcl's or Perl's per-string slack does not fit Icon). Another
string beginning at the same place (`"b" || s`, then `"x" || s`) finds
`strlo` moved and is copied.

200,000 prepends of six bytes: iconx 48.3 s, Gcon 3.33 s before,
0.011 s after. `left` and `right` gain nothing: each makes its result
in one allocation of its width. Test: `tests/programs/prepend.icn`,
recorded from iconx.

## Tuning: calling procedures (2026-11-29)

`p()`, a call of an empty procedure, took 8.2 ns over a loop of 2;
`q(1, 2)` 11.8. Profiled, most of it was in the interpreter, with
`newframe` and a call of `memset` (8%) besides. Four changes:

- **Jumps threaded at link time** (`threadjumps`): a jump to a `goto` is
  made a jump to where the `goto`s lead, and a procedure's entry
  (`Proc.entry`, where `newframe` starts it) the same. The code
  generator leaves many: a quarter of `rsg`'s instructions, and the
  first of every procedure. Only the labels each instruction jumps to
  are changed (`dis.c`'s classes; `OpScanEnter`'s `l2` is not a jump).
- **A procedure's call has a fast path in `OpCall`**, after a plain
  builtin's: for a procedure not variadic, its arguments are
  dereferenced from the caller's operands straight into the new frame's
  locals (extra ones evaluated and dropped), not into the scratch
  buffer and then copied; then the stack is checked, as before.
- `allocframe` (shared by `newframe`) clears locals and temporaries with
  loops rather than `memset`, for frames of a few slots.
- `tracing()` is inline: `vm.trace` is tested before any call.

`p()` 8.2 to 6.5 ns, `q(1, 2)` 11.8 to 10.0, `fib(25)` 6% faster.

Tried and not kept: direct threading (each instruction holding its
handler's address, `Frame.code` loaded beside `pc` rather than through
`proc`, and a `JUMP(t)` that dispatches from `t` without reading
`f->pc` back). On Apple's cores it gained a few tenths of a
nanosecond at most, within noise, for 8 bytes an instruction; and the
mechanical rewrite to `JUMP` broke a call of an integer (`2(a, b)`,
which `post.icn` makes `write := 1` do): a branch of an `if` / `else if`
chain lost the `NEXT` the chain had shared. `tests/programs/calls.icn`
(recorded from iconx) now covers each of `OpCall`'s paths, integers
among them.

What remains is mostly the code: `fib`'s recursive case runs nine
instructions, of which `setlabel` and `movevar` keep the `if`'s
result resumable, though `return` never resumes it. `fib(32)`: iconx
0.279 s, Gcon 0.138, Jcon 0.099 (about 0.057 without its start).

## Tuning: string scanning (2026-11-29)

`"abcde" ? upto('d')` took 15.1 ns, `find("de")` 16.9, `move(1)`
10.2 (Jcon, warm: 9.1, 12.3, 9.0). Profiled: the interpreter, then
`scanargs`, `cvstr` (from `scanenter`, for a subject already a string),
`mustcset`, and for `find`, `memmem` and its `memcmp`, a fifth. Five
changes:

- `scanenter` takes a string subject without calling `cvstr`;
  `mustcset` is inline for a cset (as `muststr`); `scanargs` is inlined.
- **An instruction that goes on to the next is given it, threaded past
  `goto`s, at link time** (`threadjumps`): in `l1` for `move`,
  `movevar`, `scanenter` and `scanswap`, in `l2` for `setlabel`, `once`
  and `create`, whose `l1` is their label; their handlers go there,
  not to `pc + 1`. A scan's `scanswap` then `goto` back to the loop, and
  the `goto` after `scanenter`, are no longer dispatched: four
  instructions an iteration of the benchmark, not six. The file is as
  gcon wrote it.
- A *plain generator* (`plaingen`, as `setplain`: a generator, not
  restoring, taking no variables: `upto`, `find`, ...) has a fast path
  in `OpCall` beside the plain function's.
- `find` searches with a loop for a needle of up to 16 bytes, `memmem`
  for a longer one.

`upto` 11.8 ns, `find` 11.9, `move` 8.6: `find` and `move` now ahead of
Jcon. `strbench.sh`'s `find` (a 1,000-byte subject) 709 to 396 ns.
Test: `tests/programs/scanfns.icn`, recorded from iconx.

## Tuning: counting loops and two runtime costs (2026-11-29)

**Counting loops.** `every 1 to n do e` resumes `to`'s generator each
iteration: an indirect call of `tonext` through the generator protocol.
`OpResume` now steps a `ToGen` itself (the struct and `tonext` are in
`src/vm.h`) when it has a next value, leaving everything else (the
end, overflow) to `tonext` with its state untouched. The empty loop
went from 2.0 to 1.3 ns an iteration, and every loop with it.

iconx's `to` adds without checking for overflow (undefined in C, and
in practice wrapping round): `m - 2 to m`, with `m` the largest
integer, runs on through the negative integers for practically ever.
Gcon's stops at the limit, as the range says, by decision;
`tests/programs/tolimit.icn` is recorded from Gcon, and
`tobyloop.icn`, the rest of `to`, from iconx.

**`deal`** (Jcon's benchmark) took 0.453 s against Jcon's 0.338.
Profiled: `cvstr` making strings of csets (`map(... -- ' ', ...)`, a
new cset each time), and `memmove` from substring assignment
(`shuffle`'s `!x :=: ?x`). `cset_string` now finds the members by their
bits (count trailing zeros) rather than testing all 256; and assigning
to a substring within a string makes the result in one block, not by
two concatenations (at either end it still concatenates, so that
`s[0:0] := t` and `s[1:1] := t` grow in place). 0.453 to 0.324 s.

**`rsg`** took 0.464 s against Jcon's 0.456: `type()` of a record copied
its type's name into the heap (`typename_`'s `cstr`) and measured it
with `strlen`, at each call. It now returns the name as loaded. 0.464
to 0.418 s. Test: `tests/programs/substasgn.icn`, from iconx.

## Where performance stands (Sean, 2026-11-29)

The aim was never benchmarks for their own sake, but a place where the
cheap wins are taken and what is left would mean changing the
architecture, another project. This is that place. Against Jcon on
OpenJDK 25 (`doc/performance.md`, "Gcon and Jcon"): over `bench.sh`'s
fourteen loops, Gcon's geometric mean is 0.33 of iconx's time and
Jcon's 0.43, Gcon faster on eight; over Jcon's seven programs
(`tests/bmark.sh`), 0.45 and 0.65, Gcon faster on six (`ipxref`
within 4%).

Where Jcon still wins a micro-benchmark it is HotSpot, not Jcon's
design: over the loop, `p()` costs Jcon 0.2 ns (the empty call
removed), `*s` 0.3 and `x + 407` 0.7 (work on values that never change
folded away), against Gcon's 4.4, 1.8 and 1.9. A Gcon instruction
costs about 1.5 ns to dispatch; an interpreter does not beat a JIT on
a loop of one cheap operation, and should not try to.

What further gains would take, each a project of its own:

- **Fewer, bigger instructions**: superinstructions (compare and jump;
  scan, call, swap), results produced where they are used rather than
  moved, a counting loop as one instruction (a new opcode, so a format
  change).
- **Type inference**, as Arizona's iconc did, to compile arithmetic and
  calls without dispatching on the kind of each value.
- **A generational, bump-pointer allocator and collector**, where the
  JVM is strong; allocation and collection were then the largest part of
  the allocating programs (`deal`, `rsg`; the sweep is since cheaper,
  "Tuning: the sweep", 2026-12-01).
- **A JIT** or a native compiler: ruled out (Sean; `design/design.md`,
  "Plan", its experiments).

None of these is low-hanging fruit. Further tuning should start from a
real program's profile, not a benchmark.

### Shared strings: why no copy-on-write is needed

A string is a pointer and a length (`String`, `const char *`), shared
freely: substrings, `tab()` results, constants, record type names (now
returned by `type()` as loaded). Nothing writes a string's bytes once
it exists: every operation that changes a string makes another, as in
iconx, so sharing needs no copy-on-write. The C compiler holds the
runtime to it, `const` being cast away only where `loadfunc`'s
interface copies a string into the C function's own (`alcstr`).

Bytes are written in place only where no string is: a new block before
it is given out (`gcraw`, `SB`), and `concat`'s free head and tail of
its last block, which only `concat` writes, which it moves past what
it writes, and which every collection forgets. A string is extended in
place only when it ends exactly at the free tail (begins at the free
head), so another string over the same bytes (`a || "x"`, then
`a || "y"`) finds the tail moved and is copied; the tests
(`concat.icn`, `prepend.icn`, `substasgn.icn`) check those cases
against iconx, under the sanitizers with collections forced.

## Tuning: large objects and large integers (2026-11-29)

Writing the Benchmarks Game's programs for Gcon (`tests/shootout`)
found `pidigits` taking twice iconx's time (1.85 s against 0.88 for
7,000 digits). Three causes:

- **Objects of 32 KB to 512 KB took a chunk of 1 MB each**, and counted
  1 MB towards the next collection: pidigits's numbers grow past 32 KB,
  so it collected every 16 of them, 2,922 times. The size classes now go
  to half a chunk (`classes` in `src/gc.c`), each a whole number of blocks
  to a chunk (21, 15, 10, 7, 6, 4, 3, 2): 340 collections. It matters
  for any string or list of that size too.
- `magmul` put the longer operand outside: a large number times a small
  one ran a one-step inner loop per digit. The shorter is outside now.
- A small integer multiplying a large one was made a `Big` first, and
  the product zeroed then accumulated; `mul1` multiplies by a single
  digit in one pass, and results whose every digit is written
  (`magadd`, `magsub`, `mul1`) are not zeroed (`newbigw`).

pidigits 1.85 to 0.83 s (iconx 0.88); a large number times a small one
2.55 to 1.70 µs (iconx 1.63). Test: `tests/programs/bigmul.icn`, from
iconx.

## Tuning: real arithmetic (2026-11-29)

The Benchmarks Game's floating-point programs were Gcon's weakest
against Jcon (mandelbrot 1.157 s to Jcon's 0.395). Profiled, two
fifths of mandelbrot was `cvnum`, `arith` and the operators' functions:
`operint`, the interpreter's fast path, took `+`, `-`, `*` and the
comparisons of two integers only, so every real (and every division
and remainder) went the general way. No library of mathematics would
help: the arithmetic itself is single instructions.

`operint` now takes two reals, or a real and an integer, in doubles
(`operreal`, inlined), as `arith` and `numcompare` do: the result a
real, a comparison producing `y` as a real; an infinite result, a
division by zero and real `%` are left to them, which report run-time
error 204. Integer `/` and `%` have fast paths too (`IntDiv`,
`IntMod`: truncated, as C's; by zero, and the one overflow, the least
integer by -1, left to `intarith`). mandelbrot 1.157 to 0.619 s, n-body
0.403 to 0.249, spectral-norm 0.231 to 0.192, fasta 0.240 to 0.188; a
real `+` now costs as an integer one. Integer `x + 407` may have lost
a fifth of a nanosecond (3.3 to 3.5, near the noise): the operation's
switch has two more cases. Out of line, `operreal` cost the reals a
sixth and gained the integers nothing. Test:
`tests/programs/realarith.icn`, from iconx, which reads the literal
`1e-320` (a subnormal) as 1.0; Gcon reads it as it is.

## Tuning: frames (Sean, 2026-11-30)

Two changes to frames, found while profiling calls in a JIT experiment
built on gcon-vm (a fork, not part of gcon), each a gain to the
interpreter as it is.

- **A recycled frame's temporaries are left as they were.** Storing
  NONE in every temporary of a new frame was a fifth of the cost of a
  call of a small procedure (fib: one local, ten temporaries). Every
  temporary is written before it is read: a handle by its call before
  any resumption, a label by setlabel before igoto, a scanning
  environment by scanenter, a result before its use; error conversion
  writes NONE itself. A stale value is a valid one, since recycled
  frames never outlive a collection (`frames_forget`), so the collector
  at worst keeps what it refers to until it is overwritten; a stale
  handle's generator is a dead activation's, reused as OpCall's spare
  only for a generator of the same kind, as one is already reused
  within a frame. A new frame is allocated zeroed (zeros are NONE).
- **Frames of up to 1024 slots are recycled, not 64.** A procedure of a
  hundred temporaries is not unusual (the IPL's dialogs, Sean's phwbi's
  `join` at 131 slots); at 64, each call of one made and zeroed a new
  frame. phwbi called `join` 732,000 times: 1.5 GB of frames, most of
  its 17 collections (now 5). The lists still empty at every collection,
  so what they keep is bounded as before.

Tests: `programs.sh` (with a new test, `subret`, recorded from iconx: a
procedure returning a substring of its own local, which must keep its
frame, then assigning through it), `expected.sh`, `conformance.sh`,
`headless.sh`, `graphics.sh`, `cfuncs.sh`, `damage.sh`, `nographics.sh`,
and `programs.sh` and `expected.sh` under ASan and UBSan and with
`GCONVMSTRESS=7`.

Measured on an M5 whose speed drifted (low battery), so each figure is
the old and new VM run alternately, best of three: fib(35) 515 to 430
ms (1.19); phwbi 1,450 to 1,265 (1.14); `bmark.sh` and `shootout.sh`
(old/new): binarytrees 1.10, ipxref 1.09, tgrlink 1.06, spectralnorm
1.05, queens 1.04, the rest 0.99 to 1.02, and concord 0.97 (each change
alone costs it about 2%; concord has moved by as much with most changes
to `interp.c` that do not touch what it does, the loop's layout).
`bench.sh`'s micro-benchmarks are unchanged (their procedures' frames
are small).

### Frames keep their depth (Sean, 2026-11-30)

The stack count (error 301) was the running co-expression's: every call
added its frame's cost and compared it with the limit, every return,
failure and suspension took it off. Each frame now keeps its depth, its
caller's plus its own cost (`deepen`): a call reads the caller it has,
compares and stores; a return does nothing; a resumed generator is
deepened again by its resumer; a chain's root (main's, a co-expression's
first frame, uncounted as before) has depth 0. The same sums, so the
overflow comes at the same depth: new program tests `stackdeep` and
`stackgen`, recorded from iconx, which overflows at exactly gcon's depth
(recursion; generators resumed below a deep caller), and recursion in
a co-expression compared with the previous VM (iconx dies of a bus
error there). The count was a read-modify-write of one word on every
call and return; in a JIT experiment on gcon-vm, where little else was
left of a call, it was 6% of fib's time. Here fib(35) gains 1.5% (438
to 432 ms) and `bmark.sh` and `shootout.sh` are unchanged (0.98 to
1.02, the noise).

## Tuning: the sweep (2026-12-01)

From the gcon-jit experiment's profile (its stage 0, `jit/design.md`):
the allocating programs spent 8 to 28% of their time in `gc.c`. A
sampled profile of trunk put `deal`'s collector at 11% and its
allocator at 15%, with 6 KB live at each of its collections: nearly
all of the collector's time was the sweep, which walked every block of
the 16 MB allocated since the last and wrote a free-list link into each
dead one, and the allocator then read each link back from memory long
out of the cache.

**What.** The sweep now writes only bitmaps: each chunk's allocation
bitmap becomes its mark bitmap, a word at a time, up to the highest
word the chunk has ever allocated from (`top`), and a chunk with room
goes on its class's `avail` list. Allocation takes the lowest set bit
of the current word's free bits; the word, then the chunk, then the
class's list, then a new chunk, give the next (`refill`). No dead
block is read or written until it is allocated again, and blocks are
reused in address order. `top` matters for `GCONVMSTRESS`, which
collects at every allocation: without it each collection swept every
word of every chunk, and `repeats` under ASan took 10 s, not 2. Bits
past a chunk's last block stay set in its allocation bitmap, so neither
side tests for the end.

Also fixed: a large object was zeroed to the size asked for but traced
to the end of its chunk (up to a megabyte more), so a value array's
tail could be whatever `malloc`'s reused memory held; garbage that is
not a heap pointer is ignored, so it could only keep dead objects
alive. It is now traced to the size asked for (`req`).

**Measured** (Apple M5; best of three, the old and new VMs alternately;
ms; the noise between two copies of one VM is about 1%):

| program | before | after | before/after |
|---|---:|---:|---:|
| deal | 633 | 578 | 1.10 |
| knucleotide | 1,652 | 1,571 | 1.05 |
| pidigits | 834 | 803 | 1.04 |
| rsg | 424 | 410 | 1.03 |
| binarytrees, fasta, revcomp, concord, geddump, ipxref | | | 1.01 to 1.03 |
| the others | | | 0.99 to 1.02 |

`gc_collect` left `deal`'s profile (11% to under 1%). Peak memory grew
by 1 to 2 MB (pidigits 166 to 172 MB): reuse in address order spreads
over the chunks where the free lists reused the latest freed first.

**Tried, and not kept** (no gain beyond the noise, or a loss):

- *A smaller floor for the threshold* (4 or 8 MB instead of 16), so
  that a program with little live data reuses memory still in the
  cache: no change in any program.
- *Not zeroing what the caller fills* (`|||`, `list(n, x)`, sections,
  a table's entry arrays): rsg's `pending := ... ||| pending` spends
  4% in that `memset`, but the copy that follows touches the same
  memory, and the run did not move.
- *Tables*: the hash (folded to 32 bits) beside each entry in the
  index, so that a probe compares keys only when their hashes agree,
  and growing the index rehashes nothing: knucleotide 3% and rsg 7%
  slower. Their time in `identical` is the comparison of keys that do
  match (`t[x] +:= 1` on a key already there), which no stored hash
  avoids, and the index doubles in size. *Hashing a word at a time*
  in place of FNV-1a's byte at a time: knucleotide 9% slower on its
  keys of 1 to 18 bytes.

What is left of memory management in these programs is mostly the
first write to memory not in the cache, which any allocator pays; a
generational, bump-pointer collector ("Where performance stands")
would keep a nursery in the cache but must move objects, and is still a
project of its own.

## Planned (Sean, 2026-12-03): built-ins that call back (parked)

Built and parked on the branch `predicates` (d66a271; its clients
reverted by 1b08062), not on trunk. Predicates (procedures as sets,
`design/design.md`, "Sets of strings: what was tried", 4; withdrawn:
matching procedures do the same) needed `any`, `many`, `upto`,
`bal`, `trim` and `member` to call a Gcon procedure per element. A user's step avoided
the need (`_stepfill`: the built-in leaves by `longjmp`, the step fills
its boundaries in Gcon, the built-in runs again from the start); this is
the general mechanism.

**Rejected: a re-entrant interpreter** (a built-in calls
`vm_call(p, args)`, a nested `run()` until p's frame returns). A
co-expression activated in the callback would run another chain's
frames on the outer chain's C stack, and a transfer back could arrive
out of order: iconx avoids that with a C stack per co-expression,
switched in assembly, and gcon's frame-chain co-expressions are why
`@C` is about a hundred times faster than iconx's. It would also break
the collector's safe points (a collection during the callback, with
heap pointers on the built-in's C stack) and let nested predicates and
steps overflow the C stack. Nothing in gcon-vm recurses in C.

**Planned: resumable built-ins, by continuation** (as Lua 5.2's
`lua_callk`, whose continuation lets a coroutine yield across a call
from C). A built-in that needs a call asks the interpreter for it and is
resumed with the result; its state is a heap object, the callee an
ordinary frame on the current chain, so co-expressions, errors, tracing
and the collector are unchanged.

- **Asking.** The built-in's signature stays `bool`. It fills
  `vm.callreq` (procedure, arguments, continuation), sets `vm.pending`
  and returns false; the interpreter tests `vm.pending` on a built-in's
  failure path only, so the success path and built-ins that never call
  back cost nothing.
- **The continuation is a `Gen`** (already a heap struct with `next`
  and `mark`, reached from the frame that holds it): the built-in as a
  small state machine holding its arguments as Values, its position,
  and the last callback's result (`cbval`, `cbok`). A one-shot function
  (`any`) gets a one-shot Gen; a generator (`upto`) is one.
- **The interpreter.** On `vm.pending` it pushes p's frame with the
  arguments, marks it `f->cont = g` (a new `Frame` field, in place of
  the test `f->proc == vm.fillproc`), and leaves the calling
  instruction's pc where it is. `OpReturn`, `OpFail` and `OpSuspend`
  test `f->cont` (one comparison, as `fillproc` costs now); on a
  callback frame they store the result in `g->cbval`/`g->cbok`, pop the
  frame, and call `g->next(g, &out)` again in place of the instruction:
  true completes the instruction with `out`, false with `vm.pending`
  starts the next call, false otherwise fails it.
- **Bounded.** A callback gives at most one result, as `with`'s step
  expression: a suspending callee counts as returning, and its
  suspended frame is dropped, as in any bounded expression.
- **Errors** propagate as usual; the traceback shows the built-in
  (`any(letter, ...)`) above the callee (`letter(g)`).
- **Co-expressions**: the callback's frames are on the current chain;
  if control never comes back, the continuation is garbage.
- **The collector** may run during a callback (between its
  instructions, as always): the paused built-in's state is a reachable,
  marked Gen. A boundary array may be evicted meanwhile (`step.c`'s
  eight-entry cache), so a resumed built-in fetches its `Bounds` again,
  by key, and never keeps the pointer across a call.
- **Captured state.** A built-in captures `&subject` and its positions
  when it starts: a callee that changes `&pos` does not disturb a
  `many` in progress, and its effect after the call is what any
  procedure called during a scan has.
- **The limit.** Only a built-in invoked directly by an instruction can
  ask for a call: C helpers inside conversions (`cvstr`) cannot pause.
  Predicates are taken only at the top level of the built-ins that take
  a set, which is where they are wanted.

**Payoff.** Predicates in `any`, `many`, `upto`, `bal`, `trim` and
`member`. A user's step without restarts, if wanted: `_stepfill` could
resume instead of rerunning, filling boundaries a piece at a time, so
`*`, `!` and `?` could ask the step about each member of a uset (today
a user's step takes a uset's strings as they are, design.md, "the step
gives the alphabet"); the fill-and-retry path works, so moving it is
optional. Higher-order built-ins for Gcon files, as Go's library has:
`sort(L, less)` (`sort.Slice`), `map` with a procedure (`strings.Map`),
splitting by a predicate (`strings.FieldsFunc`), none touching Icon
9.5's built-ins. One documented interface in place of the `fillproc`
tests and `longjmp` code 2.

**Cost.** In the interpreter, the `pending` test, the `cont` field and
the three hooks (benchmarks should show nothing). Each built-in that
calls back becomes a state machine, a loop over elements, keeping its
C fast path when no argument is a procedure: half a dozen to begin. Per
element, a procedure call and a resume dispatch, as a user's step costs
now: documented as slower than a set.

**Order.** The mechanism, with `member(p, x)` its first and smallest
client; `any`, `many` and `upto`; `bal` and `trim`; `_stepfill` only if
a reason appears.

## Quickening and a tail-calling loop (Sean, 2026-12-05)

gcon-jit's portable findings, scavenged (design.md, "Decision (Sean,
2026-12-05): the native back end is parked"): its stage 1, quickening,
and stage 1b, a tail-calling loop (gcon-jit's `jit/design.md`; commits
2114854 and 3b2c720 there, cherry-picked and adapted).

- **Quickening.** An oper or assign first runs its Init form, which
  looks at its operands' types and rewrites the instruction's `qop` to
  one of 23 forms specialised for them (integer and real arithmetic
  and comparisons, a list subscript by an integer, a field of a cached
  record type, assignment to a local, global, list element or field).
  A form guards its types; a miss sends it back to Init, and after four
  misses the site stays generic. `op` never changes, so error
  conversion, tracing and the disassembler see what gcon wrote. New
  since the jit: never under a step (`in->step.kind`), as `operint`;
  and the steps' tests run in the matrix. `Instr` stays 72 bytes:
  `qop`, `qmiss` and `qfield` in its padding, and `QField`'s record
  type in `h`, which an oper never uses (`QREC`; with it as a field of
  its own, 80 bytes measured the same).
- **The loop.** The handlers are written once (`CASE ... NEXT`) and
  compile three ways: tail calls by default where the compiler has
  `musttail` (each handler its own function, chained through a table;
  `preserve_none` and `no_stack_protector` where there are), computed
  goto (`-DGCONVM_GOTO`), a switch (`-DGCONVM_SWITCH`).
- **Tested.** `vm/tests/vmbuilds.sh`: `programs.sh`, `expected.sh`,
  `steps.sh` and `graphemes.sh` under seven builds (as built,
  `GCONVMQUICK=off`, every guard missing (`-DGCON_QUICKFAIL`), goto,
  switch, and ASan with UBSan on the normal and missing builds): 28
  of 28.
- **Measured** (`vm/tests/vmbench.sh`, Apple M5, best of three; time
  over trunk's): mandelbrot 0.64, fannkuchredux 0.74, spectralnorm
  0.73, nbody 0.79, queens 0.81, fasta 0.91, binarytrees 0.92,
  knucleotide 0.96; phwbi 1.18 times faster; rsg, tgrlink, geddump,
  pidigits, revcomp 0.97 to 1.00; concord 1.01, ipxref 1.02, deal
  1.03, the same in every run (stage 1 alone, the goto loop, gave the
  same 1.01 to 1.04). The steps (`stepbench.sh`) are unchanged: they
  are in the scanning built-ins, which quickening does not touch.
  With `GCONVMQUICK=off` the generic paths are 2 to 19% behind trunk's:
  the larger loop's cost, which quickening repays where it applies.
  Profiles do not locate the string programs' 1 to 3%.

### Where the time goes now (2026-12-05)

gcon-jit's stage 0 profile, rerun on trunk with quickening and the
tail-calling loop, and a count of what the generic handlers do (a
scratch build tallying each generic oper by operator and operand
kinds, each call by callee, each `derefvar` by kind):

- **`derefvar` of a field or list element**: the largest single item
  in every loop-bound program (fannkuchredux 170 million calls, phwbi
  108 million, nbody 69 million). `QIndexLI` and `QField` make
  variables, and whatever uses them reads them through it, out of
  line. `deref` now reads a field and a list element inline (as the
  native spike's `nderef`).
- **Table elements**: `t[k] +:= 1` made a variable, then searched for
  k to read it and again to store (knucleotide 35 million, rsg 13
  million `derefvar`s of a table element). The variable now keeps the
  entry where it found k, with the table's own copy of the key, and
  uses it while that entry still holds that key bit for bit (a
  deletion leaves NONE there; compaction moves entries; either sends
  it to search again; a key bitwise the same is the same key). Test
  `programs/telem` (iconx's output): variables kept across a deletion,
  growth and compaction, a re-insertion, a default, an equal key not
  the same string.
- Calls (`OpCall`'s direct paths for procedures and plain builtins)
  show nothing cheap left; string `==`, `===` and `||` (ipxref, rsg,
  concord, 11 to 17 million each) are the next generic operations.

Measured against trunk (`vmbench.sh`; spectralnorm rechecked, best of
three repeated): rsg 0.90, knucleotide 0.92, binarytrees 0.95, nbody
0.95, spectralnorm 0.95, phwbi 1.06 times faster, ipxref 0.96, queens
0.98, fannkuchredux 0.98, the rest 0.99 to 1.01, deal 1.03 (as
before). vmbuilds.sh 28 of 28.

Next, by the same counts (Sean's call; design notes before code): a
value, not a variable, where the compiler sees `a[i]` or `r.f` only
read; generator fusion (`every i := 1 to n` as a counted loop: `...`
6 million calls in fannkuchredux, 4 million in fasta; phwbi's
`every !q := mp`); superinstructions for the commonest pairs. Static
type inference is not worth it for the interpreter (quickening has
its types; values are already unboxed): it is the multiplier for
native code, if that is ever unparked.

## Proposed (Sean, 2026-12-05): a value, not a variable

**The idea.** `a[i]` and `r.f` make variables (`KListElem`, `KField`);
where all that uses one reads it, at once, the variable is made only
to be dereferenced. Make the value instead.

**What exists.** The compiler has the analysis already: `valuesubs`
(src/compile.c) turns a `[]` or `[:]` whose result, a temporary, has
one use, reached from the subscript's success alone through gotos and
pure operations, and dereferencing it, into `[].` or `[:].` (with
the callee as an extra argument where the use is a call: a value
only if that callee dereferences its arguments). gcon-vm makes a value
from these for strings (no substring variable) and tables (no
element variable; ops.c, `o_indexv`). Lists are left out: `QIndexLI`
and `operint`'s `OpIndex` make a `KListElem` for `[].` as for `[]`.
Fields have no value form: the compiler emits `field f` alone.

**The work.**

1. Lists: `[].` with two arguments on a list and an integer quickens
   to a form storing the element (`QIndexLIV`); `operint` likewise.
   Small: a quickened form, its fallbacks, the matrix.
2. Fields: `valuesubs` also for field references (an `r.f` whose one
   use reads it at once), compiled as a second key of the field
   operation (`.f.`, as `[].`), and `QField`'s value form beside it.
   The disassembler, tracing (trace.c names `[].` as `[]`) and
   `self/compiler.gcn` (which must stay byte for byte with the C:
   `self/tests/compile.sh`) follow.

**Measured (a spike of step 1, not committed).** Against trunk with
the inline `deref` (4404700), best of three, repeated: nbody 0.93,
fasta 0.96, queens 0.97, spectralnorm 1.00, phwbi 1.01, fannkuchredux
1.02 to 1.03, ipxref 1.02. Little: the inline `deref` already took
most of what the variable cost (an index variable is not allocated;
reading one is now a few loads, not a call), and the extra handler
costs fannkuchredux about what it saves. Fields would be the same
shape.

**Recommendation: not now.** Step 1 alone is noise on balance; step
2 is more work (the compiler, its Gcon twin, a new key in the program
format's operation names) for a gain of the same size. Revisit if a
change elsewhere makes variables dearer again (a moving collector,
say), or together with superinstructions, where an index whose
result is a value fuses with its use.

## Proposed (Sean, 2026-12-05): generator fusion

**The idea.** A loop `every i := e1 to e2 do body` runs, each
iteration: the body, then `resume` of the `to` generator, then
`assign i := t`, two dispatches of loop control. Likewise `every x
:= !l` and `every !r := e` over lists and records. Fusion does each
iteration's control in one instruction, without the generator
protocol.

**What exists.** `OpResume` already steps `i to j by k` inline when
the generator is `to`'s (`tonext`): no indirect call, no `Gen`
protocol, an integer stepped in place. What is left per iteration is
two dispatches (resume, assign) where one would do, and for `!` the
indirect call through `listnext` or `recnext`.

**Counts** (a scratch tally of every resume by its generator and by
the instruction after it, as a share of all instructions executed):

| program | `to` then assign to a local | `!` list | `!` record |
|---|---|---|---|
| knucleotide | 14.2% | | |
| queens | 12.5% | | |
| fasta | 7.4% | | |
| spectralnorm | 5.9% | | |
| nbody | 2.0% | 0.7% | |
| ipxref | | 17.3% (not then assigned) | |
| phwbi | | | 7.0% (then assigned through the field) |
| the rest | under 1% | | |

**The work, in two steps.**

1. *VM only:* `!` over a list or a record stepped inline in
   `OpResume`, as `to` is (`ListGen`, `RecGen`: the next index, the
   bounds rechecked each time, since the list can change size under
   it; producing the same `KListElem` or `KField` variable). No
   compiler or format change; the generic path stays for the rest.
   Estimate, at the 2 to 3 ns an indirect `next` and its returns cost:
   ipxref about 10%, phwbi about 5%.
2. *Compiler and VM:* `resume` followed by `assign local := t`, with
   t used nowhere else, fused into one instruction (`OpResumeTo
   local`, or a resume carrying a destination local) when the
   generator is `to` with integer state; any other generator, or a
   `to` over reals or large integers, takes the generic resume and
   then assigns as now. The call that starts the loop the same
   (`call ... op to` then assign). Saves one dispatch per iteration:
   from the counts at about 1.5 ns each, knucleotide and fasta about
   3%, spectralnorm 3%, queens about 7%. Touches the compiler (a peephole
   after `optimise`), `self/compiler.gcn` and `encoder.gcn`, the
   program format (an opcode: format 5, `gcon dis`, the loader), the
   tracer (a resumed `to` is not traced, so nothing visible changes)
   and error conversion (assignment to a local cannot fail).

**Recommendation: step 1 now** (the VM alone, a quickening-sized
change, with programs over lists and records that change under `!`
added to the tests, checked against iconx), **step 2 only if step 1's
measurements and a spike of step 2 together justify a format
change**: its gain is a few percent on four programs, against the
compiler, its Gcon twin and a new program format.

**Step 1 measured (2026-12-05): not merged.** Built and tested
(`OpResume` stepping `listnext` and `recnext` as it does `tonext`;
`vmbuilds.sh` 28 of 28; the new test `programs/bang`, `!` over lists
that shrink, grow and lose their front under it, records, nesting,
co-expressions, checked against iconx, kept). Against 4404700, best of
three, repeated: ipxref 0.98 to 0.99, phwbi 1.00 to 1.01, the rest
noise. The estimate priced the indirect `next` and its return at 2 to
3 ns; on the M5 it is well predicted and costs a fraction of that.
The same correction applies to step 2's estimate (a dispatch saved,
at 1.5 ns): measured gains here run at a third to a half of what the
counts suggest. Step 2 is not worth a format change. With this, the
loop is at its happy place: what remains is architecture (fewer,
larger instructions; native code).

## Quickened string operations (Sean, 2026-12-05)

Measured rather than guessed (the estimate above said a few percent
at best). `==`, `~==`, `===` and `||` on two strings quicken to
`QSEqSS`, `QSNeSS`, `QIdSS` and `QCatSS`: the comparison (length,
then the same pointer or `memcmp`) and `concat` called directly,
without the scratch arguments, the indirect call and `muststr`'s
conversions (`===` went by `operint`). A number or cset meeting the
site misses, and the generic handler converts it as before. Test
`programs/strops` (iconx's output): sites that see strings, then
numbers and csets, then strings. `vmbuilds.sh` 28 of 28.

Against f830fc2: ipxref 0.86, concord 0.90, rsg 0.91, fasta 0.96;
the words step (`stepbench.sh`, a user step in Gcon, much of it string
comparison) segments in 1,462 ms, from about 1,650; the rest 0.98 to
1.00. The generic string path was costlier than its share of
dispatches suggested: three conversions and an indirect call per
operation, not one dispatch. String-heavy Gcon (a macro processor,
say) is where this shows.

## The macro benchmark: a troff-like expander, bytes and code points (2026-12-05)

`vm/tests/macro.sh` runs `tests/macro/macro.gcn`, a small troff-like
macro expander written for it (Sean plans troff in Gcon: its macro
language is string munging): requests, macros with arguments, strings,
registers, escapes, conditionals, filling and justifying. Its document
is the package `tests/macro/tmac`, then sections made from
`tests/stepbench`'s eleven texts (headings, paragraphs with font
changes, characters such as `\(em`, strings and registers, a list, a
quotation), repeated to size. The same program runs under `&bytes`
and under `&codepoints`; every procedure opens with `with step do`, a
step being lexical. Under `&bytes` a Cyrillic line is justified to 72
bytes, about 40 letters; under `&codepoints` to 72 letters. Checked:
the English sections made ASCII format alike under both, and each
step's output against `tests/macro/sums`. (`&graphemes` would need
ksets for the cset tests: error 157 there, by design.)

**The profile, and what came of it** (Apple M5; 4 MB of input; time
in seconds, then codepoints over bytes):

| | bytes | codepoints | ratio |
|---|---|---|---|
| c706181 | 0.317 | 0.431 | 1.36 |
| quickening under a step | 0.283 | 0.378 | 1.34 |
| and the boundary cache's changes | 0.286 | 0.349 | 1.22 |

- **`write`: a quarter of the time under `&bytes`**, to /dev/null:
  each `write` flushes, as iconx's. Kept (Sean: conformance with
  Arizona; "Files" above).
- **Nothing written inside a `with` was quickened** (nor took
  `operint`): an operation with a step operand was left to the generic
  handler, though only one of `operint`'s cases depends on the step,
  `*s` on a string. Now all quicken under a step and `operint` runs,
  but for that case (left to `o_size`). Only built-ins read `vm.step`,
  and every path to one sets it, so a quickened form needs no
  `SETSTEP`. A mutant without the `*s` exception fails programs,
  steps and graphemes.
- **The boundary cache** (step.c), under `&codepoints` about 30% of
  the time: `*w` on each fresh word (a miss: an array malloc'd, filled
  by a call per byte, the evicted one freed), `many`, `upto` and `find`
  on each fresh line, and a linear search of the 8 slots on every
  call for the same subject. Now: `*s` of a string up to 256 bytes is
  counted, eight ASCII bytes at a time, without an array
  (`step_count`); arrays are built with ASCII stepped inline; an
  evicted slot's array is reused if it has room and is not over four
  times the size; the slot last found is tried first. Checks added to
  `steps.gcn`: `*s` against `!s`'s count on valid and malformed UTF-8,
  short and long (a mutant miscounting fails them).
- **Tried and dropped:** a shared identity array (`off[i] = i`) for
  ASCII strings, found by a scan instead of made: 0.5%, noise, since
  most lines hold some non-ASCII after expansion (the dashes and
  quotes), even in English. Also measured nothing on the ordinary
  benchmarks: they use no `with`.

What UTF-8 costs a macro expander now, over bytes: about a fifth, in
finding each fresh line's element boundaries once, and in `step_member`
decoding each code point a cset test reads.

## Graphics: closed windows freed (2026-12-07)

Reported by Jason (icon95 under X11 and SDL, `gpxtest`: Dialog, then
Cancel, again and again; memory only grows). The cause is the IPL's:
`BevelRectangle` (`bevel.icn`) keeps two clones of every window it
draws on in a global table, for ever, so the dialog's window, closed,
still has bindings. Arizona's iconx keeps the window's pixmap then
(`wclose`: the window goes, the canvas stays while other bindings
hold it): Xvfb grew 313 KB a dialog under iconx, as under gcon's X11
server. gcon hid the window instead (`STATE` hidden) and kept it whole:
the SDL server grew 15 MB a dialog, Cocoa's 4.7 MB. `bevel.icn` is
kept as it is in icon95; Gcon's port changed it (below).

- **A closed canvas is freed** (`close_canvas`): `close` of a window
  closes it for every binding (error 142 on any, as iconx's), so
  nothing can read the canvas the other bindings hold: the server frees
  it and its window (`FREE`) whatever the bindings. gcon keeps less
  than iconx here, unobservably.
- **Bindings are freed with their values.** iconx never frees a window
  value's binding (files are not finalized), nor a closed window's
  state or contexts: about 1.6 KB a window opened and closed. Now each
  binding records its `File`, the bindings with values are listed, and
  after marking `gfx_forget` frees those whose values are garbage (as
  `step_forget`'s weak cache, by `gc_survives`), and with them the
  context (counted by `refcount`, the bindings sharing it) and the
  window state (counted by `nbind`; `refcount` stays Icon's count of
  the bindings open on it, for `Uncouple`). An open state's first
  value is marked (`filep`), so only a closed state can lose all its
  bindings. Generators that keep a binding across suspension
  (`WAttrib`'s, `Pixel`'s) mark its value. `Clone` makes its value
  before the attributes, so that a failure leaves the binding to the
  collector, and raises the open count only once made; `open`'s
  failures free what they made.
- **Contexts' gcs are freed**: `FREEGC` (protocol 7). The server kept
  every gc ever sent, in a list searched on each drawing request, and
  so did gcon-vm (`sentgcs`).

After: a dialog opened and cancelled 300 times leaves the server and
gcon-vm as they were (`vm/tests/graphics.sh` runs `tests/leak.gcn`: 5000
windows closed while clones hold them, measured as resident sizes).

Then (Sean, the same day: "Gcon is ours, with no contract to be
bug-for-bug faithful to Arizona"):

- **`bevel.gcn` caches nothing.** Each Bevel procedure clones the
  window for its shadow and highlight, draws, and uncouples the clones
  (`bev_lookup`, `bev_done`); `BevelReset` does nothing. The IPL's own
  notes admitted the cache's fault ("this abstraction fails if the
  background color changes or if clipping is set"); fresh clones take
  the background, clipping and origin of the moment. The cost, two
  clones and a colour conversion a call, does not show: 300 dialogs
  opened and cancelled took 7.2 to 7.3 s, 7.4 to 7.8 s before, and
  gcon-vm stays flat (it grew 1.6 KB a dialog). Uncoupling keeps the
  window's open count true, so that `Uncouple` of its last binding closes it, as Icon says (the IPL's
  cached clones held every window open). icon95 keeps the IPL's file.
- **A closed file's buffers are freed** (`release`, file.c): its read
  and write buffers (64 KB each), a directory's entries (now copied
  into each string read), and its place in `vm.files` (the files
  written, flushed at exit, whose marking kept every one alive). Its
  descriptor is forgotten, so `seek` and `where` fail, as iconx's do
  on a closed file (before, they used the closed descriptor's number,
  perhaps reused by another file). `leak.gcn` writes, reads and closes
  a file and reads the directory in each round: 68 MB a 2000 rounds
  before. Then macOS's `leaks` found the last: `open` of a directory
  never freed its list of names once copied (640 bytes here).

## Jcon's joins, flags and cuts (Todd Proebsting, 2026-12-13)

Todd wrote (2026-12-13) that he has reworked two things in Jcon's IR
that gcon's translation shares: the resumption of generators and the
indirect jumps (Jcon 5bbf7dd, 2026-12-08, and the hand-over note
`proto/seq/DESIGN.md`, 2026-12-11). Noted, not taken.

**What changed in Jcon.** An alternation, `if`, `case`, or a loop left
by `break` can produce its result in several places, and resuming it
must go back to the one that did. Jcon said this, as gcon still does,
with a label stored in a temporary and an indirect jump through it
(gcon's `setlabel` and `igoto`). Its IR now says it as a call and a
return: `Deliver(join, resumeLabel)` goes to the join's one success
label, `ResumeJoin(join)` goes back to the resume label of the
`Deliver` that last reached it; repeated alternation keeps a flag (a
two-way branch, not a label); and `Cut` names the joins and suspended
generators abandoned where a bounded expression succeeds, at `break`
and `next`, at a `case` selection and at a limitation's limit. The
code from a join's success label to its resumption is then entered
only at that label, and nests: a back end may treat it as a nested
function. The prototype in `proto/seq` does, an interpreter in which
every generator takes a `yield` function, in the shape of Go's
`iter.Seq`. Jcon's own code generator lowers joins back to label
temporaries and indirect jumps, so it is no faster (Todd: not faster,
but the code reflects the source's structure).

**For gcon-vm.**

- *Joins:* in a bytecode interpreter `ResumeJoin` is still a jump
  through a stored label, so nothing is gained in speed. Their
  structure serves a recursive or callback back end, which gcon-vm is
  not (non-recursive, frames on the heap), and analysis such as the
  parked `infer`'s.
- *Flags* for `|e`: a conditional branch for an indirect one;
  negligible.
- *Cuts:* the one with a run-time use. A dead activation's handle
  stays in its temporary until overwritten (above, "A recycled frame's
  temporaries are left as they were"), so the collector may keep what
  it refers to. A cut says where it could be released or its generator
  recycled. Worth it only if a measurement shows the retention matters.
- *Jcon's open TODO, "results":* a branch that can produce at most one
  result needs no resume label, and a construct all of whose branches
  are so needs no join. `optimise` (`src/compile.c`) already drops a
  `setlabel` whose `igoto` cannot be reached (a bounded context); the
  unbounded case would drop more `setlabel`/`igoto` pairs. The only
  candidate for gcon, and only if a count over the corpus (the IPL,
  `bmark`, `shootout`) finds enough of them to matter: low-hanging
  fruit or nothing.
