# Book conformance: rulings

Each place where Gcon follows the book and icont does not (design.md,
"Proposed (Sean, 2026-12-17): Gcon conforms to the book"). gicon keeps
icont's behaviour in every case below.

The definition is Todd Proebsting's, from icon-tests'
`doc/CONFORMANCE.md`:
- The book governs: *The Icon Programming Language*, third edition,
  as amended by the 9.5 release notes.
- Where every document is silent, icont is the guide: a difference
  there is from the implementation, not the language.

Each ruling gives:
- the citation, with page and quotation (the book is in the public
  domain: `books/iconbook.pdf` in the workspace);
- what icont does and what the book requires;
- the ruling;
- its status: **proposed** (Sean to confirm), **ruled**, or **built**
  (with its test).

A ruling that needs reading between the lines says so.

## R1. Sections that run off the string or list

`"abc"[-3+:5]`, `"abc"[2-:3]`, and the same on lists.

- **Book**: Appendix D, pp. 304-305, `x1[i1+:i2]`: "produces the
  substring of x1 between i1 and i1 + i2 ... In either case, i1 and i2
  may be nonpositive. In either case, the subscripting operation fails
  if a subscript is out of range." `x1[i1-:i2]` has the same words.
  Chapter 4, pp. 57-58, where the book defines the notation rather
  than listing it: "Range specifications also can be given by a
  position and an offset from that position. The range specification
  i+:j specifies a substring starting at i of length j. The offset can
  be negative: i-:j specifies a substring starting at i but consisting
  of the j characters to the left of i, rather than to the right."
- **icont**: does the arithmetic before converting `i1` to a position:
  - `"abc"[-3+:5]` is `"abc"[-3:2]`, which is `"a"`;
  - `"abc"[2-:3]` is `"abc"[2:-1]`, which is `"b"`;
  - `[1,2,3][-3+:5]` is a list of one element.
- **The book's reading**: `i1` is a position, here 1, so the section
  ends at 6, which is out of range, and the section fails. This is
  Todd's check (`section.string.plus-past-end`, `minus-before-start`)
  and Jcon's ("Subscripting" in Jcon's notes on its differences).
- **Contested**: "between i1 and i1 + i2", taken literally with a
  nonpositive `i1`, is icont's arithmetic. The ruling rests on "fails
  if a subscript is out of range" and on "may be nonpositive" meaning
  a position counted from the right, not a number added to.
- **What icont gives**, against Chapter 4's words, for `s := "abc"`:

  | Expression | Chapter 4 | icont |
  |---|---|---|
  | `s[0+:1]` | 1 character starting at the end: fails | `"abc"` |
  | `s[-1+:2]` | 2 characters starting at the last: fails | `"ab"` |
  | `s[3-:3]` | 3 characters to the left of position 3: fails | `"c"` |
  | `s[-3+:5]` | 5 characters from the start: fails | `"a"` |

  A nonpositive subscript is a notation for counting from the right.
  Where icont's arithmetic crosses zero, the count switches ends, and
  the section is neither "of length j" nor "the j characters to the
  left".
- **First ruling (Sean, 2026-12-17, morning), since reversed**:
  icont's. The `5` is not a subscript but a difference between
  subscripts, applied to the subscript as written (`-3`, in range),
  giving `2`, also in range, so nothing is out of range. That is the
  literal reading of Appendix D's "between i1 and i1 + i2", and the
  case for icont: `s[i+:j]` is exactly `s[i:i+j]`, as icont compiles
  it, and has been for 30 years.
- **Ruling (Sean, 2026-12-17)**: the book's reading. `i1` is converted
  to a position first; the section runs `i2` from there and fails if
  it runs past either end. Two reasons:
  - Chapter 4 defines the notation, and Appendix D's "between i1 and
    i1 + i2" is its shorthand. icont contradicts Chapter 4 in exactly
    the cases where the arithmetic crosses an end.
  - Informed opinion: Jcon's authors, Gregg Townsend and Todd
    Proebsting, judged icont's behaviour "arguably an implementation
    error" in 1998 (below), and Todd holds the same today.
    Overruling that would need a compelling reason, and there is none:
    no real program reaches the case (measured, below).

  gicon keeps icont's behaviour. The reference (`doc/ref`, `gicon/doc/ref`,
  operators, `x1[i1+:i2]` and `x1[i1-:i2]`) now quotes Chapter 4, and
  notes the difference: under "Gcon:" in gcon's, "Icon 9.5:" in gicon's.
  Status: built (2026-12-17). The only ruling with work in gcon-vm:
  gcon's compiler emits the operation `+:` or `-:` (`vm/src/ops.c`,
  `offset`: i converted to a position, j added or subtracted, failure
  past either end) where gicon's emits icont's `+` or `-`, and `[:]`
  follows both. A bad i or j is error 101 in gcon (icont's `+` gives
  102); the traceback shows `{"abc"[2+:"a"]}`. Tests:
  `vm/tests/programs/book.gcn` (every i and j from -4 to 4),
  `traceback/lines` and `psect` (`.book.std`, `.book.err`), Arizona's
  `lists` and `substring` (`vm/tests/book/general`, and
  `expected/tests-general/*.book.out`).
- **History**: Jcon has failed these sections since 1998 (`81ed7e5`,
  by "gmt", Gregg Townsend; Jcon is his and Todd Proebsting's). Its
  `doc/diffs.md`: "Version 9 of Icon allows
  wrap-around subscripting of strings and lists, for example
  `s[-3+:5]`. This is arguably an implementation error, and such
  expressions fail in Jcon." Arizona's own `tests/general/substring.icn`
  records icont's sections. Its comment "#some SHOULD fail" is true
  under either reading, so it settles nothing.
- **Measured (2026-12-17)**: a survey build (in scratch, never
  committed) logged each `+:` or `-:` section where the two readings
  differ. The corpora that ran on it were:
  - Arizona's `tests/general` and IPL programs (`expected.sh`,
    `conformance.sh`);
  - gcon's `vm/tests/programs`, `bmark.sh` and `shootout.sh`;
  - icon-tests' correctness, messages and performance programs;
  - troff in Gcon's whole suite (555 lines with sections, thousands of
    pages set);
  - `self/`'s workload.

  Only tests written to probe this behaviour differ:
  - `tests/general/substring.icn` (and its copies in Jcon and
    icon-tests), cases F and G;
  - Jcon's `lists.icn` (`x[-3+:6]`, `x[3-:6]`, "# should fail");
  - Todd's two checks.

  No program that does real work reaches the case, under either
  reading.

## R2. `()` and `{}` are expressions

icont gives four results the book does not (`design/syntax.md`, "`{}`
and `()` that vanish"):

| Form | icont | The book |
|---|---|---|
| `[()]`, `[{}]` | `[]` | a list of one `&null` |
| `f(())`, `f({})` | no argument | one argument, `&null` |
| `if e1 then e2 else {}` | no else clause: fails if `e1` fails | `&null` if `e1` fails |
| `{}(e1, ..., en)` | `(e1, ..., en)`; `{}()` fails | invokes `&null`: run-time error 106 |

- **Book**: Appendix A, pp. 250-252. These are all expressions:
  - parenthesized-expression: `( expression`<sub>opt</sub>` )`;
  - compound-expression: `{ expression-sequence }`.

  The grammar's other rules take them as written expressions:
  - list-expression: `[ expression-list ]`;
  - invocation-expression: `expression`<sub>opt</sub>` ( expression-list )`;
  - else-clause: `else expression`.

  An omitted expression is a different thing. p. 31: "If an argument
  is omitted, as in write(), the value of that argument is null";
  Appendix D, p. 304: "[ ] produces an empty list".
- **icont**: its parser makes one node, `N_Empty`, for an omitted
  expression and for `()` or `{}` as written. `Paren` and `Brace` in
  `src/icont/tgrammar.c` return what is inside them, unchanged. The
  code generator then counts an `N_Empty` argument list as no elements
  (`tcode.c`, `N_List` and `N_Invok`), and an `N_Empty` else clause as
  none (`N_If`).
- **Read between the lines**: the book never gives the value of `()`
  or `{}` alone. `&null` is inferred, as follows:
  - icont gives `&null` everywhere else;
  - the book gives `&null` for an omitted argument (p. 31) and for an
    omitted `return` expression.
- **The sharpest consequence**: `{}(e1, ..., en)` invokes `&null`.
  Appendix D, p. 305, `x(x1, ..., xn)`: "Errors: 106 x not procedure
  or integer".
- **Ruling (Sean, 2026-12-17)**: as the table's last column: `()` and
  `{}` are `&null` wherever they appear. Status: built (2026-12-17):
  `omitted` in `src/compile.c` is `syn_omitted` only under `GCON_ICON`;
  tests `omitted.book.std`, `book.gcn`.
- **Considered: that `()` and `{}` fail.** That would match icont in
  two of the four forms (`else {}` and `{}()` fail), but it would
  change every other use, all `&null` under icont today:
  - `x := ()` would leave `x` as it was;
  - `if c then {}` would fail exactly when `c` succeeds;
  - `case 1 of { 1: {} }` would fail.

  `&null` changes only the four forms where icont is inconsistent with
  itself, and gives `()` and `{}` one meaning everywhere. Failure would
  also need a rule the book does not have: it gives every omitted
  expression it speaks of the value `&null`.
- **The corpus** (IPL and `icon/tests`): seven empty `{}` and no
  `[()]`, `f(())` or `({})`. All seven are in statement position,
  meaning "do nothing", where neither choice changes what the program
  does:
  - `procs/datetime.icn` 574 and `procs/io.icn` 522: `0: {}`;
  - `progs/conman.icn` 223 and 226: `then { }`;
  - `gpacks/ged/textedit.icn`: `else {}`, `"r" | "\r": {}`, `then {}`.

## R3. Escapes the book does not list

- **Book**: Appendix A, pp. 254-255. The escapes are:

  ```
  \b \d \e \f \l \n \r \t \v \' \" \\ \ddd \xdd \^c
  ```

  It says "\ddd stands for the character with octal code ddd, where d
  is an octal digit 0, 1, ..., 7", and "If the character following a
  backslash is not one of those in the preceding list, the backslash
  is ignored. Therefore, \a stands for a."
- **icont**: its escape table (`src/h/esctab.h`) has more escapes than
  the list:
  - `"\8"` and `"\9"` are the characters 8 and 9 (the octal digits'
    row of the table runs on);
  - `\B \D \E \F \L \N \R \T \V` are the escapes of the matching lower
    case letters (`"\N"` is a newline).
- **Ruling**:
  - `"\8"` is `"8"` and `"\9"` is `"9"`;
  - each capital letter stands for itself (`"\N"` is `"N"`).

  Ruled (Sean, 2026-12-17), as proposed. Status: built (2026-12-17):
  `esc` in `src/lit.c`, icont's extra entries under `GCON_ICON`; tests
  `escapes.book.std`, `strings.book.std`, `book.gcn`.

## R4. `end` after an expression on the same line

`procedure main(); write("hi") end`, all on one line.

- **Book**: Appendix A, pp. 248-249 and 256:
  - procedure-declaration: `header locals`<sub>opt</sub>
    `initial-clause`<sub>opt</sub> `expression-sequence`<sub>opt</sub>
    `end`, with no separator before `end`;
  - expression-sequence: `expression`<sub>opt</sub>, or
    `expression`<sub>opt</sub> `; expression-sequence`;
  - p. 256: a semicolon is inserted "at the end of a line if an
    expression ends on that line and the next line begins with
    another expression". `end` does not begin an expression, so no
    semicolon is needed or inserted.
- **icont**: refuses the program ("missing semicolon or operator").
  Its grammar makes a procedure body `{ nexpr ; }`, so the last
  expression needs a `;`, or a line break, which inserts one
  (`design/syntax.md`, "Statement separators").
- **Ruling (Sean, 2026-12-17)**: accept it, as the grammar does. Gcon
  would accept more programs than icont, and change none that icont
  accepts. Todd's `syntax.end-after-expression` (required) checks it.
  Found by icon-tests. Status: built (2026-12-17): `src/syntax.c`'s
  procedure body, `end` a separator in gcon; tests `bookend.gcn`, and
  in `src/tests/gicon.sh` gicon's refusal.

## How icon-tests classes these (2026-12-17)

Todd's suite added 57 checks from our list (2630f73, 334 in all).
gcon fails 10 of them, icont 13:
- **R1**: `section.string.plus-past-end` and `minus-before-start`,
  class required. Both gcon and icont fail them today; R1, as
  ruled, passes them.
- **R2**: `empty.paren-in-list`, `paren-argument`, `brace-else` and
  `brace-invoked`, class sensible (his class for what the documents do
  not settle, where icont does something odd). Each expects what R2
  rules.
- **R3**: `escape.eight-nine`, `capitals` and `cset`, class required.
- **R4**: `syntax.end-after-expression`, class required.
- **icont alone**: `bits.large.*`, where Gcon is already correct.

Built (2026-12-17): gcon passes all 330 checks that pass or fail (the
other 4 are sysdef, information); gicon fails the 10 as icont does,
and passes the `bits.large.*` three. In the correctness suite,
which compares with icont's output, gcon differs where these
programs try the ruled corners: `jcon/emptyexp`, `jcon/lists`,
`jcon/substring` and `language/more` (`s[3+:i]` for i below 0);
`jcon/nargs` as before (`open` as icont without graphics). messages:
81 of 81.

## Where the book is silent: icont kept

Not rulings, but recorded so that no one has to look again:
- `"\x"` with no hex digit after it is NUL.
- An octal escape above `\377` keeps its low eight bits: `"\777"` is
  `"\xff"`.
- `\^c` is the low five bits of any character `c`: `"\^?"` is
  `"\x1f"`, not DEL. The book says "the character corresponding to
  the five low-order bits of c", so this case is in fact defined.

## Before this list: iconx's bugs

Already in both builds, since 2026-11-29: large-integer `iand`, `ior`
and `ixor`, where iconx is wrong. Gcon and gicon give the correct
values (CLAUDE.md, the working agreement). That is a different kind of
departure: iconx contradicts arithmetic, not the book's text.

## To survey

- Jcon's notes on its differences from Arizona's Icon, as a
  cross-check. The Icon website's pages are not redistributable, so
  read them; never copy them.
- The rest of Appendix D, entry by entry, against icont. Todd's suite
  covers part of it.
- The 9.5 release notes' amendments, which Todd's suite checks.
