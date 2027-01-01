# Gcon design notes

Gcon runs Icon 9.5 programs on a virtual machine written in Go. It is one
binary: it translates Icon source to Gcon's own bytecode and executes it.
It supports Go 1.24 and later.

Compatibility target: the *language* of Icon 9.5, checked against the
reference implementation. Compatibility with icont's ucode/icode files
is not a goal; Gcon has its own bytecode.

## Scope and direction

Gcon is meant to become a standalone Icon toolchain in the Go mould:
`go install` puts one `gcon` command on the path, and that command
gathers the tools under subcommands (run, build, fmt, the language
server, ...). Over time it takes in what now lives in separate projects:
the formatter and language server (icontools), the tree-sitter grammar
and editor extensions, and graphics (see "Graphics: a separate display
server" below).

icontools and icon-sdl remain standalone, for the wider Icon community,
built around the reference implementation. Gcon does not depend on them.
It forked the icontools front end (lexer, parser, name resolution,
built-in catalogue, and the icont oracle) at icontools 9cf9615, and the
two evolve independently. Syntax facts are in [syntax.md](syntax.md).

Dependencies: the core (front end, translator, VM, and tools that work on
source) uses only the standard library.

### Decision (2026-11-26): Gcon in C; the Go implementation is the reference

**Gcon becomes a C program**, with the Go implementation frozen as the
reference it is ported against. "Go showed it can be done. C is how it
*is* done." What carries over from the Go is the design, not the
language: the root layout (`bin`, `lib`, `libexec`, as GOROOT), the
`gcon` command ensemble (run, build, fmt, the language server, ...), and
one repository with one `build.sh` whose only requirement is a C
compiler (and C++ for the display server).

**Why.** gcon-vm, the runtime, is already C (see "the VM in C" below),
and keeping a second runtime in Go forked behaviour at every feature
(`loadfunc`, graphics, `&features`); retiring the Go VM alone would have
left Gcon a Go translator in front of a C runtime, two toolchains to
build one program. The front end and tools are small (about 6,200 lines
of Go here, and the formatter and language server about 3,200 in
icontools' fork of the same front end), use little beyond `strings`,
`fmt`, `sort`, `strconv` and `utf8`, and gcon-vm already has the C they
need (buffers, maps, UTF-8 and the Unicode tables, large integers,
iconx-exact real conversion, the program format's decoder, which the
encoder mirrors).

**How: a differential port.** Each part is ported to C and proved
identical to the Go before the next: `gcon build` must produce the same
built program, byte for byte, for every file of the corpus (the
reference tests, the IPL, `icn/`, Gcon's test data); `gcon fmt` the same
output; the language server the same replies to recorded sessions; and
the icont oracle tests carry over. Order: lexer and literals, parser,
preprocessor, name resolution, compiler and encoder (`gcon build`
complete), the driver (run, env, the root), the formatter, the language
server. Then the Go goes, all at once. What C makes harder is planned
for: a JSON reader and writer for the language server, `curl` for
fetching the documentation, the generated tables kept as files with
their generators as scripts, the sanitizers throughout and a fuzzer on
the lexer and parser (the language server parses whatever is in the
editor). Windows waits.

**The reference.** The Go implementation is frozen at the commit that
records this decision, tagged `go-reference`: no new features, fixes
only where the port finds that the Go was wrong (and then in both). Its
Go VM is not removed piecemeal; it goes with the rest. Before freezing,
the predefined symbols became the runtime's (gcon-vm's `&features`:
`_DYNAMIC_LOADING`, `_EXTERNAL_VALUES`, `_GRAPHICS`), so the reference
builds what gcon-vm runs; `prepro` is therefore no longer in the Go
VM's conformance list (it passes on gcon-vm, its output iconx's), and
the `keywords` program test leaves the graphics keywords to gcon-vm's
tests. gcon-vm checks its runs against recorded results
(`tests/expected/` there), first recorded from the Go VM.

### Done (2026-11-26): the Go removed

With the language server ported, every part was proved, and the Go
went, all at once: `cmd/`, `internal/`, `go.mod` and the Go tools; the
tag `go-reference` keeps them. `build.sh` builds `bin/gcon` from
`src/`, and needs only a C compiler (C++ and CMake for the display
server). The differential tests against the Go (`src/tests/diff.sh`,
with `tools/refdump`) are retired with it (Sean): they had done their
work, and from here the oracles are icont and iconx for what Icon
defines, and Gcon's own recorded results and probes for what it adds
("Two oracles"). Also gone: the Go VM, and with it `GCONVM=go` and its
case in a built program's header (`GCONVM` now always names a
gcon-vm); gcon-vm's `tests/dis.sh` (its `gcon dis` was the Go's,
against which it proved the loader; the C's is gcon-vm's own listing)
and `tests/vs-go.sh`. The tables generated from the Go (`tokens.inc`,
`builtin.inc`, gcon-vm's `gen_tables.c`) are kept as files and
maintained by hand, but for the printability table, which moved to
gcon-vm's `unicode.c`, generated by `vm/tools/mkunicode.sh` (a C program,
reading the Unicode Character Database; it reproduces the Go's 17.0.0
table exactly). The program tests
moved to `vm/tests/programs`, and the Go's conformance test (Icon's
own suite against iconx's output) became `vm/tests/conformance.sh`,
the Arizona oracle run directly: 84 of the 89 pass, `prepro` now among
them.

### gcon vet (2026-11-26)

`gcon vet [-icon95] file.icn ...` (`src/vet.c`), as Go's vet, reports
only what is almost certainly a mistake, as "file:line: message" (exit
status 1 if there are findings, 2 if a program does not translate);
the language server shows the same findings as warnings (source
`gcon vet`; the Icon 9.5 checks when the client sets
`initializationOptions.icon95`). Each file is vetted as a program,
with the files it links, and findings are reported in the files
outside the root's library. The first checks find code that fails at
run time:

- a field reference that no record declares (error 207), in a
  procedure the program reaches from main or a name declared
  invocable: a procedure only `invocable all` keeps, or none, almost
  certainly never runs, and a library's records may be its callers'.
  In the language server, everywhere (Sean, 2026-12-31): a procedure
  being written is called by nothing yet, and a library has no main.
  It goes by the records of the file's directory and its links, and is
  silent if a link is not found. Over 1,428 files, Sean's, Gcon's and
  the IPL's, the only new reports were in three IPL procedure files
  whose records are their callers', and a test that links by `IPATH`;
- a numeric comparison with a string or cset literal that has no
  digit (102);
- a call of a local or static that shadows a procedure, record
  constructor or built-in function and is never assigned (106);
  parameters are passed values, so are not reported;
- string invocation of a procedure or record constructor that
  icont's linker (and Gcon's) discards (106);
- (2026-11-27) a cset and a uset that certainly meet (error 128, or
  `===` that can never succeed; "Csets and usets");
- (2026-11-27) a link declaration that resolves to the program's own
  main file, which is already part of the program, so that nothing is
  linked, silently, as in icont: `link unicode` in a program named
  `unicode.icn` finds the program itself before `lib/gcon/unicode.icn`.
  The driver records how each link resolved (`Front.links`) and the
  language server answers from its own search (`VetOptions.link`).
- (2026-12-05) a kset and a cset, uset or string literal that
  certainly meet in `++`, `--`, `**` or their assignments (error
  158: nothing converts silently to a kset), or `===` and `~===`
  (never identical), and `kset` of a string literal (158); settype's
  kinds gain the kset (`&kset`, `kset(...)`, `prefix(...)`). As the
  cset and uset mix, variables are not followed
  (`src/tests/vet/ksetmix.gcn`).
- (2026-12-05) a procedure, record or global named as a built-in
  function, where a file of the program that does not link the
  declaring file (directly or through others) uses the name: the
  declaration replaces the built-in in every file, so that file, which
  cannot know of it, gets it in place of the built-in it meant
  (`self/`'s `move` and `seq`, below). A file that links the
  declaring one means the replacement, and a name used only in its
  own file is a deliberate replacement: neither is reported. It is
  reported at the declaration, naming the files that use it (a
  library's findings are not shown, and a call is only half the
  story; this supersedes the proposal, at 2026-12-04's decision, to
  warn at the call). The driver gives the direction
  (`VetOptions.links`, from the link graph `related` uses); the
  language server has none and counts every other file, each one the
  document links. In the corpus: three findings, all real: the IPL's
  `keypunch` declares `key`, which `window.icn` calls on a table, and
  `icn/matrix.icn`'s `left` and `right` replace the built-ins that
  `vlist` and `dialog` call, in `icn/gui.icn`, which links all three
  (`src/tests/vet/replaces.gcn`).

The checks of the whole program are made only for a complete program
(every link found) that declares main. With `-icon95`, also what Icon
9.5 lacks: uset literals, Gcon's
built-ins and keywords, and links to Gcon's own library (`lib/gcon`). File
mode `"u"`, first planned as a check, is 9.5's too ("untranslated"),
and the IPL uses it, so it is not reported.

Tuned on the IPL's programs and packages, Icon's tests and `icn/`
(809 programs), every finding read: ten, all real. Seven are
deliberate, in `tests/general/errors.icn`, which tests run-time
errors. Two are a bug in the IPL: `progs/strpsgml.icn` declares
locals `readtbl` and `stripunb`, hiding the procedures it links, so
it fails with error 106 on any input (iconx too). One is
`packs/ibpag2/ibpag2.icn`, which its Makefile links with
`ibreader.u1` on icont's command line, not by `link`; as Gcon builds
it (one file and what it links), the field is no record's. With
`-icon95` there are no findings in the IPL or Icon's tests.
`src/tests/vet.sh` keeps the probes (`src/tests/vet/`) and these
findings as golden files, checks that the language server reports
the probes' findings, and that vet never crashes on the corpus.

**Built (Sean's request, 2026-12-13): unused locals.** Vet warns of a
local or static that its procedure declares and never names again,
left on the `local` line as the code changed. Not a mistake (the
program runs the same), so a warning, as the doc comments' are
(`VetFinding.warning`): printed, without changing the exit status;
the language server marks it unnecessary (`DiagnosticTag` 1), which
editors fade. A local only assigned counts as used (Go's compiler
would object; the assignment is the leftover's tell, and a common
one, so a later check could take it). Not reported: parameters (a
procedure called through a value, a step's `i`, may need none), and
the locals of a procedure that calls `variable`, which reaches one by
its name. A name only in code the preprocessor leaves out is unused
in that build, and reported. In the corpus, 692 warnings over the
809 programs; those read (a dozen, from ten files) are all real,
`icn/treeform.icn`'s `h` used only as a field, `.h`
(`src/tests/vet/unused.gcn`).

**Built (Sean, 2026-12-13): `\[hex]` in a plain literal.** Beside
`\u` and `\U`, vet reports `\[hex]` in a plain string or cset (not
`$"..."` or `$'...'`): read as Icon 9.5 reads it, the text `[hex]`,
silently, where Gcon's escape was meant (met twice in a day, in
`hyphenate.gcn`'s plumed j, `"j\[309]"`). Only `\[` followed by one
to six hex digits and `]` is reported; another `\[` is a bracket
escaped, as Icon 9.5 means it. A finding, as `\u` is (exit status 1);
not in a `.icn` file (`src/tests/vet/uescape.gcn`).

**Built (Sean, 2026-12-13): vet prints the resolver's warnings.** The
language server showed more than vet printed: the front end's own
diagnostics, whose warnings, "undeclared identifier" (icont's `-u`)
and an assignment to a built-in function, vet did not print, nor
`gcon build` (the resolver's errors alone). Vet now prints them too,
as warnings that do not change the exit status (`VetOptions.resolver`,
which `gcon vet` sets and the language server, which shows them
itself, does not), so the two agree. The resolver reports an
undeclared identifier once in each procedure, at its first use, and
only in a complete program. In the corpus, 2,635 of them, almost all
the IPL's implicit locals; those read are real, `icn/bbox.icn`'s
`scale` and `mscale` among them, declared in `icn/common.icn`, which
it does not link.

### Decision (2026-11-26): editor support is forked into Gcon

**Decision (Sean): Gcon carries its own editor support, in `editors/`,
forked from icontools' and tree-sitter-icon, as its front end was.**
`editors/tree-sitter-gcon` is tree-sitter-icon (at 6070fd3) renamed,
with literals that show Gcon's additions: escapes are `escape_sequence`
nodes (a uset's with `\u` and `\U`) and a uset's `..` a `range_operator`, where
tree-sitter-icon makes each literal one token. The trees are otherwise
the same: the same 30 of 1,776 corpus files fail with both grammars.
`editors/zed` and `editors/vscode` are icontools' extensions running
`gcon lsp` (initialization options `icon95` and `ipath`), with
highlighting from Gcon's catalogue (`editors/gen.sh`, and the VS Code
extension's `gen-grammar.js`). Zed reads the grammar from this
repository's subdirectory, pinned by commit (`path` in a grammar entry
of `extension.toml`, which Zed accepts though its documentation does not
list it; its own OCaml extension uses it).

The extensions are in their editors' languages (Rust, TypeScript), not
C: they are not part of Gcon's build, and `build.sh` does not touch
them. icontools and tree-sitter-icon stay as they are, for Arizona
Icon; a user installs Gcon's extension or icontools', since both claim
`.icn`. `editors/test.sh` tests all three.

**Decision (Sean, 2026-11-30): icontools, tree-sitter-icon and icon-sdl
are retired.** Since `link unicode` (v0.8.0), a file without it is
exactly Icon 9.5's to `gcon lsp`, `gcon vet` and `gcon fmt`, and to the
grammars (below, "Csets and usets", Highlighting), so Gcon's editor
support serves Arizona Icon's programmers as well as icontools did.
icontools (icfmt, iconls and their extensions) and tree-sitter-icon,
which only icontools' Zed extension used, are retired, their READMEs
pointing here and their repositories archived. icon-sdl, the SDL3 +
Blend2D backend for Arizona's iconx, is retired with them: Gcon's display servers
replaced it, and `tools/ipl/patch.sh` makes the IPL's few changes
itself.

### Decision (2026-11-26): Gcon is its own oracle for fmt and lsp

The C Gcon is now gospel for Gcon (Sean): `gcon fmt` and `gcon lsp` are
no longer checked against icontools' icfmt and iconls, which are
entirely independent of Gcon and may go their own way. Their tests
check Gcon against itself: golden files recorded from it
(`src/tests/fmt/`, `src/tests/lsp/`; `-update` rewrites them, to be
read before committing), and properties that need no oracle over the
whole corpus: formatting never crashes, keeps every token and changes
nothing the second time; the language server answers every request
without a word on standard error. Hovers with reference pages are
checked on fixtures in the pages' formats (`src/tests/lsp/ref`, written
for icontools' tests), since the pages themselves are not
redistributable. No Gcon test needs Go.

icontools stays as it is, standalone (above); Gcon's formatter and
language server are ported from Gcon's own fork.

**The language server's memory (2026-11-28).** Ported from Go, `gcon
lsp` built a document's whole program (every file of its directory and
their links) and resolved its names afresh for every request, and freed
none of it, as Go's collector had: 4 GB for the test's features session
on the IPL's `gprocs/dialog.icn`, which a Linux VM's 8 GB could not
hold. Now the workspace has a generation, moved on by every open,
change and close (and a file changed on disk); each open document's
program, its files in order and the resolutions made in it are kept
for the generation they were made in (`ProgCache`), and freed
(`sema_free_program`, `sema_free_info`) when the next is made. A
file's macro scopes are kept while it and the files it includes are
the same documents, and own their definitions. Requests free what they
build (replies, completion items, document symbols). The same session
takes 216 MB and a fifteenth of the time, with the same replies; 200
edits with requests between them, 408 MB, not 4 GB. What remains per
edit is the replaced document itself (its text and syntax tree): the
parser has no free yet, and older caches may still point at it.
`src/tests/lsp.sh` has an editing session, run under the sanitizers
with `SANITIZE=1`.

**Two oracles (2026-11-26, after the parser's port).** Checking the C
only against the Go would make the port C to Go to C, with Icon itself
reached only through the Go. So the authorities are:

1. *Arizona Icon* (icont, iconx, their C sources) for everything Icon
   defines: syntax, semantics, error messages, program results. Where
   it has well-made C for a job, the port starts from that C, not from
   the Go (Icon's sources are public domain; reused code is identified
   as modified).
2. *The Go reference* only for what Icon has no counterpart for: the
   Unicode extensions (usets, the `u` functions, literal ranges), the graphics
   protocol, Gcon's program format, the tooling (the lossless tree,
   error recovery for an editor, the formatter, the language server),
   and the infrastructure (the distribution layout, GCONROOT, the
   driver's search paths and commands: below).
3. Where the two disagree on something Icon defines, icont wins and the
   Go is fixed.

The differential tests against the Go stay (they are what proves the
Go can go), and the icont oracle tests are ported to run directly on
the C.

The first consequence is in the parser. icont's (yacc's `tparse.c`)
keeps its parse stack on the heap and grows it, so it has no nesting
ceiling; the Go recurses on goroutine stacks, which fail at 1 GB (a
million nested parentheses); a recursive C parser fails at a few
thousand. icont's code cannot be taken whole (it keeps no tokens or
trivia, and its recovery, three `error` rules, is a compiler's, not an
editor's), but its design is: the C parser keeps its own stack on the
heap and does not recurse, and the passes after it walk trees
iteratively, so nothing in the toolchain has a stack ceiling. Its
trees and errors are the Go's for every input the Go can parse.

**Decision (2026-11-26, Sean): the compiler is iterative too.** Here
icont itself has a ceiling: its code generator (`tcode.c`'s `traverse`)
recurses, and crashes at 200,000 nested calls; the Go's recursion
manages that but fails at a million (its 1 GB stack). A recursive C
compiler would fail in the tens of thousands, and a big thread stack
would only raise the ceiling. "Recursion is goto in a fancy frock": the
C compiler keeps its own stack of frames on the heap, as the parser
does, at the price of a harder port. Its output must be the Go's byte
for byte, so each frame makes its side effects (labels, temporaries,
constants, globals, instructions) in exactly the Go's order. (Measuring
this found the Go's compiler quadratic in nesting depth, 17 s for
20,000 nested calls, finding each expression's line by collecting all
its tokens; fixed, with identical output.) The C compiler is done:
byte for byte the Go's over the corpus, linked programs and deep
nesting, and a million levels deep compiles in seconds. Its stacks of
enclosing loops and scans are linked lists (break truncates them, create
empties them, in constant time, by pointing at an earlier node), which
showed the Go's to alias: break's expression, compiled with the stacks
resliced, could append over the enclosing loop or scan, so that a later
next went to the wrong loop, or leaving the break swapped the wrong
scanning environment. Fixed in the Go (copies), with tests
(`internal/run/testdata/breakloop.icn`, `breakscan.icn`).

The preprocessor is the first part ported from icont's code itself
(`src/ipp.c` is icont's `ipp.c`, its output in Gcon's form), checked
against `icont -E` (text, positions and errors) as well as the Go. The
port found three places where the Go was not icont's, fixed in both:
an error's offending value is shown as it is, in quotes (the Go quoted
it as Go does, escaping quotes and backslashes); an included file is
looked for on the path as icont's `pathfind` does (each directory, a
"/" added if it lacks one, and the *last component* of the name;
absolute names too; no cleaning of the path), where the Go joined and
cleaned the whole name; and a file that opens but cannot be read ends
at once, where the Go reported "cannot open". A fourth came later, from
the differential test's damaged files: a directive line ends at a NUL
byte, as icont's C strings do (so `$define X "|<NUL>|"` is an
unterminated literal); the Go read on past it. In other lines Gcon
keeps a NUL as an ordinary byte, departing from icont on purpose:
icont loses the rest of such a line *and its newline*, joining it to
the next, a defect rather than a definition.

**Scripts are shell, sed and awk (2026-11-26, Sean).** No Python or
Perl in the tree: generators (`src/tests/gentoken.sh`,
`genbuiltin.sh`, `graphics/tools/mkxcolors.sh`) are sh and awk, and a
job that needs a real program (the damaged files of `diff.sh`, which
hold arbitrary bytes) is written in C (`src/tests/variants.c`; in
`vm/tests`, `timeout.c`, `besttime.c` and `damage.c`), built by the
script that uses it.

Name resolution (`src/sema.c`) is the Go's, its diagnostics icont's
(translator `tsym.c`, linker `lglob.c` and `lsym.c`), and is checked
against `icont -u`. Its port found the Go's wording not icont's, fixed
in both: a duplicate record field is `"f": redeclared identifier` (the
Go said "duplicate field name"); a local declared twice is "redeclared
identifier" only if both are the same kind (parameter, local, static),
and "inconsistent redeclaration" otherwise (icont's `install`); an
unknown keyword is `"x": invalid keyword` (the Go wrote `&x`); and an
inconsistent redeclaration says no more than icont's text. The other
declaration it conflicts with, which the Go put in the message ("also
a record in a.icn"), is now the diagnostic's `Related` symbol, for the
language server to give as related information. Positions stay Gcon's
(a line for the linker's errors too, which icont gives only the file),
and undeclared identifiers are flagged in every procedure, where icont
-u reports only those its linker keeps (an editor wants them all).

**Decision (2026-11-26): the driver and infrastructure are Gcon's.**
What a file *means* is icont's to say; how the toolchain is laid out
and finds things is not. Gcon's distribution layout, the GCONROOT
protocol (Go's GOROOT model), and the search order built on them (the
current directory, LPATH or IPATH, then the root) stay as the Go
reference has them, and the Go is their oracle. So the C does not take
icont's extra search of the source file's own directory (`tunix.c`
prepends it to LPATH), nor its fallback to a `lib` directory beside
icont. Within one directory, how a name is turned into a path is still
icont's (`pathfind`, above), for link as for `$include`.

The driver is ported (`src/driver.c`, `src/main.c`, built by
`build.sh` as `bin/gcon`). It does as the Go did, but for what was
Go's own: the root is $GCONROOT, the directory above the executable,
or one named at build time (`-DGCON_DEFAULT_ROOT=`), Go's module cache
(for a Gcon installed by `go install`) no longer being a place to look;
programs run on gcon-vm only (there is no Go VM); `gcon dis` is
gcon-vm's listing (`gcon-vm -dis`, which the loader tests proved
identical to the Go's); and the version, as the Go stamps its own, is a
pseudo-version naming the commit, stamped by `build.sh`. Its
`gcon build` wrote what the Go's wrote, byte for byte but for the
header's name of the `gcon` that built it.

The formatter is ported (`src/format.c`, `gcon fmt`), from icontools'
`internal/format` and `icfmt`: Gcon's front end is icontools' fork, so
the trees are the same and `icfmt` was its oracle while it was ported
(identical over the corpus and its damaged variants, every formatted
file's tokens kept). Gcon's additions to the language are lexical (the
uset literal, with its `\u`, `\U` and ranges) and pass through it as
written.

The language server is ported (`src/lsp.c`, `gcon lsp`), from
icontools' `iconls`, which was its oracle while it was ported but for
what Gcon defines: files are found through Gcon's root (no ucode),
diagnostics are icont's, and hovers and completions include Gcon's
built-ins and keywords (marked as not in Icon 9.5). Hovers show the
reference's entries (`doc/ref`). **Decision (Sean, 2026-12-01):** the
Icon books are in the public domain (their authors placed them there,
as their copyright pages say), so the reference's entries for Icon
9.5 are the text of *The Icon Programming Language*'s Appendix D (and
its errors page Appendix G's), with "Icon 9.5:" and "Gcon:" notes where
they differ; the graphics entries will be the graphics book's. In the
HTML, an entry for a Gcon addition carries a "Gcon" label at the right
of its heading (Sean, 2026-12-02): the built-ins `src/builtin.inc` marks
as Gcon's, `uclass` and `with`, found by `doc.c`'s `markgcon`, so the
Markdown needs no markup of its own. `gcon lsp
fetch-docs`, which downloaded the Arizona website's reference pages
(not redistributable) to a local cache, as `iconls fetch-docs` did, is
removed with `src/refdocs.c`.

### Graphics: a separate display server

**Decision (2026-11-25): graphics runs in a separate display server
process, X11 / Plan 9 style.** gconx and the server talk a protocol over
a socket. This supersedes the earlier plan (same day) to link icon-sdl's
backend into Gcon through cgo; the choice of icon-sdl's backend over a Go
toolkit such as Fyne stands, but it becomes the server.

**Division of labour.** gconx owns everything Icon's graphics model
demands of the language: the event queue as an Icon list (`Pending()`),
`Event()` blocking and polling, `&x`, `&y`, `&interval` and the other
event keywords, `WDelay`, window and context values. The server owns the
display: it creates windows, keeps the canvases, draws, and feeds raw
events back. It can be written in any language and run on its own.

**Why.**

- Gcon stays pure Go: no cgo, no C++ toolchain, no build tag,
  cross-compilation intact, and `go install` of Gcon never needs C.
- The macOS rule that SDL owns the main thread is the server's concern
  alone; gconx needs no `LockOSThread`.
- A server crash cannot corrupt the interpreter's state.
- Precedent is close: plan9port's `devdraw` is a helper process that
  libdraw (and Go's `9fans.net/go/draw`) drives over a pipe, adopted
  partly to get Cocoa's main thread out of the client.

**Canvases live in the server** (as in X11 and Plan 9's `/dev/draw`),
not in the client (as in Wayland). A client-side canvas would make
`Pixel`, `CopyArea` and `drawop=reverse` local, but would need a
rasteriser in gconx: Blend2D through cgo again, or a pure-Go one built
from scratch. With server-side canvases the reference server is
icon-sdl's backend almost unchanged (branch `sdl-graphics`, design in
`icon-sdl/sdl/design.md`), wrapped in a small C `main` that reads
requests:

- **Canvas layer** (`src/sdl/canvas.c`): each window is an RGBA image at
  the display's backing scale, drawn with Blend2D, holding the graphics
  context (colours, line style, drawop, fonts, clipping, patterns) and
  the pixel-level operations Icon defines (`drawop=reverse` as XOR,
  `CopyArea`, `Pixel`, images). Behaviour has been compared against the
  X11 backend, which is the reference.
- **Platform layer** (`src/sdl/plat.c`): SDL3 windows, presentation,
  events, cursors; font discovery by CoreText (macOS) and fontconfig
  (Linux).
- **Dependencies** are vendored source tarballs pinned by SHA-256
  (`deps/deps.lock`: SDL3, Blend2D, AsmJit), and builds never use the
  network. The server keeps that discipline, with its own build.
- **Threads.** The server has no interpreter, so SDL keeps the main
  thread and requests are read from the socket by another thread (or
  woken into the SDL loop); icon-sdl's main-thread request mechanism
  carries over. The new icon-sdl files are MIT, by Sean Jensen, so they
  can be used as they are.

**Protocol rules.**

- **Shaped for latency.** Icon draws in many small synchronous calls.
  Drawing requests are fire-and-forget into a buffer, flushed when gconx
  blocks (`Event`, `WDelay`, `delay`), flushes (`WFlush`, `WSync`), needs
  a reply, or exits. Round trips are kept to calls that need an answer:
  `Pixel` (one request per rectangle), opening a window or font, geometry
  queries. A local socket round trip is some tens of microseconds,
  comparable to the ~35 µs icon-sdl already pays per main-thread request.
- **Answer locally where the semantics allow.** Colour names (Icon's
  colour grammar is fixed) and attribute bookkeeping are done in Go; font
  metrics and glyph advances come back once when a font is opened, so
  `TextWidth` and `WAttrib("ascent")` need no round trip.
  `ReadImage`/`WriteImage` use Go's `image/gif` and `image/png`, sending
  pixels rather than file names, so the server never touches the
  program's files.
- **No asynchronous errors** (X11's trap). Anything that can fail in Icon
  terms (bad colour, font not found, window open failing) is either
  decided in gconx or is a request with a reply. Pipelined drawing
  requests cannot fail; a server error on one is a protocol error that
  ends the program.
- **Objects by id:** windows (canvases) and graphics contexts, so
  `Clone` and `Couple` map onto X11's drawable / GC split.
- **Version handshake** first on every connection.
- **Startup.** gconx starts the server lazily on the first
  `open(..., "g")`, as a child on a socketpair, found next to the Gcon
  binary or named by an environment variable (which could instead name a
  socket to connect to, giving remote display).

**Testing.** A headless server in Go (drawing into `image.RGBA`, or just
recording requests) gives golden tests for the graphics functions with
no display; protocol transcripts are diffable.

**Costs accepted.** A protocol to design, document and version; two
programs to distribute and to find at run time; bulk pixel traffic for
images (shared memory is a later optimisation if it ever matters).

**The server** is `gcon-graphics`, in its own repository, forked from
icon-sdl's backend and vendored deps (2026-11-25). Its design notes
cover the server side and the protocol.

**Wire format:** modelled on Plan 9's draw protocol (draw(3)): compact
binary messages, client-chosen integer ids, few replies.

**Open question:** how the Go headless server and gcon-graphics are kept
in step (a shared conformance suite over the protocol).

## Prior art

### iconx 9.5

- The interpreter suspends a generator by **calling `interp()` recursively**,
  so a suspended generator's state lives on the C stack. Built-in generators
  (`!`, `find`, `upto`, ...) are C functions that suspend the same way.
- Because of that, each co-expression needs its own C stack. In 9.5 that
  stack comes from a **pthread**: `src/common/rswitch.c` creates one thread
  per co-expression, and every switch is a semaphore post plus a semaphore
  wait (named semaphores on macOS). Earlier versions used per-platform
  assembly to swap stack pointers.

### Jcon (Proebsting and Townsend)

Jcon translates Icon to the JVM using the translation in Proebsting's
"Simple Translation of Goal-Directed Evaluation" (PLDI 1997). It
implemented co-expressions with Java threads.

### Goaldi (Proebsting and Townsend)

Source: github.com/proebsting/goaldi (examined at commit 983d69b, January 2025).
Goaldi is an Icon-like language, not compatible with Icon, whose
interpreter is written in Go.

- The translator is written in Goaldi itself (`tran/*.gd`, bootstrapped).
  It emits an IR based on the Proebsting translation, as labelled chunks
  of instructions (`ir/structs.go`: `Ir_Goto`, `Ir_IndirectGoto`,
  `Ir_Succeed{ResumeLabel}`, `Ir_Fail`, `Ir_Call`, `Ir_ResumeValue`, ...).
- Goal-directed control *within* a procedure is entirely gotos between
  chunks: no recursion.
- Procedure results are a pair `(Value, *Closure)`: failure is `(nil, nil)`,
  return is `(v, nil)`, and suspension is `(v, resume)`
  (`runtime/calling.go`). Frames are heap objects, so a suspended procedure
  survives in a closure rather than on the Go stack.
- Procedure *calls*, however, recurse on the Go stack (`execute` calls
  `Call` and then `execute` again). So code that is still running inside a
  call chain does need its own Go stack, and Goaldi's `create` starts a
  **goroutine** (`interp/execute.go`, `Ir_Create`). Co-expressions are
  reduced to channels: values go out but not in, and there is no symmetric
  transfer, `&source` or `^C` (`doc/diffs.adoc`, "Co-Expressions").

Takeaways: the Proebsting translation works well in Go, and it is what
Gcon's code generator should use. But Goaldi gave up exactly the part of
Icon that Gcon has to keep: full co-expressions.

## Co-expressions

Measured 2026-11-25 on an Apple M-series Mac, Go 1.27, iconx 9.5 built
from the reference tree (`experiments/coswitch`):

| implementation                              | `@c` round trip | create + first `@` |
|---------------------------------------------|----------------:|-------------------:|
| iconx 9.5 (pthreads and semaphores)         |        2,600 ns |          18,400 ns |
| goroutine and channel handoff (symmetric)   |   188 ns (135 ns with GOMAXPROCS=1) | 844 ns |
| `iter.Pull` (runtime coroutine, asymmetric) |           30 ns |             144 ns |
| explicit-stack VM (toy lower bound)         |           ~1 ns |              46 ns |

The iconx run spent 80% of its time in the kernel (2.4M involuntary
context switches per 1M activations).

Goroutines would be an easy and large improvement over 9.5, but they bring
problems of their own:

- Icon transfer is symmetric (`v @ &source`, or transfer to a third
  co-expression). `iter.Pull` cannot express that, so the general case
  needs channels.
- Parked goroutines are never garbage-collected. An unreachable
  co-expression would need a `runtime.AddCleanup` hook to wake its
  goroutine and unwind it.
- A runtime error inside a co-expression's goroutine has to be recovered
  and handed to `&main`.

Measured again on Gcon's real VM loop once co-expressions were built
(2026-11-25, same machine; `experiments/coswitch/vmswitch.icn`, timed
externally, per operation including about 10 ns of loop overhead):

| implementation | `@c` round trip | `@(create 1)` |
|----------------|----------------:|--------------:|
| iconx 9.5      |        2,520 ns |     17,750 ns |
| Gcon           |           30 ns |        150 ns |

### Decision: a non-recursive VM

Gcon's VM never recurses on the Go stack for Icon-level control:

- Goal-directed evaluation within a procedure compiles to jumps, using
  the Proebsting translation as Goaldi does.
- Procedure call, return, suspend, resume and fail push and pop
  heap-allocated frames on an explicit stack owned by the VM loop.
- Built-in generators are resumable Go values (state machines with a
  `Next` method), not functions that yield through callbacks. No Icon 9.5
  built-in calls back into Icon code, so nothing forces re-entry into the
  interpreter.
- A co-expression is a frame stack plus its activator and the template
  that `^C` (refresh) needs. `@` switches the VM's current stack. That
  gives value transmission, symmetric transfer, `&source`, `&current`,
  `&main` and `^C` at the cost of a pointer swap. The garbage collector
  reclaims unreachable co-expressions, and there is no `COEXPSIZE` limit.

Cost: built-in generators are more work to write than yield loops. That
is the deliberate trade.

### Decision (2026-11-25): values as tagged structs

A Value was a Go interface (`any`). Storing an integer or a real in an
interface allocates (Go preboxes only 0 to 255), and so does a variable
such as `L[i]`, a struct; profiles of the VM showed boxing and the
garbage collection it causes as the largest cost after the string
functions were fixed. Working around it (preboxed small integers,
inline integer paths) recovered some of the gap with iconx, not the
gap, so a Value becomes a tagged struct:

```go
type Value struct {
	k Kind           // the type, or the kind of variable
	n uint64         // an integer, a real's bits, or an index
	p unsafe.Pointer // the heap object, or nil
}
```

Integers, reals and `&null` are held in the struct; strings, csets,
large integers and structures by pointer; a variable is a kind with a
pointer and an index (a list element is the list and the index, a
field the record and the field's number; a local or global, a pointer
to its slot), so making one allocates nothing. The kind 0 is "no
value" (Go's nil interface in the old representation), distinct from
`&null`. `p` always holds a real pointer or nil, so the garbage
collector sees the struct as it would any pointer. Values are 24 bytes
instead of 16, so lists and tables take half as much memory again.

**Evidence** (`experiments/valuerep`): two interpreters with Gcon's
dispatch loop, frames and instruction layout, differing only in the
representation, running the same loops. The struct is 3.2 times as
fast in each, with no allocation: an integer loop `x := i + 407` 12.3
ns to 3.9, a subscript `v := L[3]` 15.8 to 4.9, a real loop `r := r +
1.5` 12.4 to 4.0 (Apple M-series). iconx takes 7 ns for `4 + 7`,
including its loop.

**Migration** (done, 2026-11-25). The VM's code works through
constructors and accessors (`v.Kind()`, `v.Int()`, `IntVal(i)`,
`v.AsList()`, ...) in place of Go type switches and assertions. It was
done in two mechanical steps, each checked by the full test suite, the
conformance tests and the differential test against iconx:

1. `V(x)` and `v.Any()` bridged the new representation and the old
   concrete types, and a throwaway codemod using `go/types` rewrote the
   791 places the type checker flagged; 16 more by hand.
2. A second codemod turned `V(x)` into the constructor for `x`'s static
   type, comma-ok assertions into `AsT` methods and type switches into
   switches on the kind; the hot paths (dispatch loop, calls,
   generators, variables, conversions) were then made native by hand.
   `V` and `Any` remain for code off the hot paths.

Along the way: a generator in a Value is its pointer and a number
naming its type (`gen.go`; a closure generator by its closure pointer,
which a test checks), so holding one allocates nothing; a saved
scanning environment is held in the Value; table keys hold structures
by pointer, and deleted table entries are reclaimed in place unless a
traversal shares the arrays (copy-on-write).

**Result** (2026-11-25, Apple M-series). The empty `every` loop takes 4
ns against iconx's 7; integer arithmetic and comparison are faster
than iconx's; `L[i]` 19 ns, without allocation. `micro.icn`'s geometric
mean is 2.35 times iconx's time: the core operations gained, and what
remains is in built-in functions (most scanning and string functions
take four to six times iconx's time) and in strings, each of which is
a `*String` allocated on the heap where iconx's are a pointer and a
length into its string region. Of the benchmark programs, `rsg` runs in
a third of iconx's time and `queens` level; `deal`, `concord` and
`ipxref` (string and table work) are slower. Output is identical, and
the differential test shows the same five known differences.

**Strings in Values** (2026-11-25). `String` is a value type, and a
string Value holds a pointer to its bytes with the length (56 bits),
unit and ASCII flag in `n`, so making a string Value or a substring
allocates nothing, as in iconx. `NewString` finds whether a string is
ASCII as it is made; a substring of ASCII is ASCII; otherwise the flag
is found when needed. A saved scanning environment packs the subject's
length (32 bits) and the position (29 bits) beside the unit and flag,
falling back to an allocated record (`KScanEnvBox`) beyond those.
Generators take their arguments from the scratch buffer, since they
take what they need when called (reversible assignment, which keeps its
variables, copies them; the poison-argument run found it), and how a
builtin's arguments are adjusted is worked out once rather than looked
up by name at each call. `micro.icn`'s geometric mean went from 2.35 to
1.97 times iconx's time (3.51 before the day's work); 12 operations are
faster than iconx's, 8 within 1.5 times, 64 within three. What remains
is mostly the number of instructions an operation takes and the cost
of a call to a built-in function.

**Built-in calls and structures** (2026-11-25). Unary `*`, `+`, `-` and
`===`/`~===` have inline paths like integer arithmetic's; `tab`, `move`
and `=s`, which produce one value and restore `&pos` when resumed, keep
the old position in the handle instead of a generator object
(`Builtin.Restore`); `upto` and `find` are struct generators (one
allocation, not a closure and its captured offset); `push` reuses the
room before a list's first element, so a run of pushes and pops does
not allocate (`TestListDeque` checks the list against a slice over
random sequences); a frame's locals and temporaries are one
allocation; a cset caches its complement; `copy` of a table or set
clones its index without hashing again. `micro.icn`'s geometric mean is
now 1.61 times iconx's time (3.51 at the start of the day): 14
operations faster than iconx's, 29 within 1.5 times, 55 within three,
14 beyond. The rest is mostly a procedure call (about three times
iconx's), `suspend`, conversion of strings to numbers, and the
instruction count of compiled expressions.

### Decision (2026-11-25): the VM in C (gcon-vm)

A stock-take after a day of performance work, which took the Go VM from
3.51 to 1.61 times iconx's time over `micro.icn`.

- **Wins.** Co-expressions are cheap by design: a non-recursive VM with
  frames that are not on the C stack makes activation a frame switch
  (21 ns, against 2611 for iconx on macOS, which switches threads). The
  display server keeps graphics out of the interpreter's process and
  language. The toolchain (front end, `build` and `dis`, the
  built-program format, GCONROOT, the conformance, program and
  differential tests) does not depend on the VM's language.
- **Loss.** Go is the wrong language for a VM meant to match iconx. It
  reached within 1.6 times, and beat iconx on loops and arithmetic, but
  only by working against the runtime (`unsafe` for tagged values,
  generators dispatched by a type number, closures held by pointer);
  and it keeps costs C does not have: a write barrier on every store of
  a value into the heap while the collector marks, frames on the heap,
  bounds checks, switch dispatch, allocation through the collector.
- **Neutral.** UTF-8 processing is straightforward with positions as
  bytes; Unicode's semantics (two units, csets with code-point ranges,
  `image()`, mixed operands) bring complexity of their own, whatever the
  language.

So Gcon's VM moves to C, in its own repository, **gcon-vm**, beside Gcon
and gcon-graphics, keeping C builds out of this one: Gcon remains the Go
toolchain (translation, `build`, `fmt`, the language server) and hands
bytecode, in the built-program format, to gcon-vm. gcon-vm ports this
VM's design and semantics rather than extending iconx, whose
thread-switched co-expressions and 8-bit strings and csets run through
its whole runtime. A spike (gcon-vm's `experiments/spike`, beside this
repository's `experiments/valuerep`) measured C at about twice Go's
speed for the same design: `x := i + 407` 2.1 ns against 3.7, `L[3]`
2.7 against 5.2, a call with frames on a stack 3.5 against 7.4. The Go
VM stays as the reference implementation, and as a second oracle in
testing, until gcon-vm passes the tests; gcon-vm's `design/design.md`
has the plan.

### Decision (2026-11-26): gcon run uses gcon-vm

gcon-vm runs Gcon's built programs with the same results as this VM
(Gcon's program tests, the reference tests, 260 IPL programs), at about
half its time, and co-expressions at a hundredth of iconx's. So `gcon
run` hands programs to it when it is installed (`internal/run`,
`gconvm.go`):

- **Which VM.** `$GCONVM` if set: a gcon-vm, or `go` for this VM; else
  `libexec/gcon-vm` in the root, if executable; else this VM. `gcon env`
  shows the choice (`GCONVM`, `GCONVMFROM`).
- **A built program** is run as it is: `gcon` `exec`s gcon-vm on the file,
  so `gcon`'s process becomes gcon-vm's, and the exit status, signals and
  standard streams are simply its own; `&progname` is the name the
  program was invoked by, as before.
- **A built program's header** runs gcon-vm itself where it can, so as
  not to start `gcon`: `$GCONVM` if it names one; else, unless `$GCON` or a
  `gcon` beside the program is there to decide, the gcon-vm of the root of
  the `gcon` that built it, recorded in the header (`GCVM`) as that `gcon`'s
  path is; else `gcon run` as before (and so `GCONVM=go` goes through
  `gcon` to this VM). The header also finds the `gcon` beside the program by
  parameter expansion rather than `sed`, so it starts no command but the
  VM. Hello world now starts in 6.6 ms (gcon-vm itself 4.2, the rest
  sh), against 8.0 through Gcon and 11.2 for icont's output on iconx.
  `TestHeaderChoice` checks the order, with stand-ins for `gcon` and
  gcon-vm.
- **Source** is translated as before, built to a temporary file deleted
  at once (gcon-vm reads it as `/dev/fd/N`, inherited across the
  `exec`, rewound first since opening `/dev/fd/N` shares the offset on
  macOS), and run with `-progname` set to the name the program has from
  source (`vm.ProgName`). Translation errors are reported by Gcon as
  before. Nothing is left on disk. (Since 2026-12-11 gcon-vm is given
  the descriptor itself, `-fd N`, and reads it from offset 0: Haiku has
  no `/dev/fd`.)
- **Unix only.** gcon-vm is POSIX C; elsewhere Gcon uses this VM.
- **This VM stays**, in-process: the tests run it (it is the reference),
  and `gcon run` falls back to it. `TestExecVM` runs every program test
  from source through the hand-over itself, when `GCONVM` names a
  gcon-vm (it is skipped otherwise): its test binary re-runs itself as
  a child that calls `ExecVM`, since `exec` replaces the process.

### Declined (Sean, 2026-12-11): suffixless names

icont takes `icont foo` as `foo.icn`. Proposed: `gcon build`/`run foo`
as `foo.gcn`, then `foo.icn` (icon95: `foo.icn`). Declined: `gcon run
foo` already means the built program `foo` (a built program's header
runs itself as `gcon run "$0"` when its own gcon-vm has gone), so a
suffixless name would have to choose between source and program, by
an order to learn or a flag in new headers. Sean: such conveniences
end up more trouble than they are worth; as things are, a name means
the file it names, with no second guessing.

## Strings and Unicode

Icon 9.5 strings are bytes, and a cset is a set of 256 byte values. Gcon
keeps both exactly, and adds UTF-8 as something a program asks for where
it reads characters: a second kind of cset, the **uset**, whose members
are code points as well as bytes, and a few `u` functions. Strings stay
bytes throughout, as in Go.

### Decision (Sean, 2026-12-01): `utf8` and `unicode`

Worked out in a discussion document (Sean's `notes/unicode.txt`, outside
the repository) and decided as a whole. It supersedes the passages below
that it contradicts, each marked; where they disagree, this section
rules. **Status:** being implemented, step by step (done: the literals,
`$'...'`, `$"..."` and `\[hex]`; `link utf8`, with `link unicode` its
superset, `uclass` alone needing unicode; `unext`, `uprev`, `ufull`,
`umember`, with `vm/tests/programs/ustep.icn`; `lib/gcon` gated as built-ins,
and `utf8.icn`'s string functions in Gcon; `unicode.icn` generated in
Gcon from the UCD, with `uclass`, `uupper` and `ulower`, and gcon-vm's
`uclass.c` gone: all done, 2026-12-01); the passages below describe
the code as it stands until each step lands.

**Principles.**

- **Characters, not strings, are Unicode.** A string is bytes, always.
  What reads a character as UTF-8 is an operation asked for where it is
  written: a uset given to a scanning function, or a `u` function. There
  is no Unicode string type.
- **Go's philosophy**: no ambiguity, no hidden coercions, no
  overloading; no indexing or counting by character built in.
- **Strings stay immutable values.** No in-place mutation, even
  length-preserving: substrings share storage, strings are hashed as
  table keys and set members, and literals are constants. As Go mutates
  a `[]byte` and never a `string`, Gcon mutates a list (below).
- **The Arizona Principle** (named by Carl Sturtivant on the Icon list,
  2026-12-01): a working Icon 9.5 program's behaviour must not change
  when a link is added at its top, to the greatest extent possible. It
  is what makes strings bytes, and rules out a second, Unicode string
  type, whose conversions and mixed operations would make Gcon Icon and
  a "uIcon" at once. Gcon holds to it further than Carl asked: a
  program's own declarations win over a library module's names, `_`
  names are private, and nothing already written reads differently
  (the `$`, below). Only a call of an undeclared name that a link
  makes a built-in (`unext`, say) can change.

**Two modules**, split by Go's rule that `unicode/utf8` has no tables:

- **`link utf8`**: whatever needs no Unicode tables: the uset, `$'...'`,
  `&uset`, `$"..."`, `uchar`, `uord`, `uvalid`, `uimage`, `uset`,
  `unext`, `uprev`, `ufull`, `umember`, the UTF-8 paths of the
  scanning functions, and the code-point-level string functions.
  (`uimage` reads gcon-vm's table of printable characters, which the
  image of a uset already uses: as Go's `strconv` carries its own
  `IsPrint` table, not `unicode/utf8`.)
- **`link unicode`**: whatever needs the Unicode Character Database:
  `uclass`, case mapping (`uupper`, `ulower`). For the file that says
  it, `link unicode` is a superset of `link utf8`.
- Both are per file, as `link unicode` is today; without them a file is
  exactly Icon 9.5.
- **The VM's job is done at `utf8`.** `unicode` is a library written in
  Gcon on `utf8`, generated from the UCD; it carries the tables, and
  gcon-vm carries none.

**Literals.**

- **Usets are written `$'...'`**, replacing `u'...'`, which is an
  identifier and a literal told apart only by whitespace (`u 'x'` and
  `u'x'`). `$` already prefixes 9.5's digraphs (`$(`, `$<`).
- **One escape for a code point, `\[hex]`**, replacing `\u` and `\U`:
  `$'\[3b1]..\[3c9]'`. Hex only, for good: 1 to 6 digits, closed by `]`
  (the closing bracket is what makes a variable width safe, where `\U`
  needed a fixed one); a surrogate or a value above 10FFFF is a
  compile-time error. No character names: a name needs the UCD, which
  is `unicode`'s, not the lexer's.
- **`$"..."`** is a string literal that also accepts `\[hex]`, yielding
  the code point's UTF-8 bytes. It is an ordinary byte string. Plain
  `"..."` and `'...'` stay exactly 9.5's: `"\[ff]"` is `[ff]`.
- **The `$` stays, even under `link utf8`.** Reading `'...'` as a uset
  and `"..."` with `\[hex]` in a file that links utf8 was considered and
  rejected: adding a link must never change the meaning of lines already
  written (the Arizona Principle, above; in Go adding an import never
  does), and it would silently
  change `'é'` from two bytes to one code point, `'a..z'` from three
  members to a range, and `"\[ff]"` from `[ff]` to `ÿ`.
- **Migration: a clean break in one release.** `u'...'`, `\u` and `\U`
  are errors that name the new form; Gcon's own tree is converted in the
  same commit; the release notes give each change with an example.
  Files using only uset names link `utf8`.

**Primitives.**

- **One operation, a step over one character, in two directions** (Go's
  `utf8.DecodeRune` and `DecodeLastRune`):
  - `unext(s, i)`: the end of the character that begins at `i`;
  - `uprev(s, i)`: the start of the character that ends at `i`.

  O(1). Defaults as the scanning functions': `&subject` and `&pos`;
  given `s`, `i` defaults to the end `s` is read from, 1 for `unext` and
  0 for `uprev`. `unext` fails at the end of `s`, `uprev` at its start.
  The whole space, in mirror image:

  | | |
  |---|---|
  | first character | `s[1:unext(s)]` |
  | last character | `s[uprev(s):0]` |
  | step forward in a scan | `tab(unext())` |
  | step back in a scan | `tab(uprev())` |

  A position inside a character is read as Go reads it, the same both
  ways: `unext` reads one invalid byte forward, `uprev` one back.
  Neither snaps a position to a boundary. Both directions split any
  text into the same characters, invalid bytes included: checked over
  every string of up to 5 bytes drawn from 11 that stand for every kind
  (ASCII, continuation bytes at the edges of the ranges after E0, ED, F0
  and F4, each kind of lead byte, bytes that never begin one), 177,156
  strings (`vm/tests/programs/ustep.icn`, which also checks the uset
  scanning functions against their definitions and `ufull`).
- **`ufull(s)`**: the position where a character cut off at the end of
  `s` begins, or `*s + 1` if none is (Go's `utf8.FullRune`, asked of the
  tail, the only place a block read can cut one). O(1). Lines need
  nothing (a newline is never inside a UTF-8 sequence); blocks do:

  ```
  carry := ""
  while b := carry || reads(f, 4096) do {
      scan(b[1:k := ufull(b)])
      carry := b[k:0]
  }
  scan(carry)
  ```
- **`umember(u, s)`**: `s` if `s` is one character (error 205
  otherwise, as `uord`) and a member of the uset `u`, else failure. A
  `u` function, not `member` extended: no overloading.
- **The uset scanner is defined by them.** The building blocks are two,
  a step and membership: `any(u, s, i)` is `unext(s, i)` when
  `umember(u, s[i:unext(s, i)])` succeeds, and `many`, `upto`, `bal` and
  `trim` likewise. 9.5's cset scanning has the same shape with a byte
  step; a uset changes only the step. The built-ins stay in the VM,
  being hot, and their Gcon definitions are their specification and the
  reference for a differential test.
- **Mutation is a list** of character substrings, with Icon's list
  operations (`push`, `pop`, `put`, `pull`, `L[i] :=: L[j]`). No
  helpers: both directions are one line, linear, and the first copies
  no text.

  ```
  L := []; s ? while put(L, tab(unext()))
  every (t := "") ||:= !L
  ```

**Library.**

- `lib/gcon/utf8.icn`, in Gcon: `ureverse`, `uleft`, `uright`,
  `ucenter`, `umap`, `udetab`, `uentab` (a character, and a column, is a
  code point). Benchmarked; any that earns it becomes a built-in.
- `lib/gcon/unicode.icn`, in Gcon, generated from the UCD by
  `tools/unicode.sh`: `uclass`, `uupper`, `ulower` (simple one-to-one
  case mappings, as Go's `unicode.ToUpper`: `ß` stays `ß`, lengths never
  change). Each class is a uset constant; the tables travel only in
  programs that link unicode, and gcon-vm drops `uclass.c`. It is
  Gcon's proof that `utf8` is enough to build Unicode on.
- Out: `ucount` (a column is a code point, but a count is not a
  length), `ufold` (until asked for), normalization, graphemes, display
  width.
- **Gcon's own modules are gated as built-ins are** (`lib/gcon` only;
  the IPL keeps 9.5's program-wide globals): their procedures and
  globals are compiled under internal names no identifier can spell; a
  name resolves to them only in a file that links the module (the
  module's own files see each other); a declaration of the same name
  anywhere in the program wins, as it hides a built-in; `proc` finds
  them only if some file links the module. No records whose values
  reach the program. So moving a function between Gcon and C changes
  nothing a program sees. Closed: not a package system for users'
  libraries.

  **Implemented (2026-12-01).** A file is a module when its absolute
  path is directly in the root's `lib/gcon` (`sema_modulename`, set by
  the driver and the language server); its name is the base name. In
  sema a module's procedures and globals live apart
  (`Program.modglobals`), and resolution is: in a module's own file, its
  modules' names first, so that a program cannot reach inside it;
  elsewhere the program's own declarations, then the names of the
  modules the file links (`link utf8` and `link unicode` as before,
  `link NAME` for any other module), then the built-ins. The compiler
  names them `module.name` (`sema_globalname`), and their statics
  `module.name x`. gcon-vm's string invocation tries the program's own
  name, then any `module.name` (a module is in a program only if some
  file links it); a name containing `.` is never looked up directly.
  `invocable "name"` keeps a module's procedure of that name too.
  - **Private names (Sean's convention, from Go).** A module's name that
    begins with `_` is its own: no linking file sees it, string
    invocation does not find it, and `gcon doc file.icn` leaves it out
    unless asked for by name. So `utf8.icn`'s helpers (`_chars`,
    `_join`, ...) never collide with a program's.
  - **Records** in a module are an error ("a record in a module of
    Gcon's library").
  - Tests: `vm/tests/programs/ustrings.icn` (a program's own private
    `_join` beside `utf8.icn`'s), `ushadow.icn` (a program's own
    `ucenter` wins, string invocation of either),
    `src/tests/lsp/libgate.icn` (hover, definition, completion).

### Decision (Sean, 2026-12-02): `link gcon`, not `link utf8`

`link gcon` declares intent: this file is Gcon source. It is the one
guard for Gcon's syntax and keywords, and gives what `link utf8` gave
(the module is `lib/gcon/gcon.icn`, the built-ins' module `gcon`, the
program's info key `gcon`; gcon-vm still reads v0.9's `utf8` key).
`link unicode` implies it. `utf8` is gone, not kept as a synonym: its
link no longer resolves, and the driver's error, and the language
server's (through vet, `VetLinkMissing`), say "Gcon's utf8 is now link
gcon". The sections above keep their history's names.

### The step: how it was reached (Sean and Claude, 2026-12-02)

Worked out in the workspace's `notes/step.txt` (retired 2026-12-04;
this section and "Sets of strings: what was tried" keep what it
established). The decisions that follow it build on these.

**Generalized Icon.** Icon's scanning is parameterised by two things
Arizona fixed at the byte: a *step* (how far one element goes, `i +
1`) and a *membership test* (is this element in that set, a cset).
Every scanning function is a shape over those two: `any` one element
in the set, `many` a run, `upto` the positions before members, `bal`
runs with nesting, `move` n elements, `trim` elements from the right.
Gcon names the two parameters and keeps Arizona's values as the
defaults, so every 9.5 program, and every expression outside a `with`,
is the default instance. (Icon itself generalised SNOBOL's patterns
into ordinary expressions in the same way.)

**Segmentation, not encoding.** A step decides where elements are:
bytes, code points, graphemes, words, lines, each a segmentation of
the one below. Encodings are another axis. Everything that compares an
element with something the program wrote (a literal, a set, `find`'s
argument, `map`'s tables, `==`, table keys) compares bytes, and the
program's side is UTF-8 because the source is: under a UTF-16 step
`s[1]` of "é" would be `"\xe9\x00"` and `any('a')` would fail on
`"a\x00"`. So the step abstracts segmentation only; UTF-8 is the
internal encoding (ASCII is itself, it self-synchronises, and byte
order is code point order), and other encodings are converted at I/O,
Go's way (`unicode/utf16`). Notes for that library, when it comes: a
module per family, both directions and a byte order (a BOM read on
input, written when asked); invalid input fails by default, with a
replacing variant; unpaired surrogates (Windows file names) need
WTF-8 if ever; a stream reader holds back a cut unit, as `ufull` does.

**Positions are Icon's, held as bytes.** Icon defines positions
*between* characters and never mentions bytes; Arizona is the case
where an element is a byte, so its positions look like C's indices.
Under a step everything positional moves together (`s[i]`, `*s`, `!s`,
`?s`, `&pos`, `tab`, `move`, the scanning functions' results, `left`,
`reverse`, ...), while the representation stays bytes and `==`, `<<`,
hashing, `ord`, `char`, `image` and I/O stay bytes always. No integer
position can then fall inside an element, so `find` and `match` are
aligned by construction and `*s` is still a position. The prices:
`s[i]` is a walk (the boundary array, below, makes it a lookup), and
non-additivity: under graphemes `s ||:= c` may leave `*s` unchanged
(a combining mark joins the element before). That is grapheme
algebra, not Gcon's (Sean); the docs show it.

**Crossing steps.** A position means something only under the step it
was computed by. `&pos` is held in bytes and read and assigned through
the scan's step, with error 220 where it is not on a boundary: the
one implicit crossing, and a checked one. An integer passed between
code under different steps (to the IPL, say) cannot be checked: it is
Python 2's byte-offset bug, and Gcon can only make it visible: the
step as an ordinary parameter, explicit casts, a vet warning. Typed
positions (Swift's `String.Index`) are safe but end integer arithmetic
on positions, too far from Icon. **Not built:** the two casts (the
byte position of element position i in s, and back, failing off a
boundary), and vet's warning (a position computed under a step passed
straight to a procedure that takes no step).

**Segment first.** A C built-in cannot call a Gcon procedure (gcon-vm
never recurses in C). The options were (A) a re-entrant interpreter,
ruled out (vm/design, "Built-ins that call back"); (B) resumable
built-ins, each a state machine; (C) handing over to a Gcon
implementation of the function; (D) segment first: the built-ins read
a boundary array (the byte offsets of s's elements under the step),
cached per string and step, filled in C for the built-in steps and in
Gcon for a user's. D was chosen because everything bolted on beside
the stepper derives from the array: the back step is a binary search
(no mirror to register), the casts are lookups, the cache is the
array, the `&pos` check is membership in it, and a step's contract
(pure, increasing) is what a segmentation is, checked on the array
(error 205; 221 since 2026-12-13, below). One O(n) pass per new string
and step, 4 bytes an element; a step in Gcon costs a call per element
(about 0.3 µs), once per string.

**Built in to graphemes (Sean).** Icon is still seen as a
text-processing language and the mailing list's interest is
graphemes, so bytes, code points and graphemes are steps in C, fast; a
user's step in Gcon is supported and documented as markedly slower.
Unicode's other segmentations (words and sentences, UAX #29; line
breaks, UAX #14) can be added as built-in steps if wanted. BiDi (UAX
#9) and shaping are not segmentation at all: they are libraries,
whatever the step design (the display servers' text is a graphics
question).

**Scope: lexical for random access, dynamic for scanning.** Scanning
is already dynamically scoped (`&subject` and `&pos` are seen by
matching procedures), random access is not; each keeps that scoping.
`&step` (per procedure, dynamic) blurred them and is withdrawn (below):
it made `*s` depend on a value set elsewhere, allowed a crossing in
mid-procedure by assignment, and gave a built-in passed as a value its
caller's step. An inner `with` in a scan changes the scan's step for
its extent (`&pos` checked on each side), rather than being forbidden
or starting a nested scan. `with` is an expression, as `while` is,
because Icon has no blocks (`{...}` is a compound expression); no
identifier `with` was found in the IPL, Arizona's tests or `icn/`
(2026-12-02).

**Error numbers.** 156 (step expected, a type error) and 220
(position not on a boundary, a value error) were chosen free in gcon,
Unicon (`data.r`: 1xx to 192, 2xx to 218, 224, 240) and Object Icon
(1xx to 179, 2xx to 219), so that `&errornumber` means one thing
across the Icons where it can; 129/130 and 217/218, next in sequence,
are taken by both. (Gcon's own 127/128 already clash; not worth
moving.) 221 (step does not segment the string; Sean, 2026-12-13),
free in all three too, replaced 205 (invalid value), whose offending
value was the position where the step stopped: met in Sean's first
user step (a syllable step for Cornish hyphenation, which failed on
the word list's counts and tabs), "invalid value: 1", in a traceback
that ended in `many`, said nothing of the step. A step written as a
matching procedure, failing where it finds nothing it wants, is the
natural mistake; 221 names it, and its offending value is the string,
which shows what the step met (the position is found by calling the
step by hand). The tutorial says so in "A step covers the whole
string".

**Parked.** Porting the IPL to steps: `lib/ipl` stays as it is
(grandfathered, bytes, tracked from upstream); procedures worth a
place in Gcon's library are ported into `lib/gcon`, deliberately:
classify by a static scan (byte-natured: `ord`, `char`, bit
operations, binary formats; text-natured: scanning, positions,
`left`, `map`, `reverse`), close over the call graph
(`tools/iplclosure.sh`) so that helpers get the step too, and prove
each port under `&bytes` identical to the IPL original on the corpus
(the IPL as oracle); start from `doc/ipl-candidates.txt`. Also parked:
a function giving a string's elements as a list (Go's `[]rune(s)`:
the random-access form under a step), the encodings library,
normalization's siblings (word and sentence steps, line breaking),
BiDi.

### Withdrawn (Sean, 2026-12-02): `&step`

`&step`, a per-procedure keyword naming the step (what a character
is), with a `&step` parameter that took the caller's, was implemented
(eb27e6c) and reverted the same day. It is replaced, in design, by a
control structure, `with p do e`, spelled and parsed as `while`:
`p`, any expression giving a step, is evaluated once (bounded) on
entry. `*s`, `s[i]`, `reverse`, ... written inside `e` follow `p`
(lexical); while `e` runs, `p` is also the step of any scan in
progress, wherever the `with` is written, so matching procedures
inherit it as they inherit `&subject`; a scan starts with the step in
force where its `?` is written. The built-ins read a boundary array per
string and step, cached, so none calls back into Gcon; bytes, code
points and graphemes are steps in C. The decision follows.

### Decision (Sean, 2026-12-02): `with p do e`

The design is "The step: how it was reached", above; it is built in
stages.

**Built (random access):** `with` is reserved where a file links gcon
(the lexer tokenizes again with it reserved when the file has both the
identifier `with` and that link; tree-sitter takes either reading,
GLR, so a 9.5 file's `with` is still a name). `with p do e` is an
expression with `while`'s precedence; `do` is required; its results
are e's; it fails if p does. p is checked by the operator `with`
(run-time error 156, step expected, where it is not one) and kept in a
hidden local (`create` copies it); every `oper` and `call` compiled
within e names that local as its step (format 4's `step` operand), and
gcon-vm sets `vm.step` from it before the built-in runs. `&bytes`
(`&null`), `&codepoints` (the function `unext`) and `&graphemes` (the
function `gnext`) are the steps.
Under a step, `*s`, `s[i]`, `s[i:j]`, `!s`, `?s`, `left`, `right`,
`center`, `reverse`, `map`, `trim`, `detab` and `entab` work on
elements (`vm/src/step.c`: a boundary array per string and step, eight
cached, least recently used freed; a collection forgets the keys of
the strings it frees, as of 2026-12-05: the collector moves nothing,
and forgetting every key re-segmented a scan's subject after each
collection, nine tenths of a subscripting loop's time). Csets stay bytes; `==`, `<<`, hashing, `ord`, `char`,
`image` and I/O are bytes always. utf8's shadows (`ureverse` ...
`uentab`), which the built-ins under `&codepoints` equal, are removed
(`vm/tests/programs/ustrings.icn` checks the built-ins now);
`lib/gcon/gcon.icn` declares nothing.

**Built (scanning):** the scan in progress has a step, `vm.scanstep`,
beside `&subject` and `&pos` and saved with them; a scan starts with
the step written where its `?` is (`scanenter` carries the step
operand). A `with` makes its p the scan's step while e runs: the
operator `stepenter` checks `&pos` and saves the scan's step in an
environment holding only a step, pushed on the compiler's scan stack,
so that every way out of e (a result, failure, `break`, `next`,
`return`, `suspend`) gives the step back and resuming e takes p again,
each with `&pos` checked (error 220, position not on a boundary;
fatal on leaving, as any error in `scanswap`). `&pos` stays bytes
inside and is read and assigned as an element position. `tab`, `move`,
`pos`, `any`, `many`, `upto`, `find`, `match`, `bal` and `=s` read the
subject by the scan's step and a string argument by the lexical one;
`find` and `match` take only a match that begins and ends on
boundaries (Q4). Under bytes each is 9.5's, by its old code. `unext`,
`uprev`, `ufull` and `umember` stay bytes.

**Built (graphemes):** `&graphemes` is the step by extended grapheme
cluster (UAX #29); its value is the function `gnext`, with `gprev` its
mirror (byte positions, as `unext` and `uprev`). The classes the rules
read (Grapheme_Cluster_Break, Extend split by Indic_Conjunct_Break,
Extended_Pictographic, InCB=Consonant) are in one table of ranges
with the widths (below), `vm/src/wctab.h`, generated by
`vm/tools/mkwcwidth.sh` from the
vendored UCD (`deps/update.sh unicode` fetches the property files and
`GraphemeBreakTest.txt`); `wcwidth.c` holds the rules, forward with the
state GB9c, GB11 and GB12/13 need, and backward to a boundary no
earlier text can undo, then forward. `vm/tests/graphemes.sh` passes
all of Unicode 17's test, by `gnext`, `gprev`, `!s` and `s[i]`. Csets
and usets match single characters still; `detab` and `entab` count a
grapheme as a column.

**Built (display width; Sean, 2026-12-02):** the tables carried for
graphemes pay for a terminal width too. `uwidth(s, i)` (link gcon) is
the width of s in terminal columns, a grapheme at a time, as modern
terminals lay text out: a grapheme is as wide as its widest code point
(East Asian Width W or F two, Mn, Me, Cf but U+00AD and
Default_Ignorable_Code_Point none), but a flag, or a grapheme holding
U+FE0F, two; East Asian Ambiguous i columns, 1 or 2; it fails on a
control character (Cc, Zl, Zp), as C's `wcswidth` gives -1. The C is
a module of its own, `vm/src/wcwidth.h`, `wcwidth.c` and the generated
`wctab.h` (with Unicode's licence notice), libc only, made to be
copied into other programs (Sean's editors). `left`, `right`, `center`,
`detab` and `entab` keep counting elements: whether they should count
columns is left to the users (Sean: start conservatively).

**Built (steps in Gcon):** a procedure p(s, i), producing the end of
the element that begins at byte position i, is a step ("Segment first",
above): the built-ins never call it, they read the boundary
array as for the built-in steps. Where one is missing, `step_bounds`
leaves the built-in by `longjmp` (code 2; every step-aware operation
asks for its arrays before it changes anything, and `detab`/`entab`
asks first under such a step), and `run()` pushes an ordinary frame of
`gcon._stepfill(p, s)` (`lib/gcon/gcon.icn`, linked wherever `with`
can be written), whose caller is the interrupted frame. It calls p
along s and returns the list of ends; its return (or failure) is
caught in `OpReturn`/`OpFail` (one comparison, `f->proc ==
vm.fillproc`), which installs the array (`step_install`: increasing,
the last `*s + 1`, else error 205, raised at the interrupted
instruction) and runs that instruction again. Nothing recurses in C; a
step may itself use steps written in Gcon, its fills nested as calls.
A user step's array is cached with a copy of its string as key, so a
collection does not lose it and a string converted afresh on each try
finds it. A procedure used as a step gets a small kind number
(`StepUser` + index; `step.c`). An error in p shows in the traceback
under `_stepfill(p, s)`.

Sets of strings followed (`${...}`, 8ae3c8e) and were reverted: see
"Decision (Sean, 2026-12-03): usets are sets of code points".

### Decision (Sean, 2026-12-03): `unext`, `uprev`, `gnext`, `gprev`

The steps were named for where they land in the string (`uend`, the
end of the character that begins at `i`; `ustart`, the start of the
one that ends there; `gend` and `gstart` the same for graphemes), but
a programmer reaches for them to move: `tab(uend())` takes the *next*
character, `tab(ustart())` the *previous* one. They are renamed for
that use: `uend` is `unext`, `ustart` `uprev`, `gend` `gnext` and
`gstart` `gprev`, before v0.10.0, with no synonyms (only v0.9's
`uend` and `ustart` were released). Their meanings are unchanged;
this document's earlier sections use the new names throughout.

### Decision (Sean, 2026-12-03): `unormal`, normalization in `unicode`

Two spellings of one text (U+00E9, or "e" and U+0301) are different
bytes, and `==`, `find`, tables and usets compare bytes; steps do not
help, since `&graphemes` counts both alike but its elements still
compare as bytes. (Found when a doc example's decomposed output came
back composed through an editor.) `link unicode` gains `unormal(s,
form)`: s in normalization form "NFC" (the default), "NFD", "NFKC" or
"NFKD" (UAX #15); a string argument for the form, as `uclass` takes a
name, where Go has `norm.NFC.String(s)`; any other form is error 205.
The `u` prefix is the module's, as `uupper` and `ulower`; whether text
is normal is `s == unormal(s)`, no predicate. It is Gcon, generated
into `lib/gcon/unicode.icn` by `tools/unicode.sh`, as case mapping is
(gcon-vm keeps no tables but the steps'): string literals of the
combining classes, the full canonical and compatibility decompositions
(precomputed, so no recursion at run time) and the primary composites,
made from `UnicodeData.txt` and `CompositionExclusions.txt`, built into
tables on first use (2 ms); Hangul syllables by arithmetic. Decompose,
order each run of marks by class (stable), then compose by UAX #15's
algorithm. ASCII returns at once; an invalid byte is kept, a starter
that combines with nothing. About 5 MB/s for NFC on mixed European
text; a program linking `unicode` grows by about 60 KB.
`vm/tests/normalization.sh` runs Unicode's `NormalizationTest.txt` (all
20,034 lines, and every code point Part 1 does not list unchanged in
every form), vendored with `CompositionExclusions.txt` in
`deps/unicode` (2.8 MB, by far the largest file there).

### Decision (revised 2026-11-27): strings are bytes; UTF-8 is asked for

The first design (2026-11-25, "one representation, two units") gave
every string a **unit**, text or bytes, set by a literal's contents, a
file's mode and a mixed-operand rule, and read a text string's
characters as UTF-8 everywhere: in `move`, `!s`, `ord`, `map`, the
padding widths, and cset matching, whose single universe held bytes and
code points together. Files were text by default.

In use, the unit was the problem. How a line of scanning code behaved
depended on where its subject had come from, which nothing in the line
showed, and the default broke 9.5 programs on binary data. Read in the
default mode, the bytes `ab`, `é` (UTF-8), `cd`, `\xe9`, `ef` gave:

- `tab(many(&cset))` stopped after 2 bytes, not 9: `&cset` holds the
  byte 0xE9 but not the code point U+00E9 that `C3 A9` decoded to;
- `ord(move(1))` at 3 was 233 and moved 2 bytes;
- `ord(!s)` of the lone byte was 65533, not 233;
- `~&cset` was every non-ASCII code point, not the empty cset, which
  gave three accepted conformance differences (`checkc.icn`,
  `scan.icn`).

The same lesson came first from `reads` (2026-11-27), which had
counted characters in text files and had to go back to 9.5's bytes
(see the end of this section).

**The decision:**

- **A string is bytes**, with no unit, as in Icon 9.5 and Go. Every
  string operation is 9.5's: `*s`, subscripts, `move`, `!s`, `ord`,
  `char`, `map`, `reverse`, `trim`, `left`, `right`, `center`, `detab`,
  `entab`, comparison, `reads`, `read`. A 9.5 program behaves as in 9.5
  on any data.
- **A cset is 9.5's**: a set of the 256 byte values. `'é'` in a UTF-8
  source file is `{0xC3, 0xA9}`, as icont makes it, and `~&cset` is
  empty.
- **A uset** is a set of characters drawn from the bytes and the code
  points (below). It is what the first design's cset was.
- **The cset argument says how scanning steps.** `any`, `many`, `upto`,
  `bal` and `trim` read bytes when given a cset and UTF-8 characters
  when given a uset. The intent is visible where the match is written,
  and a procedure that takes its cset as a parameter (as many in the IPL
  do: `tab(many(c))`) works on UTF-8 text when its caller passes a
  uset, and as before otherwise.
- **A few `u` functions** give a character's value, which no position
  or count involves: `uord`, `uchar` ("Characters: usets, not counts").
- **All positions are byte positions, always** (Sean, 2026-11-27): no
  function that takes or produces a position, length or count reads
  UTF-8, so `move`, `tab`, `pos`, `match`, `find` and `=s` have no
  counterparts.

**Not chosen:**

- *A scanning mode*, lexical (a `utf` declaration to the end of a
  block) or dynamic (a variant of `?` setting a flag in the scanning
  environment beside `&subject` and `&pos`). A lexical mode makes the
  same text mean different things by where it stands, including what
  `'é'` is; the compiler would still need two operations for every
  character-reading function and the mode would only choose between
  them. A dynamic mode brings back the defect from the other side: an
  IPL procedure written for bytes would start decoding when called
  inside a UTF-8 scan, invisibly at the call. Perl's lexical
  `use bytes` is the cautionary example; its own documentation
  discourages it.
- *`rune` counterparts of every scanning function* (`tabrune`,
  `uptorune`, `?rune`, ...). With positions in bytes, most of them would
  be the same function; with the uset, the rest dispatch on their
  argument.

### Prior art

- **Goaldi** makes every string Unicode, stored as parallel low-byte and
  high-bits arrays (`runtime/vstring.go`). It has no byte strings (`readb`
  puts one byte in each character), and it **drops string scanning and
  csets** (`doc/diffs.adoc`).
- **Object Icon** (objecticon.sourceforge.net, "Unicode") adds a `ucs`
  type: a UTF-8 string with an offset index for random access, written
  `u"..."`. Its csets range over 0 to 0x10FFFF, and it adds `&uset`,
  `uchar` and `ucs()`. Unicode is opt-in there (a `u` prefix, plus
  `$encoding UTF-8`), and mixing a `ucs` with an invalid string is a
  runtime error. Gcon takes its names (`&uset`, `uchar`, the `u`
  prefix) but puts the Unicode in the set, not the string.
- **Go** strings are bytes; `range`, `unicode/utf8` and the functions
  that take runes decode where asked. Gcon follows its handling of
  malformed UTF-8 exactly (below).
- **Rust's `regex`** matches bytes or text, and Unicode is a property of
  the pattern (`(?-u)` turns it off within a group), not of the
  haystack: the model for usets.

### Strings

- **Literals** are their bytes, exactly as icont reads them: a UTF-8
  character in the source is its bytes, and the escapes are 9.5's.
  (Superseded 2026-12-01, above: a code point is `\[hex]`, in `$'...'`
  and `$"..."` alone; `\u` and `\U` are no longer Gcon's escapes, and in
  Gcon's literals are errors naming the new form. What follows is the
  history.)
  **Decision (Sean, 2026-11-30): `\u` and `\U` are escapes only in a
  uset literal.** They were first escapes in every literal, but in 9.5
  `\u` is not an escape (icont reads `"\u00e9"` as the five characters
  `u00e9`), and Gcon's additions are kept to the uset, so that strings
  and csets are exactly 9.5's and a program that ignores usets is a 9.5
  program. A string holds a character as its UTF-8 bytes, written as
  themselves or `\x` escapes, or made by `uchar`; `gcon vet` warns of
  `\u` or `\U` in a string or cset, which is likely meant as Go's. In a
  uset, `\u` takes exactly 4 hex digits and `\U` exactly 6; a surrogate
  or a value above 0x10FFFF is a compile-time error. Both widths are
  fixed (Sean, 2026-11-28; `\U` took 1 to 6 before): reading "up to"
  made Go's `\U0001f600` silently U+01F6 and `00`, the trap of octal
  escapes; with a fixed width what follows is never part of the escape.
  One escape, `\U` alone, was tried and dropped: `u'caf\U0000e9'` is
  noise where `u'caf\u00e9'` is not.
- **Files** read and write bytes, unchanged, in every mode. Mode `"u"`
  is 9.5's ("untranslated"; below).
- **`reads(f, n)` reads n bytes**, as in 9.5: it is what binary formats
  are read with, and its counts must agree with `seek` and `where` (the
  IPL's `abkform.icn` reads a byte with `reads(f)` and backs over it
  with `seek(f, where(f) - 1)`), and with the 9.5 programs that read a
  file in fixed-size blocks. Mode `"u"` does change `read`, as in iconx:
  only `"\n"` ends a line, where otherwise `"\r"` and `"\r\n"` do too.
- **Malformed UTF-8 is read as Go reads it**, wherever Gcon reads
  characters (uset matching, `uset(s)`, `uord`): each byte
  that does not begin a valid sequence is a one-byte character, which
  `utf8.DecodeRuneInString` reports as U+FFFD. Every character is a
  substring of the original bytes, so `s` is always the concatenation of
  its characters, and any data round-trips unchanged.
- **UTF-8 is the only text encoding.** Gcon does not transcode or guess
  encodings. A Latin-1 file is bytes, as in 9.5; read with the `u`
  functions, its non-UTF-8 bytes are one-byte characters.
- Out of scope: normalization, grapheme clusters and display width.
  Gcon's character is the rune, as in Go.

### Characters: usets, not counts

**Decision (Sean, 2026-11-27): all positions are byte positions,
always.** No function that takes or produces a position, a length or a
count reads UTF-8: `move`, `tab`, `pos`, `*s`, subscripts, `reads`, and
the positions the scanning functions produce, are bytes, and none has a
`u` counterpart. Go makes the same choice: it never indexes or counts by
code point except through `unicode/utf8`, a package a program calls by
name. Counting and indexing characters is where Unicode is thorny (is a
character a code point or a grapheme?), and Gcon stays out of it. (The
first revision's `umove`, `ulen`, `uchars` and `ureads` are withdrawn.)

What reads UTF-8 is a uset given to a scanning function, and that is
enough to walk text a character at a time, the job of Go's
`utf8.DecodeRuneInString`:

- `tab(any(&uset))` is one character: the substring holding the next
  UTF-8 sequence (or invalid byte), with `&pos` moved past it. It is the
  decoding primitive in scanning form.
- `upto(&uset, s)` generates the byte position of each character of `s`
  in turn.
- `s ? while c := tab(any(&uset)) do ...` goes through the characters as
  substrings.

**A substring costs nothing.** A string value is a pointer and a length
(`String` in gcon-vm), so a substring is a slice of its string, made
with no allocation and no copy, as `!s`, `tab` and `s[i:j]` already are.
Generating the characters of a string as substrings puts no load on the
allocator or the collector; only the generator itself is allocated.

The `u` functions kept are those that give a character's value, which a
substring cannot:

- `uord(s)`: the code point of the one character `s` (error 205
  otherwise, as `ord`); U+FFFD for an invalid byte, as Go, whose value
  `ord` gives.
  **Not a prefix (Sean, 2026-11-27).** Go's `utf8.DecodeRune` reads the
  first character of its argument and returns its width too, which is
  what makes it usable; a `uord` that read a prefix could return only
  the code point, and the width cannot be recovered from it (an invalid
  byte gives U+FFFD, whose encoding is 3 bytes). In Gcon the width
  comes from scanning: `tab(any(&uset))` decodes one character and
  moves `&pos` past it, and `uord` of that substring is its value.
  Requiring exactly one character is also `ord`'s rule (`ord("ab")` is
  error 205), and catches a slice through a character where it is
  made.
- `uchar(i)`: the UTF-8 encoding of the code point i; an invalid code
  point gives U+FFFD, as Go's `string(rune)`.
- `uvalid(s)`: `s` if all of it is valid UTF-8, else failure, as Go's
  `utf8.Valid`. Whether the character at `&pos` is valid is a
  scanner's question: `tab(any(&uset))` takes a whole sequence, or a
  single byte (which `uord` gives as U+FFFD).
- `uimage(x)` (asked for on the Icon list, 2026-12-02): `image(x)`,
  but in a string's image a printable UTF-8 character (Go's
  `strconv.IsPrint`) is itself, not `\x` escapes of its bytes.
  `image` stays exactly 9.5's, under the link too (the Arizona
  Principle). The image is still a 9.5 string literal for the same
  bytes, so it
  needs no link to read back: invalid bytes and characters that are
  not printable keep `image`'s byte escapes (not `\[hex]`, which only
  `$"..."` reads), and nothing invisible hides in it (a bidirectional
  override, a zero-width joiner, a soft hyphen: so an emoji ZWJ
  sequence shows its joiners, as Go's `%q` does). Any other value's
  image is `image`'s: a cset's members are bytes.
- `uset(x)`, `$'...'` and `&uset`, beside `cset(x)`, `'...'` and
  `&cset`.

**Decided (Sean, 2026-11-27):**

- **Unicode is quarantined in the uset.** Everything Unicode-aware
  follows from the definition of a uset and its use in the scanning
  functions; it does not seep into the rest of the language. Go strikes
  the same balance.
- **No character generator**, as syntax (`u!s`) or as a function:
  `tab(any(&uset))` in a loop does the job. (Gcon has no rune type and
  is not to get one; a generator would have produced substrings.)
- **`len` and `readrunes` are removed** (they were in v0.2.0): counting
  code points is not meaningful, as Go recognises by giving it no
  operator. A program that does need a count has `upto(&uset, s)`.
- `reverse`, `map`, `left`, `right`, `center`, `detab` and `entab` stay
  9.5's, on bytes.
- These names are hidden by a declaration of the same name, as any
  built-in's; none of `uord`, `uchar`, `uset` or `uvalid` occurs in
  `icon/tests`, `icon/ipl` or `icn/`.

**Status (2026-11-27).** Implemented: strings without units, 9.5's
csets, `image`, I/O with iconx's untranslated mode `"u"`; usets (the
type, `u'...'`, `uset(x)`, `uord`, `&uset`, the algebra, matching with
the ASCII fast path, errors 127 and 128, `gcon vet`'s check) through
gcon-vm, the front end, `gcon fmt`, `gcon lsp`, tree-sitter-gcon and the
editors; the built program's format at version 3 (no unit byte on
strings, a cset its 256 bits, a uset its bits and ranges). `runes`,
`bytes`, `len` and `readrunes` are removed. `uclass` is in `lib/gcon`
(since v0.8.0 a built-in, given by `link unicode`).

### Positions are bytes

**Decision (2026-11-25; 2026-11-27, always).** As in Go and in 9.5, a
position, subscript, length or count is in bytes; what reads a character
decodes it at a byte position.

| Bytes: positions, subscripts, lengths, counts | Characters: what reads UTF-8 |
|---|---|
| `*s`, `s[i]`, `s[i:j]`, `s[i+:n]`, `!s` | the tests `any`, `many`, `upto`, `bal` and `trim` make with a uset, and their steps |
| `&pos`, `tab(i)`, `pos(i)`, `move(n)` | `uord(s)` |
| positions produced by `upto`, `many`, `any`, `find`, `match`, `bal` | |
| `reads(f, n)`, `seek(f, i)`, `where(f)` | |

- Slicing anywhere is safe, by the malformed-UTF-8 rule: a slice through
  a character yields lone bytes, which rejoin to the character.
  Positions produced with a uset fall on character boundaries whenever
  the subject is valid UTF-8, since uset matching steps over whole
  characters, so `tab(upto(u))` and `tab(many(u))` never split one.
- `tab(&pos + 1)` and `move(1)` can split a character where
  `tab(any(&uset))` cannot.

### Csets and usets

**Csets** are 9.5's: sets of the 256 byte values, stored as a 256-bit
set, with 9.5's literals, conversions, operations, keywords, `image`
and `string`.

**Decision (Sean, 2026-11-30): cset literals are exactly 9.5's; ranges
are the uset literal's alone.** Ranges with Pascal's `..` were first
added to both literals (v0.4.0 to v0.7.0), but in 9.5 `..` in a cset
literal is only the member `.`, so a 9.5 program's `image('a..z')` is
`'.az'`, and Gcon must not change it. Csets and usets are now separate
in their literals as in their values: a cset literal decodes exactly as
a string does (icont's escapes alone, above), and a range is
written as a uset, `$'a..zA..Z_'`, with `uset(c)` the one conversion
from a cset. Before the change none of the 1,655 cset literals in the
reference tree and `icn/` contained `..`, nor did Gcon's own library.

**Ranges** in a uset literal use Pascal's `..`: `$'a..zA..Z_'`,
`$'\x00..\x1f'`, `$'α..ω'`. A range is inclusive. An unescaped `..`
must have a member on each side; a `.` endpoint is written `\.`, so
`$'\...z'` is the range from `.` to `z`. A `..` at either end of a
literal, three unescaped dots, or a descending range is a compile-time
error.

**Decision (Sean, 2026-11-30, v0.8.0): Gcon is Icon 9.5; `link unicode`
adds usets, per file.** Without it a file is exactly 9.5's: `uchar`,
`uclass`, `uord`, `uset` and `uvalid` are not built-in names there (an undeclared
one is a local, as in 9.5), and `&uset` and a uset literal are
compile-time errors ("a uset literal, which needs link unicode").
`link unicode` links `lib/gcon/unicode.icn`, which holds no procedures
(its header is the documentation), and gives the file
that says it the five names, `&uset` and
`$'...'`. That file alone:
each file that uses usets links unicode itself, as a Go file imports
the packages it uses, so that `gcon build`, `gcon vet` and the
language server, which sees a file and what it links, always agree
(per program was considered: a library file relying on its program's
link would build but show errors in an editor; a project file, as
Go's `go.mod`, was a new concept for one module). `unicode.icn` itself
needs no link. At run time, `proc` and string invocation find the five
functions only in a program some file of which links unicode (its
build information says `unicode`), so `proc("uset")` fails elsewhere,
as under iconx. The syntax stays in the lexer and parser everywhere:
`$'...'` and `&uset` are errors in 9.5 too, so gating them lexically
would buy nothing, and a tree that depends on a `link` (which may
follow the literal) would split the formatter, tree-sitter and the
language server. The scanning functions already test a cset or uset
once per call, a cset then running 9.5's loop.

**Highlighting (2026-11-30).** The tree-sitter queries and the VS Code
extension's TextMate grammar colour only 9.5's built-in functions
(`editors/gen.sh` and `gen-grammar.js` skip the catalogue's Gcon
entries): a grammar cannot see a file's `link unicode`, and a 9.5
program may declare its own `uset`. `gcon lsp` marks the five, where a
file's names resolve to them, as semantic tokens ("function",
"defaultLibrary"), which an editor lays over the grammar's colours.
The uset literal's colours stay in the grammars, since `$'...'` is an
error in 9.5 anyway. So a file without `link unicode` is coloured, as
it is checked, exactly as Icon 9.5; the editor support serves Arizona
Icon's programmers too, which retired icontools (above, "Editor support
is forked into Gcon").

**Usets** have one universe of characters:

- the 128 ASCII characters;
- the 128 non-ASCII **bytes**, 0x80–0xFF; and
- the non-ASCII **code points**: 0x80–0x10FFFF less the 2,048 surrogates.

That makes 1,112,192 characters. The byte 0xE9 and the code point U+00E9
are different members: `$'\xe9é'` has two. A cset's members are a part
of this universe (ASCII and the bytes), so `uset(c)` has exactly the
members of `c`.

**Decision (Sean, 2026-11-27): csets and usets do not mix.** As in Go,
which converts between types only when told to, there is no silent
conversion from a cset to a uset or from a uset to a cset. `uset(c)` is
the one conversion, from a cset to a uset; nothing converts a uset to a
cset. Where the two meet, Gcon raises run-time error 128, "cset and uset
mixed" (127, "uset expected", is a value that cannot be a uset), and
`gcon vet` reports the mixes it can be sure of (below). Strings still
convert to whichever is wanted, as they convert to csets in 9.5.

- **Type.** `type(u)` is `"uset"`. A uset and a cset are never `===`,
  even with the same members (as `'abc'` and `"abc"` are not in 9.5);
  `===` and `~===` compare any two values, so this fails rather than
  raising an error, and `gcon vet` reports it. `sort` orders usets after
  csets.
- **Literals** `$'...'`: a UTF-8 character in the source is a code point
  member, `\[hex]` a code point, `\x80`–`\xff` a byte; invalid source
  bytes are byte members. Ranges (above) have both ends code
  points (a range spanning the surrogates skips them) or both bytes
  (`$'\x80..\xff'`), ASCII counting as either; a mixed range is a
  compile-time error. `$'` is free syntax: in 9.5 `$` before a quote is
  a syntax error (`u'...'`, the first spelling, is now an error that
  names the new one).
- **Algebra.** Complement is over the whole universe. `++`, `--` and
  `**` of two usets give a uset (a string operand is converted); of a
  uset and a cset, error 128. So usets form a Boolean algebra:
  `~~u === u`, De Morgan's laws hold, `a -- b === a ** ~b`, and `===` is
  equality of members.
- **Conversions.** `uset(x)` converts a string by reading its characters
  as UTF-8 (valid sequences are code points, invalid bytes are bytes),
  and a cset exactly; it fails for a value with no string, as `cset`
  does. `cset(u)` is error 128, as is a uset given where a cset is
  required (`many(c)` with a cset is 9.5's; a uset there is read as a
  uset, below). `string(u)` and the other string conversions are as for
  a cset: its canonical string.
- **The value is a string.** A uset's canonical string is its members
  sorted in string (`<<`) order and concatenated, a code point by its
  UTF-8 encoding and a byte as itself. Read as UTF-8, it is exactly its
  members: in sorted order a lone lead byte (0xC2–0xF4) is followed only
  by members whose first byte is at least as large, which is never a
  continuation byte, so it cannot fuse with them
  (`experiments/csetorder` checks this). `string(u)` is that string,
  `!u` generates the members in order, and `*u` counts them.
- **Keywords.** `&uset` is the whole universe, `~$''`. The predefined
  csets (`&cset`, `&ascii`, `&letters`, ...) stay csets.
- **Matching.** With a uset, the scanning functions read the subject's
  characters as UTF-8. A character is a code point or an invalid byte
  (as `utf8.DecodeRuneInString` splits it), and matches when it is a
  member: an invalid byte matches only that byte member, and a real
  U+FFFD only the code point U+FFFD; an ASCII byte is tested with no
  decoding. `bal` steps by characters when any of its cset arguments is
  a uset; then all must be (a cset among them is error 128), and its
  first defaults to `&uset`. `trim(s, u)` trims whole characters. The
  region of `s` the positions give ends the subject: a sequence its end
  splits is read as bytes.
- **`gcon vet`** reports a cset and a uset that certainly meet: where
  the kinds of both operands are known (literals, the cset keywords and
  `&uset`, `cset(...)` and `uset(...)`, and `~`, `++`, `--` and `**` of
  these), in `++`, `--`, `**` and their assignments, `bal`'s arguments
  and `cset(u)` (error 128), and in `===` and `~===` (never identical).
  It does not follow variables. The check is always on, not only with
  `-icon95` (`src/tests/vet/setmix.icn`).
- **Representation.** The canonical string is the meaning, not the
  storage: `~$'a'` would be about 4 MB as a string. Storage is a 256-bit
  set for ASCII and the bytes, and a sorted list of code-point ranges.
  The string is built only when asked for.
- **Unicode classes are a function, not language (Sean, 2026-11-27).**
  No class syntax: the `\p{Name}` proposal is withdrawn. `uclass(name)`
  produces the class as a uset. **Decision (Sean, 2026-11-30, v0.8.0):
  `uclass` is a built-in, given by `link unicode` as the other four
  are.** It was a procedure of a generated library module (`link
  uclass`, then `lib/gcon/unicode.icn`), which made it a global of the
  whole program while the other four were names only in a file that links
  unicode; as a built-in it follows the same rule, and `link unicode`
  is the one switch for everything Unicode.
  - **Names** are those of Go's `unicode` package: the general
    categories, one letter or two (`L`, `Lu`, `Ll`, `N`, `Nd`, `P`, `S`,
    `Z`, `Zs`, `C`, ...), and the scripts (`Latin`, `Greek`, `Han`, ...).
    An unknown name fails, as `proc` does with one; a value that is not
    a string is error 103.
  - Classes combine with the uset algebra (`++`, `--`, `**`, `~`); a
    class is just a set of code points (not grapheme clusters, case
    folding or normalization).
  - **In gcon-vm** (superseded 2026-12-01: the classes are now uset
    literals in `lib/gcon/unicode.icn`, generated by `tools/unicode.sh`,
    and `uclass` a procedure of it; `vm/src/uclass.c` is gone). The classes' ranges are a table in `vm/src/uclass.c`,
    generated by `tools/unicode.sh` from the Unicode Character Database
    (general categories from `UnicodeData.txt`, scripts from
    `Scripts.txt`) and committed, as gcon-vm's printable table
    (`vm/src/unicode.c`) is; `src/tests/doc.sh` checks that it, and the
    reference's page of the classes (`doc/ref/uclass.md`), are what the
    vendored data makes. A class's uset is made the first time it is
    asked for, from the table, and kept: about 6,000 ranges for 210
    classes. `lib/gcon/unicode.icn` holds no procedures: it is what
    `link unicode` links, and its header is the documentation.
  - **The data** is vendored in `deps/unicode/` (17.0.0), pinned by
    SHA-256 in `deps/deps.lock`; only `deps/update.sh` downloads, and
    builds never use the network.
  - **Updating, on demand.** `deps/update.sh unicode [VERSION]` fetches
    `UnicodeData.txt` and `Scripts.txt` from unicode.org (VERSION, or
    the latest: `Public/UCD/latest`, whose concrete version is read from
    `Scripts.txt`'s header, so that the lock always names a version),
    replaces `deps/unicode/`, and records the version and SHA-256s in
    `deps/deps.lock`; it then reruns `tools/unicode.sh` and
    `vm/tools/mkunicode.sh`, so that the classes and the printable table
    (`image`) move to the same version. It is the only step that uses
    the network, and it is never run by a build.
  - `&letters`, `&digits` and the other cset keywords stay 9.5's ASCII
    csets.

### image()

- **Strings** image exactly as 9.5: bytes as iconx escapes them (`\b \t
  \n \v \f \r \e \d`, other control characters and bytes 0x80–0xFF as
  `\xNN`). **Decision (Sean, 2026-11-30): a string's image is iconx's,
  byte for byte.** `image` has one contract, a literal that rebuilds the
  value, and readability is no part of it; a string is bytes, with no
  meaning in the language beyond them (UTF-8 only once they leave the
  program). Until v0.7.1 a valid UTF-8 sequence for a printable code
  point appeared as itself (`"café"` where iconx writes
  `"caf\xc3\xa9"`), and one that was not printable as a `\u` escape.
- **Csets** image exactly as 9.5. Since a cset's bytes are listed in
  ascending order, a lead byte is never followed by a continuation byte,
  so no image shows a character by accident. A cset whose members are
  those of a predefined cset images as its name, as iconx's `csname`
  does.
- **Usets** image as `$'...'`, read by the uset literal's rule: `&uset`
  by name; otherwise every member when there are at most 256 (a
  printable code point as itself, others as `\[hex]` escapes),
  else with
  ranges, code-point ranges first, then byte ranges, runs of 4 or more
  written `x..y`, and a `.` at either end of a range written `\.`. For
  example, `image(~$'a')` is `` $'\x00..`b..\[10ffff]\x80..\xff' ``.

### Compatibility

- **9.5 programs** behave as in 9.5 on any data. The three accepted
  differences in `checkc.icn` and `scan.icn` disappear. Strings and
  csets are exactly 9.5's, literals and images included (v0.7.1). What
  remains: the new built-in names (hidden by declarations; none in the
  corpus).
- **Gcon v0.2.0 programs** that relied on text strings change: `move`,
  `!s`, `ord`, `map`, `reverse`, the padding widths and cset matching
  read bytes; `'é'` is two byte members; `runes`, `bytes` and `&uset`
  are gone. The fix is to say UTF-8 where it is meant: a uset in the
  scanning function (`$'...'`, `uset(s)`), and `uord` and `uchar` for
  code points. A breaking change is a minor version in v0.x, by Go's
  rules.

### Implementation: the byte path is iconx's

The lesson of `reads`: the first design's work for the text unit
(decoding, character counts, unit tags) had become the common path, and
`reads` became simpler and faster when it went back to 9.5. With bytes
the default, each 9.5 operation should be the C iconx's is: `memcpy`,
loops over bytes, a 256-bit membership test (iconx's `Testb`), a
256-entry table for `map`. Decoding lives only in uset matching,
`uset(s)` and the few `u` functions.

In the uset paths, the scanning functions keep the ASCII fast path
(Sean, 2026-11-27): a byte below 0x80 is a whole character, tested in
the uset's bitmap with no decoding; only a byte from 0x80 starts a
decode. So ASCII text costs the same with a uset as with a cset.

So:

- the string value loses its unit tag, and its cached ASCII flag unless
  a measured fast path still needs it;
- a cset is a bare 256-bit set; the bitmap plus code-point ranges is
  the uset;
- the loader, the compiler and C functions (`cfuncs`) stop classifying
  strings by content;
- each changed operation is measured before and after, with iconx as
  the bar (string- and scan-heavy programs from `vm/tests/programs` and
  the IPL).

**The audit (2026-11-27).** Every UTF-8 decode left in gcon-vm is on a
Unicode path: uset matching, `uord`, `uvalid`, `uchar`, `trim` with a
uset, `image` (from byte 0x80 only), the disassembler and message
quoting. `vm/tests/strbench.sh` times 18 string and cset operations on
a 1,000-byte subject against iconx (macOS, arm64). Three were at or
above iconx's time and were rewritten; the rest were already below it:

| operation | iconx ns | before | after | gcon/iconx |
|---|---|---|---|---|
| `repl("ab", 500)` | 292 | 628 | 62 | 0.21 |
| `center("abc", 1000, "-")` | 527 | 548 | 79 | 0.15 |
| `cset(S)` | 1,571 | 1,603 | 447 | 0.28 |
| `detab(W)` (20 bytes) | 62 | 70 | 63 | 1.01 |

- `repl` and the padding of `left`, `right` and `center` fill by
  doubling: one copy of the pattern, then the filled part copied onto
  the rest, at shifts that are multiples of the pattern's length
  (`fillfwd`, `fillback`), where they copied a byte or one copy at a
  time. Checked against iconx byte for byte over every combination of
  four strings, widths 0 to 12 and five pads.
- `cset(s)` sets bits in four interleaved sets, merged at the end: with
  one, each byte waited on the previous byte's store to the same word.
- `detab` and `entab` keep their tab stops on the stack and size their
  buffer once; a 20-byte call is now call overhead, as iconx's is.

The others, gcon/iconx: `s1 || s2` 0.20, `==` 0.20, `reverse` 0.12,
`trim` 0.20, `string(c)` 0.41, `move` through a subject 0.43,
`tab(many(c))` scanning 0.56, `image` 0.69, `*s` 0.74, `map` 0.78,
`char(ord(s))` 0.82, sections 0.87, `!s` 0.88, `find` 0.94. With a
uset in place of the equivalent cset, scanning ASCII or UTF-8 text
takes the same time (the ASCII fast path).

Order of work: strings and csets in gcon-vm (done, 2026-11-27); then
the uset beside the cset, with `u'...'` in the front end, `gcon fmt`,
`gcon lsp` (and its documentation of Gcon's additions) and
tree-sitter-gcon; then the audit of the byte paths, with measurements.

## The compiler's optimisation (2026-11-29)

Proebsting's translation gives every expression a resume label, and an
expression of several results (an `if`, an alternation) records which
part to resume in a temporary (`setlabel`), read by an `igoto` at its
resume label, with each part's result moved into one temporary
(`movevar`). In a bounded context nothing resumes it: the `igoto` is
never reached, and its `setlabel`s are dead stores. The translation
also leaves `goto`s that jumps are resolved past, and code after a
`return`. `optimise` (`src/compile.c`, after `link`) removes, from each
procedure's code:

- a `setlabel` whose temporary no reachable instruction uses (other
  than `setlabel`s, `move`s and `movevar`s writing it);
- `movevar t := v` leading, on or by `goto`s, to `return t`, which
  becomes `return v`, with the return's line and file, for `&trace`
  (`return` of a local dereferences it, of a global returns the
  variable, as `movevar` then `return` did);
- whatever control cannot reach: from the entry, by falling through
  and jumps, a `setlabel`'s label counting only from a reachable
  `igoto` of its temporary, a `create`'s as a co-expression's entry.

Labels are renumbered, one that pointed at a removed `setlabel` to the
instruction after it. Over the IPL's graphics programs (all they link)
and four of `vm/tests/bmark`: 113,748 instructions before, 79,990
after; `goto` 26,751 to 9,020, `setlabel` 7,740 to 2,961. `fib`'s
recursive case runs seven instructions, not nine: `fib(32)` 0.138 s to
0.120 (iconx 0.279, Jcon 0.099). The tests are of behaviour, so of
this too: the programs, recorded runs and conformance tests, and the
oracle; the compiler under the sanitizers over 457 files.

**Subscripts that are only read** (`valuesubs`). `s[i]` of a string
variable is a substring variable, `T[k]` a table element variable,
each allocated, though most are only read: `ord(s[i])`, `x := s[i]`,
`s[i] == "a"`. iconx makes them too (its `tvsubs`, `tvtbl`), but reading
binary data is mostly that: a quarter of the time of decoding
big-endian integers with `ord` and `ishift`. `optimise` makes `"[]."`
and `"[:]."` of the `[]` and `[:]` whose result, a temporary, has one
use, which dereferences it, reached from the subscript's success by
`goto`s and pure operations alone (arithmetic, comparisons,
concatenation, size, fields, subscripts: no assignment, call or
generator) and from nowhere else. gcon-vm then makes a value, not a
variable: a slice of the string, or the table's value or default. The
timing is Icon's: an operand is dereferenced when its operation is
done, so `s[1] || (s := "abc")` uses the new `s`, and a resumed
generator between a subscript and its use runs the use again later
(`every write(s[1] || !"ab") do s := "q"` writes `ha` and `qb`); both
keep their variables. A use that is a call cannot be decided by the
compiler (`name(s[i])` takes the variable; a global such as `write` can
be assigned `name`): the subscript gets the callee as an extra
argument, its value at the subscript being the one the call uses, and
makes a value only for a procedure, a record constructor or a builtin
that dereferences its arguments (`ops.c`, `valuesub`). The new keys
are builtins, resolved at load, so the format's version is unchanged
(an older gcon-vm refuses them as built by a newer Gcon). Tracebacks
show them as `[]` and `[:]`, without the callee. Reading big-endian
integers bitwise: 0.41 s to 0.33, by arithmetic 0.37 to 0.30; the IPL's
`base64` and `bincvt` 0.77 to 0.74. `vm/tests/programs/valuesub.icn`
(recorded from iconx) checks the cases that must keep their variables.

Tail calls are not eliminated: iconx keeps every frame, which
`&level`, tracebacks and `&trace` show, and a generator called in
`return p(x)` must not suspend to the caller's caller.

## Linking

### Why icont has .u1 and .u2

icont translates each file on its own into two ucode files: `.u2` holds
the file's global facts (declared globals, procedure and record names,
`link` and `invocable` declarations), `.u1` its code. Translating a
file alone, icont cannot tell whether an undeclared identifier is a
global or a local, so `.u1` leaves such names unresolved. The linker
(`link.c`) therefore works in phases: read every `.u2`, following `link`
declarations transitively, to build the global table; optionally scan
the `.u1` files to drop procedures nothing reaches (`scanrefs`); then
read the `.u1` files, resolve the names, and generate code. Keeping the
global facts in their own small file let phase one avoid reading code
and let each `.u1` be read as a forward-only stream, which mattered on
the machines Icon was written for. The phases need two sections, not
two files: a single file with its global section first serves as well
(Unicon has a single `.u`, as we understand it).

### Decision (2026-11-25): link from source, no build files

Gcon has no ucode (its bytecode is its own) and translates quickly, so
`link` works on source: `link foo` finds `foo.icn`, searching the
current directory and then the directories of `IPATH` (separated by
spaces or colons), as icont's `pathfind` searches for `foo.u1`; `link
"path"` names a file. Linked files are found transitively, each once,
and the whole program is resolved and compiled together, which is
icont's phases one and three done in memory. Nothing is written beside
the sources. If translating large libraries ever becomes slow, compiled
units can be cached in a per-user cache directory keyed by a hash of
their contents, one file per unit with its global section first; that
is an optimisation for later, not a format to design now. icont's rules
carry over: inconsistent redeclarations across files are errors, and
procedures nothing reaches and nothing declares invocable are dropped.
The Icon Program Library is used from its source, which Gcon finds in
its root after `IPATH` (see "Decision: a Gcon root, as GOROOT").

Implemented in `run.TranslateLinked`: files are read breadth first from
the main file, each once (by absolute path), so cycles are harmless. A
candidate that declares `procedure main` is passed over and the search
goes on: it cannot be linked into a program (it would redeclare main),
and passing over it is what icont does in effect, since a program's
source has no `.u1` unless someone translated it as a library. Without
this, `link lists` from an IPL file run in icon/tests/general finds the
test program `lists.icn` there. a
linked file is known in the program by the name it was linked by plus
".icn" (`&file`, tracebacks and trace lines say "printf.icn"), as icont
knows a library file by the name it was translated under. An unfound
file is an error at its `link` ("cannot resolve reference to file
'foo.icn'"; icont names 'foo.u1'). A redeclaration across files is
reported at the later declaration with the earlier one named, where
icont's linker gives only the file. Program tests link files from
`internal/run/testdata/lib`, which `expect.sh` translates with `icont
-c` for iconx; the conformance test links the IPL from `ipl/procs`.

### Decision (2026-11-25): the built program is an icont-style script

`gcon build` writes one file, the counterpart of icont's icode
executable, and that is its only artefact: no self-contained binary.
Programs are meant to be invocable files in an Icon/gcon environment,
not binaries to distribute, and people coming from Icon already have
an installation and expect this. (A self-contained binary, Gcon with
the program appended, was considered: one file and no dependence on an
installed Gcon, but a few MB per program, built per platform, and on
macOS appending to the binary fails strict code-signing validation.)

The file follows icont's: a `#!/bin/sh` header that finds `gcon` and
execs it on the file with the arguments, then a marker line, then the
program. icont's header tries `$ICONX`, then iconx beside the program,
then the iconx it was built with, then `iconx` on `PATH`. Gcon's tries
`$GCONVM`, `$GCON`, then the gcon-vm it was built with, then `gcon`
beside the program, the `gcon` that built it, then `gcon` on `PATH`.
(Sean, 2026-11-29: the runtime the program was built with before
anything found beside it, unlike icont's, so that a stale `gcon` there
cannot take its place; one beside it still serves a program copied
with it to where the recorded one is not. A standalone program,
gcon-vm and the program in one file, was reconsidered and rejected
again: the lookup made strict is enough.)
`&progname` is the file's name as invoked (`$0`), as in
iconx.

What follows the marker is the program as linked bytecode, as in
icont: a serialisation of the whole compiled `vm.Program` (code,
constants, globals, records, procedures), the counterpart of icode,
written once and only when asked for. Built-in functions and operators
are recorded by name, not as Go function values. The format carries a
version; Gcon refuses a file whose version it does not read, saying to
rebuild it, as a newer iconx refuses old icode. (Bundling the linked
sources instead, translated at each run, was considered and set aside.)

Reconsidered the same day, with measurements: translating at each run
is cheap. For a real graphics application (seven local libraries and the IPL's
graphics library, 1167 globals), translation takes 25 ms and `gcon run`
to its usage message 32 ms, against 8 ms for iconx running the icont-
built program and 92 ms for icont to build it; a small program
translates in 2 ms. So running from source (an executable `.icn` with a
`#!/usr/bin/env gcon` first line, which is an Icon comment) would be
fast enough. The snapshot was kept for what it isolates: a built
program depends only on Gcon, not on the application's source tree and
the library sources (`IPATH`, `LPATH`) being present and unchanged at
run time. Defining the serialisation is a one-off cost.

### The built program's format

Defined in `internal/vm/encode.go`; `gcon dis` lists a built program (or
source) in full. The file is the shell header, the marker line
`[gcon program follows]`, then the encoded program:

- **Magic** `\x89GCN\r\n\x1a\n` (PNG's device: a non-ASCII first
  byte and line endings that a text-mode copy would mangle), then the
  **format version**, a varint. Gcon reads exactly one version; any
  other is refused with "program built by a newer (older) Gcon ...:
  rebuild it", as iconx refuses icode of another version. A file is
  recognised as built when it starts `#!` and a line holding the
  marker is followed by the magic, so `gcon run` takes either source
  or a built program, and the header simply runs `gcon run "$0" "$@"`.
- **Sections**, each a four-byte tag, a varint length and that many
  bytes. As in PNG, a tag whose first letter is upper case is
  required: a Gcon that does not know it refuses the file ("built by
  a newer Gcon?"). One with a lower-case first letter may be skipped,
  so information can be added later without invalidating built
  programs. The required sections come in a fixed order:
  `Bltn` (builtins), `Recd` (record types), `Proc` (procedures),
  `Cnst` (constants), `Glob` (globals with their names and initial
  values, then main and the invocable set). The optional `info`
  section holds the build information: Gcon's version and the
  preprocessor's predefined symbols, which are decided when the
  program is built (a program built without `_GRAPHICS` keeps its
  non-graphics branches). The last section, `End `, holds the CRC-32
  of everything before it.
- **Builtins by reference.** A program holds no Go function values:
  each builtin is a (table, name) pair: an `Ops` key (`u-` for unary
  minus, `&pos`), a `Functions` name, an assignment marker, `!`, a
  field operator `.name`, or a stub for an unimplemented function.
  Decoding a pair gives the very same `*Builtin` (the VM compares
  some by identity), so `FieldOp`, `Unsupported` and `AsgnOp` are
  memoised, one per name. An unknown name is refused at load ("built
  by a newer Gcon?"), not left to fail when called.
- **Values** are tagged: null, integer, large integer (sign and
  magnitude), real (its IEEE bits, so exact), string (its bytes),
  cset (its 256-bit bitmap), uset (its bitmap and code-point ranges),
  and builtin,
  procedure or record type by index in their sections, so that each
  stays one shared object.
- **Instructions**: the opcode, a byte of flags saying which fields
  are nonzero, the line as a difference from the previous
  instruction's, then the present fields (operands as
  `index<<3 | kind`). Writing only nonzero fields, rather than a
  fixed shape per opcode, keeps the format independent of which
  fields each instruction uses.

**What changes the version.** The opcode numbers in `instr.go` are now
explicit and are part of the format: an opcode is never renumbered or
reused. Adding one, changing what an instruction does with its fields,
or changing the encoding changes `FormatVersion`. So does a change in
what the compiler decides at build time that a built program would
keep: for example, the graphics keywords (`&x`, `&col`, ...) now compile
to failure, so when graphics arrives the version should change and old
built programs be rebuilt. New builtins do not change it: names are
resolved at load.

**Checking.** Decoding checks every count, index and label, the operand
kinds the VM relies on (`vm.Validate`), and the checksum, so a
truncated, damaged or mismatched file is reported, not run. This guards
against accidents, not malice: a built program is a program, and can do
what it likes anyway. Tests: every test program and 621 programs of the
reference tree round-trip (the decoded program lists identically, its
builtins are the same values, and re-encoding gives the same bytes);
every program test runs again from its built file; every truncation
and every changed byte of a sample is reported; unknown optional
sections are skipped and unknown required ones refused.

Measured on the same application (see above): the built file is 342 KB (icont's
icode is 717 KB) and runs to its usage message in 5 to 10 ms, against
30 ms from source and 8 ms for iconx.

`gcon build file.icn` writes `file` in the current directory, as icont
does (`-o` names it), executable where readable. `gcon dis file` lists
constants, globals and each procedure's instructions, with builtins by
reference (`[op u-]`) and every field shown.

### Decision (2026-11-25): a Gcon root, as GOROOT

The IPL ships with Gcon as source files in a root directory, as Go's
standard library ships in GOROOT, not embedded in the binary: its
sources stay there to read, learn from and copy, and the language
server can link to them. This is icont's arrangement made explicit:
icont always appends `<bin>/../lib` to `IPATH` and `LPATH`
(`tunix.c`, `libpath`), where Icon's installation puts the translated
library.

```
$GCONROOT/
  bin/gcon
  libexec/gcon-graphics     the display server, when there is one
  libexec/gcon-vm           the VM in C, when installed (gcon-vm's tools/install.sh)
  lib/ipl/procs, gprocs     the IPL's procedures (link)
  lib/ipl/incl, gincl       its include files ($include)
  lib/ipl/UPSTREAM          the upstream commit and each file's SHA-256
```

`lib/ipl` keeps the IPL's own directory names, and leaves room for a
library of Gcon's own beside it.

**Search.** `link` searches the current directory, then `IPATH`, then
`lib/ipl/procs` and `lib/ipl/gprocs`; `$include` searches the current
directory, then `LPATH`, then `lib/ipl/incl` and `lib/ipl/gincl`. To
change a library file, copy it to a directory on `IPATH` (or `LPATH`),
where it comes first. A built program is a snapshot, so the root
matters only when building, never when running.

**Finding the root** (`internal/root`), as Go finds GOROOT:

1. `$GCONROOT`, used as it is.
2. The directory above the executable, after following symbolic links,
   if it holds `lib/ipl/procs`: an unpacked release, a symbolic link
   such as `/usr/local/bin/gcon`, or a repository checkout, which is
   itself a root once Gcon is built into it (`go build -o bin/gcon
   ./cmd/gcon`), as Go's source tree builds `bin/go`.
3. A default set at link time, for packagers who put the binary and
   the library apart: `-ldflags "-X
   github.com/phonologus/gcon/internal/root.defaultRoot=DIR"`.
4. The module cache, for `go install
   github.com/phonologus/gcon/cmd/gcon@VERSION`: the go command has
   downloaded the whole module, `lib` included, to
   `$GOMODCACHE/github.com/phonologus/gcon@VERSION` (the cache found as
   the go command finds it: `GOMODCACHE`, else `GOPATH`'s first
   directory plus `/pkg/mod`, else `$HOME/go/pkg/mod`; upper-case letters
   escaped as `!` and lower case). It is read-only but readable, and
   matches the binary's version exactly. Only a released version is
   looked for there, not a development build, and `go clean -modcache`
   removes it.

`gcon env` prints the root, how it was found, `IPATH`, `LPATH`, the
resulting search paths and the version, in a form sh can read. A
failed `link` with no root found adds a line pointing to it.

**Distribution** is then a tarball of the root
(`gcon-VERSION-OS-ARCH.tar.gz`), unpacked anywhere with its `bin` on
`PATH`, as Go's is; `go install` serves without graphics.

**The library's copy.** `tools/ipl/update.sh` copies `procs`, `gprocs`,
`incl` and `gincl` from the local clone of the reference
implementation (never the network) and writes `UPSTREAM`; a test
checks that the files are exactly those it lists. The reference
implementation declares its material public domain, but
`gprocs/cardbits.icn` carries copyright and permission notices for its
card bitmaps (from the XView "Spider" game: Sun Microsystems, Network
Computing Devices, Donald Woods, David Lemke, Heather Rose), each
asking to appear in supporting documentation. That is probably an
oversight upstream; as a precaution the file is distributed unchanged
and `NOTICE`, at the top of the tree, reproduces the notices verbatim
(a test checks that it does). A release tarball of the root includes
`NOTICE`, `LICENSE` and `lib/ipl/README`.

## The preprocessor

`internal/ipp` is icont's preprocessor (`src/common/ipp.c`), ported
step for step: `$define`, `$undef`, `$ifdef`, `$ifndef`, `$else`,
`$endif`, `$include`, `$line`, `$error`, and `#line` at a line's start;
substitution of whole identifiers outside literals, numbers and
comments, rescanned, never within its own definition; icont's error
messages. Every file is preprocessed, each on its own from the
predefined symbols, as icont translates each file on its own. The
predefined symbols are `_V9` and one for each of Gcon's `&features`
(`_UNIX`, and `_MACINTOSH` on macOS, as iconx's macOS build defines it;
`_ASCII`, `_CO_EXPRESSIONS`, `_KEYBOARD_FUNCTIONS`, `_LARGE_INTEGERS`,
`_PIPES`, `_SYSTEM_FUNCTION`), each "1". `$include` searches the
current directory, then `LPATH`, as icont's `pathfind`.

Positions survive `$include` because the output has exactly one line for
each line read (directive and skipped lines become empty, and a
definition is a single line), and a map records each output line's file
and line. Name resolution and the compiler take every position from the
map (`sema.File.Locate`); an instruction carries a file index as well as
its line (`Instr.File`, `Proc.FileAt`), so code included in the middle
of a procedure reports its own file in `&file`, traces and tracebacks.
`$line n` makes the directive line n, so the next is n+1, as icont's
`#line` markers do. Once a file is preprocessed, none of its identifiers
is a preprocessor symbol for name resolution (`sema.File.Preprocessed`).

Verified: `ipp`'s `TestOracle` compares the output with `icont -E` on
every corpus file icont can preprocess (1188 of 1203), ignoring blank
lines and icont's `#line` markers, adding the two predefined symbols of
the reference icont that Gcon lacks (dynamic loading, external values);
`testdata/preproc.icn` checks expansion, conditionals, `$include` within
a procedure, `$line`, the predefined symbols and digraphs against iconx.

## Implementation status

### Translation and VM

- The compiler (`internal/compile`) emits VM instructions directly from
  the syntax tree using Proebsting's translation, with no separate IR:
  each expression is compiled given its failure and success labels and
  returns its start and resume labels and its result operand. Labels may
  be aliases of other labels, resolved (with jump threading) when a
  procedure is finished. Code is never entered by falling into it.
- Operands are temporaries, locals, globals or constants. Locals and
  globals are read when the instruction using them runs, which gives
  Icon's late dereferencing (`write(x, x := 2)` writes `22`) at no cost.
  Expressions that produce variables (alternation, `if`, list elements)
  carry references: `*Value` for locals and globals, and `Var` values
  such as list elements.
- A co-expression (`internal/vm/coexpr.go`) is a frame chain plus its
  activator and state: not started, suspended after a result, waiting
  at its own activation, or exhausted. Its body is a separate region of
  the creating procedure's code, run in a new frame with copies of the
  creator's locals. One function, `transfer`, resumes a co-expression
  in whichever state it is, so activation, results, failure and
  symmetric transfer through `&source` are all the same operation.
- String scanning follows Jcon's translation: `OpScanEnter` saves the
  scanning environment in a temporary and `OpScanSwap` exchanges it with
  the current one. `&subject` and `&pos` are global, as in iconx:
  switching co-expressions does not switch them. Leaving scans early
  (`return`, `fail`, `suspend`, `break`, `next`) exchanges the
  environments of the scans being left, innermost first, as iconx's
  results show; `suspend` re-enters them when resumed.
- `break e` is resumable: a gate in the loop records e's resume label.
- Csets (`internal/vm/cset.go`) are a 256-bit set of ASCII and bytes plus
  sorted code-point ranges. Cset literals
  with `..` ranges are decoded by `lit.Cset`.
- Reals format as iconx's `rtos` does: C's `%.10g`, with `.0` added when
  there is no decimal point or exponent, and `inf.0` for infinities. Go's
  `strconv.FormatFloat(x, 'g', 10, 64)` is `%.10g` exactly. Arithmetic,
  conversions and `^` follow iconx's `oarith.r` (`ripow` is reproduced
  step for step, so results agree to the last bit); `to` truncates real
  operands to integers, as iconx does. Errors 204, 205 and 206 are raised
  where iconx raises them.
- String functions (`internal/vm/strfuncs.go`) follow iconx's `fstr.r`
  step for step (the order in which `left`, `right` and `center` lay
  down copies of the pad, and `center`'s parity adjustment), working in
  characters of the strings' units. `detab` and `entab` count a
  printable code point as one column in text.
- Files (`internal/vm/file.go`): `open` (modes `r w a b c u p`, pipes
  through `/bin/sh`), `close` (a pipe's close returns its command's exit
  status), `read`, `reads`, `readrunes`, `write` and `writes` with file arguments,
  `stop`, `flush`, `seek`, `where`, `remove`, `rename`, `getenv`,
  `system`, `!f`, and `&input`, `&output`, `&errout`. As in iconx,
  every `write` flushes its file (below), so standard output and
  `&errout` stay in order when they go to one file. `system` returns C's
  wait status (exit code times 256), but a pipe's `close` returns the
  exit code itself: iconx returns `(pclose(fp) >> 8) & 0377` (fsys.r).
  Commands run as C's `system` and `popen` run them: `/bin/sh` with
  `argv[0]` "sh" (so the shell's messages begin "sh:"), inheriting
  Gcon's standard streams; a command read through a pipe reads Gcon's
  standard input. Gcon passes its streams to a command as the
  operating-system files they are, so a command's output never depends
  on Gcon relaying it; only when Gcon was given other streams (as in
  tests) does it relay them, and a pipe command then gets empty input,
  since a reader cannot be shared. Open files are flushed when the
  program ends, as C's `exit` does, and pipes written to are closed so
  their commands see the end of their input and finish; Gcon waits for
  them only if it is relaying their output (iconx does not wait).
- The evaluation stack (`push` in `internal/vm/vm.go`). Gcon's frames
  are on the heap, so recursion is bounded only by memory; runaway
  recursion stops, as in iconx, with run-time error 301, which `&error`
  never converts (though `runerr(301)` is converted, as any error is).
  Each co-expression counts what its active calls would take on iconx's
  stack: nine descriptors a frame plus one per parameter and local,
  against a capacity of 500000 descriptors, or `MSTKSIZE` words at two
  to a descriptor. Measured against iconx, this gives its overflow depth
  to within two calls for simple recursion (55554 calls of a procedure
  with no parameters or locals, 45454 with one of each, 29412 with three
  and five). iconx's stack also holds expression temporaries, which the
  model leaves out, so where those are deep Gcon goes deeper (the IPL's
  `lisp` overflows at 45455 calls, iconx at 13158). A suspended frame
  is not counted, as it is not in `&level`.
- Tables and sets (`internal/vm/structs.go`) are insertion-ordered maps
  keyed by `===`: numbers, strings and csets by value, structures by
  identity.
- **Decision: iteration order is randomised, as in Go.** Each traversal
  (`!T`, `key(T)`, `!S`) starts at a random entry and goes round in
  insertion order, as Go's map iteration starts at a random point. Icon
  leaves the order unspecified (iconx's is the order of its hash table),
  and randomising it keeps programs from coming to depend on one; a
  program that prints a table unsorted gives different output from run
  to run. The randomness is not `&random`'s, so `?x` sequences are not
  disturbed. A traversal works on a snapshot of the keys: it produces
  each key present throughout once, skips keys deleted meanwhile, and
  may not produce keys added meanwhile. Set operations and `sort` use
  insertion order, so their results are deterministic. No reference
  test depends on iteration order; the suite passes with randomisation
  on. (The alternatives were insertion order, and reproducing iconx's
  hash order exactly.) `sort`
  follows iconx's `anycmp` order (null, integer, real, string, cset,
  file, co-expression, procedure, list, set, table, record; structures
  by serial number, records by type name then serial) and `sortf` its
  `nthcmp`. Gcon sorts stably where iconx uses `qsort`, so elements that
  compare equal (such as table entries with equal values in `sort(t, 2)`)
  may come out in a different order.
- Output: **Decision (Sean, 2026-11-30, v0.8.0): iconx's flushing, with
  no switch.** iconx flushes the file at the end of every `write`,
  `writes` and `stop` call (`fflush` in `fsys.r`), and so does Gcon, for
  every file, standard output included; nothing else flushes, so
  `writes("a", f, "b")` leaves `"a"` in standard output's buffer, as
  iconx's stdio does. Until v0.8.0 Gcon kept standard output in large
  blocks and flushed it whenever something else could observe it
  (reading `&input`, writing `&errout`): much faster at output (a
  `write(2)` per call is what iconx pays), but a program watched as it
  runs (`tail -f`, a pipe read line by line) saw its output late, and
  output not yet written was lost if it was killed. An opt-out was
  considered and declined: complexity for its own sake. Output from an
  interrupted call appears after the error message, as in iconx: a call
  converts each run of its arguments (up to a file argument) first,
  then writes them straight into the file's buffer, so no copy of its
  output is assembled; an argument that cannot be converted leaves
  nothing of its run written, which is what lets the arguments before
  it be kept.
- `read` ends a line at `\n`, `\r\n` or a lone `\r`, except in an
  untranslated (`"u"`) file, where only `\n` does and `\r` is kept, as
  iconx's own line reading does. `open`'s mode letters map onto C's
  `fopen` modes exactly as in iconx (`"rw"` and `"b"` update a file
  without truncating it).
- Limitation `e \ n` evaluates n first; when e's results run out, n is
  resumed and e starts again.
- Records: a declaration's global holds a `RecordType`, whose call makes a
  `Record`. Field references are looked up by name when they run, so
  `x.f` works on any record type with a field `f`; `r[i]` and `r["f"]`
  subscript by position or field name.
- Gcon's extra built-ins (`uchar`, `uord`, `uset`, `uvalid`) and the
  keyword `&uset` are in the catalogue marked `Gcon` ("Strings and
  Unicode"; `runes`, `bytes`, `len` and `readrunes` were removed on
  2026-11-27). Like any built-in, they are hidden by a declaration of
  the same name but not by an undeclared use, which would assign to
  the global. None occurs in the reference tree or `icn/`.
  `text`, an earlier choice, was rejected: it is a natural variable
  name, used undeclared in `tests/general/diffwrds.icn`.
- Error conversion (`internal/vm/errors.go`) follows iconx's `err_msg`
  (`errmsg.r`). A run-time error is a Go panic carrying a
  `RuntimeError`; the main loop runs under one deferred `recover`, so
  the normal path pays nothing per instruction. When `&error` is
  nonzero, it is decremented, `&errornumber`, `&errortext` and
  `&errorvalue` record the error, and the instruction that raised it
  takes its failure label: the frame that was running (`vm.cur`) is
  still at that instruction, because the pc moves only after an
  instruction completes. The instructions that can raise errors all
  have failure labels (`OpOper`, `OpCall`, `OpResume`, `OpAssign`,
  `OpActivate`, and `OpScanEnter`, which was given one, resuming the
  subject expression). An error at any other instruction is reported
  as usual. `&errornumber` and `&errortext` fail when there is no error
  number; `&errorvalue` fails when the error had no offending value, as
  with `runerr(i)` called with only one argument (an explicit `&null`
  counts as a value). As in iconx, an interrupted `write` keeps the
  output it had produced. `errorclear()` and `runerr()` are as in
  `fmisc.r`. Checked against iconx by `testdata/errconv.icn`.
- String invocation (`internal/vm/invoke.go`) follows iconx's `invoke`
  and `strprc`: a value that is not a procedure is first converted to an
  integer, which selects an argument (so `"2"(a, b)` is `b`); otherwise
  it is converted to a string naming a global procedure, function or
  record constructor, or else (when it does not start with a letter) an
  operator, chosen by spelling and the number of arguments (`"-"(x)`
  negates, `"-"(x, y)` subtracts). Anything else is error 106. As icont's
  linker discards the globals that main does not reach (`lglob.c`,
  `scanrefs`), the compiler records which globals each procedure refers
  to and `Program.Invocable` marks those reachable from main or named
  in an `invocable` declaration; `invocable all` keeps them all. As in
  icont, the only identifier `invocable` accepts is `all`. The
  assignment operators invoked by name (`":="(x, y)`, `"<-"`, `":=:"`,
  `"<->"`) receive their arguments as variables, as iconx's operators
  with undereferenced arguments do (`Builtin.NoDeref`).
- `&line` is the line of the keyword; `&file` is the source path as
  given to Gcon, as iconx's is the path given to icont. iconx looks the
  line up from its instruction pointer after the keyword instruction,
  so when icont's line table starts a new entry right there (it emits
  one for nearly every node whose line or column differs), `&line`
  reports the next entry's line: in `f(&line,` / `&line)` spread over
  lines 8 and 9, iconx gives 9 and 8. That depends on icont's code order
  and is not reproduced; on one line the two agree.
- **Large integers** (`internal/vm/bigint.go`), as iconx's `rlrgint.r`.
  An integer is an `Int` (int64) when it fits and a `*Big` (wrapping
  `math/big.Int`) otherwise. Results are always normalised, so a `Big`
  never holds a value that fits an `Int`: `===`, table keys and set
  membership compare `Big`s by value and never confuse the two types.
  Arithmetic on `Int`s keeps its fast path and redoes an operation in
  `math/big` only when it overflows (no measurable cost on an integer
  loop). Literals, numeric strings (decimal and radix) and
  `integer(r)` of a real beyond int64 make large integers; contexts that
  need a word-sized integer (positions, `to`, `seq`, list subscripts,
  `repl` counts: iconx's `cnv:C_integer`) give error 101, as iconx does.
  `seq` and `s[i+:j]` still raise 203 on overflow, as in iconx.
  Matching iconx in detail:
  - `/` truncates and `%` takes the sign of the dividend (C's rules);
  - conversion to real follows `bigtoreal`, summing base 2^32 digits from
    the top so that rounding agrees; a value too large for a real makes
    `real()` fail and is error 102 in mixed arithmetic;
  - `image()` shows `integer(~10^n)` when iconx's estimate of the number
    of digits (from its base 2^32 digits) is 30 or more;
  - `x ^ y` with y <= 0: `0 ^ y` is error 204 (including `0 ^ 0`), `1`
    and `-1` give 1 or -1, anything else 0; a large exponent with any
    other base is error 307, where iconx runs out of memory; a real to a
    large power is computed as `bigpowri` does, without an overflow
    check, so `2.0 ^ (2 ^ 100)` is `inf.0`;
  - `iand`, `ior`, `ixor`, `icom` and `ishift` act on two's complement
    values of unbounded width. `ishift(i, j)` is `i * 2^j` rounded down,
    so a right shift extends the sign, as iconx's does for large and
    small values alike (`vm/tests/programs/ishift.icn`, recorded from
    iconx). A left shift makes as large an integer as memory allows, as
    iconx's: where an allocation fails, error 307 (`ishift(1, 2^50)`);
    a large shift count is error 101. Once gcon refused shifts past
    2^32, and large integers had at most 2^31 digits: their digit
    counts are 64 bits now. iconx's `iand`, `ior` and `ixor` of a large
    integer work in the larger operand's digits with no room for the
    sign, and are wrong where its top digit's bits are all ones:
    `ixor(2^64 - 1, -1)` is 0 there, not -2^64. Gcon gives the two's
    complement result (`vm/tests/programs/bitwise.icn`, recorded from
    gcon). On small integers the bitwise functions and `ishift` are
    computed by the interpreter itself (`bitcall`, interp.c), as the
    arithmetic operators are by `operint`.
  `&features` lists the features Gcon has, with iconx's names. `lgint`, `overflow`, `arith`,
  `radix` and `over` pass; `large` matches except for its `&trace`
  output. `testdata/bigint.icn` checks the edge cases against iconx.
- `?x` and `&random` (`internal/vm/random.go`) reproduce iconx's
  generator (`oref.r`, `RandVal`): `&random` starts at 0 and steps as
  `(1103515245 * &random + 453816694) mod 2^31`, scaled by iconx's
  `RanScale`, so a program that seeds `&random` gets iconx's results for
  integers (large ones by `bigrand`'s digit-by-digit method), strings,
  csets, lists and records. Elements of lists, records and tables are
  produced as variables (`?L := x`). Tables and sets choose by position
  in insertion order where iconx uses its hash order, so `?T` and `?S`
  differ from iconx even with the same seed. A random character of a
  string held in a variable is a substring variable, as `s[i]` is.
- Reversible assignment: `x <- y` and `x <-> y` save the old values
  before assigning; resumed, they restore them and fail (iconx's `rasgn`
  and `rswap`). The compiler emits them inline, as it does `:=:`. As in
  iconx, each assignment that fails makes the operator fail at once, so
  `x :=: &pos` with an invalid x leaves x assigned and &pos not, and a
  resumed `&pos <-> x` whose `&pos := old` fails (the subject having
  been shortened meanwhile) leaves x unrestored (`subjpos`).
- Procedures return and suspend variables, as iconx's `retderef`
  decides: a variable in the procedure's own frame (a local or
  parameter) is dereferenced, since the frame is going away; globals,
  statics, structure elements and keywords are produced as variables,
  so `f(x) := y` assigns through what `f` returned.
- **Tracing** (`internal/vm/trace.go`), as iconx's `rdebug.r`. While
  `&trace` is nonzero, each procedure call, return, suspension, failure
  and resumption, and each co-expression activation, return and failure,
  writes a line to `&errout` and decrements `&trace` (negative traces
  indefinitely); `&trace` starts at the environment variable `TRACE`, so
  main's call can be traced. Built-in functions are not traced. Lines
  are `file: line  ` (the file's last 13 characters), then `| ` for each
  `&level`; calls show the arguments as the procedure receives them
  (padded, or gathered into a variadic list). `&level` counts procedure
  calls: up on a call or resumption, down on a return, suspension or
  failure, unchanged by co-expression switches. The lines match iconx's
  because each leaving instruction carries the line of its keyword
  (`return`, `suspend`, `fail`, or `end` for falling off the end) and a
  call carries the line of its `(`. Values are shown by `OutImage`,
  iconx's `outimage`, which run-time error messages use as well: strings
  past 16 characters and csets past 16 members end in `...`, lists show
  their elements (`list_1 = [1,2,3]`, at most 3 at each end), records
  their fields, and inside them lists and records are shown by size;
  variables appear as `(variable = ...)` or `&pos = ...`.
- **Run-time error messages** are iconx's (`errmsg.r`, and `tracebk`
  and `ttrace` in `rdebug.r`): the header, the offending value by
  `OutImage`, then a traceback of the active calls from the outermost,
  each with its parameters' current values and " from line n in file"
  (main has none; the base of a co-expression shows where its creating
  procedure was called from), and last the failing operation: `{x + y}`,
  `{x[i]}`, `{x[i:j]}`, `{x to y by z}`, `{x ? ..}`, `{v @ c}`,
  `{x . field}` (iconx prints the word "field"), `limit counter: n`,
  `f(args)` for a call (by the name a string resolved to, if it did), and
  so on. Details reproduced: operands that iconx's operators take as
  variables (the subscripted value, the targets of assignments, `!x`,
  `?x`) show as `(variable = ...)`; the left operand of a binary
  operator shows as already converted (`{"5" || list_1 = []}` for `5 || []`), as
  iconx converts in place; a built-in generator failing on resumption
  shows its call. To match, `x[i+:j]` compiles to `i + j` then a section,
  as icont does (so `s[1+:"z"]` is error 102), and `:=:` and `<->` check
  that both operands are variables before assigning either. Checked by
  the programs in `testdata/traceback`, each one error.
- **Substring variables** (`internal/vm/substr.go`), iconx's substring
  trapped variables: `s[i]`, `s[i:j]`, `s[i+:n]`, `?s` and `!s` produce
  a `SubstrVar` (the variable, a byte position and a length) when `s` is
  a variable holding a string, not merely one convertible to a string
  (`s := 12345; s[2] := "x"` is error 111, as in iconx). Assigning to it
  converts the value to a string, replaces that part of the string,
  assigns the whole back to the variable (assigning to `&subject` this
  way resets `&pos`) and takes the new length; dereferencing checks the
  string is still a string and long enough (errors 103, 205). A
  substring of a substring refers to the original variable. The
  operators that make them (`Builtin.RefFirst`) receive their first
  operand as a variable. When `:=:` or `<->` exchanges two substrings of
  one string, each assignment shifts the other substring, if it is to
  the right, by the change in length (the compiler records the partner
  operand on each assignment), which reproduces iconx's `adj1`/`adj2`
  in `swap` and `rswap`, forward and when `<->` is resumed.
- `p ! L` calls `p` with the elements of list or record `L` (error 126
  otherwise), as iconx's `Op_Apply`: an `OpCall` marked `ApplyOp`.
- Repeated alternation `|e` (also written `||e`, `|||e`, as icont reads
  them) generates e's results over and over until a round produces none.
- Prefix tokens that are sequences of unary operators apply right to
  left, as icont's `unopb` emits them: `++x` is `+(+x)`, `~==x` is
  `~(=(=x))`.
- `x @:= c` is `x := x @ c`, and `x &:= y` is `x := y` with x evaluated
  first; the other augmented assignments are `x := x op y` as before.
- **Procedures as values** (`internal/vm/names.go`): `proc(s, i)` finds
  what string invocation would (`i` operands, default 1; `i = 0` only
  built-in functions); `args(p)` is iconx's `nparam`, taken for built-in
  functions from iconx's own reports (a variadic function with n fixed
  parameters gives -(n+1)); `function()` generates Gcon's built-in
  function names. A call of a built-in written in the program has its
  arguments fitted to the parameters as iconx's `invoke` does (padded
  with `&null`, extras dropped), so `"~==="()` or `image()` work.
- **Variables by name**: `name(v)` as iconx's `get_name` (identifiers,
  keywords, `L[i]` with a literal "L", `rec.field`, `T[key]`,
  `x[i:j]`); `variable(s)` as `getvar` (keywords, then the running
  procedure's parameters, locals and statics, then globals the linker
  kept). Procedures record their local names (`Proc.LocalNames`), in
  iconx's order: parameters, locals as declared, implicit locals by
  first use, then statics (`Proc.Statics`). `display(i, f)` lists the
  current co-expression, the identifiers of the `i` innermost
  activations, and the kept globals, sorted, as `xdisp`.
- `open` of a directory for reading reads its entries (with "." and
  "..", sorted): `read` and `!f` an entry, `reads(f, n)` an entry cut to
  n bytes; `seek` and `where` fail, as iconx's `ReadDirectory`.
  `x[]` is `x[&null]`, as icont compiles an empty subscript list.
- The keyboard functions `getch`, `getche` and `kbhit` (`kbd*.go`) put a
  terminal on standard input into non-canonical mode while they run, as
  iconx's `rsys.r` does, using the standard library's `ioctl` on macOS
  and Linux; they read through `&input`'s buffer, so `kbhit` leaves what
  it sees for the next read. Off a terminal they read standard input
  as it comes (`kbhit` succeeds there at end of file, as `select` does).
  `collect` checks its arguments and does nothing (memory is Go's);
  `chdir` and `delay` are as iconx's.
- Not provided: `loadfunc` (dynamic loading of C functions; error 121),
  and `fattrib`, which iconx's Unix builds leave out.
- Programmer-defined control operations: `p{e1, ..., en}` is
  `p([create e1, ..., create en])`, as icont's `Pdco` rules build it
  (an empty `ei` is `create &null`; `p{}` passes an empty list).
- **Keywords** (`internal/vm/keywords.go`), as iconx's `keyword.r`:
  `&clock`, `&date` and `&dateline` in iconx's formats; `&time` is
  processor time in milliseconds (`getrusage`, as iconx's `millisec`);
  `&host`; `&version` is "Icon Version 9.5 (Gcon)"; `&progname` is the
  name the program would have if built by icont and run from its
  directory (`./kwds` for `kwds.icn`, as iconx's is its `argv[0]`), and
  assignable; `&dump`, when nonzero at the end (normal, `exit`, `stop`
  or a run-time error), writes iconx's termination dump; `&eventcode`,
  `&eventsource` and `&eventvalue` are plain variables; the mouse-event
  codes (`&lpress` .. `&resize`) are iconx's constants; `&x`, `&y`,
  `&row`, `&col`, `&interval`, `&control`, `&shift`, `&meta`,
  `&window` and `&column` fail, as in an Icon without graphics.
  The storage keywords describe iconx's regions, which Gcon does not
  have: `&collections` counts every collection (since 2026-12-05;
  before, only `collect()`'s calls, and `collect()` did not collect),
  `collect(i)` by region i too, as iconx counts
  collections (total, and by region);
  `&regions` gives
  iconx's initial sizes (0, 500000, 500000); `&storage` gives
  zeros, where iconx reports bytes used; `&allocated` gives the bytes
  allocated since the start (see "Deliberate simplifications").
- Operators that produce at most one result are `OpOper` instructions
  calling a Go function; generators (`to`, `!`, built-in generators)
  and procedure calls use `OpCall` and `OpResume` with a handle in a
  temporary, which holds a suspended frame or a Go `Generator`.

### Deliberate simplifications (to be removed)

- `&storage` is zeros, and `&regions` fixed: Gcon's one heap has no
  regions. `&allocated` counts what is allocated since the start
  (strings and big integers' digits as the string region, the rest as
  blocks), so the IPL's `large()` works; `ilib` differs from iconx
  only in its `randomize` line, which depends on the clock.

## Verification

- Oracle: `icon/tests/general` has 99 `.icn`/`.std` pairs. Gcon's
  conformance test runs each program and compares its output with the
  `.std` file. Programs that do not yet pass are listed explicitly, so
  progress shows up in the diff.
- Program tests (`internal/run/testdata`): each `FILE.icn` has its
  expected standard output and exit status recorded from iconx by
  `tools/iconx/expect.sh`; a program with a line `#STDERR` also has its
  standard error recorded (`FILE.err`) and compared, which is how trace
  output is checked.
- New syntax and semantics facts go here, with the C source or test that
  shows them.
- Differential testing (`tools/difftest`): for programs with no
  recorded output, such as the IPL's, each program is built by icont
  and by Gcon and run under both, as `./NAME` in its own directory, with
  its own source as standard input; output, standard error and exit
  status are compared, and a program whose iconx output differs between
  two runs is set aside as nondeterministic.

  ```
  go run ./tools/difftest -iconx $(tools/iconx/build.sh) -gcon bin/gcon ../icon/ipl/progs/*.icn
  ```

  On `ipl/progs` (2026-11-25), 247 of 275 programs behave identically.
  The first run found five bugs, now fixed and covered by program tests:
  a pipe's `close` returned the wait status, not the exit code; a
  command read through a pipe got no standard input; a pipe left open
  at exit lost its command's output (Gcon relayed the command's output
  and died first); commands ran as "/bin/sh", not "sh"; and runaway
  recursion had no limit (error 301). Tracebacks also now show a
  built-in function's arguments adjusted to its arity, and the
  arguments of a call of a non-procedure as variables, as iconx does.
  The remaining differences are understood:

  | Program | Difference |
  |---|---|
  | `gftrace` | prints `&version` |
  | `ifncsgen` | `function()` includes Gcon's Unicode functions and not `loadfunc` |
  | `lisp` | overflows the stack at another depth (see "The evaluation stack") |
  | `normalize` | iconx gives `p ! L` the previous location: icont's `N_Apply` emits none (tcode.c); not copied |
  | `when` | parses `ls -al` columns of its own directory, whose built files differ in size |
  | `htget`, `weblinks` | link `cfunc`, C functions loaded by `loadfunc` |

  Eight programs are nondeterministic under iconx (clocks, dates,
  orphaned processes) and 13 do not finish with their source as input.

- Performance (`icon/tests/bench`, 2026-11-25, Apple M-series, both
  programs built). The five benchmarks give identical output; whole
  programs run from twice as fast to 2.5 times slower than iconx, and the
  IPL programs above at a median 1.07 times iconx's time, being
  dominated by start-up and I/O. `micro.icn` (from Jcon), which times
  each of 108 operations in a loop, shows where the time goes:
  - Gcon wins co-expression activation by two orders of magnitude (21
    ns to 2611: iconx on macOS switches co-expressions through
    threads), and conjunction (`1&2&3&4&5`, compiled to jumps);
  - I/O, global access and real conversion are level;
  - most operations take three to five times as long (geometric mean
    3.5): the cost of each instruction, in which boxing integers into
    `Value` (`any`) is a likely part;
  - some string functions took ten to seventy times as long (`map`,
    `reverse`, `detab`, `entab`, `left`, `right`, `center`, `trim`).
    The cause was not UTF-8 but how they handled characters: each
    split its strings into a `[]string` of one-character strings and
    joined the result, and `map` built a Go map from its arguments on
    every call. They now work on bytes when every character is one
    (bytes strings, and ASCII text, which a string records), use byte
    offsets otherwise, build results directly, and `map` keeps its last
    table as iconx does (a VM's `mapTab`); a cset caches its string
    form, which `map(s, &lcase, &ucase)` needs on every call. The
    functions alone are two to 27 times faster
    (`internal/vm/strfuncs_test.go`), and in `micro.icn` they are now
    2.4 to 7 times iconx's time, the same band as other operations; the
    geometric mean over all operations went from 3.51 to 2.88.
  - The cost of each instruction (`go test ./internal/run -bench VM`
    times single operations through the VM). First round:
    - Arguments of calls that do not keep them (functions other than
      generators, procedures, record constructors) go in a scratch
      buffer the VM reuses, not a new slice per call (`scratchArgs`).
      `GCONDEBUG=poisonargs` overwrites the buffer after every call, so
      a function that kept it fails visibly; the whole test suite
      passes so, and a deliberately broken list literal is caught.
    - Integer arithmetic and comparison are computed inline when both
      operands are Ints (`fastInt`, via the operator's `intOp`),
      falling back to the operator's function for anything else.
    - Boxing an Int into a Value allocates beyond 255; `mkInt` hands
      out boxes for -256 to 4095 made together at start-up. (Boxes made
      lazily over a wider range measured slower: scattered over the
      heap, they missed the cache when a counter ran through them.)
    - Serial numbers are plain counters, not a map lookup by type name.
    - Tuning the garbage collector (GOGC) changed nothing measurable.

    `x + 407` went from 30.5 to 13.3 ns with no allocation, and in
    `micro.icn` integer arithmetic and comparison are now level with
    iconx; the geometric mean over its operations went from 2.88 to
    2.36 times iconx's time. What remains is structural: Ints beyond
    the boxed range and every real still allocate when stored in a
    Value; operators and functions go through a general call that
    converts their operands; a subscript or field always makes a
    variable, even where only its value is used; and `to` and other
    generators go through an interface call per result.

## Plan

1. **Front end.** Done: forked from icontools 9cf9615, with its oracle
   tests passing.
2. **Vertical slice.** Done (see "Implementation status"): integers,
   strings, lists, locals, globals and statics, procedures and generators,
   the control structures, `write` and a few other built-ins. The string
   value carries its unit and ASCII flag from the start.
3. **Co-expressions.** Done: `create`, `@` with transmission, `^`,
   `*C`, `&current`, `&source` and `&main`, with symmetric transfer.
   Switch cost confirmed on the real VM loop (see "Co-expressions").
4. Grow the value types and built-ins, driven by the conformance suite.
5. `gcon build` producing an icont-style script. Done (see "The built
   program's format"), with `gcon dis`.
6. The IPL in a Gcon root, found as Go finds GOROOT. Done (see
   "Decision: a Gcon root, as GOROOT"), with `gcon env`.
7. A differential test of IPL programs against iconx. Done: the IPL's
   programs against recorded runs (`vm/tests/expected.sh`), and its
   graphics programs against icon-sdl's iconx (`vm/tests/iconx.sh`).
8. The memory keywords. Done in C: `&collections` and `&allocated`
   count, `&regions` and `&storage` are fixed ("Deliberate
   simplifications"); `loadfunc` is supported (`lib/libcfunc.so`).
9. A distribution section, with packaging when graphics arrives.
10. gcon-vm, the VM in C (see "Decision: the VM in C"), reading the
    built-program format; the Go VM stays as the reference meanwhile.
11. Gcon in C (see "Decision: Gcon in C"). Done: the front end
    (lexer, preprocessor, parser, name resolution, compiler and
    encoder), the driver, `gcon fmt` and the language server; then the
    Go removed, all at once ("Done: the Go removed"). Then `gcon vet`;
    then graphics again (a bug Sean has found).
12. `gcon vet`. Done ("gcon vet"), with the first set of checks; more
    as mistakes are found. Next (Sean, 2026-11-26): graphics again (a
    bug Sean has found).
13. Graphics, the IPL's bin programs, editor support. Done: the key
    bug fixed, the IPL's graphics programs matching icon-sdl's iconx,
    Arizona's bin programs and C functions shipped, the Zed and VS Code
    extensions and the tree-sitter grammar ("Decision: editor support
    is forked into Gcon"). Released as v0.1.0 (2026-11-26).

Next, after v0.1.0 (Sean, 2026-11-26):

- Bugs found in real use. Released as v0.2.0 (2026-11-27), with the
  editor extensions and the grammar at 0.2.0 too: `reads` counts bytes
  and produces bytes, as Icon 9.5's low-level reader; the new built-in
  `readrunes` reads characters (a minor version, by Go's rules, since
  `reads` changed and `readrunes` is new); `reads`, `write` and
  `writes` allocate once and no longer leak.
- Strings are bytes; Unicode quarantined in usets (Sean, 2026-11-27).
  Released as v0.3.0 (2026-11-27), with the editor extensions and the
  grammar at 0.3.0 too: a minor version, by Go's rules, since programs
  that relied on v0.2.0's text strings or its removed built-ins must
  adapt ("Strings and Unicode").
- Faster, after v0.3.0 (2026-11-27): the byte paths audited against
  iconx (`repl`, padding, `cset(s)`, `detab`), and the collector's
  slowdown from usets removed. Released as v0.3.1, a patch version: no
  change to the language.
- Linux: built from a fresh checkout and run on Fedora (gcc, x86_64;
  Sean, 2026-11-27), phwbi included. gcc's two warnings (lto-wrapper,
  scan.c) fixed. Not yet run there: the test suites, and a
  measurement against iconx on the same machine.
- Strings are bytes (decision 2026-11-27, "Strings and Unicode"): done
  (2026-11-27): gcon-vm without units, 9.5's csets, usets beside them
  through the front end, `gcon fmt`, `gcon lsp`, `gcon vet`,
  tree-sitter-gcon and the editors; released as v0.3.0. The byte paths
  audited against iconx and measured (2026-11-27, after v0.3.0).
- Unicode classes: done (2026-11-27): `link uclass`, `uclass(name)` a
  uset, generated by build.sh (`tools/uclass.sh`) from the Unicode
  database vendored in `deps/unicode`, which `deps/update.sh unicode
  [VERSION]` refreshes (see "Csets and usets").
- Documentation: `gcon help` and `gcon doc`, modelled on Go's (plan
  agreed with Sean 2026-11-27; see "Documentation" below). Released as
  v0.4.0 (2026-11-27), a minor version by Go's rules: new commands
  (`gcon help`, `gcon doc`), doc comments, vet's doc comment warnings,
  and `&version` now "Icon Version 9.5 (Gcon)"; the editor extensions
  and the grammar at 0.4.0 too. v0.4.1 (2026-11-27), a patch: `gcon doc`
  serves the documentation, so the IPL opens in the browser and examples
  can be edited and run (see "Served, with Run"). v0.4.2 (2026-11-28), a
  patch: `gcon doc` serves in the background and returns at once (a
  terminal browser in the foreground; no browser is an error, not the
  page as text), the help pages link to each other, the guide and the
  reference entries, and `\U` takes exactly 6 hex digits (fewer is a
  compile-time error; Sean chose a patch, short ones being barely
  documented). v0.5.0 (2026-11-28), a minor version (Sean: nothing
  breaks, but a large step): native display servers on the protocol,
  X11 (Arizona's pixels) and Cocoa (the Mac's own, antialiased), each
  built by default for its platform, the SDL server opt-in (`./build.sh
  --withSDL`; graphics/design/design.md, "Native display servers").
  v0.6.0 (2026-11-28), a minor version (Sean): the Wayland server,
  Linux's first full test run, the headless server and gcon's own
  rasterizer with stb_truetype outline fonts (SDL on the system's SDL3,
  no C++ or CMake), the `antialias` attribute, image codecs in gcon-vm,
  `gcon build -nographics`, `Font` naming the font found (programs may
  see the difference: a minor version by the rule as well as the size),
  the language server's memory, and the IPL in `gcon doc` with its
  sources.
  v0.6.1 (2026-11-28), a patch (Sean): every display server hides a
  window on STATE hidden (X11, Cocoa and Wayland left a dialog showing
  after its close, reported on Ghost\D), and Free\D's signed rlim_t.
  v0.6.2 (2026-11-29), a patch (Sean: nothing a program must adapt
  to): performance, prompted by a question on the mailing list from
  Todd Proebsting about Jcon on a modern JVM: concatenation in place
  both ways, cheaper calls of builtins and procedures, the compiler's
  `optimise` pass, scanning, counting loops (vm/design/design.md, the
  "Tuning" sections and "Where performance stands"); Jcon's benchmarks
  as `vm/tests/bmark`.
  v0.6.3 (2026-11-29), a patch (Sean): benchmark suites for comparing
  implementations of Icon like for like, prompted by Clinton Jeffery's
  question on the list: `vm/tests/bmark.sh -unicon` (Icon's five at
  Unicon 12's sizes and inputs), `vm/tests/shootout.sh` (nine Benchmarks
  Game problems written for gcon, checked against the published outputs),
  `-with COMMAND` for any implementation (Unicon 13.3 in
  `doc/performance.md`); size classes to 512 KB and faster large integers
  times small, found by pidigits.
  v0.6.4 (2026-11-29), a patch (Sean): Object Icon in the benchmarks
  (`-with oit`, a prelude for its dialect; Jason Martin asked on the
  list), `doc/performance.md` set out by implementation, the README on
  what works without a display server; a JVM backend and display servers
  beyond the native, headless and SDL ones decided against (a web one
  written and reverted).
  v0.6.5 (2026-11-29), a patch (Sean): real arithmetic, and division and
  remainder, on the interpreter's fast path (mandelbrot 1.157 to 0.619 s);
  building where gcon does not know the system by name (Haiku: its own
  argv[0] to find itself, -lnetwork, IPL C functions that do not compile
  left out); a built program running on the gcon-vm it was built with
  before a gcon beside it; output buffering documented as a difference
  from iconx.
  v0.7.0 (2026-11-29), a minor version (Sean): `iand`, `ior` and `ixor`
  on the interpreter's fast path, a left shift of a small integer done in
  place; subscripts that are only read made values by the compiler
  (`"[]."`, `"[:]."`: a program built now needs this gcon-vm); `ishift`
  as large as memory allows, error 307 where it runs out, as iconx; and,
  departing from iconx where it is wrong, two's complement `iand`, `ior`
  and `ixor` of large integers (Sean: correct, not iconx's). Decoding
  binary integers 0.61 s to 0.33 (iconx 0.78); the Benchmarks Game 0.30
  of iconx's time.
  v0.8.0 (2026-11-30), a minor version (Sean): Gcon is Icon 9.5, from
  Carl Sturtivant's question on the Icon list (`image('a..z')` must be
  `'.az'`): cset literals and strings exactly 9.5's (no cset ranges,
  `\u` only in usets, `image` of a string iconx's bytes); `link
  unicode` per file gives the five Unicode built-ins (`uclass` now one
  of gcon-vm's), `&uset` and `u'...'`; output flushed per `write`, as
  iconx (the Benchmarks Game 0.35 of iconx's time, Icon's own 0.48;
  every comparison table measured again).
  v0.8.1 (2026-11-30), a patch (Sean): the predefined symbol
  `_GCON_GRAPHICS` and the feature "Gcon graphics", in place of
  icon-sdl's `_SDL_GRAPHICS` and "SDL graphics"; the differences from
  9.5 rewritten (doc/icon95.md), the uset escapes documented as exactly
  4 and 6 hex digits, not Go's.
  v0.8.2 (2026-11-30), a patch (Sean): the grammars colour 9.5's
  built-ins alone and `gcon lsp` marks Gcon's by semantic tokens where
  a file links unicode, so a file without it is 9.5's to every tool;
  icontools, tree-sitter-icon and icon-sdl retired; the README's
  introduction and example rewritten.
  v0.9.0 (2026-12-01), a minor version (Sean): UTF-8 by design
  ("utf8 and unicode", above): `$'...'` usets, `$"..."` strings and
  `\[hex]` escapes, a clean break from `u'...'`, `\u` and `\U`; `link
  utf8` (no tables) and `link unicode` (the UCD, in Gcon); the step
  `unext`/`uprev`, `ufull`, `umember`; `lib/gcon` modules gated as
  built-ins, `utf8.icn`'s string functions by character and the
  generated `unicode.icn` (`uclass`, `uupper`, `ulower`) in Gcon,
  gcon-vm without `uclass.c`; the reference the Icon books' text, `gcon
  fmt` laying out doc comments in its schematic, `fetch-docs` removed;
  `doc/utf8.md`; frames faster (from the gcon-jit experiment).
  v0.9.1 (2026-12-01), a patch (Sean): the collector sweeps bitmaps,
  not blocks (deal 1.10 times, knucleotide 1.05); a large object traced
  only to its size; gcon-jit retired, Gcon staying architecture
  agnostic.
  v0.10.0 (2026-12-04), a minor version (Sean): Gcon reads only `.gcn`
  (Icon 9.5 is icon95's, github.com/phonologus/icon95); `with p do e`
  and the steps `&bytes`, `&codepoints`, `&graphemes` and procedures,
  in scanning too; graphemes (`gnext`, `gprev`) and `uwidth`; usets
  sets of code points again and ksets, sets of strings, for testing
  elements under any step (error 157); `unormal`; names private to a
  file by an underscore, a global declared in two files an error; the
  IPL's 42 files Gcon's programs need ported to `lib/gcon`, `lib/ipl`
  and cfuncs gone, the shipped programs ported (vib writes `.gcn`);
  the editors Gcon's; `doc/intro.md`; the self-hosted front end in
  `self/` (not shipped); built programs record Gcon's version.
  v0.11.0 (2026-12-05), a minor version (Sean): `gcon cvt` (Icon 9.5 to
  Gcon), and `gcon build` and `run` of whole Icon 9.5 programs
  through it; a global declared in two files one variable again, as
  in Icon, `gcon vet` warning where neither file links the other;
  vet's kset-mix and replaced-built-in checks; `collect()` collects;
  the interpreter's quickening and tail-calling loop (gcon-jit's
  portable wins), inline dereferencing, table elements kept, strings
  quickened, the steps' boundary cache cheaper (loop programs 0.64 to
  0.81 of v0.10.0's time); `self/` frozen as a workload; gcon-vm clean
  under GCC and glibc's sanitizers too.
  v0.11.1 (2026-12-06), a patch (Sean): `icall.h`'s `ArgExternal`
  compiles (`vm/tests/loadfunc.sh`); gcon-vm clean under GCC 15's
  `-Wmaybe-musttail-local-addr` (reported by Carl);
  `tools/gccbuild.sh` builds the tree with `-Werror` under the newest
  GCC and cc.
  v0.12.0 (2026-12-06), a minor version (Sean): the keyword `&pid`, the
  process id (troff in Gcon needs it for `\n($$`); a program that uses
  it needs v0.12.0's gcon-vm.
  v0.12.1 (2026-12-07), a patch (Sean): memory freed (Jason's report:
  a dialog opened and cancelled, again and again): a closed window's
  canvas, whatever clones remain; window bindings, contexts and
  states once their values are garbage; contexts' gcs (`FREEGC`,
  protocol 7); a closed file's buffers and directory entries;
  `bevel.gcn` keeps no clones (`vm/design/design.md`, "Graphics:
  closed windows freed"; `vm/tests/leak.gcn`).
  v0.13.0 (2026-12-10), a minor version (Sean): the function `sha256`,
  the SHA-256 digest of a string as hex (troff in Gcon pins a case's
  fonts by it; a program that uses it needs v0.13.0's gcon-vm); `{}`
  and `()` vanish where icont takes them for an omitted expression
  (`else {}`, `[{}]`, `f({})`, `{}(...)`: `design/syntax.md`; found by
  Jcon's `ast_sem`, on the branch `infer`); `gcon vet` of several
  files vets a module named beside its program in it, and prints a
  finding in a shared file once.
  v0.13.1 (2026-12-11), a patch (Sean): Haiku, from the mailing list:
  the Wayland server's buffers by `shm_open` where there is no
  `memfd_create`; `gcon run` hands gcon-vm the descriptor, `-fd N`, not
  `/dev/fd/N`; the X11 and Wayland servers link `-lnetwork` there
  (`design/development.md`, "On other systems").
- Next (Sean, 2026-12-05), Gcon being his own rather than Arizona's,
  but kept as close to Icon as it can be:
  - `link` stays as it is: transitive, one namespace. Go's discipline
    (every name a file uses declared in it or in a file it links
    itself, links not passing names on) was considered and set aside:
    the non-transitivity would fill files with `link` noise.
  - `gcon cvt`, near the top of the list: a mechanical first pass
    from Icon 9.5's `.icn` to `.gcn`, the friction of the IPL port and
    the benchmarks made a tool, like `go fix`: what it cannot decide it
    notes, never guesses. Built: "Built (2026-12-05): `gcon cvt`" below
    (the plan's `\[` and `_X_WINDOW_SYSTEM` rewrites were wrong: `\[` is
    9.5's in Gcon's `"..."`, and the symbol is reported). `tools/asgcn.sh`
    stays, for the oracle tests, which need the source unchanged.
  - A native back end, the whole toolchain in Gcon (Sean): under
    discussion. Decided (Sean, 2026-12-05): C is the red line. The
    display servers already need a C compiler, so Gcon always has that
    dependency and no other: closer to the metal means what C gives.
    LLVM IR (considered: icnc, Icon's ucode to LLVM IR, stackless, its
    runtime mostly in typed Icon) is out of scope. Generated C stays
    architecture agnostic, as the interpreter is. Built from VM code,
    stackless (a C function per procedure, frames on the heap, a driver
    loop), the generator in Gcon (`self/`) alone: "Decision (Sean,
    2026-12-05): a native back end through C", with its spike; parked
    (Sean, 2026-12-05), its stock-take beside it.
- Side quest, parked (Sean, 2026-11-27): a display server that draws
  on a terminal, so graphics programs approximate where there is no
  framebuffer. The protocol reference (doc/internals) is what it needs.
- Experiments, for when one is chosen (Sean, 2026-11-28):
  - WebAssembly: gcon-vm itself (plain C, libc only) built for wasm,
    with a JavaScript display server drawing the protocol on a canvas,
    for reach, not speed: `gcon doc`'s examples run in the browser with
    no server, and an Icon playground. Not Icon compiled to wasm
    (generators need stack switching). A native compiler or JIT is a
    dead end (Sean; confirmed 2026-12-01, when the gcon-jit experiment,
    a copy-and-patch JIT twice as fast on arm64, was retired: Gcon stays
    architecture agnostic, an interpreter in portable C, and takes from
    such work only what is portable). So is a JVM backend (considered 2026-11-29, against
    Jcon): the compiler's translation is Jcon's and would carry over, but
    the runtime (about 17,000 of gcon-vm's 19,000 lines) would exist twice,
    co-expressions would need threads, a start would cost 40 ms, and only
    loops of real arithmetic would gain (vm/design/design.md, "Where
    performance stands").
  - Display servers beyond the native platforms' (Cocoa, Wayland, X11),
    none (headless) and the SDL fallback are projects of their own,
    speaking the protocol (doc/internals/protocol.md), not part of the
    distribution (Sean, 2026-11-29). A server whose windows are in a web
    browser was written and reverted (4b8d54d): a starting point for such
    a project.
  - Go's channels: `experiments/chan`, tasks and channels in plain Icon
    on co-expressions; its README lists what is missing (`select` with
    send cases and `default`, timers).
  - Dog-fooding: parts of the toolchain written in Gcon. First an HTTP
    server for the docs, as `gcon doc` serves them (`src/httpd.c`);
    Icon 9.5 has no sockets (they are Unicon's), so this needs a way to
    listen and accept, as C functions loaded by `loadfunc` (as the IPL's
    cfuncs) or built-ins. Then, more ambitiously, the language server:
    LSP over standard input and output needs nothing new, but it needs
    Gcon's front end (lexer, parser, name resolution) in Gcon, checked
    against `gcon lsp`'s golden files.

## Documentation

### Plan (2026-11-27): help and doc, as Go's

In prose the toolchain is Gcon, as the language is Icon; the command,
the programs (`gcon-vm`, `gcon-graphics`), paths and code stay lower
case (Sean, 2026-11-27). As Go, two commands:

- **`gcon help [command|topic]`**, the tool's own manual: an overview
  and the commands; each command's page with its flags (`gcon CMD -h`
  prints the same page, to standard output, exit 0; misuse still gets
  the usage line on standard error, exit 2); topics: `environment`
  (every variable a user may set, and the search order), `library`
  (IPATH, LPATH, the root), `icon95` (the differences from Icon 9.5),
  `unicode`, `graphics`. Plain text files in the tree, compiled into
  Gcon by an sh/awk generator, so help is always the installed
  version's and works without a root. Variables for developers and
  tests (GCONVMDEBUG, GCONVMSTRESS, ICONSDL_TEST_*, LSPCOMPLETE) are
  in design/development.md, not in help.
- **`gcon doc [name|topic]`**, the documentation tree, Markdown,
  shipped in the root as Go's `doc/`, opened in the browser (see
  "Delivery" below). A name is looked up as `go doc` looks: a
  built-in function or keyword (`gcon doc find`, `gcon doc
  '&subject'`, `gcon doc WAttrib`), then an IPL procedure (from its
  file's public-domain header comment), then a topic. Topics: the
  guide (the user-facing parts of README.md, which becomes a front
  page), Gcon's additions, graphics and its attributes, the editors,
  and **internals**, for the curious and for anyone writing another
  display server: the built program's format and the instruction set,
  values, the interpreter, the collector, the `loadfunc` interface,
  and the graphics wire protocol (graphics/design/protocol.md moved
  there and becomes the reference; the design notes keep the history
  and link to it). `gcon lsp` hovers the same Markdown, so `fetch-docs`
  becomes optional (and, 2026-12-01, is removed: above, "The language
  server").

### Delivery: one tree, more than one reader (2026-11-27)

The Markdown tree is the source; delivery is a renderer over it.

**Decision (Sean, 2026-11-27): `gcon doc` is rustup's by default, with
flags for Go's and the rest.** `gcon doc [name|topic]` opens the page in
the local web browser, as `rustup doc std::vec::Vec` does: the
installed version's documentation, offline, straight to the entry. The
HTML is rendered from the tree by `build.sh` into the root
(`doc/html`), with a generated search index for the browser; the
browser is `$BROWSER`, else `open` (macOS) or `xdg-open`. Flags for the
other outputs, all to standard output:

- `-raw`: the Markdown itself.
- `-html`: the page's HTML, unrendered.
- `-man`: the page as roff (`man(7)` macros), so it reads as a manual
  page (`gcon doc -man find | man -l -`).
- `-text`: plain text, as `go doc` prints, through `$PAGER` on a
  terminal.

Proposed beside them, from comparable tools, to be settled when built:
`-path` (print the HTML file's path and open nothing, as `rustup doc
--path`, `man -w`, `perldoc -l`); `-k word` (search entry names and
summaries, as `man -k`, `pydoc -k`); `-list` (the topics and entries);
`-short` (the one-line summary, as `go doc -short`); `-http addr`
(serve the tree, for a browser on another machine, as `godoc -http`,
`pydoc -p`). Where there is no browser to open (no display, or opening
fails), `gcon doc` falls back to `-text` and says so (since 2026-11-28,
an error instead, naming `-text` and `-http`).

What that asks of the tree, from the start:

- A small, written-down subset of Markdown (headings, paragraphs,
  lists, fenced code, inline code, emphasis, links, simple tables),
  checked, so that both renderers stay small C, libc only.
- Links between pages as relative `.md` paths, and each entry a
  heading with a stable anchor, so a link resolves to a topic in the
  terminal and to a file and anchor in HTML.
- Nothing that only one reader can show.

### What of the IPL is essential (2026-11-27)

Gcon ships the IPL's library so that Icon programs run unchanged, but
much of it is of its time, and Gcon's own standard library is still to
decide (Sean). What Gcon's distribution itself needs is measured by
`tools/iplclosure.sh`: the files that the programs it builds and ships
(`lib/ipl/gprogs`, vib) and `link cfunc` link and include, to the end.
On 2026-11-27, 43 library files of the 392 (`procs` 11 of 252, `gprocs`
32 of 140; mostly vib's interface toolkit, `vsetup`, `vidgets` and the
v-files, which programs vib makes link too) and 2 of `gincl`'s 5.

That set is the first list of candidates for Gcon's standard library,
`doc/ipl-candidates.txt`, which `gcon doc` marks; it is to be curated,
not taken as the answer. A later sprint: what Gcon's standard library
should hold (the candidates, things Gcon itself would add, such as
`uclass`), what of the IPL stays for compatibility, and what can go.

### The reference, and copyright

Icon's source tree declares itself public domain (its README),
including the runtime's `.r` files, `doc/`, the man pages and the IPL's
header comments (a few IPL files, such as `gprocs/cardbits.icn`, carry
their own notices). The Arizona web pages and the books are not ours to
copy. Facts are not copyrightable: signatures, defaults, error numbers,
failure and generation, behaviour. So the reference is written fresh:
facts drawn from the runtime's C (an sh/awk extractor writes each
entry's skeleton: signature, defaults, `runerr` numbers, result type,
whether it suspends) and checked against Gcon; Gcon's own wording and
examples, in a fixed layout (Synopsis, Description, Defaults, Errors,
Fails/Generates, Example, See also); never written with Arizona's pages
open. `src/gcondoc.inc`'s entries move into it.

### Runnable examples

As Go's: an entry's example is an `icon` block followed by an
`Output:` block; a test driver (sh/awk) runs each under `gcon run` and
compares, so the documentation is verified as the code is. Internals
examples (`gcon dis` listings) are checked the same way.

Checks against drift: every `getenv` in src, vm/src and graphics/src
is documented; every built-in in `builtin.inc` has exactly one entry
and every opcode in `vm.h` one in the instruction set; every flag of a
command appears in its help page; help output has golden files, as
`fmt.sh` and `lsp.sh`.

### Served, with Run (Sean, 2026-11-27)

**Decision (Sean, 2026-11-27): `gcon doc` serves the documentation
itself, as Go 1.25's `go doc -http` does, and every example can be
edited and run where it stands, as on go.dev.** Two rough edges after
v0.4.0 led here: `gcon doc WOpen` printed text (the IPL had no HTML,
so there was nothing to open), and examples had no Run button, which a
`file://` page cannot have (something must run the program).

- By default `gcon doc [name]` listens on the loopback address, on a
  free port, opens the browser at the page, and serves until the
  browser has closed its pages (or it is interrupted): each page
  POSTs `/alive` with hello when it loads, a ping every 30 seconds,
  and bye on `pagehide` (`sendBeacon`), and the server stops 5
  seconds after the last has gone (a bye, or 5 minutes without a
  ping), never before the first hello. Not a held connection per
  page: browsers allow six per host, so a seventh tab would hang.
  `-http addr` serves on addr, opens nothing and stops only when
  interrupted. Where there was no browser to open, the page was shown as
  text, as before (no longer: below).
- The default server goes into the background (2026-11-28), as a
  daemon, forked before the browser is run (its requests wait in the
  listen queue): the command prints the URL and the server's pid and
  returns once the browser command has, so the command line is free at
  once (open and xdg-open return straight away) and the grace after
  the last page goes costs nothing. The child calls `setsid` and sends
  its standard streams to `/dev/null`, so ^C and a closed terminal
  leave it alone and nothing it says lands on a later prompt. Nobody
  can interrupt it there, so it also stops if no page has said hello
  within 2 minutes (a browser without JavaScript; `-http` serves those,
  in the foreground).
- The browser runs in the foreground and is waited for, so that a
  terminal browser in `$BROWSER` (lynx, w3m) has the terminal, and its
  output is left alone (only open's and xdg-open's chatter goes to
  `/dev/null`). Before, it was run before the server accepted, so a
  terminal browser's request waited for the browser to exit: it hung.
  A `$BROWSER` that does not return (a GUI browser started cold) keeps
  the command line until it exits, as with `man`'s or git's.
- No browser (no display and no `$BROWSER`), or one that fails (a
  non-zero exit), is an error that names `-text` and `-http`; the
  server is killed. It used to fall back to the page as text, which
  surprised more than it helped.
- Pages are rendered on request from the tree (the stylesheet, script
  and search index from memory), so the server needs no built HTML.
  The IPL is served too, at `/ipl/index.html` and `/ipl/NAME.html` (a
  file or a procedure), and a program's own doc comments, or a Markdown
  file, at `/file/NAME.html`; the IPL is still kept out of the static
  HTML, the search and `-list` (step 5: not anointed).
- The static HTML (`doc/html`, `-build`, `-path`) stays, for reading
  without the server: its examples have Copy only.
- Run: the page's script POSTs the program to `/run`; the server writes
  it as `prog.icn` in a directory of its own, runs `gcon run prog.icn`
  in a process group of its own (standard input empty), and replies
  with standard output and error together and the exit status
  (`X-Gcon-Status`). Stop aborts the request; the server sees the
  connection close and kills the group. A run is killed after 60
  seconds, and its output kept to 1 MB. Graphics examples open real
  windows (those in the reference use hidden canvases).
- Guards: a run needs the server's secret (128 random bits, given only
  to its own pages, in `data-run`; a custom header, so a page elsewhere
  cannot send it without a CORS preflight the server never grants), and
  every request a Host of the loopback address and the server's port,
  against DNS rebinding. Served on another address (`-http :8080`),
  nothing runs.
- `src/httpd.c`: a small HTTP/1.1 server, libc sockets only, a child
  process per connection, one request each (`Connection: close`).
- Ambiguous IPL procedure names no longer stop `gcon doc` (exit 2, a
  list that left out the first file): the first file's declaration is
  shown, with "Also declared in" the others.

### Order

0. The Gcon sweep: prose in the READMEs, notes, help and the editors'
   display names (not released changelog entries, not code).
1. `gcon help`, its pages and topics; the `getenv` check. Done
   (2026-11-27): the pages in `src/help`, compiled in by `tools/embed.sh`
   (`src/helppages.inc`, committed); checked by `src/tests/help.sh`;
   the variables for development listed in design/development.md.
2. The doc tree and `gcon doc` topics: README split, internal sections
   to design/development.md, the internals pages (protocol moved; the
   built program's format brought up to date: it still names the Go
   reference's files; the instruction set). The renderers: one Markdown
   reader in C for the subset, writing HTML (build.sh, `-html`), text
   (`-text`) and roff (`-man`); opening the browser, and the fallback.
   Done (2026-11-27): `markdown.c`, `mdrender.c`, `doc.c`; the tree in
   `doc/` (the guide from README.md, which is now a front page; the
   internals: the built program, the instructions, the VM, C functions,
   the protocol), checked by `src/tests/doc.sh` against the code (each
   instruction, the format version). The search index is built with the
   HTML, so 2c folded into 2a.
3. The reference's machinery: entry format, the extractor, the example
   runner, lookup by name in `gcon doc` and `gcon lsp`. Done
   (2026-11-27): entries in `doc/ref` (format in development.md, "The
   reference"); `tools/refskel.sh`; `gcon doc -test`; `gcon doc NAME`
   for an entry (alone, or at its anchor); hover from the entries, the
   fetched pages as a fallback. Seeded with the scanning functions and
   two keywords.
4. The reference in batches: core functions, keywords, graphics
   functions and attributes. Done (2026-11-27): every built-in function
   and keyword (208 entries, all but `fattrib` and the `Win` functions,
   which Gcon does not provide) on eleven pages, 206 examples run by
   `gcon doc -test`; doc.sh checks the reference is complete. Hover
   shows an entry without its examples. Found on the way: the to-by
   operator's name (`image(proc("...", 3))`), fixed to iconx's.
5. IPL procedures from their header comments. Done (2026-11-27), but
   not anointed (Sean): the IPL is shown apart from the tree, its header
   comments as Arizona wrote them (`gcon doc ipl`, `gcon doc ipl/strings`,
   `gcon doc WOpen` when the tree has no such name), not in the search or
   `-list`. Since 2026-11-28 (Sean) its index and file pages are pages of
   the tree (so linked from the landing page's "The library", checked,
   and in the static HTML), and each file's page and each procedure's
   carries the file's whole source, folded (a fence `folded TITLE`: in
   HTML a `<details>` opened by its title, elsewhere the title alone).
   Candidates for Gcon's standard library carry a
   banner, as rustdoc marks nightly items (Sean): the list is
   `doc/ipl-candidates.txt`; see "What of the IPL is essential". Hover
   on a procedure of `lib/gcon` with a reference entry shows the entry.
6. Doc comments (Sean, 2026-11-27), as Go's: lightweight and
   heuristic, not Rust's full Markdown. The comment lines directly
   before a procedure, record or global (or the IPL's `#:` line after
   a procedure heading) document it; paragraphs, indented lines kept as
   they are, lists and headings recognised by Go's rules. One reader
   in C feeds `gcon doc NAME` for a program's or library's
   declarations (as `go doc` does for a package), `gcon lsp`'s hover
   (which shows the comment as it is now) and perhaps `gcon vet` (a
   comment that names another declaration). The IPL's header
   convention (step 5) is read the same way. Done (2026-11-27):
   `src/doccomment.c` (the reader, Go's rules), `gcon doc file.icn
   [name]`, hover in `gcon lsp`, the guide's `doc/comments.md`; doc.sh
   checks golden files and that every Icon file of the corpus (1221)
   gives Markdown in the subset. gcon vet warns of doc comments that
   will not read as meant (a copied comment, a line indented a little
   after text, a list item continued without indentation): warnings,
   not changing its exit status (Sean); tuned on the corpus to 30, all
   fair. IPL headers are dedented section by section, their layout
   kept.
   **Added (Sean, 2026-12-01): the reference's schematic.** So that a
   procedure reads as a built-in's entry (the book's Appendix D,
   `doc/ref`), a doc comment may open with a synopsis line (a call, `:`
   and its result's type, then perhaps a tag), shown as the synopsis
   in place of the declaration, and have paragraphs beginning
   `Default:`/`Defaults:`, `Error:`/`Errors:` (items separated by
   semicolons, each an argument or error number and its text), shown
   as the reference's tables, and `See also:` (and the graphics
   book's `Values:`, `Initial value:` and `Link:`), text. Moving a procedure
   between Gcon and C then changes nothing its reader sees either.
   `lib/gcon/utf8.icn`'s procedures use it; `doc/comments.md` shows it.
   `gcon fmt` lays such a comment out as the reference does
   (`doccomment_tidy`, Sean): the tag at the text's column 40, one blank
   line between blocks, the fields together with their values aligned,
   a Default's or Error's items one to a line (the reader takes a line
   indented to the value column as the next item, one indented further
   as the item's text continued) and long ones wrapped at 72; prose is
   not reflowed. `src/tests/doc/schematic.icn` is its probe.

Decided (Sean, 2026-11-27): the internal notes are in `design/` (and
`vm/design/`, `graphics/design/`), so that `doc/` is only what ships.

### Decision (Sean, 2026-12-03): usets are sets of code points

The uset was made a set of strings (8ae3c8e: `${...}`, ranges of
strings and interval notation, `&U`), then read by the step (5d62974,
52a172b: the step gave the alphabet). All three are reverted
(7197894, first on the branch `predicates`). A code point is a letter
of the alphabet and a string a word over it: one set holding both made
the set infinite,
its complement unable to keep its strings, and membership dependent on
the step ("Sets of strings: what was tried", below).

- **A uset is a set of characters**: code points, and the bytes that
  are not valid UTF-8, as before 8ae3c8e. It is written `$'...'`, with
  Pascal ranges (`$'a..z'`); `&uset` is every character, as `&cset` is
  every byte (Sean preferred `&U`, but the parallel wins). Complement
  is relative to `&uset`, and exact: `~~u === u`.
- **Under `&graphemes`, a uset tested a grapheme's first code
  point**, its base, for a few hours: replaced by error 157, below.
- **A set of exact graphemes** (é in either spelling, a flag, an emoji
  with its skin tone) is Icon's own `set` of strings: union,
  intersection and difference, and rightly no complement. Scanning
  with one is a matching procedure (`if member(S, move(1)) ...`).
- Unchanged: `$"..."` strings, `\[hex]` (also in `$'...'`), `with`
  and the steps, and their names (`unext`, `uprev`, `gnext`, `gprev`).
- Built programs are format 4 again, which is exactly these usets:
  format 5 (string ranges) is refused, not misread.

### Decision (Sean, 2026-12-03): steps that segment

A step does two jobs, until now taken as one: it **segments** a
string (where each element ends, so that positions count elements:
`move`, `tab`, `*s`, `s[i]`, `!s`, `reverse`, `left`, `find`), and it
supplies an **alphabet** for the functions that test one element
against a set (`any`, `many`, `upto`, `bal`, `trim`, given a cset or
a uset). `&bytes` and `&codepoints` do both: each element is a letter,
a byte or a character (a UTF-8 sequence only stands in for one
character code). `&graphemes` and a procedure's step only segment: a
grapheme is a genuine string (a base and its marks, a flag's pair, an
emoji sequence), as a word or "\r\n" is, and the set of graphemes is
not an alphabet. Asking whether a grapheme is in a set of letters is a
category error, as asking whether a syllable is in {a, e, i} is.

- **Under `&graphemes` or a procedure's step, `any`, `many`, `upto`,
  `bal` and `trim` are run-time error 157**, "no alphabet under this
  step", the offending value the step (`step_alphabet`, `vm/src/
  step.c`; the step that counts is the one the function reads its
  string by: the scan's for `&subject`, else the lexical). The base
  rule (a uset testing a grapheme's first code point) is withdrawn: it
  hid the category error behind a coercion.
- **Everything that only cuts and counts stays**: `with &graphemes`
  reverses, pads, subscripts, moves and finds by grapheme; that is
  where its worth is (the Introduction's examples).
- **Testing a grapheme is a procedure's job**: a matching procedure
  over `move(1)` (`doc/intro.md`, "Your own matching procedures"),
  asking of each grapheme what it means to: its base (`with
  &codepoints do any(letters, g)`), or membership in a set of exact
  strings (`member(S, g)`, Icon's own sets).
- Classic set scans by code point, nested where a whole grapheme is
  wanted: the Introduction's accent-blind search finds a bare vowel
  by code point after NFD, then takes the grapheme by `with &graphemes
  do move(1)`.
- **Superseded in part (2026-12-04):** under a segmenting step the
  scanning functions take a kset ("Decision (Sean, 2026-12-04):
  ksets", below); a cset or uset there stays error 157.

### Sets of strings: what was tried (Sean and Claude, 2026-12-02 to 04)

Graphemes made sets of characters hard, because a grapheme is a
string. Six designs were tried in three days, four of them built; what
each established is kept here, since the kset (below) is assembled
from their working parts.

1. **One set of strings for everything** (S1 to S4, 8ae3c8e,
   reverted). Membership as "is this element, a string, in the set",
   so csets, usets and grapheme sets are one kind; `${...}` with
   string ranges and interval notation; `&U`. Facts found:
   - *Order.* Byte order on UTF-8 is code point order: total, stable,
     the order of `<<` and `sort`, Go's `sort.Strings`. Collation (é
     with e, ß with ss) is a library's service, never a set's order.
     Membership is by bytes, as `==` is: precomposed and decomposed
     é are different members; normalization is explicit.
   - *Successors.* Every string s has a least successor, `s ||
     "\x00"`: an excluded lower end is a closed one. No string has a
     greatest predecessor ("l", "lz", "lzz", ... below "m"), so only
     an upper end needs marks: closed, open or absent.
   - *Enumeration.* A string interval cannot be generated in byte
     order (between "a" and "b" lie "a\x00", "a\x00\x00", ...;
     shortlex would enumerate, but is not the set's order). Arizona's
     precedent: an operator with no meaning for its value is a
     run-time error (`*x` 112, `?x` 113, `!x` 116); a conversion that
     cannot be made fails.
   - *What broke:* letters and words in one type. `"a".."z"` holds
     "apple"; a lexicographic range is asymmetric at the top (a + U+0301
     is in `"a".."z"`, z + U+0301 is not), cured for classes by
     half-open ranges `[c, c+1)`, "the strings beginning with c".
2. **The step gives the alphabet** (5d62974, 52a172b, reverted). `*u`,
   `!u`, `member(u, s)` read the uset through the step in force,
   `u ∩ A(p)`; a stray byte read as U+FFFD for membership. Sound
   (restriction to an alphabet is a Boolean homomorphism: `(~u) ∩ A =
   A - (u ∩ A)`), but machinery for taming an infinity the literal
   had created, and a set's meaning hung on where it was used.
3. **Enumerations instead of ranges** (not built). A set written as a
   string split by the step: SNOBOL's `ANY('aeiou')`, Icon's
   `any("aeiou")`. Finite by construction, but complement (`many(~'
   ')` is everyday Icon) needs cofinite sets, and "a letter with any
   marks" is lost.
4. **Predicates, sets by intension** (branch `predicates`, d66a271 and
   ac228cc, reverted by 1b08062). A procedure accepted where a set is,
   with a mixed algebra and Zermelo's separation deciding which results
   can be counted (`u ** p` finite when u is). What broke ("Holding it
   wrong", Sean): every example ran unchanged in plain 9.5 as a
   matching procedure over `move(1)`, step-aware for free, so the
   predicates only duplicated `with` inside the runtime and turned the
   primitives into higher-order functions. The mechanism they needed,
   built-ins that call back by continuation, is built and parked on
   the branch (`vm/design/design.md`, "Built-ins that call back").
5. **Code points again, with a base rule** (7197894), then **error 157**
   (above): a uset tests code points; under graphemes it tested the
   base for a few hours, then not at all: asking whether a grapheme is
   in a set of letters is a category error.
6. **Sets with their universe, `<U, S>`** (not built). Complement is
   only defined relative to a universe; csets never showed it, all
   sharing `&cset`. Icon already obeys this: csets have `~`, sets
   (no universe) do not. As a value carrying any U it fails: difference
   cannot be component-wise (`<U,S> -- <U,T>` would have an empty
   universe), mixed universes break De Morgan (`~(A ** B)` and `~A ++
   ~B` get different universes), and Icon's sets as `<all values, S>`
   cannot enumerate a complement. Fixed universes per type, the kset's,
   keep the point and lose the problems.

The kset takes the interval representation from 1, the base rule from
5 as an explicit function (`prefix`), and a universe per type from 6;
it leaves out what broke: letters and words in one type, a set read
through the step, and syntax for string intervals.

### Decision (Sean, 2026-12-04): ksets

A third set type beside the cset and the uset (K for Kleene):

| type | members | universe | finite |
|---|---|---|---|
| cset | bytes | `&cset` | yes |
| uset | characters (code points, stray bytes) | `&uset` | yes |
| kset | strings | `&kset`, every string | no |

Csets and usets are unchanged. A kset is an immutable value, as a
cset: `++`, `**`, `--`, and `~` relative to `&kset`; `===` by value;
a table key by value; `type(K)` is "kset"; in `sort`'s order of types
it follows the uset.

- **Ksets never follow the step.** A kset is a set of strings: `*K`
  counts strings, `!K` generates them in byte order, `member(K, s)`
  tests s. Only finite ksets can be counted or generated: `*`, `?`,
  `!` (and `sort`) on an infinite one are errors 112, 113 and 116.
  Membership always works. (The step-relative reading was design 2's
  trap.)
- **Under every step** `any`, `many`, `upto`, `bal` and `trim` take a
  kset, testing each element (a byte, a character, a grapheme, a
  user's element) as a string. A cset or uset under `&graphemes` or a
  user's step stays error 157, whose text points to ksets.
- **Constructors, no literal** (Sean: revisit a restricted literal if
  constructors prove burdensome, defining an alphabet say):
  - `kset(x)`: exactly x's members: a list's strings, a uset's
    one-character strings, a cset's one-byte strings. A plain string
    is an error: `{"abc"}` or `{"a", "b", "c"}` is ambiguous.
  - `prefix(x)`: every string beginning with one of x's members: a
    string, a list of strings, a uset or a cset. "Graphemes whose base
    is a letter" is `prefix(letters)`, the withdrawn base rule as a
    function; `prefix("")` is `&kset`.
  - `uset(K)`, `cset(K)`: K's one-character, one-byte members. Always
    defined, even for an infinite K (there are finitely many
    characters), and lossy, as 9.5's `cset("hello")`.
  - `&kset`, every string.
- **No implicit coercions** between strings, csets, usets and ksets:
  a kset operator with another kind of operand is a run-time error (a
  new 1xx, "kset expected", chosen free across the Icons as 156 was).
- **Representation**: canonical, sorted, disjoint half-open intervals
  `[lo, hi)` of strings in byte order, `hi` possibly absent; a closed
  upper end b is `[.., b || "\x00")`. A member p is `[p, p ||
  "\x00")`; `prefix(p)` is `[p, q)`, q being p with its trailing
  `\xff` bytes dropped and its last byte incremented (absent if none
  is left). Membership is a binary search; the algebra is a merge;
  complement swaps gaps for intervals. The interval form is internal
  only.
- **image reads back** (Sean): `image(K)` is an expression of
  `kset(...)` and `prefix(...)` over list and uset literals with `~`,
  `++` and `--` (`kset(["ch", "dz"])`, `prefix($'a..z')`,
  `prefix("a") -- prefix("ab")`, `~kset([""])`), canonical (one kset,
  one image) and as short as can be found: the complement's form under
  `~` where it is shorter. Every kset has one, since every kset is
  made from `kset` and `prefix` by the operators, so every interval
  end is a member's successor or a prefix's bound; turning intervals
  back into prefixes is CIDR aggregation (address ranges into
  prefixes), with differences allowed to keep it short.
- **Built programs are unchanged** (format 4): ksets have no literal,
  and built-ins are named, not numbered, in the program.

**Plan of work.**

1. gcon-vm: `T_KSET` and `vm/src/kset.c`, from 8ae3c8e's
   `vm/src/uset.c` (canonical ranges, successors, membership, merge,
   complement, size, generation, hash, compare), without its literal
   and step-reading parts; the type's places in `gc`, `conv`,
   `image`, `ops`, `struct`, `trace`, `type`, `sort`, `copy`.
2. Built-ins (Gcon files only): `kset`, `prefix`, `&kset`, `member`,
   the kset cases of `uset` and `cset`, the operators, the errors.
3. Scanning: `any`, `many`, `upto`, `bal`, `trim` with a kset under
   every step; error 157's text.
4. `image` and its round trip: random ksets built from the
   constructors and operators, each image compiled and run, `===` to
   the original (as 8ae3c8e checked its ranges by brute force).
5. Tests (`vm/tests/programs/kset.icn`: the algebra and De Morgan,
   finite and infinite, both conversions, `prefix` at `\xff` and `""`,
   scans under each step, a decomposed "Käse" by `prefix(letters)`),
   `programs.sh`, `expected.sh`, the fmt and lsp goldens, `help.sh`,
   `doc.sh`, the sanitizers; `conformance.sh` untouched (9.5 files
   cannot see ksets).
6. Docs: `doc/ref` entries (`kset`, `prefix`, `&kset`, with examples
   `gcon doc -test` runs), `doc/unicode.md`, `doc/ref/errors.md`,
   the help pages, and the Introduction's grapheme scans by
   `prefix`. Editors need nothing: no syntax, and `gcon lsp` reads
   the built-ins' names from `src/builtin.inc`.

**Built (2026-12-04).** As decided, with these particulars:

- `vm/src/kset.c` keeps a kset as a strictly increasing array of
  endpoints, a T_STRINGS block: the intervals `[e0, e1)`, `[e2, e3)`,
  ..., the last without an end if the count is odd. A string is a
  member if the endpoints at or below it are odd in number; the
  algebra is a parity merge; `~` toggles the endpoint "". A kset is
  finite if each pair is `lo, lo || "\x00"^k`, its size the sum of
  the k. `uset(K)` splits ranges at the surrogates.
- The image is found over the tree of prefix nodes the endpoints
  make (breadth first): each node is costed both ways, its default
  kept or flipped (a tie keeps it), children first; terms come out
  parents first, sorted by length, prefixes before points, `++`
  before `--`, then by string; adjacent terms of one sign and kind are
  one call, `prefix($'...')`/`kset($'...')` for two or more
  characters, else a list. If the root flips, the image is `~(...)`
  of the complement's. `vm/tests/ksets.sh` checks the algebra against
  its meaning on probe strings, and compiles random ksets' images back
  (same members, same image).
- Under `&graphemes` or a user's step, `trim`'s omitted set is
  `kset([" "])`, and `bal`'s c2 and c3 are `kset(["("])` and
  `kset([")"])` (c1 omitted is any element, as under `&codepoints`);
  a cset or uset given is 157, whose text is now "kset expected under
  this step". Under `&bytes`, a kset given takes the element path (a
  one-byte string per element).
- `sort(K)` of a finite kset is its strings in byte order (116 if
  infinite, as `!K`); `copy(K)` is K. `prefix(K)` of a kset is error
  103: not needed yet.
- Error 158, "kset expected": free in gcon, Unicon and Object Icon.
- `src/tests/oracle.c`'s `semanorm` no longer drops icont's
  "undeclared" for Gcon's built-ins: since `link gcon` gates them,
  gcon reports them in a 9.5 file too (idolboot's local `prefix`).
- Done (2026-12-05): `gcon vet` reports a kset mixed with a cset,
  uset or string, as it does csets with usets ("gcon vet", above).

### Decision (Sean, 2026-12-04): ksets test elements; tokenizing is a step

Ksets are general: whatever a step cuts, a kset tests, so they serve
tokenizing as much as graphemes, and that may be the bigger win. How:

- **A kset is tested by membership only.** It is a set of strings, as a
  cset is of bytes and a uset of characters: the step says what an
  element is, the set says yes or no to it. The three stay parallel
  categories; none consumes input as a pattern does.
- **Withdrawn before it was built: `match(K)`** (the longest member of
  K at `&pos`, maximal munch over bytes) and `find(K)`. They would make
  a kset a pattern, mixing the categories again (Sean: "another
  rabbit-hole"; what we have is in some sense "pure").
- **Tokenizing is a step.** A procedure p(s, i) giving the end of the
  token that begins at i makes a string's elements its tokens; under
  `with p do`, `move(1)`, `*s`, `!s` and positions count tokens, and
  `any`, `many`, `upto` and `bal` take ksets of them
  (`kset(["if", "then"])`, `kset(["("])`). Maximal munch, where a
  language needs it, lives inside that one procedure, written with
  csets, usets and comparisons as usual.

Open, in order:

1. **The idiom.** A worked tokenizer for something real (Icon itself,
   or a small expression language for the docs): a step that cuts
   tokens, then scanning over them with ksets, and `bal` over brackets.
   It shows where the idiom reads well and where it is clumsy.
2. **The step procedure's work**: what a tokenizing step needs from
   the language, and whether anything in the library helps write one.
3. **Speed**: a user step is the slow path (gcon-vm calls p along each
   string the first time it is read by it). If tokenizing is idiomatic,
   that cost decides whether it is practical on real files; portable
   runtime work only (the "happy place" rule).

**Presentation** (Sean): this shapes how the Introduction presents
Gcon's features. Steps and ksets are one general mechanism, segment
then test; tokenizing shows it, and grapheme scanning is then
*derived* from it, `&graphemes` being one segmentation among others,
rather than presented as a Unicode feature of its own.

**Self-hosting and the callbacks (Sean, 2026-12-04).** The worked
tokenizer is Icon's own lexer, in Gcon, as a step: the first piece of
a self-hosting Gcon ("the ultimate dog-fooding"). Its oracles exist
already: icont's token stream (`tools/icontok`) and gcon's C lexer,
both proved on the corpus by `src/tests/oracle.sh`. User steps will be
everywhere in idiomatic Gcon, so the callback mechanism parked on
`predicates` (d66a271) is likely to return; it is decided with numbers.
The order:

1. Icon's lexer as a step, in Gcon.
2. Checked token for token against icont and the C lexer on the corpus.
3. Profiled under trunk's step calls: where the time goes (calls into
   Icon, boundary bookkeeping, the procedure's own scanning).
4. Then decide: the callback mechanism, or a narrower piece (quickened
   step calls, boundaries cached per string), portable only.

Past the lexer (parser, compiler), self-hosting is Sean's decision.

**The lexer, built and measured (2026-12-04).** `self/lex.icn` is
Icon 9.5's lexer in Gcon: the step `token` cuts source into tokens,
blank runs, newlines, comments and directive lines (operators by
icont's longest prefix, inside the step); every other decision is
kset membership: reserved words, `prefix(&letters ++ '_') -- reserved`,
numbers (`prefix(&digits) ++ prefix([".0", ..., ".9"])`), icont's
Beginners and Enders for semicolon insertion. `self/tests/lex.sh`:
token streams identical to icont's on all 1188 corpus files (the C
lexer's count in `oracle.sh`), 300 mutants, and hand-made cases against
the C lexer (directives, digraphs, continued literals, each lexical
error). Two of Icon's own traps met on the way: `return &pos` inside a
scan returns the restored `&pos` (iconx agrees; `.&pos`), and `move(1)
== "^"` failing undoes the move.

Profile, 2.3 MB of the corpus (569,000 elements, 306,000 tokens),
gcon-vm on arm64, linear in size:

| | ms |
|---|---|
| the step procedure called in a plain loop | 96 |
| `*src` under the step (boundaries found and cached) | 104 |
| `!src` under the step | 130 |
| the lexer, without output | 255-273 |
| the lexer, writing icontok's stream | 465 |

So the step machinery itself, the calls into Icon and the boundary
bookkeeping, is under 10 ms of 270 (about 3%), `!`'s substrings another
26. The time is ordinary interpretation: the step's own scanning (about
a third) and the classification by ksets, line counting and semicolon
logic (about half). Output is iconx's cost too (600,000 writes: 0.33 s
of system time in each).

Step 4, recommended (Claude; Sean decides): the callback mechanism is
not needed for speed here: what it would save is the 3%. User steps
are practical as they are (about 5 MB/s, twice the C lexer's time); what
would speed idiomatic Gcon is the interpreter's general speed
(quickening, `jit/design.md`), and kset membership if the profile ever
names it. `predicates` stays parked unless something other than speed
calls for it.

**Where self-hosting lives (Sean, 2026-12-04).** `self/` grows on trunk
while it is additive and oracle-checked: nothing in `build.sh` or the
shipped toolchain depends on it, and each piece is proved against an
oracle that exists (icont's tokens and trees, the C front end). Work
that makes the toolchain depend on self-hosted code goes on a branch,
after a design discussion of the bootstrap.

Bootstrap, Sean's instinct: a minimal `gcon-bootstrap` kept in the
tree, compiled by a C compiler; where no compatible gcon binary exists
on a system, the build makes gcon-bootstrap first, and builds gcon with
it. The C compiler stays the only requirement. Open: what "minimal" is
(the C front end as it is, or a smaller one that compiles only the
self-hosted gcon's own source), and what "compatible" is (gcon's
version, the built-program format).

Next in `self/`: (1) the lexer learns Gcon's tokens: `$'...'`,
`$"..."`, the old `u'...'` (still a uset literal token, so that its
error names the new form) and `with`, reserved only in a file that has
it and links gcon or unicode; the C lexer is the oracle (icont knows
none of them). (2) The grammar in Gcon, checked tree for tree against
`oracle trees` on the corpus and the mutants.

**The lexer learns Gcon (2026-12-04).** `self/lex.icn` now has
`$'...'`, `$"..."`, the old `u'...'` and `with` (a first pass over the
elements finds whether the file has `with` and links gcon or unicode,
the C lexer's `linksgcon`); usets and `$"` strings join the literal
ksets, and `with` moves from the identifiers to the reserved words
there. `self/tests/lex.sh` adds gcon's own sources (830 files, all but
the IPL's copy) against the C lexer, and hand-made cases for digraphs
and `with`, reserved and not. A third Icon trap: in the step's
`... & directive(s[i + 1] | "")`, a failing test resumes the
alternation and succeeds on `""`, taking `$(` at a line's start for a
directive; a `$(` line alone, spelling the operator, hid it from the
first hand-made case.

**The grammar in Gcon (2026-12-04).** Bootstrapping's finer points
wait until gcon is self-hosted (Sean): only then is it known what
"minimal" is. The lexer is now a library, `self/lexer.icn`: `lex(src)`
generates `tok(kind, text, line, col)` records, the inserted semicolons
and end of file among them; `self/lex.icn` prints the stream as before.
`self/parse.icn` is icont's grammar (`src/h/grammar.h`) by plain
recursive descent, a procedure a level, the operator levels one
procedure, `left(ops, sub)`, over ksets of the tokens each level takes
(a procedure passed as a value: no callbacks needed). Trees are strings
in icontok's form, built bottom up; only icont's tree shapes needed
care (`buildarray`'s nested `[`, `Activat`'s swapped operands, the
`Pdco` list of `Create`s, `f{}` as yacc's shift picks it). Greedy
descent is yacc's resolution of the grammar's conflicts (dangling
`else`, `do`, `suspend e do`) without further thought. About 440 lines.

`self/tests/parse.sh` (as `oracle.sh`): trees identical to icont's in
the 1,177 files and 7,750 procedures the C parser matches, 10 rejected
by both, 1 skipped (icont's non-syntax errors); 1,500 mutants agree
(377 trees, 1,119 rejected by both, 4 skipped); gcon's own 816 valid
sources tree for tree against the C parser (26 rejected by both).
`oracle trees` now prints Gcon's `(With p e)`, once unknown to it, and
`(Uset l:c)`, once a Cset. The oracles found no bug in the parser:
its first run passed, after the first sample had shown two slips (a
generator where a list was wanted, a table's &null default);
the lexer's refactor had one (an `||` binding tighter
than `&` in the printer). Speed: a 78 KB file, 139 procedures, lexed
and parsed in 0.04 s.

Next in `self/`: (3) name resolution, against `oracle sema` (icont -u's
diagnostics), then the compiler; the parser's trees are icont's, so
the next step will want a tree of records, not strings: the string
form stays as the oracle's printer.

**Names resolved in Gcon (2026-12-04).** The parser became a library
too, `self/parser.icn`: `parse(src)` gives the declarations as records
(`procdecl`, `recorddecl`, `globaldecl`, `linkdecl`, `invocabledecl`),
expressions as `node(kind, op, kids, tok)` in icontok's terms, the
empty expression `&null`; `self/parse.icn` prints them, the oracle's
form only. A syntax error abandons the descent by co-expression: the
parse runs in one, and the error activates `&source` and is never
resumed, Icon's longjmp. `self/resolve.icn` is `src/sema.c`'s rules
(the same local kind twice redeclared, different kinds inconsistent;
procedures and records clashing across files; duplicate fields;
invalid keywords; Gcon's keywords, usets and `$"..."` without `link
gcon`; then, if the translator found nothing, the linker's undeclared
identifiers in the procedures reachable from main and the invocable
declarations). `self/sema.icn` prints them as `oracle sema` does; a
file is given as icont -E makes it where it needs the preprocessor
(`NAME=PATH`), so the lexer now honours `#line` as icont's
preprocessor reads it. The built-in names are ksets in
`self/builtins.icn`, generated from `src/builtin.inc` by
`self/builtins.sh` (`sema.sh` checks it is current). Lib/gcon's
modules are not resolved yet: a program that links is not comparable,
as for the C oracle. About 1,130 lines in all.

`self/tests/sema.sh`: icont -u's diagnostics in all 568 comparable
programs (438 diagnostics), the C oracle's count exactly, and the same
642 not comparable. Two more Icon traps, both mine to know better: a
list constructor fails if an element does (`[x, if c then e]` with no
`else`: the `If` node vanished; the corpus's trees found it), and a
generator passed as an argument is only its first result
(`commalist("identifier" | "string-literal")` took no strings; gcon's
own `link "x"` found it). Also: `global` and `link` are reserved, and
a record and a procedure share one namespace.

Correction: the "830" and "816" gcon sources of the two notes above
counted a stale copy of gcon's tree (26 November) inside Zed's ignored
grammar checkout, `editors/zed/grammars/gcon`. The scripts now skip it:
gcon's own sources are about 260 files, all agreeing.

**Order from here (Sean, 2026-12-04: agreed).** (1) The compiler in
Gcon, on the programs that link nothing, checked against the C
compiler's output: first the instructions, as `gcon dis` lists them,
then the encoder, byte for byte against `gcon build`. It is where the
unknowns are, and it tests early whether icont's tree shapes, which
`self/` copies, compile as well as gcon's own syntax tree does. (2)
The whole-program front end: linking along the search path, the
preprocessor (icont -E is a crutch of the tests), `lib/gcon`'s modules
and `module.name`. (3) The milestone: self-hosted Gcon compiles
`self/`, identical to the C's output; then the bootstrap questions get
their answers.

**The compiler in Gcon (2026-12-04).** `self/compiler.icn` is
`src/compile.c` transliterated, recursively, as the Go reference was
(an expression kind a procedure, which calls its parts'), with the
label resolution, `optimise` and `valuesubs` as they are; `self/dis.icn`
lists what it makes as `gcon dis` does, and `self/tests/compile.sh`
compares them: 673 programs of the corpus and gcon's own tree
identical, 130,619 instructions (those that link nothing and need no
preprocessing; `lib/gcon`'s modules wait for the linker). icont's tree
shapes did not compile as well as gcon's own tree: they lose three
things the compiler keeps, so `parser.icn` has three more nodes, which
`parse.icn` prints back as icont's: Paren (`(e)` has a position of its
own, which a line of code can carry), Brace (`{e}` is a block, with an
entry jump) and Index (`x[i, j]` is compiled as one operation, not as
`x[i][j]`). Every node carries its first token, from which the
instructions take their lines, and the resolver records what each
identifier token means. The bugs met on the way were Icon's, all of
them, and worth recording as the traps of writing in it: names (a
procedure is a global, so the compiler's `expr` was the parser's;
`seq`, `move` and `index` are built-ins; `fail`, `next`, `then`,
`local`, `to` and `invocable` are reserved, even as field names);
`aug := *o > 2 & ...`, which assigns `*o > 2` (`&` binds looser than
`:=`); `if c then 1` as an argument, which fails the call when `c`
fails; `(/d | /d[i])` backtracking into `d[i]` when `d` is null;
`c.op == "default"` when `op` is null (an error, not a failure);
`s[3:0]` failing on a short string, and with it the `write` around
it; `left(s, 16)` truncating where Go's `%-16s` pads; and resolving
labels in place, so that a later lookup read a code index as a label.

**The encoder in Gcon (2026-12-04).** `self/encoder.icn` is
`src/prog.c`'s `encode`, and `self/build.icn` writes what `encode`
makes behind `src/driver.c`'s shell header, as `gcon build` does;
`self/tests/build.sh` compares the two byte for byte over the same
programs as `compile.sh`: all 673 identical, 2,089,267 bytes. Gcon
needed nothing it lacks to do it: a real's IEEE bits are found by
halving and doubling, which are exact; large integers' bytes by
division; the CRC-32 with `iand`, `ixor` and `ishift`. One more trap:
`every s ||:= f(!L) | fail` fails the procedure after the last element,
since the alternative is tried once `f(!L)` has no more results. And
one finding about the C: `buildinfo` passes the version as `gcon`,
which `encode` drops, the key being the one it keeps for a program
that links gcon, so no built program records the version of the gcon
that built it. `build.sh` takes the information from the C's own
output, so it agrees either way.

**The front end in Gcon (2026-12-04).** `self/build.icn` builds a
program as `gcon build` does, src/driver.c's front end: each file
preprocessed (`self/preproc.icn`, ipp.c; the predefined symbols are
the build information's `predefined`, the include path `LPATH` then
the root's `incl` and `gincl`), parsed with the preprocessor's line
map, linked files found along `IPATH`, the root's `procs`, `gprocs`
and `lib/gcon` (the first candidate without a `main`, each file once
by absolute path), a file in a `lib/gcon` a module, then resolved,
compiled and encoded. Usets are decoded as lit.c decodes them (pieces
with an escaped flag, so that only a bare `..` is a range), their code
points sorted, merged and cut to the universe as prog.c's
`uset_addrunes`; the encoder sets the information's `gcon` and
`unicode` from the program, dropping the build's. `self/tests/build.sh`
now builds every file of the corpus the C builds, linking and
preprocessed ones and `lib/gcon` included: all byte-identical. Two
lessons: an absent list element is not null (`[c]` has no `[2]`, so
`/p[2]` fails: pieces carry an explicit `&null`); and Icon's one
namespace bit again (see the vet idea below): `build.icn`'s `global
errs` was the resolver's, the list `resolve` returns, so adding its
elements to it never ended; the test now limits each build
(`TIMEOUT`) and reports a killed one.

**Self-hosted (2026-12-04).** Gcon compiles itself: `self/build.icn`,
built by the C `gcon build` (stage 1), builds every program of `self/`
byte-identical with the C's (stage 2), and its own build of
`build.icn` builds `build.icn` again to the same 119,778 bytes (stage
3, the fixed point). `self/tests/bootstrap.sh` checks the three
stages; with `-corpus`, stage 2's build builds the whole corpus too
(`self/tests/build.sh` with `BUILD`). The self-hosted build takes
0.17 s for its own 4,020 lines, the C 0.01 s. Not yet in Gcon: the
rest of the `gcon` command (run, fmt, vet, lsp, doc, dis, help), which
moves to Gcon later (Sean: "a noble goal", and its speed will make us
look at the runtime again).

**Decision (Sean, 2026-12-04): the bootstrap is a ready-built
`build`.** Whoever can compile gcon-vm (C only) can run a committed,
built `build`, which then builds the Gcon toolchain from source.
Details (where it lives, when it is refreshed) wait for the work.

**Idea (Sean, 2026-12-04; settled by the decision below): `gcon vet` flags
a global declared in more than one file.** Icon has one namespace: a
program's linked files share every global, procedure and record name,
and two files that each declare `global errs` share one variable,
which is legal and silent. Writing `self/` met it four times: the
compiler's `expr`, `ident` and `casex` were the parser's; `collect`,
`seq` and `move` are built-ins; `section` and `operand` were taken;
and `build.icn`'s `global errs` was the resolver's, which `resolve`
returns, so that `every put(errs, !r[1])` walked a list as it grew it
and never ended (on programs with resolution errors only). The clashes
of procedures and records are errors already; a global declared in two
files is not, and is sometimes meant: so vet's warning, naming both
declarations, not an error. The resolver knows every declaration and
its file, so the check is cheap. The decision below settles it: in
`.gcn` files a global declared twice is an error; in `.icn` programs,
where it is how files share a variable, vet warns.

**Decision (Sean, 2026-12-04): `.gcn` files; names private by an
underscore, never qualified.** The suffix says the language: a `.icn`
file is exactly Icon 9.5, no line in it changing that (the Arizona
Principle, made stronger), and a `.gcn` file is Gcon throughout, its
features (usets, `$"..."`, `with`, ksets) without asking. `link gcon`
goes (kept a release with a warning); `link unicode` becomes an
ordinary library. Tools know the language from the name before
parsing: editors choose a grammar by extension, and `gcon lsp`, the
help and the resolver lose their per-file gating. A `.gcn` program
links `.icn` files (the IPL is Icon's library); a `.icn` links only
`.icn`, so that it means what icont makes of it.

Names in `.gcn` files follow the rule `lib/gcon` has now, extended to
every `.gcn` file: a name beginning with an underscore is private to
its file; every other name is public, and bare, Icon's one namespace,
shared with the main file and the `.icn` files linked. A file sees a
linked file's public globals without declaring them again, so in
`.gcn` a global declared in two files is an error, as a procedure
declared in two is already; the silent sharing that bit `self/`
(`global errs`) is caught when compiling. `.icn` keeps Icon's rules
(`global x` in two files is how Icon shares a variable, C's `extern`),
and `gcon vet` warns of it there. Vet also warns of a procedure that
replaces a built-in (`move`, `seq` in `self/`), which replaces it for
every file of the program, those that meant the built-in included.
Records stay as they are: `type(r)` is `"point"`.

Why not qualified names (considered 2026-12-04): Go's `m.name` (a
module per file; the resolver telling a module member from a field,
as Go's compiler does, hover saying which) and then `m::name`
(Unicon's `pkg::name`; `::` never occurs in Icon 9.5, where no
expression begins with `:`, and a single `:` is taken by slices and
case clauses: `s[m:p]`) were both worked through. Qualification
answers collisions between libraries that both export a name, a scale
Gcon is nowhere near; it costs ink on every use, and questions
(shadowing, `type(r)` as `"m::point"`, `proc("m::p")`, the main file
as a module) that the underscore rule never raises. Privacy without
qualification gives most of what modules are for at no cost on the
page (Sean: "we're moving away from the simplicity of Icon").
Qualified names can be added on top later, should two real libraries
collide, without changing what this rule defines.

Still to settle before building: `link m` finds `m.gcn` before `m.icn`
in each directory along `IPATH`, both there an error; the editors,
one grammar but two languages (Icon and Gcon); renaming `lib/gcon`
and `self/` to `.gcn` (the corpus and oracles stay `.icn`); whether
`lib/gcon`'s compiled names (`module.name`) stay as they are inside.

**Decision (Sean, 2026-12-04): Gcon links no `.icn` at all; what it
needs of the IPL is ported.** Icon 9.5 is icon95's (github.com/phonologus/icon95,
the divorce); Gcon reads only `.gcn`. `link m` finds `m.gcn` along the
path and nothing else; `$include` takes `.gcn` text too. This
supersedes the paragraph above that let a `.gcn` program link `.icn`
files, and settles its "still to settle" list: no search order between
`m.gcn` and `m.icn`, one language for the editors, `gcon lsp`, `gcon
fmt` and the help. Item 3 of the plan of 2026-12-04 (vet's warning of a
global declared in two `.icn` files) goes with it: in `.gcn` that is an
error. Vet's warning of a procedure replacing a built-in remains
(built 2026-12-05, at the declaration, for files that do not link it:
"gcon vet", above).

Graphics are essential (Sean), so the IPL's library that Gcon's
programs need is ported first: the 43 files of `doc/ipl-candidates.txt`
(32 gprocs: `wopen`, `dialog`, the vidgets, ...; 11 procs: `options`,
`strings`, `lists`, `io`, ...). Checked (2026-12-04) against what
differs in a `.gcn` file: `with` occurs only in strings; no global is
declared in two of them; none replaces a built-in; none uses `\[`
(and plain strings keep 9.5's meaning of it anyway); their links stay
within the set. So porting is renaming, but for two things:
`_Vbomb`, defined in `vstd` and called from 15 vidget files, is
private under the underscore rule and is renamed (`Vbomb`); and the
includes `vdefns.icn` (9 files) and `keysyms.icn` (`vtext`) from the
IPL's `gincl` become `.gcn` files in Gcon's library. The ported files
keep their headers and authors (the IPL is public domain), with a line
saying where they came from. The programs gcon ships (`vib`,
`colrbook`, `colrpick`, `fontpick`, `palette`, `wevents`, `xgamma`)
are ported the same way; `vib` then writes `.gcn` interface code. The
ported library sits in `lib/gcon`, every `.gcn` file a module under
the underscore rule, so `lib/gcon`'s special compiled names
(`module.name`) give way to it.

Order of work: (1) `.gcn` in the front end, gcon-vm and the editors;
(2) the port (renames, `_Vbomb`, the two includes); (3) the programs;
(4) `.icn` and `lib/ipl` leave gcon (with `cfuncs`). The port is checked
against icon95: the same vidget programs built by both draw the same
pictures. Open: how gcon's front end is tested once it reads only
`.gcn` (Icon's corpus is `.icn`): presented to it as Gcon (9.5 is
nearly a subset: `with` is reserved, a global declared twice an
error), or icont's oracle role passes to icon95 and gcon's tests are
its own recorded results.

**Step 1 built (2026-12-04): `.gcn` in the front end and the editors.**
A file is Gcon if and only if its name ends in `.gcn`
(`lex_gconfile`), and a program is in its main file's language: a
`.gcn` file links only `.gcn` files and a `.icn` file only `.icn` ones
(`findlink(name, ext, ...)`), so until step 4 the two languages live
side by side and never mix. `lib/gcon` holds `.gcn` files only, so a
`.icn` program cannot see it. Every Gcon program links
`lib/gcon/gcon.gcn` (`_stepfill`, which gcon-vm calls for user steps)
as `link gcon` once did, implicitly. `link gcon` and `link utf8` are
errors in either language ("link gcon is gone: Gcon source is a .gcn
file"). The resolver, `gcon lsp`'s semantic tokens and `gcon vet`
decide by the name, and the program's `unicode` information is no
longer written (gcon-vm still reads it, as `gcon`); gcon-vm needed no
other change. The 43 Gcon files of the tree (`self/`, the Unicode
tests and probes, `lib/gcon`) are `.gcn`, their `link gcon` lines
gone. The editors claim `.gcn` as the same language, the server
telling the two apart by name.

Transitional, until step 4 removes `.icn`: standard input to `gcon
fmt` is Icon 9.5's (it has no name); `gcon vet -icon95` stays,
reporting Gcon's additions in a `.gcn` file. The documentation's
examples, and the served Run, are `.gcn`: every Icon 9.5 example runs
unchanged as Gcon (doc.sh's checks), a first sign for the open
question above. `self/` follows the name rule: `lex(src, map, gcon)`
and `parse(src, map, gcon)` take the language (`gconlang(name)`), and
`dis.gcn` takes `lib/gcon/gcon.gcn` as a module after a `.gcn`
program, so `self/tests/compile.sh` now compares the 25 Gcon programs
it skipped while they said `link gcon` (uset constants listed by
`image`). The underscore rule and the error for a global declared in
two `.gcn` files are not built yet.

**Built (2026-12-04): names across `.gcn` files.** The two rules of
"`.gcn` files; names private by an underscore", for every `.gcn` file,
before the port (Sean). A procedure or global whose name begins with `_`
is private to its file: a file not a module gets a private scope
(`privscopes`: its base name less `.gcn`, made unique in the program
with `#2`, `#3`, ...), its private names live apart beside the
modules' (`sema_scope`) and compile as `scope._name`, so that the
runtime never confuses two files' `_helper`, and `proc("_helper")`
does not reach one, as with modules. Records are never private (a
record's name is its values' type). A name declared in two `.gcn`
files, a global among them, is an error at each declaration, naming
the other file by its base name (the place is the related one), so
that an editor shows it in whichever file is open: "declared in two
files, also in F: .gcn files share their globals without declaring
them again". It caught `self/`'s `vmfunctions`, declared in both
`builtins.gcn` and `compiler.gcn`. `.icn` keeps Icon 9.5's rules.
`self/` mirrors both (its resolver now also checks `global`
declarations, as the C does); `gcon doc` hides any `.gcn` file's
private names, as it did a module's. (The error for a name declared
in two files was undone on 2026-12-05: "Decision (Sean, 2026-12-05): a
global declared in two files is Icon's", below.)

**Framing (Sean, 2026-12-04).** Gcon is a dialect of Icon 9.5: if you
know Icon 9.5 you will feel right at home, but Gcon adds a few things
of its own to the language. The README, `doc/index.md`, the
introduction, the differences page and `gcon help icon95` open so.

**Decision (Sean, 2026-12-04): the editor extensions are Gcon's.** The
Zed and VS Code extensions are named "Gcon" (their ids were already
`gcon`), and claim only `.gcn` files, as the language Gcon (VS Code's
id `gcon`, settings under `[gcon]`; Zed's language "Gcon"); `.icn` files
are icon95's extensions' (the tree-sitter grammar's file types too).
So they no longer clash with icontools' or Unicon's extensions. The
TextMate scope stays `source.icon`, internal; the grammar still parses
Icon 9.5, which Gcon contains.

**Built (2026-12-04): `lib/gcon`'s files are ordinary `.gcn` files.**
Step 2's first part, as the plan above has it: a file of `lib/gcon` is
no longer a module whose names exist only where it is linked
(`module.name`). Its public procedures and globals are the program's,
as any linked file's (Icon's one namespace, so a program's own
`uupper` beside `link unicode` is an inconsistent redeclaration), and
its `_names` are private under the underscore rule, their scope its
module name (`sema_scope`, `privscopes`): gcon-vm still calls
`gcon._stepfill` by name. Records in a library file are allowed. The
test `ushadow` became `libnames`. `self/resolve.gcn` and
`compiler.gcn` follow.

**Built (2026-12-04): step 2, the port.** The IPL's 43 files of
`doc/ipl-candidates.txt` are `.gcn` files of Gcon's library: the 11
procs in `lib/gcon`, the 32 gprocs in `lib/gcon/gprocs`, and the
includes `vdefns.gcn` and `keysyms.gcn` (as `tools/ipl/patch.sh` left
it) in `lib/gcon/gincl`. The graphics files have directories of their
own so that `-nographics` leaves them off the search paths, as it
leaves the IPL's gprocs and gincl (`cfg_libpath`, `cfg_includepath`;
`gcon lsp` and `self/build.gcn` the same). Each file keeps its authors'
header, with a block saying it is Gcon's port of which IPL file; the
changes are `File:` and `See also:`/`Includes:` names, the includes'
names, and `_Vbomb` as `Vbomb`. The port was a one-off: from now on
these are Gcon's own sources, edited in place (no update script).
Checked by `vm/tests/port.sh`: vib's busy-box (every kind of vidget,
values set through the vidget procedures, bevel, color and gpxop
drawing) on a hidden canvas, a checksum of every 16 rows of pixels,
and a sample of every procs file, each run as `.gcn` on gcon and as
`.icn` on icon95 with Arizona's IPL: identical, and recorded. The
reference's completeness check (`doc.sh`) covers only Gcon's own files
in `lib/gcon`; the port is documented by its header comments, which
`gcon doc` still shows from `lib/ipl` until step 4.

**Built (2026-12-04): step 3, the programs.** The programs gcon ships
(`colrbook`, `colrpick`, `fontpick`, `palette`, `wevents`, `xgamma`,
and vib's 16 files) are ported to Gcon in `progs` (`progs/vib`), as
the library was: headers kept with a note of origin, `.gcn` names for
the files and includes. `build.sh` builds them from there. vib writes
Gcon: new files are `app<n>.gcn`, a name without an extension gets
`.gcn`, and its prototype is `vibproto.gcn`, built by `gcon build`
(Arizona's `icont -s -o`, which a Gcon installation lacks; icon95's
vib still runs `icont`). Checked by `arizona.sh`, which now runs each
port under gcon beside the IPL file it came from (its header names
it, from `../icon/ipl`) under Arizona's iconx: the same output and
status; and by `window.sh`'s vib test: vib opens the busy-box's
interface without `ui_atts`, saves it and quits by keys (meta-s,
meta-q), and the file it wrote, geometry left out (each server's fonts
size labels), is recorded. icon95's vib wrote the same file byte for
byte; the prototype was built and run by hand.

**Built (2026-12-04): step 4, Gcon reads only `.gcn`.** A file not
named `.gcn` is refused by `gcon build`, `run`, `fmt`, `vet` and `doc`
("PATH: not a Gcon file: Gcon reads .gcn files (Icon 9.5 source is
icon95's)"); `gcon lsp` reads any document as Gcon and adds that
diagnostic at its start; standard input to `gcon fmt` is Gcon.
`self/` the same (`gconlang` fails for any other name; `build.gcn`
refuses). `lib/ipl`, `tools/ipl`, `tools/iplclosure.sh` and
`doc/ipl-candidates.txt` are gone: a root is a directory with
`lib/gcon` (`root_is`), and the search paths are `IPATH` or `LPATH`
then Gcon's library. The IPL's C functions went with them
(`lib/libcfunc.so`, `vm/tests/cfuncs.sh`, gcon-vm's addition of the
root's `lib` to `FPATH`, and the port of `cfunc`, which only loaded
them: 42 ported files remain); `loadfunc` stays, as Icon 9.5's built-in
(`experiments/tk` uses it). `gcon doc ipl` shows the ported files,
each named by the IPL file its header names (`ipl/procs/strings`), so
the pages keep their names; the candidates' marks are gone.

The open question above, how the front end is tested once it reads
only `.gcn`, is settled the first way (Claude, 2026-12-04): Icon's
corpus is presented as Gcon (`tools/asgcn.sh`: `FILE.icn` copied as
`FILE.gcn`, its `$include`s renamed, the `.icn` kept beside it as
data; `-names` renames file names in recorded output), and icont and
iconx stay the oracles. Two differences of Gcon's are set aside where
they show, each named: a global declared in two files is an error
(`src/tests/sema/link2`; `igrep` in `expected.sh`), and Gcon's built-in
functions are names, so icont's "undeclared identifier" for one is not
gcon's (`idolboot`'s `prefix`); `oracle.sh` and `self/tests/sema.sh`
drop those messages. The oracle's own probes (`src/tests/sema`,
`compile`, `pp`) stay `.icn`, icont's inputs, and are presented as Gcon
wherever gcon reads them. Every other test reads `.gcn`: the probes of
`fmt`, `vet`, `lsp`, `doc` and `lit`, `self/tests/lex`, the
experiments; `tools/iconx/expect.sh` records a `.gcn` program from
iconx as `.icn`. Icon's `cfuncs` and `extlvals` tests no longer pass
(86 of 89), and vet's corpus lost two programs' findings (`strpsgml`,
`gramanal`: they link IPL files Gcon does not port).

`self/`'s resolver reported a global declared in two files as the
translator's error, where the C relates it to the other declaration and
so reports it as the linker's; the translator's error hid the linker's
other diagnostics (`self/tests/sema.sh` on `link2`, now presented to
it). It now does as the C.

**Built (2026-12-04): the 9.5 mode culled.** With every file Gcon,
what decided between the two languages went: the lexer's and parser's
`gcon` flag (`with` is always reserved), `SemaFile`'s `gcon`,
`sema_links` and the link names it read, `builtin_module`, the
resolver's "needs a .gcn file" diagnostics, vet's findings for a Gcon
built-in called where it was no name, `docext` in the language server,
the extension parameter of the driver's `findlink`, and `self/`'s the
same. Gcon's built-ins are names in every file, so the decision above
("At run time, `proc` and string invocation find the five functions
only in a program some file of which links unicode") is moot: gcon-vm
no longer hides them (`hidden` in `builtins.c` is gone), and a built
program's information no longer carries the marker `gcon: 1` it was
for. The key `gcon` now holds Gcon's version, as `buildinfo` always
gave it and `encode` used to overwrite. `gcon vet -icon95` stays.

**Built (2026-12-05): `gcon cvt`.** As planned above (Sean: near the
top of the list), `src/cvt.c`: Icon 9.5 source to Gcon, as edits to
the original text, everything else kept byte for byte. The files named
(and the `.icn` files of directories named) are read as one set, as
Icon 9.5 (`syn_parse_icon`, `lex_tokenize_icon`: `with` an identifier,
the only lexical difference, since Gcon's `"..."` and `'...'` decode as
9.5's, `\[` included), with the `.gcn` files of Gcon's library they
link; a file of the set is one program with what it links,
transitively, and a name in a file is judged by every program the file
is in. A link resolves as Gcon will resolve it once converted: the
file's own directory, then a file of the set by name (the least deep,
so that `ipl/procs` comes before a package's copy; a tie reported),
then the library path. Changed: `with` renamed `with_`; an undeclared
identifier named as one of Gcon's built-ins (Icon's local) declared
`local` in its procedure; a procedure or global named `_x` that files
of one program share renamed `x` (in their comments too);
(a global declared in a file and in one it links was removed from the
linking file until the decision below);
`.icn` in `$include` and in comments naming a file converted or of the
library (`File:`, `Includes:`, `See also:`). Reported, not changed:
links and includes to nothing converted or in the library (convert it
too); (until the decision below, a global declared in two files a
program links, neither linking the other, and a file declaring names
`$include`d by two files of a program); a declaration replacing a
built-in (as in Icon); and
`_X_WINDOW_SYSTEM`, never defined in Gcon: the IPL's port kept it where
it chooses X's font names (`viface`) and changed `keysyms` by hand, so
mapping it to `_GCON_GRAPHICS` would be a guess. A file that does not
parse whole (an include fragment, or `$ifdef` branches read together)
is converted by its tokens only, and reported. New names avoid every
identifier of the programs a renaming touches (`x`, else `x_`, ...).
Exit status 1 if anything was reported for a person, 2 on errors;
`-n` writes nothing, `-o dir` writes elsewhere, `-f` overwrites.

Checked by `src/tests/cvt.sh`: golden cases (`src/tests/cvt/NAME/`,
each a set; `-update`), the command line, the whole IPL converted
under the sanitizers, the 42 files `lib/gcon` ported by hand coming out
as the port has them (but its provenance blocks and the keysyms
decision), and `CVT=1 vm/tests/expected.sh`: Icon's tests and the IPL's
programs converted by cvt, against their recordings: 317 pass, as
presented by `asgcn.sh`. Of the IPL's programs 535 build converted,
522 presented as before, none lost: the 13 gained are programs a
global declared twice kept out (`igrep`, whose converted runs match
Arizona's iconx, the weaving package, `yahtz`, ...). Sean's phwbi
(`../icn`, two programs and their libraries): nothing reported, the one
change its `$include "keysyms.icn"`; the hand port in `../gcn` agrees,
but for edits that are not conversion.

**Decision (Sean, 2026-12-05): a global declared in two files is
Icon's.** The IPL's drawtree has each `draw_*.icn` `$include
"info.icn"`, its globals, so each file declares them again; Icon makes
them one variable, and the rule of "Built (2026-12-04): names across
`.gcn` files" (a global declared in one file only, an error otherwise)
rejected the program. As `link` stays transitive, Gcon keeps Icon's
semantics: a `global` may share its name with anything, in any files
(`globaldeclname` in `src/sema.c` and `self/resolve.gcn`), and the
error is gone. What the rule caught that was worth catching, two files
sharing a global without knowing of each other, is `gcon vet`'s: a
global a file declares that another file of the program declares too
(global, procedure or record), neither file linking the other
(transitively), is reported at each, unless the two are one
declaration of a file both `$include` (the preprocessor's map gives
the same source file). The driver keeps the program's link edges for
it (`Front`'s `linkfrom`/`linkto`). The language server does not make
the check: a document's program is what it links, so its own
declaration always reaches the other. In the IPL it finds what was
accidental: `drawlab`, `fstars` and `rstars` each with its own `size`
(`fstarlab`, `rstarlab`), and `navitrix`'s global `directory`, which
in `seqdraft` overwrites `io`'s procedure `directory`; drawtree builds
and is quiet. `gcon cvt` no longer removes declarations or reports
them. The underscore rule stays: `_x` is private to its file.
`igrep`, kept out by the rule, is recorded again (its run iconx's).

**Decision (Sean, 2026-12-05): a native back end through C.** C is the
red line ("Next (Sean, 2026-12-05)", above): the display servers need a
C compiler already, so a native Gcon program is C that the system's
compiler builds, linked with gcon-vm's runtime. LLVM IR is out of scope.
Three choices, all Sean's:

1. **From gcon's VM code, not the syntax tree.** The C is generated
   from what the compiler already makes (as icnc works from icont's
   ucode), so every program runs both ways and gcon-vm is the oracle:
   `programs.sh`, `conformance.sh`, `expected.sh`, `bmark.sh` and
   `shootout.sh` become differential tests at no cost. Optimisation
   over the tree (iconc's type inference) can come later, on the same
   generator, if it is ever worth it.
2. **Stackless: a C function per procedure, frames on the heap.** As
   gcon-vm and icnc are: a procedure's frame is gcon-vm's `Frame`, its
   `pc` where it resumes, and the procedure a C function that runs from
   there until it calls, returns, suspends or fails, giving the frame to
   run next to a driver loop (`while (f) f = f->proc->native(f)`). The C
   stack never grows with Icon's, so co-expressions stay a switch of
   frame chains, the collector precise (no roots on the C stack), and
   recursion bounded by memory alone. Not iconc's way (suspension as C
   calls, co-expressions on stacks switched by per-platform assembly:
   over the red line), and not one C function for the whole program
   (fastest, but compilers handle tens of thousands of labels in one
   function badly). Guaranteed tail calls (clang's `musttail`, GCC 15's)
   would beat the driver loop but are not standard C: the loop is the
   portable form, a tail call a possible refinement where the compiler
   has one.
3. **The generator is Gcon, in `self/`, with no C twin.** The first
   part of the toolchain written in Gcon alone: its check is running
   what it makes, not a C reference.

`gcon build -native`, when it exists, runs `$CC`; the default stays the
built program for gcon-vm, so building never needs a compiler. A
native program is one executable file.

What it can buy is measured already: gcon-jit's copy and patch (gcon-vm's
handlers laid end to end, no dispatch) made loop- and call-bound
programs about twice trunk's speed (phwbi 2.13, binarytrees 1.98, fib
2.26, spectralnorm 1.93), and left programs bound by strings, tables,
large integers and I/O where they were (concord, deal, knucleotide,
revcomp, pidigits 0.98-1.03): their time is the runtime's. C should do
a little better than stencils (the compiler allocates registers within
a procedure and folds constants), and the census's monomorphism (100%
of executions at one-signature sites in 14 of 16 programs) allows typed
fast paths later. Expect about twice and more on half the programs,
nothing on the rest.

**The spike (planned).** A measured experiment, on a branch `native`
of gcon, not merged until Sean decides from its figures.

- *The runtime as a library.* `vm/src` but `main.c`, built as
  `libgcon-vm.a` by a script of the branch (not `build.sh` yet), with a
  header for generated code: the loop's handlers as functions (or
  `static inline` where small: moves, gotos, the integer fast paths), so
  that a generated procedure does what `loop` does for each instruction
  and nothing else. The interpreter itself stays as it is.
- *The program's data stays gcon-vm's.* The native executable embeds
  the encoded program (the bytes `gcon build` writes) and loads it
  with `load.c` as gcon-vm does: constants, records, globals, builtins,
  the line tables, tracing and `&file`/`&line` all as now. Only each
  procedure's code is replaced, by its C function, attached by index
  after linking. Generated code stores `f->pc` before anything that can
  fail with an error, call or suspend, so run-time errors, tracebacks
  and `&line` are gcon-vm's.
- *The code.* Each of the 20 instructions as C, its labels (`l1`, `l2`)
  as C labels; `OpIGoto` and resumption as a `switch` on `f->pc` over
  the labels that can be resumed or jumped to indirectly; a call of a
  procedure returns its new frame to the driver; builtins are called
  as gcon-vm calls them. Run-time errors still `longjmp` to the driver,
  which converts or reports them as `run` does.
- *The generator.* `self/cgen.gcn`: the compiled program (from
  `compiler.gcn`, as `build.gcn` has it) to C; a main `self/native.gcn`,
  `build.gcn`'s front end then cgen, writing the C, which a script
  compiles with `$CC -O2` against the library.
- *Correctness first.* `programs.sh` and `expected.sh` run native
  against their recordings, and the benchmarks' outputs against their
  sums, before any timing; under ASan and UBSan too.
- *Measured.* fib, binarytrees, nbody, spectralnorm, queens and phwbi
  (loop- and call-bound), with concord and knucleotide as controls
  (expected unchanged); gcon-vm against native, best of several runs,
  beside gcon-jit's figures. If native does not clearly beat 1.5 times
  on the loop-bound programs, the spike stops and the reason is
  recorded here, as gcon-jit's was.
- Not in the spike: co-expressions beyond what the tests need,
  `loadfunc`, graphics (they link the same runtime, so they should
  work, but are not measured), and `gcon build -native` itself.

**The spike's results (branch `native`, 14e1c15; its design.md has
both rounds in full).** Correct throughout: `programs.sh` 133 of 133
and `expected.sh` 318 of 318 native, at `-O1` and under ASan and UBSan.
The first cut (every operator but small-integer arithmetic through a
`nat_` function) was not fast: 0.81 (nbody) to 1.59. The second round
inlined interp.c's `operint` paths (integers and reals, fields, list
subscripts, structure assignment). gcon-vm's time over native's, Apple
M5, best of three: nbody 2.16, mandelbrot 2.13, fannkuchredux 2.08,
queens 1.97, spectralnorm 1.96, phwbi 1.82, fasta 1.38, binarytrees
1.33, fib(35) 1.14; concord, deal, ipxref, rsg, knucleotide, pidigits,
revcomp, tgrlink and geddump 1.00 to 1.07. The stop rule was met.

**Stock-take (Claude, 2026-12-05).** What emitting C buys: about twice
on loop-bound programs, as gcon-jit's copy-and-patch did, from
portable C; nothing on strings, tables and large integers, where the
time is the runtime's, the same in both (and the byte paths already
beat iconx's: "Measured (2026-12-05): the steps under stress"); little
on calls (the driver's round trip, which the stackless design keeps);
and one self-contained executable. What it costs: build time (phwbi,
6246 lines: about 20 s native against 0.04 s, nearly all the C
compiler's, on 187,000 lines and 6.6 MB of C; the generator takes 1
s); size (4.3 MB against 289 KB); a toolchain, with its flags and
behaviours, at every native program's build; a second execution
engine for good (the `nat_` functions copy the loop's handlers, and
cgen's inline paths mirror `operint`: every change to an
instruction's semantics made and tested twice; already `collect()`'s
collection waits, natively, for the next backward jump or call); and
productising (the generator runs on the self-hosted front end, which
builds no `.icn`; a native leg in the suites, over 20 minutes
sanitized). The interpreter's portable wins from gcon-jit (quickening,
the tail-calling loop: 1.15 to 1.5 on loop programs) help every
program, need no toolchain, keep one engine, and narrow native's lead.

**Decision (Sean, 2026-12-05): the native back end is parked.** The
branch `native` stays, unmerged, as `predicates` does. If a real
workload ever needs loop speed: a generator reading built VM code,
over handlers shared with the interpreter. Sean's take-aways, the
next work:

- *Scavenge gcon-jit's portable wins* into gcon-vm (`gcon-jit`'s
  `jit/design.md`: quickening, the tail-calling loop; its stage 0
  profile), judged across all programs (the happy place's rule).
- *A self-contained binary from `gcon build`*, in place of the shell
  script that finds a gcon-vm: what the native executable showed is
  wanted, without a C compiler (gcon-vm with the program in it).

**Decision (Sean, 2026-12-05): Gcon builds Icon 9.5 through gcon
cvt.** `gcon build` and `gcon run` take `.icn` source again, whole
programs of Icon 9.5, by running `cvt` over them as a first pass,
behind the scenes. No `fmt`, `lsp` or `vet` for `.icn` (each refuses
it, naming `cvt`): Gcon is not a development environment for 9.5, but
it runs 9.5 automatically. And a sniff test for the language: a change
to Gcon that a simple, mechanical `cvt` rule cannot carry from 9.5 is
a step too far. "Builds `.icn` programs" first, before the native
spike's second round, to make testing and benchmarking easier.

**Built (2026-12-05).** `cvt_program` (`src/cvt.c`), called by
`front_end` (`src/driver.c`) for a `.icn` main file:

- *The program.* The main file, then the `.icn` files its files link
  and `$include`, transitively (`collect`), found as icont finds them:
  the name as given (the current directory), then by its last
  component in each directory of `IPATH`, a file declaring `main`
  passed over (`proglink`, as icont passes over a program never
  translated to ucode: codeobj's `link gener` must not take
  `progs/gener.icn`); includes on `LPATH`. A link not found as a
  `.icn` file finds Gcon's library, as a `.gcn` program's does; the
  driver's `findlink` searches `.icn` before `.gcn` for an Icon
  program. A `.gcn` program never links `.icn` (Claude's conservative
  reading; widen it if wanted).
- *In memory, every line kept.* Nothing is written; the converted
  texts are kept by absolute path, and the front end and the
  preprocessor (`PPOptions.source`, for `$include`) read them in place
  of the files. The `local` declaration cvt adds for a built-in's name
  goes on the line of the procedure's first token, never a line of its
  own; comments are left alone, and an `$include` of a `.icn` file of
  the program stays as written. Errors, `&file`, `&line`, `&progname`
  and tracebacks name the Icon source: a linked file is `name.icn` in
  the program, as a `.gcn` one is `name.gcn`.
- *Errors.* What cvt cannot decide is the build's error ("... (gcon
  cvt)"), but only once the front end has none of its own: a link to
  nothing and a syntax error are more basic, and reported as for Gcon.
  Two reports are not errors in a build: `_X_WINDOW_SYSTEM` (never
  defined: a program runs as on an Icon built without X11; Icon's own
  `features` and `prepro` test it), and a file not parsed whole (the
  build's parser reports it, with its line).
- *Tests.* `vm/tests/expected.sh` builds Icon's tests and the IPL's
  programs as they are, with Arizona's IPL on `IPATH`: 318 of 318; its
  14 recordings that name a source now name the `.icn` file (only the
  names changed: 198 lines each way); `CVT=1` still builds `cvt`'s
  written `.gcn` files, the names read back as `.icn`: 318 of 318.
  `conformance.sh` builds Icon's suite as it is: 86 of 89, as before,
  with no rename of `tracer`'s `&file`. `benchlib.sh` (so `bmark.sh`
  and `shootout.sh`), `bench.sh`, `strbench.sh` and `arizona.sh`
  build `.icn` directly; `asgcn.sh` stays for the tests of Gcon's own
  tools over Icon's corpus (fmt, lsp, vet, `self/`). `src/tests/cvt.sh`
  runs the cases of `src/tests/cvtbuild` (the conversions together,
  `&file` and an error's line; a link passing over a program; an
  included file; the errors' order; Gcon's library) and checks that
  nothing is written beside them. The skipped programs that still do
  not build link `cfunc`, gone by decision.

**Measured (2026-12-05): the steps under stress.** Sean: Gcon's usual
work is strings, and with `&graphemes` and user steps they should be
stress-tested and made fast where they can be. Unicode publishes
conformance tests, not stress tests; three more are used
(`deps/update.sh unicode` fetches them): `emoji-test.txt` (every
emoji sequence one grapheme, alone and all together:
`vm/tests/graphemes.sh`), and `WordBreakProperty.txt` with
`WordBreakTest.txt`, for a word step written in Gcon as a user's step
(`vm/tests/words.gcn`, UAX #29's rules WB1 to WB999; all 1944 lines at
once). A corpus of real text in many scripts (Unicode's UDHR project)
has no stated licence for its translations, and Unicode no longer
hosts it: `vm/tests/stepbench` holds a passage written for gcon in
eleven languages instead.

- `vm/tests/steps.sh`: the word step against `WordBreakTest.txt`; 65
  checks at the edges (a base with 10,000 marks, a 2,000-link ZWJ
  chain, runs of flags, a long mixed subject, steps nested 30 deep and
  suspended across generators, error 157 for sets of letters under
  segmenting steps, ksets and prefixes of a thousand words), linear in
  their size; seven user steps that are not segmentations, each its
  run-time error (205, 221 since 2026-12-13; 301 for a step that
  segments under itself).
  All passed as written, under ASan and UBSan too.
- `vm/tests/stepbench.sh`: nine kernels under `&bytes`, `&codepoints`,
  `&graphemes` and the word step on 13 texts. Finding a string's
  elements runs at about 640 MB/s for graphemes; with them found, the
  kernels cost what bytes do or less (fewer elements), but for
  `move(1)`, which measures each element afresh (1.6 to 1.8 times
  bytes' total). The word step fills at about 8 MB/s: Gcon code, three
  quarters of it the interpreter's loop.
- Found and fixed: a collection forgot every boundary array, so a long
  subject was re-segmented after each one (nine tenths of a grapheme
  subscripting loop that allocated); the cache now holds its strings
  weakly (`gc_survives`), as the collector moves nothing. `==` and
  `~==` compare lengths, then addresses, before bytes, as `===` now
  also does.
- The byte paths were already ahead of iconx's (`strbench.sh`: every
  kernel faster but `detab`, even), and the runtime-bound programs'
  profiles (concord, ipxref, rsg) are flat: the interpreter's loop
  first, then the scanning functions. Nothing cheap is left there:
  the happy place.
- Resolved: `collect()` counted (`&collections`, as iconx's would) but
  never ran the collector, though the reference says it collects; it
  now collects at the next safe point, and `&collections` counts every
  collection (Sean, 2026-12-05; "Implementation", the keywords).

**Parked (Sean, 2026-12-05): a self-contained binary from `gcon
build`.** The shell-script header works and nothing is broken. Found
before parking: gcon-vm (558 KB) with a program appended runs, on
macOS too, but fails the signature's strict validation (any change to
a signed Mach-O does, a reserved section filled in later as well);
`codesign -s -` (part of macOS) re-signs it, or gcon could write the
ad-hoc signature itself, as Go's linker does (`cmd/internal/codesign`:
SHA-256 of each 4 KB page and a header; SHA-256 is not libc's), with
`codesign -v` as its test. Ad hoc satisfies the local check, not
Gatekeeper's for a downloaded copy (a Developer ID and notarization,
as for gcon-vm itself). Open then: graphics (the display server is an
executable of its own: found from an installation, or carried and
unpacked), and whether the script form stays.

**Decision (Sean, 2026-12-05): `self/` is frozen, a workload, not a
compiler.** Gcon keeps one compiler, the C. Why (Claude's analysis,
agreed): nothing uses `self/`'s compiler (`gcon build`, `fmt`, `vet`,
`lsp`, `doc` and `cvt` all run on the C front end), so keeping it in
step doubled every language change for a second oracle; moving the
front end to Gcon instead would take the tools with it (about 7,800
lines of C over the front end's tree) and costs about 17 times the
time (0.17 s against 0.01 s for build.gcn's 4,020 lines; about 0.4 s
an edit for the language server on a vib-sized program, against 25
ms); and Gcon's language changes are mostly the runtime's (usets,
ksets, steps), C whatever the front end is in, and were made in the C
first every time. Self-hosting proved what it set out to (a real
program of 4,300 lines in Gcon; Icon's one namespace, met four times,
gave the underscore rule and two of vet's checks).

- The tag `self-hosted` (at 3f52dde, pushed) keeps it as it was:
  byte-identical with the C at three stages, and its six tests
  (`lex`, `parse`, `sema` against icont, `pp`, `compile`, `build`
  against the C), all passing there.
- `self/`'s programs and sources stay, unchanged: they are the
  workload's inputs as well as its program. `self/tests/workload.sh`
  builds them with today's gcon and runs lex, parse, pp, sema and dis
  over every file of the Icon tree (frozen: a read-only clone), `self/`
  and the lexer's probes, and build over `self/`'s mains against a
  frozen root (`self/tests/root`, `lib/gcon/gcon.gcn` as it was); what
  they print, and the fixed point, are checked against what they
  printed at the freeze (`self/tests/sums`, 166 sums), not against
  the C. It is a runtime test (a large program whose output must not
  change) and a benchmark (lex and parse over the IPL's procs, 46,141
  lines, about 0.34 s each; build of build.gcn 0.17 s).
- Gone: the tests against the C and icont, and `self/builtins.sh`
  (`builtins.gcn` is frozen). The decision of 2026-12-04, the
  bootstrap as a ready-built `build`, lapses: there is no Gcon
  compiler to bootstrap. The native back end's generator (branch
  `native`, parked) runs on the self-hosted front end; that branch
  keeps its own copy.
- Should the language change so that `self/` no longer compiles (a
  new reserved word it uses as a name), it is mended as any test
  program would be, and its sums recorded again if what it prints
  must change; it never follows the language otherwise.
- If self-hosting comes back as a goal, it is with a second engine
  (the native back end) that closes most of the 17 times.

**Decision (Sean, 2026-12-06): `&pid`, the process id.** Icon 9.5
has no way to know its own process id (Unicon adds only `getppid()`).
troff in Gcon needs it for `\n($$`, which documents use for names of
temporary files (V10's grap paper: `.sy grap ... >junk.\n($$`); it had
asked a shell for its `$PPID`. `&pid` is a keyword, not a function:
the value is the run's, constant, as `&host` and `&version` are.
gcon-vm's `k_pid` is POSIX `getpid()`; the keyword is Gcon's (the
keyword table's flag: hover, `gcon doc`, `vet -icon95`), so icon95
leaves it out. Test: `vm/tests/programs/pid.gcn` (an integer, constant,
the parent of a shell the program starts).

**Decision (Sean, 2026-12-07): `sha256`, in gcon-vm.** troff in Gcon
pins a job's fonts by their SHA-256 (its design.md, "The type case":
the case directory's `LOCK`, a hash per font file, checked whenever the case is
mounted), so hashing is on every job's path, a dozen or more fonts of
a megabyte or so each. Sean: a piece that crucial is onboarded, in C.
`sha256(s)` is the digest of the bytes of `s` as 64 lower-case hex
digits, as `shasum -a 256` writes it (a string, not raw bytes: what a
file records and a person compares). `vm/src/sha256.c` and `sha256.h`
are FIPS 180-4 in plain C11 and libc, nothing of gcon's, made to be
copied, as `wcwidth.c`; about 3 ms for a megabyte. The function is
Gcon's (the catalogue's flag: hover, `gcon doc`, `vet -icon95`), so
icon95 leaves it out. Test: `vm/tests/programs/sha256.gcn` (FIPS
180-4's vectors, lengths about the padding's edges, a million bytes,
against `shasum`).

**Proposed (Sean, 2026-12-12): Icon 9.5 back in Gcon's tree; the
IPL linkable from Gcon.** The divorce of 2026-12-04 (Icon 9.5 as
icon95, github.com/phonologus/icon95; Gcon reading only `.gcn`) made
every fix twice over: made in gcon, ported by hand to icon95 (with
rejected hunks to merge), tested, and released in both. Measured
(2026-12-12), icon95's C with its renames undone against gcon's:

| Part | Files | The same | Lines that differ |
|---|---|---|---|
| `graphics/` | 23, 23 | 22 | 2 |
| `vm/src` | 40, 31 | 10 | about 2,500 |
| `src` | 55, 52 | 10 | about 2,900 |

The display servers are one program kept twice. The VM differs by
icon95 v1.0.1's cull of Gcon's code that no 9.5 program reaches
(steps, usets, ksets, widths, `sha256`). The front end differs in
substance: gcon culled its 9.5 mode ("Built (2026-12-04): the 9.5
mode culled"), and icon95 kept it. Meanwhile the divorce's premise has
softened: since 2026-12-05 `gcon build` and `run` take a whole `.icn`
program through `cvt` ("Decision (Sean, 2026-12-05): Gcon builds Icon
9.5 through gcon cvt"), so Gcon already runs Icon 9.5.

The proposal: one repository, gcon's, for everything Gcon, Icon 9.5
included.

- **The file's suffix chooses the language,** as now, and nothing
  else does: `.gcn` is Gcon, `.icn` is Icon 9.5 exactly (icon95's
  front end, its 9.5 mode), each program's language its main file's.
  One command, `gcon`; no second command or personality (Sean,
  2026-12-12, agreeing with Claude's proposal).
- **A Gcon program may link the IPL's `.icn` files** (Sean, agreeing
  with Claude's lean): Arizona's IPL is vendored, as it is, in
  `lib/ipl` (icon95's copy: unmodified but `cfuncs/fpoll.c`, which its
  `NOTICE` names), with `cfuncs`. A `.icn` file linked from Gcon is
  converted by `cvt` on the way in, as a `.icn` program is now; once
  the front end has its 9.5 mode back, compiling each linked file by
  its own suffix's rules (no conversion, names and lines as written)
  is the alternative, to settle in stage 2. This reverses "Decision
  (Sean, 2026-12-04): Gcon links no `.icn` at all", which the decision
  of 2026-12-05 had already taken halfway.
- **The standard library becomes curation,** not porting: Gcon has
  the whole IPL to link, so `lib/gcon`'s 42 ported files retire as the
  standard library takes shape, a small, curated set of `.gcn` (doc
  `stdlib.md`). What Gcon fixed in its ports is kept there, not lost
  to the IPL's originals: `bevel.gcn` keeps no clones of windows, as
  `bevel.icn` does (2026-12-07).
- **One documentation tree.** The reference already tags its examples
  `icon`; Gcon's additions are marked as Gcon's (the catalogue's flag,
  as hover and `vet -icon95` read it), so a page can say which
  language each thing belongs to.
- **Two editor extensions, one repository:** Gcon's claims `.gcn`,
  an Icon 9.5 one `.icn`, one grammar (it reads both).

**Names (Sean, 2026-12-12).** Todd Proebsting recalled Ralph
Griswold's two conditions when he blessed Jcon: not to claim it
implemented Icon if it had an avoidable deviation from icont's
behaviour, and not to call it Icon. Gcon takes both as its rules:

1. Gcon never says it *is* Icon. It *runs Icon 9.5 programs*, and
   every deviation is listed (`doc/icon95.md`, its corners; iconx's
   bugs not followed, as the large-integer `iand`, `ior`, `ixor`); an
   avoidable deviation is a bug to fix.
2. Nothing Gcon ships is named Icon. The language is Icon 9.5; the
   implementation is Gcon. `azicon` was considered and dropped: it
   reads as "Arizona Icon", the reference implementation's own name,
   the strongest claim of identity there is. Sean has asked the
   mailing list whether a command `icon95` would offend; the suffix
   choosing the language, Gcon needs none (Sean, 2026-12-12).

`&version` becomes `Gcon v0.14.0 (Icon Language Version 9.5)` (Sean;
the version Gcon's own, as build.sh stamps it), for `.gcn` and `.icn`
programs alike: it says what Gcon runs, not what it is. The IPL's
`version()` (`procs/version.icn`) parses it as "9.", as it does
today's "Icon Version 9.5 (Gcon)" and even Arizona's "Icon Version
9.5.25a, ..." ("9.5.2"): it was written for 9.3's "Version 9.3.", so
nothing can depend on it, and it constrains nothing. Renames to
follow, once the names settle: `_ICON95_GRAPHICS`, `vet -icon95`, the
page `icon95.md` and help topic `icon95`, the Icon 9.5 editor
extension, `ICON95ROOT`.

**Plan, in stages** (each its own commit, the suites passing):

1. *The runtime.* gcon-vm runs icon95's tests unchanged: the
   conformance suite against iconx, `expected.sh`, the graphics
   suites, icon95's programs, from `.icn`. The servers need nothing.
   icon95's cull is not taken back into gcon: gcon-vm is a superset.
2. *The front end's 9.5 mode,* from icon95's `src/`: lexing, parsing
   and naming exactly as icont for `.icn` (`with` an identifier, a
   global declared twice allowed, `_` names public, no Gcon literals),
   `src/tests/oracle.sh` against icont over the corpus; `gcon run` of
   `.icn` through it instead of `cvt` (which stays a tool, Icon 9.5 to
   Gcon); then the linking rule (`cvt`, or each file by its suffix).
3. *The IPL,* vendored with `cfuncs` and `NOTICE`, on `IPATH` for
   `.icn` programs and for Gcon's links; the programs Arizona's
   `BuildBin` builds, built from it as icon95 does.
4. *The tools:* `fmt`, `lsp` and `vet` for `.icn` in its mode
   (icon95's), the two extensions, the one documentation tree.
5. *Closing icon95:* its repository archived with a notice pointing
   here; the mailing list told. Versions are Sean's.

Costs: the 9.5 mode back in the front end (icon95's code, merged, not
written afresh), and its tests; one suite run per language (as two
repositories need now). What it buys: each fix made, tested and
released once; Gcon with the whole IPL; and the standard library free
to be small.

**Stage 1 measured (2026-12-12): gcon-vm runs icon95's suites.** In a
copy of icon95's built tree, `icon95-vm` was a wrapper running gcon-vm
(icon95's variables copied to gcon's names: `ICON95GRAPHICS` to
`GCONGRAPHICS`, ...), and its front end wrote gcon's marker line
(`[gcon program follows]`; the format and its magic are otherwise the
same), as one front end will. icon95's suites, unchanged, through it
(the wrapper counted its calls, so nothing ran on icon95-vm):

| Suite | Result |
|---|---|
| `programs.sh` | 118 pass |
| `expected.sh` | 315 pass, 3 differ |
| `conformance.sh` | 85 of 89 (icon95-vm: 86), 3 differ |
| `nographics.sh`, `graphics.sh`, `cocoa.sh`, `window.sh`, `ref.sh`, `arizona.sh`, `x11.sh` | pass |
| `headless.sh` | pixels pass; its fallback cases are the wrapper's artefact (it runs gcon-vm from beside a full set of servers; gcon's own `headless.sh` checks the same fallback, and passes) |

What differs is all where an Icon 9.5 program can see Gcon, or the
cfuncs:

- `function()` generates Gcon's 15 built-ins too (`kset`, `prefix`,
  `sha256`, `uchar`, ... `uwidth`): `ipl/progs/ifncsgen`.
- `&features` says "Gcon graphics" (icon95-vm "icon95 graphics";
  `kwds`, in both suites: conformance.sh's one edit to `kwds.icn`
  tolerates icon95's name as an optional feature).
- The run-time error texts include Gcon's (127, 128, 156, 157, 158,
  220), which `ipl/progs/irunerr` lists by trying every number.
- `cfuncs` and `extlvals`: gcon-vm does not put the root's `lib` on
  `FPATH`, so `cfunc.icn` cannot find `libcfunc.so` (gcon has no
  cfuncs): stage 3's.

So the runtime needs to know a program's language: built from `.icn`,
it hides Gcon's built-ins from `function()` and `proc`, and Gcon's
error texts, and its `&features` and `&version` are those settled
under "Names" above. The built program can carry it (a build
information key), set by the front end; that belongs with stage 2.
Nothing else in gcon-vm differs for Icon 9.5's programs, its tests or
the IPL's.

**Built (2026-12-12): stage 2, the front end's 9.5 mode.** A file's
suffix chooses its language, at each step of the front end, and
`gcon build`/`run` of a `.icn` program no longer goes through `cvt`
(which stays the tool, Icon 9.5 to Gcon):

- *Lexing:* a `.icn` file (`lex_iconfile`) is read by
  `lex_tokenize_icon`: `with` an identifier, and Gcon's literals,
  `$'...'` and `$"..."`, not literals (`$` then a quote is icont's
  error).
- *Naming* (`sema.c`): a `.icn` file has no private scope (a name
  beginning `_` is as any other); Gcon's 15 functions (the catalogue's
  flag) are undeclared identifiers in it, so locals, and Gcon's 6
  keywords invalid, as icont finds them.
- *The linking rule,* settled: each file by its own suffix, not
  converted on the way in, its names and lines as written. A Gcon
  program's `link name` finds `name.gcn` (current directory, `IPATH`,
  Gcon's library) and then `name.icn` in the same places; an Icon 9.5
  program `name.icn` first, as icont, then `name.gcn`, as before. This
  reverses "Decision (Sean, 2026-12-04): Gcon links no `.icn` at all".
  A `.gcn` file's `_x` stays private to it, a `.icn` file's is public:
  the two are different variables (`vm/tests/programs/linkicn.gcn`).
- *The program's language* is recorded in its build information,
  `language: Icon 9.5`, for a `.icn` main file (a Gcon program, or one
  built earlier, has none). gcon-vm (`iconprogram`) then shows it
  nothing of Gcon's: `function()` and string invocation find none of
  Gcon's 15 functions (`Builtin.gcon`), and Gcon's errors (127, 128,
  156 to 158, 220) have no text. `ipl/progs/ifncsgen` and `irunerr`
  now run byte for byte as icon95's recordings (accepted, `ACCEPTED`).
  `&features` and `&version` wait on the names.
- *The oracle:* `oracle.c` reads a `.icn` file as Icon 9.5, and
  `oracle.sh` lost its allowance for Gcon's built-ins (icont's
  "undeclared identifier" for them was filtered out): no differences,
  over the corpus and two new programs (`src/tests/sema/gconnames.icn`,
  `with` and Gcon's names in 9.5; `sema/private`, `_` names shared
  across files and clashing, as icont): 570 programs, 443 diagnostics.

With it (Sean, 2026-12-12): the old uset literal `u'...'`, kept since
`$'...'` replaced it so as to name the new form in its error, is gone:
`u'x'` is `u` then a cset, a syntax error, in Gcon as in Icon 9.5 (a
note for the release). And `src/tests/cvt.sh`'s check of the port
against `cvt` failed for `bevel.gcn`, changed by hand on 2026-12-07 (no
cache of clones), unnoticed where `../icon` is absent (the check
skips): the check now passes over it, as over keysyms' and vtext's.

**Names, Todd's notes (mailing list, 2026-12-12).** Todd Proebsting,
speaking for himself, not for Ralph: he never names an Icon derivative
beginning "Icon", to keep his promise to Ralph, and would rather no
one did. There is one Icon, defined by its legacy implementation
(where the book and icont differ, icont rules: `[()]` is `[]` under
icont, though the book implies `[&null]`; gcon agrees with icont, in
both languages, since v0.13.0). A language that adds to Icon, Unicode
say, is a new language and wants a new name; "Icon with Unicode
extensions" describes it well, "Unicode Icon" goes too far. Calling
the Icon part "Icon95" he finds redundant and confusing, though
informal names ("Icon 9.5", "classic Icon", "Arizona Icon") are fine
for avoiding confusion, and a flag such as `--icon95` is fine, being a
flag. And a story: he proposed to Ralph an exclusive alternation for
Jcon, `e1 ~| e2` (all of e1's values if it produces any, else all of
e2's); Ralph said there would be no more additions to Icon, and that
his support for Jcon as an implementation of Icon would cool if it
diverged. Todd now thinks Ralph right: no one need ask "which Icon?"
about semantics.

This fits what Gcon already is: a language of its own name, which
runs Icon, by suffix, exactly. Proposed (Claude, for Sean), to follow:

- "icon95" goes as a *name*, everywhere it names something: the
  language is Icon, its version 9.5 (as `&version` will say, `Icon
  Language Version 9.5`); `gcon vet -icon95` becomes `-icon`; the help
  topic `icon95` and page `icon95.md` ("Differences from Icon 9.5")
  become `icon`; `_ICON95_GRAPHICS` leaves with icon95's repository.
- In prose, "Icon 9.5" where the version matters, else "Icon"; never
  "Gcon is Icon" nor "Icon with ..." as a name. "A dialect of Icon
  9.5" (Sean's framing) stays: it says where Gcon comes from, not what
  it is called.
- The `.icn` editor extension: it serves Icon itself, not a
  derivative, so "Icon" in its name describes, not claims; its
  publisher is Gcon's, and its description says Gcon's tools serve it.
- icon95's closing notice (stage 5) says Icon programs now run on Gcon,
  as `.icn` files, exactly.

**Built (2026-12-12): stage 3, the IPL vendored.** `lib/ipl` is what
icon95 shipped of the IPL (procs, gprocs, incl, gincl; gprogs and
gpacks/vib, the programs Arizona's BuildBin builds; cfuncs), copied
from `../icon` by `tools/ipl/update.sh` (icon95's) with `UPSTREAM`
(the commit, each file's SHA-256), and changed only by
`tools/ipl/patch.sh`: the key names under `_X_KEYSYMS` for
`_GCON_GRAPHICS`, vib's prototypes by `gcon build`, and fpoll.c on
Haiku (icon95 made that one by hand; here it is a patch, three lines,
each marked "gcon:"). `NOTICE` names the changes and carries
cardbits.icn's notices, as icon95's did.

- `tools/ipl/check.sh`, run by `build.sh`, fails the build where a
  file differs from `UPSTREAM` and is not listed as patched. It would
  have caught what it found at once in icon95: the divorce's renaming
  had made the IPL's `GconjPDCO` (generalized conjunction) and
  `Gconj_` into `icon95jPDCO` and `icon95j_` (icon95 ebd0900, with the
  same check).
- The search paths: `lib/ipl/procs` and `gprocs` after `lib/gcon` and
  its `gprocs` (`cfg_libpath`), `lib/ipl/incl` and `gincl` after
  `lib/gcon/gincl`, the g directories not with `-nographics`. The
  order of languages (stage 2's `findlink`) does the rest: an Icon 9.5
  program links the IPL's `graphics.icn` and never Gcon's port; a Gcon
  program the port, and the IPL's file only where no port exists.
- The C functions: `build.sh` builds `lib/ipl/cfuncs` into
  `lib/libcfunc.so` (icon95's way), and gcon-vm adds the root's `lib`
  to `FPATH` (`fpath_root`, icon95's), where `cfunc.icn` finds it:
  `cfuncs` and `extlvals` now pass the conformance suite (88 of 89; the
  89th, `ilib`, seeds `&random` from the clock, vm/design/design.md).
- `bin/colrbook` ... `bin/vib` are still built from `progs`, Gcon's
  ports (vib writing `.gcn`); the IPL's sources in `lib/ipl/gprogs` and
  `gpacks/vib` build as they are, as Icon (vib writing `.icn`), for
  whoever wants them. Which the root's `bin` holds is Sean's to say.
- `vm/tests/expected.sh` under `CVT`: a program converted to Gcon shows
  Gcon's functions and errors, so `ifncsgen` and `irunerr` keep their
  Gcon runs as `NAME.gcn.out`, compared under `CVT` (stage 2's commit
  left `cvt.sh` failing on them: its run came before the acceptance).

**Proposed (Sean, 2026-12-12): `./build.sh --gicon`, the pure Icon
build.** Carl asked the list that icon95 not be retired: it is Icon,
identically, a carrying forward of it, and fixing bugs does not change
the language; Todd would drop the name (above). Sean's answer to both:
one source, two builds. `./build.sh` builds Gcon as now, both
languages by suffix (Gcon and Icon, Jekyll and Hyde), the default;
`./build.sh --gicon` builds from the same checkout a root that is an
implementation of Icon 9.5 and nothing else, for whoever wants an
alternative reference implementation of Icon. It replaces stage 5's
closing of icon95 with a configuration, and option 2 of the reply to
Carl (an exported pure-Icon tree) with no second tree at all: nothing
is copied or renamed (the renaming that damaged icon95's `pdco.icn`
cannot happen), one version, one test run of both.

What `--gicon` changes, all of it in the build or behind one switch
(the C's `GCON_ICON`, defined by `build.sh --gicon`), none of it in the
language or the runtime:

- *The runtime:* nothing. gcon-vm runs icon95's suites (stage 1) and
  shows an Icon program nothing of Gcon's (stage 2's `iconprogram`), so
  the `--gicon` root has the same gcon-vm; icon95's cull of Gcon's code
  stays untaken (the code is unreachable from a `.icn` program).
- *The front end:* the command reads only `.icn` files: a `.gcn`
  file is "not a source file"; the messages name Icon alone; the
  commands that exist only for Gcon go (`cvt`; `vet -icon95`, which
  `vet` of a `.icn` file makes moot).
- *The library:* the search paths leave out `lib/gcon` (and its
  `gprocs`, `gincl`): links find `IPATH` and then `lib/ipl` only, as
  under icont, and no program links `gcon.gcn`. So a program gets the
  IPL's own files, Arizona's `bevel.icn` and not Gcon's changed port,
  as a purist would want; `lib/gcon` is not installed.
- *bin:* `colrbook` ... `vib` built from `lib/ipl` (gprogs, gpacks/vib),
  vib writing `.icn` and building its prototypes with the command
  (patch.sh's BUILDPROTO), not from `progs`.
- *Documentation:* the Icon pages only. The reference's entries already
  mark Gcon's (the catalogue's flag; "Gcon:" notes); each page of
  `doc/` gets a marker (Gcon's, Icon's, or both), `gcon doc -build`
  leaving Gcon's out under `--gicon`, as `gcon help` its Gcon pages and
  paragraphs (`src/help/*.txt`, split or marked the same way).
- *The tools:* `fmt`, `lsp` and `vet` for `.icn` (stage 4 builds them
  for both builds); the Icon editor extension serves either root.
- *Tests:* icon95's suites move into gcon (its programs, expected and
  conformance runs as Icon, already gcon's own for `.icn`; its doc,
  help and fmt goldens for the `--gicon` root), and a script builds a
  `--gicon` root into a scratch directory and runs them there, as
  `vmbuilds.sh` runs its builds: without it the pure build drifts.

To decide (Sean):

1. The command's name in a `--gicon` root: `gcon` (one command, as
   decided; `&version` already says "Gcon v... (Icon Language Version
   9.5)") or `icon95` (Carl's view; the one point where Carl's and
   Todd's views part). Whichever, one source of version: build.sh's.
2. `&features` in the `--gicon` root: "Gcon graphics" (the
   implementation's feature, as "X Windows" was iconx's) or a name of
   its own; `_GCON_GRAPHICS` likewise.
3. icon95's repository: archived with a notice that the pure Icon
   build is now `./build.sh --gicon` in gcon (and the list told), once
   that build and its tests exist.

The stages after 3 become: 4, the tools for `.icn` (as before); 5, the
`--gicon` build and its test run; 6, icon95 closed by that notice.
Versions are Sean's.

**Decided (Sean, 2026-12-12): the `--gicon` root's command is
`gicon`; `&features` is the same in both builds.** This settles the
first two questions of the `--gicon` plan above (the third, icon95's
repository, stays stage 6's).

- *The name.* `gicon` does not begin with "Icon" (Todd's line, after
  Ralph's wish), the g- ties it to Gcon, and it names an implementation
  of Icon exactly, not a variant, as Jcon names one without saying
  Icon. Sean is asking Todd on the list before it is built. (GLib has
  a type `GIcon`, not a command: searches will meet it, nothing
  collides.)
- *`&version`* names the implementation, so it follows the build:
  `gicon vX.Y.Z (Icon Language Version 9.5)` in a `--gicon` root,
  `Gcon vX.Y.Z (Icon Language Version 9.5)` in the default one; the
  language part is the same, and the version build.sh's, one for both.
- *`&features` and the predefined symbol* stay "Gcon graphics" and
  `_GCON_GRAPHICS` in both builds: they name the graphics system, as
  iconx's "X Windows" named its window system, and both builds draw
  with the same display servers. Otherwise the IPL's patches
  (`keysyms.icn`, `vtext.icn`) would test two symbols, the conformance
  suite's edit to `kwds.icn` would need two cases, and a program testing
  `$ifdef _GCON_GRAPHICS` would behave by which root built it: the
  "which Icon?" question Ralph wanted gone.

**Built (2026-12-12): stage 4a, the tools read `.icn` as Icon 9.5.**
`gcon fmt`, `gcon vet` and `gcon lsp` take a `.icn` file in the front
end's 9.5 mode, as `gcon build` does (stage 2): lexed and parsed by
`lex_tokenize_icon` and `syn_parse_icon`, named with no private `_`
scope and none of Gcon's 15 functions or 6 keywords.

- *fmt* formats `.gcn` and `.icn` (a directory's both); standard input
  is Gcon, having no name. The formatter's re-lexing (would two tokens
  merge?) is the file's language's: in Icon `with` is an identifier.
- *vet* vets `.icn` (it refused them). Of a `.icn` file it leaves out
  the checks of Gcon's own features: `\u` in a string (Icon has no
  `\[hex]` to suggest), Gcon's library procedures called without their
  link, `link utf8`/`link gcon` as gone; and a procedure named as one of
  Gcon's built-ins replaces nothing in a `.icn` file that uses the name.
  The checks of Icon's run-time errors (102, 106, 207, ...) are made
  as of a `.gcn` file. `-icon95` is unchanged (it is for `.gcn` files
  meant for Arizona Icon too; its rename waits on the names).
- *lsp* reads a `.icn` document as Icon: links and includes found in
  the document's language first and then the other, with `lib/ipl`'s
  directories; the program's other files those of the same language;
  formatting and rename's lexing Icon's; hover's code blocks
  ` ```icon `; completion without `with` and Gcon's functions and
  keywords.
- *Tests:* `fmt.sh`, `vet.sh` and `lsp.sh` read Icon's corpus (the
  Icon tree, `../icn`, the oracle's probes) as `.icn` files, as they
  are, in place of `tools/asgcn.sh`'s `.gcn` copies; `fmt.sh` keeps
  goldens for the repository's `.icn` files (seven record a refusal,
  the deliberately broken `pp` and `cvt` inputs, as in icon95); the
  sessions on `sema`'s `.icn` probes are recorded under their own
  names, differing from the `.gcn` ones only as above; new: `lsp.sh`'s
  session on `gconnames.icn`, `vet.sh`'s probe `iconfile.icn`. vet's
  corpus golden gains five findings, all real, from programs now linking
  the IPL's own files (`lib/ipl`, stage 3): `strpsgml.icn` declares
  `readtbl` and `stripunb` local, hiding the procedures it links (106);
  `ged.icn`, `pfd2ill.icn` and `unravel.icn` name globals `Font`, `name`
  and `log`, replacing built-ins that files they link use.
- *Left:* stage 4b, the Icon editor extension (icon95's `editors/`,
  beside Gcon's; one grammar or two is its question: a tree-sitter
  grammar cannot see the suffix, and `with` is a name in Icon). The one
  documentation tree's page markers are the `--gicon` build's (stage 5):
  until then every page serves both languages, as now.

**Built (2026-12-12): stage 4b, one extension, two languages (Sean).**
Each editor extension keeps its name, Gcon, and serves two languages
on one grammar and one server: Gcon for `.gcn` and Icon for `.icn`.
tree-sitter-gcon already reads Icon (`with` is aliased to an identifier
where it is one), so no second grammar.

- *Zed:* `languages/gcon` (renamed from `languages/icon`, which was
  Gcon's) and `languages/icon` (name "Icon", `icn`), whose queries are
  Gcon's, file for file (`test.sh` checks it; `gen.sh` writes both);
  the server serves both, `language_ids` `gcon` and `icon`.
- *VS Code:* languages `gcon` (`.gcn`) and `icon` (`.icn`), each its
  TextMate grammar from `gen-grammar.js`: `source.gcon`, and
  `source.icon`, Gcon's without `$"..."` and `$'...'`; format on save and
  3-space tabs for both; the client serves `icon` documents only as
  files (the server picks the language by suffix: an untitled document
  would be read as Gcon). Tests: the grammar's token scopes under both,
  and Icon's literals; an integration suite on `plain.icn` (`with` and
  `uchar` names, vet's 102 still found).
- `tree-sitter-gcon/failing.txt` gains `lib/ipl`'s three files that
  fail as their originals in Arizona's tree do (stage 3), and loses
  `literals.gcn` (`u'...'`, stage 2).

*Sean's condition, for stage 5:* the `--gicon` root's server must be
Icon only. So, in the `GCON_ICON` build: `gicon lsp` (and fmt, vet)
take `.icn` only, a `.gcn` document diagnosed "not a source file" and
otherwise left alone (no Gcon features, no formatting); semantic tokens
and hover never mark or document Gcon's built-ins (a `.icn` program
already names none); the `icon95` option is refused or ignored. And the
extensions find the server as `gcon`, else `gicon` (Zed's
`worktree.which`; VS Code's `gcon.path` default), the Icon language
then the only one working. Stage 5's test run includes an lsp session
of the `--gicon` root on a `.icn` and a `.gcn` file.

**Decided (Sean, 2026-12-12): the build flag is `--gicon`,** the name
of the command it builds (`./build.sh --gicon`, a root whose command is
`gicon`). The notes above, written of `--icon`, are changed to match;
nothing built had used the flag.

**Built (2026-12-12): stage 5, `./build.sh --gicon` (Sean: "build and
test stage 5 as gicon"; committed locally, to be pushed and released if
the list raises no severe objection).** One tree, two builds. The
runtime and display servers are the same; the differences are in the
command (the C's `GCON_ICON`, `src/cmd.h`), its pages and `build.sh`.

- *The command,* `bin/gicon` in place of `bin/gcon` (a checkout is one
  root at a time: each build removes the other's command). Every
  message names it (`CMD`). It reads `.icn` files only: a `.gcn` file
  is "not a source file" to run, build, fmt and vet; links find `.icn`
  files only, in `IPATH` and `lib/ipl` (no `lib/gcon`, no implicit
  `gcon.gcn`), so a `link gcon` fails as under icont; Gcon's keywords
  are invalid and its functions no names (stage 2's 9.5 mode); `cvt`
  and `vet -icon95` are not there; fmt reads standard input as Icon;
  the root is found by `lib/ipl`.
- *The language server* (Sean's condition): a document not named
  `.icn` gets one diagnostic, "not a source file: gicon lsp reads
  Icon's .icn files", and a null answer to every request (no symbols,
  formatting, tokens, hover, ...); the `icon95` option is ignored; no
  Gcon library is searched. The extensions run `gcon`, else `gicon`
  (Zed's `worktree.which`; VS Code's default `gcon.path`).
- *`&version`* names the build, from the program's build information,
  whose first key is now the command (`gcon` or `gicon`) with its
  version: `Gcon v0.14.0 (Icon Language Version 9.5)`, `gicon v0.14.0
  (Icon Language Version 9.5)` (a program from an older gcon: `Gcon
  (Icon Language Version 9.5)`). The reference's example prints the
  name and the language part only, the version changing with every
  commit.
- *Pages:* gicon's help is `src/help/gicon` (embedded as
  `src/helppages-gicon.inc`; `help.sh -gicon` checks it as `help.sh`
  checks gcon's), its documentation `gicon/doc` (`DOCDIR`; HTML in
  `gicon/doc/html`), the IPL pages `lib/ipl`'s own files. Both were
  icon95's, renamed (gcon-vm's names and the `GCON*` variables kept:
  the runtime is the same), then brought up to date: vet's later
  checks, `-nographics`' paths, `&version`, `&features`' "Gcon
  graphics" (decided), the history and editors pages. Variants rather
  than markers: the Markdown subset has no comment to mark a paragraph
  with, the pages differ in most paragraphs (the command, the suffix,
  the library), and Icon 9.5's text is stable; `gicon.sh` runs both
  trees' examples and checks, so neither drifts unseen.
  `tools/release.sh` keeps gicon's `editors.md` vsix name with gcon's.
- *bin:* `colrbook` ... `xgamma` and `vib` from `lib/ipl` as Arizona
  has them; vib's prototypes are built by `gicon build` (patch.sh's
  BUILDPROTO, which said `gcon build`: `lib/ipl`'s vib is only ever
  built in a gicon root, gcon's being `progs/vib`).
- *Tests:* `src/tests/gicon.sh` builds a gicon root in a scratch copy
  and checks the root, the front end (11 cases above), help, `gicon doc
  -check` and `-test` (200 examples), the IPL pages, the language server
  on a `.icn` and a `.gcn` document, `gicon fmt` against `gcon fmt` on
  625 files of Icon's tree, and, with `GCON` naming gicon,
  `conformance.sh` (88 of 89, as gcon) and `expected.sh` (318 pass).
  gicon's C is also built under GCC 16 and clang with `-Werror` and run
  under the sanitizers (`doc -test`, vet over the IPL's 275 programs,
  lsp sessions). icon95's own suites need no move: they were stage 1's
  and are gcon's, as `.icn`.

Stage 6 (icon95's repository) stays Sean's, as do the versions.

**Released (Sean, 2026-12-12): v0.14.0,** a minor version: stages 2 to
5 (Icon 9.5 in Gcon's tree, the IPL vendored, the tools and editors for
`.icn`, `./build.sh --gicon`), `&version`'s new form and `u'...'` gone.
Carl is content with the `--gicon` build; Sean retires icon95 (stage 6:
its repository closed by a notice pointing here).

**Open (Sean, 2026-12-12): the `loadfunc` API.** Carl Sturtivant is
drafting a design outline for extensions to the C interface of
`loadfunc` (today Icon 9.5's `icall.h`, `vm/include`, tested by
`vm/tests/loadfunc.sh`), for gcon and gicon alike, off the list and
unhurried. Nothing waits on it; until his outline comes and Sean
decides, the interface stays as it is, and a change to it is a
decision for then, not a side effect of other work (design before
code). It touches both builds equally: the runtime is one.

**Released (Sean, 2026-12-13): v0.14.1,** a patch: run-time error 221
(step does not segment the string, "Error numbers" above) and the
tutorial's "A step covers the whole string". Sean: it tripped him up
early in learning `with`, so it should not wait for a minor version.

**Released (Sean, 2026-12-13): v0.14.2,** a patch: vet's warnings of
unused locals and statics, and the resolver's warnings printed by vet
("gcon vet", above). Warnings alone: no exit status changes.

**Released (Sean, 2026-12-13): v0.14.3,** a patch: vet's report of
`\[hex]` in a plain string or cset ("`\[hex]` in a plain literal",
above).

**Proposed (Sean, 2026-12-13): the rest of the IPL, audited.**
`lib/ipl` is what an installed Arizona Icon holds (stage 3): `make
Install` copies the library (`procs`, `gprocs`, `incl`, `gincl`) and
the programs `ipl/BuildBin` builds. Neither icon95 nor stage 3 decided
against the rest; they copied an installation. With `--gicon` standing
as an implementation of Icon 9.5, and `expected.sh`, `gicon.sh` and
`vet.sh` reading `../icon/ipl/progs` from a sibling clone, the question
is open again. What is not vendored, at `UPSTREAM`'s commit:

| Directory | Files | Size |
|---|---|---|
| progs | 275 | 1.7M |
| gprogs (but BuildBin's six) | 171 | 1.2M |
| data, gdata | 52, 26 | 0.5M, 1.3M |
| docs, gdocs | 10, 2 | 60K |
| packs | 261 | 2.0M |
| gpacks (but vib) | 137 | 1.3M |

The licence audit (Claude, 2026-12-13), of `progs`, `gprogs`, `data`,
`gdata`, `docs` and `gdocs`, by every file's header and a search for
copyright, licence and permission notices:

- *The programs are clean.* Every one of the 275 files of `progs` and
  176 of the 177 of `gprogs` says "This file is in the public domain."
  The exception, `gprogs/isd2xgrid.icn` (Griswold, 2002), says nothing,
  as `gprocs/isdxplot.icn`, already vendored, says nothing: both fall
  under the tree's README ("This material is in the public domain").
  Notices that turned up are not licences: `hcal4unx.icn` prints
  "Copyright (c) Alan D. Corre, 1990" in its banner, its header public
  domain by the same author; `solit.icn` was "inspired by" a game
  Allyn Wade copyrighted, nothing copied.
- *`data`: one file out, one to decide.* `dylan.txt` is Bob Dylan's
  "11 Outlined Epitaphs" (1964), in copyright: leave it out (no
  program names it; it is sample text). `joyce3.txt` is from
  *Finnegans Wake* (1939), in copyright in the US until the end of
  2034, public domain in the EU since 2012: leave it out too, to be
  safe. `joyce1.txt` and `joyce2.txt` (*Ulysses*, 1922), Dickens, Poe,
  Carroll, Gilbert, Darwin and Spencer are public domain. The rest is
  the IPL's own (grammars, word lists, `farber.sen`'s collected
  sayings, `palin.sen`'s palindromes) or facts (`termcap.dos`).
- *`gdata`: one file out, three in doubt.* `cl32.ims` is 241 icons
  from an old XPM collection, among them Batman, Betty Boop, Bart
  Simpson, Calvin, Hobbes, Snoopy, Tintin, Kermit, Goofy, Donald Duck,
  007 and the Macintosh logo: characters and marks owned by others,
  leave it out (only `imgpaper`, `imstogif` and `giftoims` read `.ims`
  files, from the command line). The portraits `babbage.gif`,
  `vneumann.gif` and `brennan.gif` (with their `.pts`, for
  `facebend.icn`) have no provenance: Babbage's photograph is public
  domain by age; von Neumann's may be a US government photograph but
  is not known to be; Brennan's is likely from Susan Brennan's
  caricature work (`facebend.icn` cites her 1985 paper). Leave the
  three out unless a source is found; `facebend` then runs on a
  portrait the user supplies. `rgb.txt` is X11's colour names (facts;
  the X Consortium's file); the other images (`bulb`, `cat`,
  `maryland`, `plaid`, `claude`, `unicorn`, the `.ims` patterns) carry
  no notice, from the IPL's own authors as far as the tree says.
- *`docs`: one notice.* `mr.man` says "copyright 1991 Ronald
  Florence" with no licence, though `progs/mr.icn`, by him, is public
  domain: leave it out, or carry its line in `NOTICE`. The rest are
  Arizona's.
- *`packs` and the other `gpacks`, not audited further,* because they
  are where the problems are: `packs/euler/parsell1.icn` is "All
  rights reserved ... conditions similar to GNU Copyleft", pointing at
  files not present; `packs/itweak` a permissive licence whose notice
  must travel with every copy; `gpacks/htetris` "Copyright © 1999
  Henrik Sandin, all rights reserved", then "freely distributed";
  `packs/loadfuncpp` C++ against iconx's internals (`rstructs.h`),
  meaningless under gcon-vm.

The proposal: `tools/ipl/update.sh` copies `progs`, all of `gprogs`,
`data`, `gdata`, `docs` and `gdocs`, but an exclusion list kept in the
script with each file's reason (`dylan.txt`, `joyce3.txt`, `cl32.ims`,
the three portraits and their `.pts`, `mr.man`), recorded in
`UPSTREAM` as excluded so `check.sh` knows the gap is meant. `packs`
and `gpacks` stay in Arizona's repository. `build.sh` still builds
only BuildBin's seven; the rest is source, to read, run and `gcon doc`
(`gcon doc ipl` gaining the programs, from their headers). `README`'s
"the rest of the IPL" paragraph then names only the packages and the
excluded files. The tests read `lib/ipl/progs` instead of
`../icon/ipl/progs`; they still need `../icon` for `tests/general` and
iconx. To check before building: whether `fmt.sh`'s rule (a new `.icn`
needs its golden) reaches `lib/ipl`, which would add some 450 goldens,
and whether lsp or vet index `lib/ipl` wholesale.

**Decided (Sean, 2026-12-13): `lib/ipl` stays as it is.** Not taken:
Gcon is not a new Icon distribution but a new way of using Arizona's.
`lib/ipl` holds what an installation holds (the library, BuildBin's
programs, `cfuncs`); the rest of the IPL stays in Arizona's
repository, where the tests read it. The audit above stands as a
record, should the question come back.

**Decided (Sean, 2026-12-14): no procedure literals.** Asked whether
anonymous procedures, closures as Go's `func` literals, would fit
Gcon. Icon's own equivalents were surveyed: co-expressions capture by
value (`create` copies the locals, `^c` starts again from that copy),
and in gcon-vm they are cheap (frame chains, about 78 ns made and
activated: vm/design/design.md); a procedure value with a record of
its state; `proc` and string invocation; the IPL's programmer-defined
control operations, `p{e1, e2}`. What these lack is a closure called
as a procedure, with arguments, where `with p do e`, `sortf` or a
callback takes one: in effect `create` with a parameter list. Not
taken: Griswold's group surely considered lambdas, and their absence
is to be heeded; Gcon does not diverge from Icon gratuitously, and
a parameterised `create` would invite programming patterns alien to
Icon's own. Parameterised steps and callbacks keep Icon's means: a
record of state, or a global.

**Proposed (2026-12-14): images scaled and toned.** For a manuscript
transcription tool in Gcon (Sean's; `cornish/design.md` in the
workspace, "The transcription tool"): a photograph of a folio (3024 x
4032, 12 megapixels) shown zoomed and scrolled, and corrected for
reading (gamma, contrast or levels, invert, one channel alone: the
red, for faded iron-gall ink). Icon 9.5 cannot draw an image scaled
(`CopyArea` copies at one size), and toning by `Pixel` and `DrawPoint`
over 12 megapixels is far too slow in an interpreter. Not gratuitous:
Icon has no means to do either. For discussion, nothing decided:

- **Scaling is the server's.** The full image lives on a hidden
  canvas (`ReadImage` there, once); the view is a copy of a region of
  it, scaled to the window's. So `CopyArea` with a destination size,
  `CopyArea(W1, W2, x, y, w, h, x2, y2, w2, h2)` in Gcon (two more
  arguments; Icon's eight unchanged), a new protocol request (version
  6), each server scaling: area-averaged when shrinking, and when
  enlarging either nearest (pixels visible, a palaeographer's choice)
  or bilinear, by an attribute. Sending the scaled pixels from gcon-vm
  instead would cross the pipe at every scroll.
- **Toning is gcon-vm's.** A function over a canvas's region, the
  pixels read (`READ`), transformed in C, written back (`WRITE`): a
  second hidden canvas holds the toned copy, the view copies from it.
  Name and form open: one function and a spec string (`"gamma=1.4
  contrast=1.2 invert channel=r"`), or attributes on the copy.
- **Not Icon 9.5's**: Gcon only, hidden from `.icn` programs and
  gicon as Gcon's other functions are (`iconprogram`); doc/ref entries
  marked Gcon.
- Tests: the headless server's rasterizer (`graphics/raster`) scales
  as the others; `graphics.sh` and `ref.sh` compare.

**Built (2026-12-14; Sean: "go ahead"): `ScaleArea` and `ToneArea`.**
As proposed, but two new functions rather than `CopyArea` with more
arguments: an Icon 9.5 function keeps its arity, and Gcon's are hidden
from `.icn` programs by the catalogue's flag as the others are.

- `ScaleArea(W1, W2, x, y, w, h, x2, y2, w2, h2)`: `CopyArea`'s
  arguments with a destination size, defaulting, as each rectangle's
  does, to the edge of W2 (so `ScaleArea(src, win, x, y, w, h, 0, 0)`
  fills the window). Protocol 8's `SCALE` (40), done once in the
  shared protocol reader (`graphics/src/main.c`, `do_scale`) by
  `cv_read` and `cv_write`, so every server scales alike and none
  changed: separable, each axis area-averaged where it shrinks and
  bilinear where it grows, exact where unchanged; only the
  destination's pixels on its canvas computed, and only the source
  pixels they need read. Resampling is in logical pixels: on a
  Retina window an enlarged image is drawn at the logical, not the
  device, resolution (later, if a reader wants the finer).
- `ToneArea(W, x, y, w, h, s)`: gcon-vm reads the region (`READ`),
  maps each channel through a table of 256 levels built from s
  (`channel=r|g|b|gray`, `black=N`, `white=N`, `gamma=F`, `invert`,
  in that order; error 205 for anything else), and writes it back in
  copy mode. Meant for the scaled view, a window's few megapixels, not
  the 12 of the image.
- Not done: nearest-neighbour enlarging (pixels shown as squares);
  bilinear only, until a reader asks.
- Tests: `vm/tests/scale.gcn` (run by `graphics.sh`, `scale.std`:
  identity, shrinking, growing, a destination off its canvas, the
  defaults, a window to itself; each tone word; the errors), the same
  under the Cocoa, X11, SDL and headless servers; the reference
  entries' examples (`gcon doc -test`).

**Decided and built (Sean, 2026-12-14): images upright by EXIF.** A
camera stores a photograph's pixels as the sensor saw them and says in
EXIF's Orientation tag how to turn them; Sean's iPhone photographs of
manuscripts carry it (a PNG's `eXIf` chunk: of Tregear's first 40, 31
turned a quarter, one a half). Sean: `ReadImage` honours it. gcon-vm's
`img_decode` (`vm/src/imgcodec.c`) finds the tag in a PNG's `eXIf`
chunk or a JPEG's APP1 `Exif` segment (TIFF, either byte order, IFD0's
0x0112) and turns the pixels, all eight orientations, the size the
turned one; so `ReadImage` and the `image=` attribute alike.
No oracle conflict: Arizona's Icon reads only GIF; PNG and JPEG are
Gcon's already. Checked against ImageMagick's `-auto-orient` on the
photographs (orientations 1, 3, 8: identical pixels), and
`vm/tests/orient.gcn` (graphics.sh): each orientation spliced into a
PNG and a JPEG in both byte orders, the size and the corner of a
marker read back.

**Released (Sean, 2026-12-14): v0.14.4,** a patch: `ScaleArea` and
`ToneArea` (protocol 8), `ReadImage` upright by EXIF (both above), and
the display servers' fix for a hidden canvas shown on a display of
scale 2 (it kept its 1x pixels, drawn in a quarter of the window).

**Released (Sean, 2026-12-15): v0.14.5,** a patch: a hidden canvas
keeps a position given it, shown there (graphics design notes,
"Decision (Sean, 2026-12-15): a hidden canvas keeps its position"),
and the Cocoa server's fix for a placed window shown a title bar's
height above its place.

**Released (Sean, 2026-12-15): v0.14.6,** a patch to the Cocoa server's
text (graphics design notes, "Fixed (Sean, 2026-12-15): the Cocoa
server's text, as the others draw it"): a glyph the font moves up or
down is placed as the font says (it was moved the other way), and no
ligatures or contextual alternates, as the other servers draw.

**Released (Sean, 2026-12-15): v0.14.7,** a patch: the Cocoa server's
text shaped by CoreText again (ligatures and contextual alternates,
turned off in v0.14.6, back: graphics design notes, "Reverted (Sean,
2026-12-15), the offset fix kept"); v0.14.6's placing of glyphs a font
moves vertically stays.

**Released (Sean, 2026-12-17): v0.14.8,** a patch from Todd
Proebsting's icon-tests (2026-12-16): `next` in an `every` or `suspend`
control is `&fail`, as icont; `suspend` is a loop for `break` and
`next`; operators as values take and give variables; line numbers as
Arizona's (icont's marks, iconx's line after: syntax.md, "Lines"),
"resumed" traced at iconx's line at no cost at run time; trace and
error images as iconx's (table elements, variables under `@` and `!`,
failed co-expressions); a substring of a local returned is a value;
what a co-expression transmits keeps a global as a variable.

**Decision (Sean, 2026-12-17): `cvt` is retired.** Since stage 2
(2026-12-12) a `.icn` file is compiled as it is, in the front end's
9.5 mode, and a Gcon program may link `.icn` files: nothing built or
run went through `cvt` any more, and gicon never had it. It was left
a migration tool, Icon 9.5 source rewritten as Gcon to go on editing,
whose need linking `.icn` all but removes. Gone: `gcon cvt`
(`src/cvt.c`, `cvt.h`), its page, `src/tests/cvt.sh` (with its check
of the port against `cvt`'s rewriting of the IPL: `vm/tests/port.sh`
checks the port by running it) and `vm/tests/expected.sh`'s `CVT`
mode, with the `.gcn.out` runs it compared (`ifncsgen` and `irunerr`,
which had drifted since). The history keeps it (to 4247bdd).
Found the same day: `"\X41"` was `"A"`, as though `\X` were `\x`;
icont and the book make it `"X41"` (`vm/tests/programs/escapes.gcn`).

**Released (Sean, 2026-12-17): v0.15.0,** a minor version (Sean: a
command removed breaks scripts that call it, though the language and
the VM are unchanged): `gcon cvt` retired (above); `"\X41"` is
`"X41"`, as in icont and the book, not `"A"`.

**Proposed (Sean, 2026-12-17): Gcon conforms to the book; gicon keeps
icont.** Todd Proebsting's icon-tests takes the book (*The Icon
Programming Language*, third edition, as amended by the 9.5 release
notes) as the definition of Icon. icont fails it in places, and Todd
holds that the book should prevail. Nobody yet conforms to the book.
Gcon would, as a testbed for what book conformance means in practice,
offered to the list as that. gicon stays exactly Arizona's, so no one
loses an icont they rely on.
1. *Split by build, not by suffix.* gicon is Arizona's Icon. gcon is
   the book's Icon plus Gcon's additions, for `.gcn` and `.icn` alike.
   A Gcon program links `.icn` files, and one program must not hold
   two meanings of `[()]`.
2. *Todd's definition* (icon-tests, `doc/CONFORMANCE.md`): the book
   governs, with the release notes' amendments. Where every document
   is silent, icont is the guide and Gcon keeps it. Gcon follows the
   book where the book speaks, and invents nothing where it does not.
3. *The rulings* are in `design/book.md`. Each has its citation and
   quotation, icont's behaviour and the book's, the ruling, and its
   status (proposed, ruled, built with its test). That list is the
   testbed's product. To start it:
   - R1: sections that run off the end (`"abc"[-3+:5]`): ruled
     (Sean, 2026-12-17) as the book reads, Chapter 4: "starting at i
     of length j"; a section past an end fails (first ruled as icont).
   - R2: `()` and `{}` are expressions, `&null` everywhere: ruled
     (Sean, 2026-12-17), failure considered and set aside; the
     sharpest consequence, `{}(...)`, is error 106.
   - R3: escapes the book does not list (`\8`, `\9`, the capitals):
     ruled (Sean, 2026-12-17), each the character itself.
   - R4: `end` after an expression on one line, which the grammar
     allows and icont refuses: ruled (Sean, 2026-12-17), accepted.
4. *vet warns* on every construct a ruling covers, in both builds,
   naming both meanings. For example: "`[()]`: icont makes it `[]`,
   the book a list of one `&null`". This helps anyone whose code must
   run under both.
5. *Measure first.* Run those warnings over the IPL, `icon/tests` and
   the other corpora before changing any semantics, to know how many
   real programs reach a ruled corner, and so how many of gcon's
   recorded runs (`vm/tests/expected`, `conformance.sh`) must be
   recorded again for gcon, apart from iconx's. I expect very few.

How it would be built, sketched only:
- R2 and R3 live in the front end, so the build decides them: the
  `omitted` rule in `src/compile.c`, and the escape table in
  `src/lit.c`, under `GCON_ICON`.
- R1 lives in gcon-vm, which both builds share: the compiler emits
  its own operation for `+:` and `-:` in gcon, the present `[:]` in
  gicon (the survey build showed how). No test at run time.
- Tests: gicon's recordings stay iconx's. gcon gets the book's runs
  for the ruled constructs, and passes all of icon-tests'
  conformance checks; gicon fails what icont fails.

A minor version, since it changes meaning, though only in corners. In
public, the framing is the testbed and nothing more (Sean): the
rulings list is what to show, and Todd's suite says the rest.

**Built (2026-12-17): the vet warnings, and the corpus measured.**
`gcon vet` warns, in both builds and both languages, where icont and
the Icon book differ:
- R2's four forms (`syn_omitted`, now shared with the compiler);
- R3's escapes, once a literal.

They are warnings, which leave the exit status as it was (probe
`src/tests/vet/book.icn`). Over every corpus in the workspace (the
IPL, `icon/tests`, Jcon, icon-tests, Sean's `icn`, gcon's `lib`,
`progs`, `self` and tests, troff in Gcon, mstools, grammar):
- Real programs: two `else {}` in the IPL (`gpacks/ged/textedit.icn`
  991, `procs/getmail.icn` 264), both statements whose value nothing
  uses. Nothing else.
- Tests written to probe the quirks: Jcon's `test/emptyexp.icn` and
  `test/icont/quirk-*`, `esc-*`; icon-tests' copies; one argument in
  icon-tests' `struct.icn`; and gcon's own `omitted.gcn`,
  `escapes.gcn`, `strings.gcn`.

Jcon's `test/icont` is Todd's (ac1a112, 2026-12-09, "Make the
translator agree with icont"): Jcon had read `"\N"` as `"N"`, the
book's reading, before then. The sections of R1, surveyed at run time:
`book.md`. Building R2 to R4 changes the recorded runs of tests only,
no program's.

**Built (2026-12-17): R1 to R4, in gcon; gicon keeps icont.** As the
sketch above, each under `GCON_ICON` in the front end: R1 in
`compile.c` (`F_SECTION` emits `+:` or `-:` with x, i and j, an
operation of gcon-vm's, `ops.c` `offset`, which gives the section's
end as a position or fails; gicon's compiler emits icont's `+` or
`-`), R2 in `compile.c` (`omitted`), R3 in `lit.c` (`esc`), R4 in
`syntax.c` (the procedure body takes `end` as a separator). gcon-vm
serves both builds, so the operation costs gicon nothing.

The tests keep iconx's recordings and add gcon's beside them, where
the two differ:
- `vm/tests/programs`: `NAME.book.std` (`.book.err`, `.book.exit`) is
  gcon's run, `NAME.std` iconx's. With `GCON` naming gicon,
  `programs.sh` runs only the programs that have both, built as
  `.icn`, against iconx's (gicon.sh does so). New: `book.gcn`, every
  ruling and every section from -4 to 4 of `"abc"`, its `.std` from
  iconx; `bookend.gcn`, R4.
- `expected.sh`: `NAME.book.out` and `.book.err`, for gcon only
  (Arizona's `lists` and `substring`).
- `conformance.sh`: `tests/book/general/NAME.std` replaces iconx's
  for gcon (the same two).

Todd's icon-tests: gcon passes every conformance check (330, and 4
sysdef); gicon and icont fail the same 10 (`book.md`, "How icon-tests
classes these"). Documentation: `doc/icon95.md`, "Where the book and
icont differ", `gcon help icon95`, `doc/checking.md`, the README,
`design/syntax.md`, the reference's `+:` and `-:` entries, and vet's
help (both builds).

**Released (Sean, 2026-12-31): v0.17.0,** a minor version: text in
windows is UTF-8 in a Gcon program, and `&meta` is Command under the
Cocoa server (`graphics/design/design.md`, "text in windows is
Unicode"); the language server checks field names in every procedure.

**Built (Sean, 2026-12-31): `link regex`, Plan 9's regular expressions.**
Sean: "roll our own regex lib based on the Plan9 Sam one, but with full
grapheme awareness that Gcon gives us"; wanted first by the editor to be
made of zone's transcript pane. `lib/gcon/regex.gcn`, reference
`doc/ref/regex.md`. Agreed with Sean before it was written:

- **A character is the step's.** `refind` and `rematch` are matching
  procedures alone, with no string argument: a procedure cannot see its
  caller's lexical step, but the scan's is dynamic, so they read
  `&subject` by `move(1)` and are right under any step, a user's
  included. The expression is cut the same way by being put in
  `&subject` for a moment; a program is kept for each way it is cut. The
  subject's elements are cached by gcon-vm, so this costs microseconds
  even in a megabyte.
- **Canonically equivalent characters match under `&graphemes`, and only
  there** (NFC, by `unormal`; a CR LF, one grapheme, is a newline). The
  step is known by what it makes of an e and U+0301.
- **The text is the caller's.** `rescan` and `reback` ask a `retext`
  record for the character after or before a position, any value; the
  machine counts characters itself and never compares positions. So an
  editor's list of lines is searched as it is, across lines.
  A search can stop at a place (`rescan`'s fourth argument, 2026-12-31),
  `$` still seeing the character there, as sam's `x` and `s` need in a
  range.
- **A sweep before the machine** (2026-12-31, Sean: "fix the slow regex").
  The machine took 0.6 s a megabyte, a third of it fetching characters by
  calls. Now a text is read a line at a time (`retext`'s `rest`), and a
  table, filled as it is met, gives the set of instructions that have
  threads after each character (a lazy automaton, as in grep and RE2). It
  tells that there is a match, and the last place before its end where no
  thread was left, from which the machine is run for the extent and the
  groups: 0.06 s a megabyte. If a match can begin with few characters, it
  goes to the next of them by `upto()`; a plain string is found by `find()`
  alone, 4 ms a megabyte. Not for `reback`, still 0.3 s a megabyte.

The machine is sam's `regexp.c`: a list of threads, a program for each
direction, and its order of choices, so that groups come out as sam's.
Not sam's: no limits; `$` matches at the end of a text without a newline
(as regexp(7)); `[]`, a range backward and a last `\` are errors; and
two bugs. A thread that begins earlier, come to an instruction already run
in this round for a later one, is run again; sam drops it ("this would be
bug"), and so may miss the longest match: `c+c?a|c..+` in "acécb c cba"
gives it "cécb". And sam's backward machine looks for duplicates from the
current thread, not the list's head, and overflows its list on small
expressions.

`vm/tests/regex.sh`: random expressions against the definition (every
place where the expression, as a tree, can end), under the three steps,
forward, back and in a scan; and `sam -d` where it is installed, for the
groups. About 1.5 us a character; an expression that begins with an ASCII
character goes from one to the next by `find`.

## Proposed (Sean, 2027-01-01): waiting, processes and channels

Sean: give Gcon Go's channels and `select`, now that the editor needs to wait on several
things? Agreed by Sean the same day; being built, in the order below. In short: **channels are a library,
`link chan`, in Gcon; gcon-vm gains four things a library cannot do.** No syntax. Gcon's
alone: none of it is seen by a `.icn` program or built into gicon.

### Why

The editor must attend to its window, to language servers and, later, to shells in panes,
and go on when any one of them has something. Gcon now waits for one thing at a time,
and a command is opened to be read or to be written, not both.

The first experiment (`experiments/chan`, 2026-11-26; gone, in the history before this was built) showed that tasks as co-expressions
are cheap. Run again today, beside Go on the same machine:

| | Gcon | Go |
|---|---:|---:|
| a value through a channel without a buffer | 191 ns | 120 ns |
| through one that holds 100 | 99 ns | 21 ns |
| a chain of 100,000 tasks made, and a value passed down it | 80 ms | 76 ms |

All of Gcon's is in Gcon: queues, channels and scheduler. So none of that need be in C.

### What tasks here are, and are not

- **One at a time.** They order waiting; they do not make computing faster.
- **Never interrupted.** A task runs until it waits (`send`, `recv`, `select`, `waitfor`,
  `yield`) or ends. One that computes for a second holds the others for a second. In
  return nothing changes under a program between two waits: no locks, no races. gcon-vm
  could interrupt a task after so many instructions; it is not to.
- **An ordinary read still holds everyone.** `read(f)`, `Event(W)`, `system()` and
  `delay()` are as they were. They could quietly let other tasks run; then any call might,
  and the line above would not be true. What lets others run says so by its name.

### 1. Built in: a process spoken to both ways

    p := open("gcon lsp", "pb")

`b` is Icon's letter for a file both read and written; with `p` it is error 209 in iconx, so
it takes nothing from anyone. `p` is a file: `read`, `reads`, `write`, `writes`, `flush`,
`close`.

- **Writing never waits.** What the pipe will not take is kept, and sent on whenever the
  program waits for anything at all (`read`, `wait`, `Event`, `delay`), or `flush(p)`
  is called, which waits until it has all gone, taking in meanwhile what p sends.
  Without this, two programs that each fill the other's pipe stop for ever. There is no
  limit on what is kept: who writes without ever reading will see the memory grow.
- **`close(p, "w")`** ends its input and leaves its output to be read: what `sort` needs.
  `close(p)` ends both, waits for the command, and produces its exit status, as now.
- **`kill(p)`** (Sean's) ends it at once, and all it began: so that the program decides
  when a process has hung, not `close`. p stays open, what it had sent can be read, and
  `close(p)` no longer waits. It runs in a process group of its own, for this; and so
  Ctrl-C at the terminal does not reach it, only the end of its input, as gcon-vm goes.
- **As the program ends** it is sent what is kept, given up if it takes nothing for a
  second, and not waited for, unlike the other pipes, which are. A hung one holds nobody.
- **If it has gone**, what is written is dropped, and reading comes to the end. (SIGPIPE
  is ignored on that pipe alone; a `"pw"` command that goes away is as now.)
- Its error output is ours, as with the other pipes; `2>&1` in the command joins it.
- In C: two pipes, not a socket, since some programs look at what they are given; our
  ends are not to block, and are closed in every later child, or else an end would never
  be seen. `popen`'s own pipes need that last as well.

### 2. Built in: what has arrived

    s := arrived(f, n)

at most n bytes of f that are there now, or all that are if n is null. It never waits: the
empty string if there is nothing yet, and failure at the end. `reads(f, n)` waits for all
n, which will not do for a terminal, nor for a server that stops half-way through a message.
Bytes, so a character can be cut: the rest comes next time. (Unicon's `ready` is near it,
but ours tells the end from nothing yet; hence another name.)

### 3. Built in: the wait

    every x := wait(L, ms, W) do ...

L is a list of files, processes and windows. `wait` waits until something can be had of at
least one, then generates those that are ready, in the list's order. It fails if ms
milliseconds pass first; null is for ever, 0 a look without waiting.

- **Ready**: a window, if an event is in its queue; a file, if a read would find something,
  or the end. A file on disk always is. "Something" need not be a whole line: `arrived`.
- **W**, if given, is a list of processes, each ready when all that was written to it has
  gone; generated after those of L. Writing never waits, so this is how one who writes
  much learns to go no faster than it is read.
- What is already in Gcon's own buffers counts, as it must: the system knows nothing of it.
- A hidden canvas gets no events: it counts only by what the program has put in its list.
- `wait([], ms)` is `delay(ms)`, but fails. `wait([])` would be for ever: an error.
- A closed file or window is the error that reading it is.
- A generator, as Icon would have it, where Unicon's `select` makes a list: for one,
  `x := wait(L)`; for all, `every`.

**In the protocol**, one change. Waiting for a window is a request, `WAIT`, to which the
display server replies when it has an event; so, waiting, gcon-vm is held by it. Now:

- gcon-vm sends `WAIT`, then polls the server's socket with the other files. If one of those
  is first it sends `NOP` (45), which has no reply, and reads `WAIT`'s.
- **Any request ends a `WAIT`**, which then replies with such events as it has, perhaps
  none. If the two cross, `WAIT`'s reply was on its way and `NOP` does nothing. No event is
  lost: those in the reply go on their windows' queues, as always.
- The server must notice at once. Now it looks at its socket every 100 ms, to see whether
  the client has gone. `pl_wait(ms, fd)` will return for the socket too: on X11 and
  Wayland one more in their `poll`; on Cocoa and SDL, whose events come from another thread,
  a pipe that thread writes to, in place of a condition variable. A dead client is then
  noticed at once too, and the 100 ms slices go.
- Still version 11, which no release has.

There is one place in gcon-vm that waits, used by `wait`, `Event`, `delay` and the reading of
a process, so that what is kept for processes is sent from all of them.

### 4. Built in: the switch

    switch(C)

goes to the co-expression C where it last called `switch`, or to its beginning. Unlike
`@C` it leaves C's activator as it was; and whoever called it is *parked*, until someone
switches to it.

The experiment does without, and is wrong. Its scheduler wakes a task by `@`. But let a
task use a co-expression of its own, and that one receive:

    e := create { write(recv(c)); "done" }
    x := @e

The scheduler activates the task, which was waiting for e, not e: x is null, silently, and
e is left where it was. To activate e instead would make the scheduler e's activator, and
"done" would go there. Every generator kept in a co-expression is such a case, and
the editor runs each of sam's commands in one.

With `switch` there are no tasks as such, only co-expressions that are parked. What is
queued is `&current`, whoever that is, and its ties are untouched. Nor is there a
scheduler to go through: who parks takes the next from the queue and switches to it, one
transfer, not two.

- C must be parked or not begun, and a parked one must not be activated by `@` (two tasks
  sharing a generator, say): errors both, said at once rather than found later.
- Each has its own `&subject` and `&pos`, which Icon's co-expressions share. By `@` they
  nest, and a scan is put back as it ends; but tasks interleave, and one waiting
  inside a scan would come back to another's.
- One begun by `switch` has no activator (`&source` is itself), and must not end: error.
- Traced, as an activation is.

With it came a keyword, **`&elapsed`**: the real time of the run in milliseconds. `after`
must know how much of its time has passed when something else has ended a `wait`, and Icon
has only `&clock`, in seconds, and `&time`, the processor's.

### 5. The library: `link chan`

| | |
|---|---|
| `go(create e)` | begins a task, and produces it. The program ends when main does. Its results are dropped |
| `ended(t1, t2, ...)` | waits until those tasks have ended; of a list, `ended ! L` |
| `chan(n)` | a channel that holds n values; `chan()`, none: who sends waits for who receives |
| `send(c, x)` | waits until x is taken, or there is room |
| `recv(c)` | the next value, waited for; fails once c is ended and empty |
| `poll(x)` | without waiting: of a channel, `recv`, failing if it would have to wait; of an offer, sends it if somebody takes it now, or there is room, else fails |
| `finish(c)` | no more will be sent |
| `select(x1, x2, ...)` | waits until one of them can be done, and produces it: a channel, which can then be received from; or an offer, which has then been sent |
| `offer(c, x)` | for `select`: x, to be sent on c |
| `after(ms)` | a channel that gets one value, when ms have passed |
| `waitfor(x, ms)` | holds this task alone until the file or window x is ready; fails after ms |
| `sent(p, ms)` | the same, until all written to the process p has gone |
| `yield()` | lets the others run |
| `reader(f)` | f, to be read a piece at a time: `line(r)` and `bytes(r, n)`, as `read` and `reads`, holding this task alone |

**What `go` is given** is any co-expression not yet begun, made there or elsewhere; one
made once can begin many tasks, `go(^p)` giving each a fresh copy. One already
activated is an error, for it belongs to whoever did so. A task runs to its first result
and no further: `go(create every send(c, !L))`, not `go(create send(c, !L))`.

**`select` is simpler than Go's.** Go's must choose and receive in one step, for another
thread could take the value between. Here nobody can, so it need only say which:

    case c := select(keys, server) of {
       keys:    typed(recv(c))
       server:  answered(recv(c))
    }

- Go's `default` is alternation: `x := poll(a) | poll(b) | nothing()`, and to send only if
  it can be at once, `poll(offer(c, x)) | dropped(x)`.
- A time limit is a channel: `t := after(500)`, and `t` among the rest.
- The first ready in the order given, so the order is a priority; Go's is random.
  Who is not to be starved goes first.
- **A channel ended and empty counts as ready**, as in Go, and `recv` of it fails. So one
  `finish(done)` tells every task that has `done` in its `select` to stop. (First designed to
  be passed over; then nobody waiting in a `select` could be told.)
- **A null is passed over**, as Go's nil channel is, so that a case can be there or not;
  and it fails when it is given nothing else. So one drops a channel that has ended by
  making it null, and the loop ends when all have:

      while c := select(a, b) do case c of {
         a:  act(recv(a)) | (a := &null)
         b:  act(recv(b)) | (b := &null)
      }

  (if `act` always succeeds).

**Sending is a case too** (Sean: to leave it out was gratuitous, since speaking both ways is
where this began). A task that hands things on, taking more as it waits, with
neither side holding the other:

    held := []
    repeat {
       o := if *held > 0 then offer(out, held[1]) else &null
       case select(in, o) of {
          in:  put(held, recv(in))
          o:   get(held)
       }
    }

- Receiving is chosen first and done after, by `recv`. Sending cannot be: that there is
  somebody to take x is true only once it is taken, and two tasks each waiting to see
  the other ready would wait for ever. So an offer is made and, if it is what `select`
  produces, has been taken.
- Without a buffer, a `select` that offers and a `select` that would receive must meet: the
  offer counts as something to receive, and stays open until the other's `recv` takes it
  or its own `select` is satisfied otherwise, when it is withdrawn. So whoever is woken by
  an offer looks again before `select` produces it, and if it has gone waits on.
- **A `select` that is waiting is somebody to send to**, as in Go. First it was only told that
  there was something to look at, so that `poll(offer(c, x))` found nobody while a `select`
  on c waited, each for the other: random programs found it. Now a sender leaves x in c for
  it, room or not, and it produces c. It may find, if it is slow, that a third has
  received x; then it waits on.
- To send to a process no faster than it reads: a task that receives, writes, and
  waits for `sent(p)`. Its channel is then one that can be offered to like any other.

**`finish`, not `close`.** The experiment took over `close`, files and all, for every program that
links it.

**When no task can run**, the library calls `wait` with all that tasks are waiting for, and the
nearest time. If there is nothing to wait for either, the program stops and says so, as
Go's does ("all tasks are asleep"). If some task can always run, it looks outside by
`wait(L, 0)` every so often all the same, or a busy pair would shut out the keyboard.

A task nobody can wake again is garbage, and is collected; in Go it is there for good.

**General enough?** (Sean asked.) Set beside how Go is used: tasks, channels, `select` both
ways, time limits, stopping many at once, waiting for many to end, trying without waiting.
Locks are not needed, since nothing changes between two waits; where a thing must be held
across one, a channel that holds one value is the lock. What a general program would
still miss is not channels: sockets, and more than one core, for which there are processes.

### In the editor

One channel for everything, each source with a task that fills it:

    go(create while waitfor(W) do send(inbox, input(W)))
    go(create while m := message(server) do send(inbox, m))
    while m := recv(inbox) do act(m)

So its main loop hardly needs `select`. What tasks give it is conversation. To ask a server
where a name is defined and go there:

    procedure define(v)
       go(create if at := ask(server, "textDocument/definition", place(v)) then
          send(inbox, ["goto", at]))
    end

`ask` makes a channel, writes the request, and waits on the channel; the server's reader
sends each reply to the channel of its number. Typing goes on meanwhile. Without tasks each
such exchange is a state kept by hand.

By the rule that nothing changes between waits, the text is changed in one task only, the
main one; the others send it messages.

### Left out

- **A pseudo-terminal**, for a shell in a pane, and word that a terminal has changed size,
  for the xterm. `wait` and `arrived` are made to serve them.
- **Sockets.**
- **Channels between programs**, or in several threads.

### Tests

- `open(..., "pb")`: `cat` with 10 MB both ways at once; `sort`, by `close(p, "w")`; a command
  that goes at once; two open together, each seeing its end.
- `wait`: ready by the buffer alone, by the end, by time; and in `window.sh`, under each
  server, a process and a window, whichever first, many times over, no event lost.
- `switch`: the case above, and sam's commands in tasks; the errors.
- `chan`: `chantest`, `ring` and `sieve` from the experiment, which then goes, its times
  kept here; random programs of senders and receivers against a simple model.
- All of it: a conversation with `gcon lsp`.

### Order

1. `"pb"`, `arrived` and `kill`: built (`vm/src/process.c`, `vm/tests/programs/process.gcn`).
2. `wait`, with the protocol: built (`vm/src/file.c`, `graphics/src/wake.h`; `wait.gcn` in
   `vm/tests/programs` and `vm/tests/window`).
3. `switch`, and `chan`: built (`lib/gcon/chan.gcn`; `switch.gcn`, `tasks.gcn`,
   `chanrandom.gcn`, `chanring.gcn` and `chansieve.gcn` in `vm/tests/programs`, `tasks.gcn` in
   `vm/tests/window`; `doc/chan.md`, `doc/ref/chan.md`). A ring of 1000 tasks hands on in
   270 ns (the experiment's 160: it had no offers, and a `select` cost it more), and the
   sieve's 1000th prime takes 125 ms (165).
4. `lsp.gcn`, in the editor.

Each is of use without the next.

### Decided (Sean, 2027-01-01)

1. **The names**: `wait`, `arrived`, `switch`; `finish`; `waitfor`. A program that has a
   procedure of its own by one of these names keeps it, as with any built-in.
2. **`select` takes the first ready in order**, not one at random.
3. **`close(p)` waits; `kill(p)` does not**: the program decides what has hung.
4. **`select` sends as well as receives.**

### JSON (built 2027-01-01)

Sean: the JSON a language server needs belongs in the library, and should be complete, not
good enough for that. `lib/gcon/json.gcn`, `doc/ref/json.md`. What was chosen:

- **It reads RFC 8259 and nothing else.** All 318 files of the public JSONTestSuite (not kept
  here) are taken or refused as they should be. Of those left open to a reader: a number too
  large for a real is refused; a byte order mark is passed over; bytes that are not UTF-8, and
  halves of surrogate pairs, become U+FFFD; of two members with one name, the last is taken.
- **No depth is too great**: it is written with lists for stacks, not recursion.
- **true and false are procedures**, `jsontrue` and `jsonfalse`: constants without anything to
  initialize, which are not the integers 1 and 0, nor strings, and which test themselves.
  `null` is the null value, so `member` tells it from what is absent.
- **Integers and reals are kept apart**, by the point or exponent they are written with: an
  integer is exact, however long. A real is written so that it is read back the same, in the
  fewest of 15 to 17 digits that do it (`string(r)` has ten).
- **Keys are written in order**, since a table has none of its own: one value, one text.
- **The text is made in pieces**, joined at the end: appended to as it went, with the rest
  of the work between, 3.4 MB took 4.8 s; now 0.2 s. To read it is 0.12 s.

In `link chan`, `join` was renamed `ended`: a library's names are the program's too, and `join`
was in the first program to be moved to it.

## Terminals, and `link curses` (agreed by Sean, 2027-01-01; the terminal built)

Sean: a curses for Gcon's own library ("I am a fan of TUIs"), its first user the editor's `visual`,
a `vi` that speaks sam in an xterm or Terminal.app (the editor's `design/design.md`, "`visual`").
The terminal as a file is built (`vm/src/tty.c`, `vm/tests/tty.sh`); the library is, in the editor's
tree until `visual` has been used for a while (`editor/src/curses.gcn`, `tests/curses.sh`). Sean: on
Linux and Haiku from the outset, since terminals are where platforms differ.

It is the old path. Bill Joy wrote `vi`, with code that found the cheapest way to move the cursor
and change a screen, and termcap, to know how each terminal was told. Ken Arnold, at Berkeley too,
took that code out of `vi` and made the first curses of it. What they were up against has gone:
a line of 300 baud, and some hundreds of terminals that agreed on nothing. A whole screen of 24
by 80 is a few thousand bytes, and every terminal now takes what an xterm takes. What is left is
the part that was always good: a program draws on a grid of cells, and the library finds what has
changed.

### What Gcon lacks

`getch()` takes the terminal out of its usual state for one key, and puts it back. A program that
owns the screen must keep it so, and then four things are wanting, which a library cannot do:

- **It must be put back however the program ends**: by a run-time error, by `stop`, or by a signal.
  `stty`, run by `system()`, will change it, but nothing will undo that, and the shell is left
  taking keys without showing them.
- **What was on the screen must come back before an error is written**, or its message goes with
  the screen it was written on.
- **The size changes**, and the program hears of it by a signal (`SIGWINCH`), which Gcon has not.
- **The size must be asked for.** `stty size` does it, in a process each time.

### Built in: the terminal as a file

    t := open("/dev/tty", "k", bye)     k, for keys

A file, read and written, for `wait`, `arrived`, `writes` and `close` as they are. `k` is error 209
in Icon, so that it takes nothing from anyone. It fails if there is no terminal.

- **While it is open**, keys come as they are typed, unseen, each byte as it is: Ctrl-C, Ctrl-Z,
  Ctrl-S and Return too are keys, and not the terminal's.
- **When it is closed**, the string bye is written, and the terminal put as it was. The same is done
  as the program ends, in any way but `kill -9`; before the message of a run-time error.
- **It is `/dev/tty`**, and not the standard input, so that a program can be given its text by
  a pipe and its keys by hand.
- **`ttysize(t)`** is the list of its rows and its columns: both are wanted at once, and `!` generates
  them from it (Sean: as Icon would have it).
- **When the size has changed**, `wait` finds t ready, though `arrived(t)` then gives `""`: the sign
  to ask the size again. So nothing interrupts a program, and there are no signals in the language.

`getch`, `getche` and `kbhit` stay as they are. In C: `termios` and two or three signal handlers, all in
`file.c`. That is all of it; the rest is Gcon.

### The library

    link curses

    procedure main()
       local C, k
       C := curses() | stop("no terminal")
       cursesstyle(C, "title", "yellow", , "bold")
       cursesput(C, 1, 1, "Any key, or q", "title")
       repeat {
          cursesshow(C)
          k := curseskey(C)
          if k === "q" then
             break
          cursesclear(C, 3)
          cursesput(C, 3, 1, image(k))
       }
       cursesend(C)
    end

| | |
|---|---|
| `curses()` | takes the terminal and clears it; fails if there is none, or one that is `dumb` |
| `cursesend(C)` | gives it back, as it was, with what was on it |
| `C.rows`, `C.cols` | its size |
| `cursesput(C, r, c, s, style)` | s from cell c of row r, cut at the edge; produces the cell after it |
| `cursesclear(C, r, c)` | row r, from cell c if it is given; all, if r is not |
| `cursesstyle(C, name, fg, bg, marks)` | what a style looks like: two colours, and `bold`, `dim`, `under`, `reverse` |
| `cursescursor(C, r, c, shape)` | where the cursor is to be: `block`, `bar`, or with no r, hidden |
| `cursesshow(C)` | what has changed is written |
| `curseskey(C, ms)` | the next key; fails if none comes in that time |
| `cursesstop(C)` | stops the program, as Ctrl-Z does, and draws it again when it goes on |

One grid, and no more: no windows over windows, no panels, menus or forms. ncurses grew those, and
each is a library to learn. What lies over what is the program's affair.

**Keys** are strings, as the editor has them: a character, a control character, or a name, `<left>`,
`<pageup>`, `<f5>`, `<backtab>`. Two things more can come, and are lists: `["size", rows, cols]`, and
`["paste", s]`, text pasted, whole, so that it is not taken for so many commands (most terminals
mark it, when asked). `C.file` is the terminal, to be waited for with other things: by `wait`, or in
`link chan` by `waitfor`.

**Esc, or the start of an arrow?** An arrow is sent as Esc, `[`, `A`. They come together, and a hand
cannot type so: what follows within 25 ms belongs to it. Only `[` and `O` are waited for, so Esc and
then `j`, however fast, are two keys.

**Colours** are names, or `#rrggbb`. With neither a style is the terminal's own. What the terminal
can do is as it says: `COLORTERM` says every colour, `TERM` 256 or 16, for which the nearest is taken;
`NO_COLOR` is respected, leaving the marks.

**No terminfo.** What is written is what xterm, Terminal.app, iTerm2, tmux, screen, the Linux
console and the rest all take: to move, to clear, to colour, to go to the other screen and back.
What is newer and not everywhere (the cursor's shape, pasting marked, a screen shown all at once) is
ignored where it is not known.

**How wide is a character?** The one thing terminals still do not agree on: flags, emoji joined from
several, letters with odd marks. `uwidth` says what we hold it to be. So after any text that is not
plain, the cursor is told where to go, and not trusted to have got there: if a terminal thinks
otherwise, it is wrong in that place and nowhere after it.

**What is written** is, for each row, from the first cell that changed to the last, all in one
string. Nothing tries to scroll, or to save a byte in moving. To be measured, and thought of again only if
it is slow over ssh.

### What the platforms and the terminals taught

- **macOS's `poll` refuses `/dev/tty`**, though not the same terminal by its own name; so `tty.c` finds
  that (`sysctl`, `devname`) and opens it.
- **When the line drops** the program may see the end of its keys before the signal comes. Either ends it.
- **A mark after the letter in the last column** is put by tmux on the letter before, if lines are not
  to wrap. They wrap for that one cell.
- **tmux before 3.6 gives a flag one cell.** What was feared, and it is confined as was meant: the
  letters after it are in their places.
- **`&pos` returned from a scan is the variable**, and is 1 again when it is looked at: `return .&pos`.

### How it is tested

- **Against a terminal of our own**: a small one in Gcon, that reads what is written to it and keeps
  the grid. Random drawing; after each `cursesshow` the two grids are to be the same.
- **Against tmux**, which is a real one, can be sent keys, and gives back its screen as text, with
  no window opened. Tried: it takes a flag for two cells, as `uwidth` does.
- **The putting back**: after `close`, `stop`, a run-time error, and each signal, `stty -a` says what it
  said before, and the screen is the old one. In tmux too.
- By hand, in Terminal.app and xterm: Sean's.

### Order

1. `open(..., "k")`, `ttysize`, the resizing, and their tests.
2. `curses.gcn`, written in the editor's tree, with `visual` on it, until both are right.
3. It moves to `lib/gcon`, with its pages: a reference, and an introduction as `link chan` has.

Later, if it is wanted: the same procedures on a window, so that a program for a terminal runs in
either. The editor's window is nearly that already. Nothing above stands in its way, and nothing
waits for it.
