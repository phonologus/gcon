# Gcon's standard library

Gcon will have a standard library of its own: a small, curated set of
procedures, documented in this tree as the built-in functions are, and
kept working with each release. It is still to be decided what belongs
in it.

Until then, Gcon ships [the Icon Program Library](ipl/index.md) as
Arizona wrote it, so that Icon programs that `link` it run unchanged.
Its files marked as candidates are the first list for the standard
library: those that Gcon's own programs (vib and the graphics programs
in `bin`) need.

Gcon's own library, in `lib/gcon` and searched after the IPL
([where linked files are found](help/library.md)), holds unicode,
Gcon's [Unicode support](unicode.md) and its
[character classes](ref/uclass.md), and the candidates themselves,
ported to Gcon: the IPL's 43 files that Gcon's programs need (`strings`,
`lists`, `options`, `io`, ... in `lib/gcon`; `graphics`, `wopen`, the
vidgets, `vsetup`, `dialog`, ... in `lib/gcon/gprocs`), with their
authors' header comments, which document them. A `.gcn` program links
them as an Icon program links the IPL's; their one change is that
`_Vbomb`, private in a `.gcn` file by its name, is `Vbomb`.
