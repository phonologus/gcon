# Gcon's standard library

Gcon will have a standard library of its own: a small, curated set of
procedures, documented in this tree as the built-in functions are, and
kept working with each release. It is still to be decided what belongs
in it.

Until then, Gcon's library, in `lib/gcon` ([where linked files are
found](help/library.md)), holds unicode, Gcon's [Unicode
support](unicode.md) and its [character classes](ref/uclass.md); regex,
Plan 9's [regular expressions](ref/regex.md); chan, [tasks and
channels](chan.md); json, [JSON read and written](ref/json.md); and
[the Icon Program Library's files that Gcon's programs need, ported to
Gcon](ipl/index.md): 42 files (`strings`, `lists`, `options`, `io`,
... in `lib/gcon`; `graphics`, `wopen`, the vidgets, `vsetup`,
`dialog`, ... in `lib/gcon/gprocs`), with their authors' header
comments, which document them. A program links them as an Icon program
links the IPL's; their one change is that `_Vbomb`, private by its
name, is `Vbomb`. These are the first list for the standard library.
The IPL itself is in the root too, as Arizona ships it, in `lib/ipl`
([where linked files are found](help/library.md)): Icon 9.5, which a
Gcon program links where `lib/gcon` has no port of the name.
