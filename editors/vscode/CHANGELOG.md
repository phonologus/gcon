# Changelog

## 0.17.0

The language server warns of a field name that no record has in any
procedure, called yet or not, by the records of the file's directory and
of what it links. With Gcon v0.17.0, whose windows draw and take any
character of Unicode.

## 0.16.0

The grammar accepts `end` after an expression on its line, as Gcon
now does. With Gcon v0.16.0, which follows the
Icon book where it and Arizona's icont differ (sections past an end
fail, `()` and `{}` are `&null`, `\N` is `N`, `end` may follow an
expression on its line); gicon keeps icont's behaviour.

## 0.15.0

No change to the extensions. With Gcon v0.15.0, which retires the
command `gcon cvt` (Gcon builds and links Icon 9.5 source as it is)
and reads `\X` in a string or cset as Icon does, as the letter X.

## 0.14.8

No change to the extensions. With Gcon v0.14.8, a patch found by Todd
Proebsting's icon-tests: line numbers, trace and error messages as
Arizona Icon's, and fixes to `next`, `suspend` and co-expressions.

## 0.14.7

No change to the extensions. With Gcon v0.14.7, a patch to the macOS
display server: text is shaped by macOS again (ligatures and contextual
alternates, turned off in 0.14.6).

## 0.14.6

No change to the extensions. With Gcon v0.14.6, a patch to the macOS
display server's text: glyphs a font moves up or down are placed
right, and text is drawn without ligatures or contextual alternates.

## 0.14.5

No change to the extensions. With Gcon v0.14.5, a patch to the graphics:
a hidden canvas keeps a position given it, and the macOS display server
shows a placed window where it was placed.

## 0.14.4

No change to the extensions. With Gcon v0.14.4, whose `gcon lsp` offers
the new graphics functions `ScaleArea` and `ToneArea` in completion and
hover.

## 0.14.3

No change to the extensions. With Gcon v0.14.3, whose `gcon vet` (and so
`gcon lsp`) reports `\[hex]` in a plain string or cset, which is the text
`[hex]`, as in Icon 9.5: the escape is Gcon's only in `$"..."` and `$'...'`.

## 0.14.2

No change to the extensions. With Gcon v0.14.2, whose `gcon lsp` warns of
a local or static declared and never used, faded as unnecessary; `gcon
vet` prints that warning and the translator's own (an undeclared
identifier, an assignment to a built-in function), as the editors
already showed them.

## 0.14.1

No change to the extensions. With Gcon v0.14.1, a patch: a step written
in Gcon that does not segment a string is now run-time error 221, step
does not segment the string, with the string as the offending value
(it was 205, invalid value, with a position), and the tutorial says
that a step must cover the whole string.

## 0.14.0

With Gcon v0.14.0. Each extension now has two languages: Gcon, for
`.gcn` files, and Icon, for Icon 9.5's `.icn` files, on the one grammar
and the one server, which reads a `.icn` file as Icon 9.5 exactly and
offers none of Gcon's names. In VS Code the Icon language has its own
TextMate grammar (`source.icon`, without `$"..."` and `$'...'`; Gcon's
is now `source.gcon`), with format on save and 3-space tabs. Both
extensions run `gcon`, else `gicon` (a root built by `./build.sh
--gicon`), when no path is set.

## 0.13.3

No change to the extensions. With Gcon v0.13.3, documentation alone: a
tutorial, "A tutorial: steps and ksets" (`gcon doc tutorial`).

## 0.13.2

No change to the extensions. With Gcon v0.13.2, a patch of fixes found
on Haiku: SDL's windows appear there, and `./build.sh` builds the SDL
server by default; the classic font families (Helvetica, Times,
Courier, the Lucidas) fall back to `sans`, `serif` and `typewriter`
where the system lacks them; drawing that no event wait follows is
shown; a program's own resize, reported late by the window system, no
longer cuts the canvas.

## 0.13.1

No change to the extensions. With Gcon v0.13.1, a patch of fixes for
Haiku: the Wayland display server needs no `memfd_create`, `gcon run`
of source needs no `/dev/fd`, and the X11 and Wayland servers link
libnetwork there.

## 0.13.0

No change to the extensions. With Gcon v0.13.0, a minor version: the
function `sha256`, the SHA-256 digest of a string, which the language
server knows as Gcon's (hover, completion); and fixes: `{}` and `()`
vanish where icont takes them for an omitted expression, and `gcon vet`
of several files vets each module once, in its program.

## 0.12.1

No change to the extensions. With Gcon v0.12.1, a patch of fixes:
memory a program gives up is freed (closed windows, with their
clones, contexts and canvases; closed files' buffers), and the
library's bevelled drawing keeps no clones of every window.

## 0.12.0

No change to the extensions. With Gcon v0.12.0: the keyword `&pid`,
the process id of the running program, which the language server
knows as Gcon's (hover, completion).

## 0.11.1

No change to the extensions. With Gcon v0.11.1, a patch of fixes:
`icall.h`'s `ArgExternal` compiles, and gcon-vm builds without warnings
under GCC 15 and later.

## 0.11.0

With Gcon v0.11.0: the language server shows `gcon vet`'s new findings
(a kset mixed with a cset, uset or string; a procedure or global that
replaces a built-in that another file uses), and a global declared in
two files is one variable again, as in Icon 9.5, no longer an error.
Icon 9.5 source (`.icn`) is built and run by `gcon build` and `gcon
run`, but not edited with Gcon's tools: `gcon lsp`, `fmt` and `vet`
refuse it, naming `gcon cvt`.

## 0.10.0

With Gcon v0.10.0: the extensions are named Gcon and claim only
`.gcn` files (Icon 9.5's `.icn` files are icon95's extensions'). The
grammars take `with p do e` and Gcon's literals everywhere in a `.gcn`
file, and `gcon lsp` treats every file it opens as Gcon: Gcon's
built-ins are names in every file, `with` is a reserved word, and a
file not named `.gcn` is reported as not a Gcon file. Hovers show the
reference's examples as `gcon` code.

## 0.9.1

With Gcon v0.9.1, a faster collector; the extension is unchanged.

## 0.9.0

With Gcon v0.9.0: the grammars take Gcon's new literals, `$'...'` (a
uset) and `$"..."` (a string), and their `\[hex]` escapes; `u'...'`,
`\u` and `\U` are no longer Gcon's. The language server's semantic
tokens mark Gcon's built-ins where a file links `utf8` or `unicode`,
completes and documents the procedures of Gcon's library modules a
file links, and hovers show the reference's entries, now the text of
the Icon books; `gcon lsp fetch-docs` is gone.

## 0.8.2

With Gcon v0.8.2: highlighting is Icon 9.5's. The grammar colours only
Icon 9.5's built-in functions; Gcon's (`uchar`, `uclass`, `uord`,
`uset`, `uvalid`) are coloured by `gcon lsp`'s semantic tokens, only
where a file says `link unicode`. A file without it is coloured, as it
is checked, exactly as Icon 9.5, so the extension serves Arizona Icon's
programs too, and replaces icontools' extension, now retired.

## 0.8.1

With Gcon v0.8.1: the preprocessor's graphics symbol is
`_GCON_GRAPHICS`, `&features` says "Gcon graphics", and the documents
on the differences from Icon 9.5 are rewritten (no change to the
extension itself).

## 0.8.0

With Gcon v0.8.0, which is Icon 9.5, with Unicode by `link unicode`
per file: the grammar takes `\uXXXX` and `\UXXXXXX` as escapes, and
`..` as a range, in uset literals only (in a string or cset they are
9.5's: `\u` is the letter `u`, `..` two dots); `uclass` is highlighted
as a built-in; the language server labels the Unicode built-ins
"(link unicode)" and offers them only in a file that links it.

## 0.7.0

With Gcon v0.7.0: faster bit operations and reading of binary data,
subscripts that are only read made values, large integers as large as
memory allows, and `iand`, `ior` and `ixor` of large integers correct
where iconx is not (no change to the extension itself).

## 0.6.5

With Gcon v0.6.5: faster real arithmetic, division and remainder, gcon
built on systems it does not know by name (Haiku), and a built program
running on the gcon-vm it was built with (no change to the extension
itself).

## 0.6.4

With Gcon v0.6.4: Object Icon among the benchmarks' implementations, and
the performance documentation set out by implementation (no change to
the extension itself).

## 0.6.3

With Gcon v0.6.3: benchmark suites anyone can rerun on any Icon (no
change to the extension itself).

## 0.6.2

With Gcon v0.6.2, which runs programs faster: Jcon's benchmark programs
in 0.45 of the time iconx takes, where v0.6.1 took 0.74 (no change to
the extension itself).

## 0.6.1

With Gcon v0.6.1, whose X11, Cocoa and Wayland display servers now take
a closed dialog off the screen (no change to the extension itself).

## 0.6.0

With Gcon v0.6.0: a native Wayland display server, Linux built and
tested throughout, antialiasing as an attribute, outline fonts by
stb_truetype, `Font` naming the font found, and the Icon Program
Library's sources in the documentation. The language server keeps each
document's program between edits and frees it: far less memory and
time over a long session (no change to the extension itself).

## 0.5.0

With Gcon v0.5.0, whose graphics have native display servers: Cocoa on
macOS (antialiased, at the display's scale) and X11 elsewhere (Arizona
Icon's own pictures), built by default for the platform (no change to
the extension itself).

## 0.4.2

With Gcon v0.4.2, whose `\U` escape takes exactly 6 hex digits (as `\u`
takes exactly 4); the grammar highlights it so. `gcon doc` now serves in
the background, and its help pages link to each other and to the rest
of the documentation.

## 0.4.1

With Gcon v0.4.1, whose `gcon doc` serves the documentation, with
runnable examples (no change to the extension itself).

## 0.4.0

With Gcon v0.4.0, which documents itself (`gcon help`, `gcon doc`). The
extension is "Icon (Gcon)" now. Hover shows Gcon's own reference for
the built-in functions and keywords and for `uclass`, in place of the fetched
Arizona pages (still the fallback where there is no entry), and shows doc
comments formatted by Go's rules (paragraphs, code, lists). The language
server finds linked files in the workspace folders too, and warns of doc
comments that will not read as meant.

## 0.3.1

With gcon v0.3.1, which is faster (no change to the extension itself).

## 0.3.0

With gcon v0.3.0: highlights uset literals (`u'...'`) and the new built-ins
`uset`, `uord` and `uvalid` (`utf8valid` renamed); the built-ins `len`,
`readrunes`, `runes` and `bytes` are gone. The language server documents
the additions, reports uset literal errors, follows `link` into gcon's own
library (`lib/gcon`), and warns of a cset and a uset mixed and of a link
to the program's own file.

## 0.2.0

With gcon v0.2.0: highlights gcon's new built-in `readrunes`, and the
language server documents it and `reads`, which now reads bytes.

## 0.1.0

First release, forked from icontools' Icon extension: highlighting with
gcon's additions, and gcon's language server (diagnostics and vet
warnings, hover, definition, references, completion, signature help,
rename, formatting).
