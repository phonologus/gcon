# How gicon is checked

Icon's own C sources are the authority on the language, so gicon is
checked against Arizona's icont and iconx:

- **The language:** 88 of the 89 programs in Icon's test suite give
  iconx's output exactly (`vm/tests/conformance.sh`); the other,
  `ilib`, differs only in a line that depends on the clock.
- **The front end** (preprocessor, parser and name resolution) is
  compared with icont itself on every Icon file in Arizona's source tree
  (`src/tests/oracle.sh`).
- **Graphics** are compared pixel for pixel with Arizona Icon's X11
  images (`ref.sh`), and the graphics programs gicon ships are run under
  gicon and under Arizona's own iconx, built with X11, their output
  compared (`arizona.sh`). They are also run in real windows, with
  scripted keys and clicks (`window.sh`).
- The runtime is tested under the address and undefined-behaviour
  sanitizers.

For gicon's own tools (`fmt`, `lsp` and `vet`),
gicon's recorded results are the reference: golden files, test programs,
and runs of 318 programs from the test suite and the IPL
(`vm/tests/expected.sh`). `src/tests/gicon.sh` builds a gicon root
from the checkout and runs these against it. The test drivers are
described in `design/development.md`.

## History

gicon is the Icon 9.5 build of
[Gcon](https://github.com/phonologus/gcon), a language that grows from
Icon: one source tree, built by `./build.sh --gicon` with Icon 9.5
alone as its language. It does what icon95, a separate Icon 9.5
edition of Gcon, did, from Gcon's own tree. Gcon was written first in Go, then ported to
C part by part, each part proved to give the same results as the Go
before the Go was removed (Gcon keeps it as the tag `go-reference`).
Its front end began as a fork of
[icontools](https://github.com/phonologus/icontools), which remains a
standalone formatter and language server for Arizona Icon.

## Licence

gicon is under the MIT licence; see the root's `LICENSE`. The Icon Program
Library in `lib/ipl` is in the public domain; `NOTICE`
reproduces the copyright notices on the card bitmaps in
`lib/ipl/gprocs/cardbits.icn`, as a precaution. The display servers'
vendored fonts and stb_truetype (`deps/fixed`, `deps/stb`) are in the
public domain.
