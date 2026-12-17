# How Gcon is checked

Icon's own C sources are the authority on the language, but in the
few corners where they differ from its book, Gcon follows the book
([where the book and icont differ](icon95.md#where-the-book-and-icont-differ));
gicon follows icont throughout. So Gcon is checked against Arizona's
icont and iconx:

- **The language:** 86 of the 89 programs in Icon's test suite give
  iconx's output exactly under Gcon (`vm/tests/conformance.sh`), and 88
  under gicon; the other, `ilib`, differs only in a line that depends
  on the clock. The two between, `lists` and `substring`, try sections
  that run past an end, where Gcon follows the book: Gcon's own output
  is recorded for them.
- **The front end** (preprocessor, parser and name resolution) is
  compared with icont itself on every Icon file in Arizona's source tree
  (`src/tests/oracle.sh`).
- **Graphics** are compared pixel for pixel with Arizona Icon's X11
  images (`ref.sh`), and the graphics programs Gcon ships are run under
  Gcon and under Arizona's own iconx, built with X11, their output
  compared (`arizona.sh`). They are also run in real windows, with
  scripted keys and clicks (`window.sh`).
- The runtime is tested under the address and undefined-behaviour
  sanitizers.

For Gcon's own additions (`fmt`, `lsp`, `vet` and `link unicode`),
Gcon's recorded results are the reference: golden files, test programs,
and runs of 318 programs from the test suite and the IPL
(`vm/tests/expected.sh`). The test drivers are described in `design/development.md`.

## History

Gcon was written first in Go. It was then ported to C part by part, and
each part was proved to give the same results as the Go before the Go
was removed. The Go is kept as the tag `go-reference`. The `g` came from
Go; it can stand for graphics now. The front end began as a fork of
[icontools](https://github.com/phonologus/icontools), which remains a
standalone formatter and language server for Arizona Icon.

## Licence

Gcon is under the MIT licence; see the root's `LICENSE`. The Icon Program
Library's files ported to Gcon, in `lib/gcon` and `progs`, are in the
public domain (`NOTICE`). The display servers'
vendored fonts and stb_truetype (`deps/fixed`, `deps/stb`) are in the
public domain, and the Unicode Character Database in `deps/unicode` is under the Unicode
License v3 (`deps/unicode/LICENSE`).
