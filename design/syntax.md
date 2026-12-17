# Icon syntax notes

Facts about Icon's surface syntax and name resolution that the Gcon front
end depends on, with their source in the reference tree. Carried over
from icontools (`design/design.md` at 9cf9615); keep it up to date here.

## Semicolon insertion

`icon/src/common/yylex.h` (around line 167): if a newline separates two
tokens, the first an *Ender* and the second a *Beginner*, the lexer returns
a `;` between them. Flags are in `icon/src/common/lextab.h`
(mirrored in `internal/token`, checked by `TestAgainstLextab`).

Surprises:

- Several binary-only operators are Beginners (`||`, `|||`, `**`, `++`,
  `--`, `==`, `===`, `~=`, `~==`, `~===`), because the grammar lets
  e.g. `||x` parse as `|(|x)`. So a line ending in an operand followed by a
  line starting with `||` gets a semicolon. Continuation lines must
  therefore end with the operator, not begin with it.
- `:=`, `<`, `>`, `%`, `,` and the augmented assignments are neither Beginner
  nor Ender, so a line may be broken safely after them.

Consequences for the formatter:

- Break a line only after a token that is not an Ender, or before a token
  that is not a Beginner.
- Join two lines only if no semicolon was inserted between them, or write
  the `;` explicitly.
- Self-check: re-lex the output and compare the token stream, including
  inserted semicolons, with the input.

## Preprocessor

`$define`, `$undef`, `$include`, `$ifdef`, `$ifndef`, `$else`, `$endif`,
`$line`, `$error` (`icon/src/common/ipp.c`). icont's parser sees only
expanded text. Our tools keep directives in the tree and do not expand them,
except where the LSP needs to resolve defined names.

`$(`, `$)`, `$<`, `$>` are digraphs for `{`, `}`, `[`, `]`, not directives.

## Comments

`#` to end of line. icont discards them (`yylex.h` around line 88); we keep
them as trivia.

## Grammar

`icon/src/h/grammar.h` (yacc). Error messages: `icon/src/h/parserr.h`.

## Lexical details (from `yylex.h`, `getopr` in `lextab.h`, `ipp.c`)

Confirmed against icont's own lexer on the whole corpus (see
`TestOracle`).

- **Operators** are matched greedily with no backtracking: `%:x` is an
  error, not `%` `:` `x`.
- **`.`** followed by a digit begins a real literal (`.5`); otherwise it is
  the DOT operator. `3.foo` is `3.` then `foo`.
- **Numbers**: `16rFF`, `2r101` (radix 2–36, digits case-insensitive);
  `1e10`, `1.5E-3`. `10x` is `10` then `x`.
- **Keywords** (`&subject`) are `&` followed by an identifier.
- **String/cset literals**:
  - A backslash takes the next character literally, *including a newline*,
    which continues the literal onto the next line.
  - `\^c` takes one more character, so `"\^""` is a complete literal.
  - Escapes (decoded by `src/lit.c`, `esc`): the book's are `\b \d \e
    \f \l \n \r \t \v`, `\'`, `\"`, `\\`, `\ddd` (octal), `\xdd` and
    `\^c`, and any other character after a backslash is itself (Appendix
    A). icont's table also takes the capitals `\B ... \V` as the lower
    case letters and `\8`, `\9` as `\b`, `\t`; gicon keeps that, gcon
    follows the book (2026-12-17, `design/book.md` R3). In both `\X41`
    is `X41`: only `\x` is hex.
  - `_` as the last non-blank on a line continues the literal at the first
    non-blank of the next line (blank lines are skipped too).
  - Otherwise an unescaped newline ends the literal with "unclosed quote".
  - A newline inside a continued literal does not count for semicolon
    insertion.
  - Gcon's literals, the uset `$'...'` and the string `$"..."`, are
    one token each: `$` directly followed by a quote begins it (in 9.5
    `$` before a quote is a syntax error, and ipp's `isdirective` lets
    `$'` and `$"` through at a line's start, `$` then punctuation), and
    the rest is read as a cset or string literal. `\[hex]` is an escape
    in them alone (2026-12-01, design.md "`utf8` and `unicode`").
  - The old uset literal, `u` directly followed by `'`, is gone
    (Sean, 2026-12-12): `u'x'` is `u` then a cset, as in Icon 9.5,
    and so a syntax error; until then it was one token, whose
    decoding reported "u'...' is now written $'...'".
- **Invalid characters** are skipped by icont without resetting the
  semicolon-insertion state; we emit ILLEGAL tokens with the same
  behaviour. An implicit semicolon is placed immediately before the
  Beginner that triggers it.
- **Directives**: a line whose first non-blank is `$`, followed by a blank
  or a non-punctuation character. So `$define` and `$ include` are
  directives, but `$(` at the start of a line is a digraph.
- **`#line n "file"`** comments make icont renumber lines. We always report
  physical positions, which is what editors need.
- **ipp predefines** the symbols in `src/h/features.h` (`_UNIX`, `_PIPES`,
  `_V9`, ...) as `1`, so code using them is expanded even with no
  `$define` in the file.

## Lexer output model

`lexer.Tokenize` returns every token with its *leading* trivia (Space,
Newline, Comment, Directive); trailing trivia at end of file hangs on the
EOF token. Implicit semicolons are zero-width SEMICOL tokens with
`Implicit` set. Concatenating trivia and token text reproduces the input
byte for byte. Offsets are bytes; `lexer.Lines` maps them to lines.

Not yet handled: code inside inactive `$ifdef` branches is lexed like any
other code, which can produce spurious errors. The formatter will need to
treat such regions verbatim.

## Parser

`syntax.Parse` is a hand-written recursive-descent parser over the token
stream, following `grammar.h`.

- **Precedence**: one function level per grammar level, loosest first:
  `&`; `?`; assignments and augmented assignments (right-assoc); `to ...
  by` (left); `|` (right); comparisons; `|| |||`; `+ - ++ --`;
  `* / % **`; `^` (right); `\ @ !` (binary); then prefix operators
  (including `not`), then postfix forms (`x[...]`, `x(...)`, `x{...}`,
  `x.f`).
- **Control structures** (`if`, `while`, `every`, `return`, `suspend`,
  `create`, `break`, ...) are at the tightest level but end in a full
  expression, and yacc's shift preference makes them extend as far right
  as possible: `x := if a then b else c + 1` puts `c + 1` in the else
  branch.
- **Unary forms of binary-only tokens** (`||x`, `--x`, `==x`, ...) parse as
  unary operators. icont treats `|`, `||` and `|||` prefixes all as
  repeated alternation.
- **Statement separators**: icont's procedure body is `{ nexpr ; }`, so
  the last expression before `end` needs `;` or a newline: `return 1 end`
  on one line is an error, in gicon too. The book's grammar (Appendix A)
  has no separator there, and gcon follows it (2026-12-17, `design/book.md`
  R4; `syntax.c`): `procedure main(); write(1) end` is a program. Case
  clauses are separated (not terminated) by `;`, so `{ 1: a; }` is an
  error, in both.
- **Empty lists**: `f()`, `f{}`, `[]`, `{}` have no elements in the tree;
  `f(a,,b)` has a nil middle element.
- **`{}` and `()` that vanish.** icont cannot tell `{}` and `()` (or one
  of them in parentheses or braces) from an omitted expression, so in
  four places they mean nothing at all: `if e1 then e2 else {}` has no
  else clause, and fails if `e1` fails; `[{}]` is `[]`; `f({})` passes
  no argument; `{}(e1, ..., en)` is `(e1, ..., en)`, and `{}()` fails.
  Elsewhere they are `&null`. The tree keeps them (fmt and lsp need
  them); gicon's compiler applies the rule (`omitted`, `src/compile.c`,
  `syn_omitted`; test `vm/tests/programs/omitted.gcn`, recorded from
  iconx). gcon took them for `&null` everywhere until 2026-12-10, when
  Jcon's `ast_sem`, which marks the four "dubious" and follows icont,
  showed it (the branch `infer`'s design.md, "Step 1 built"); since
  2026-12-17 gcon takes them for `&null` everywhere again, as the book
  does (`design/book.md` R2; `omitted.book.std`), and `gcon vet` warns of
  the four places in `.icn` files.
- **Not checked by the parser** (icont reports these from its symbol
  table): redeclared identifiers, inconsistent redeclaration of globals,
  unknown `&keywords`. These belong in a later semantic pass.

### Verification

`tools/icontok -t` replaces icont's code generator with a printer of the
parse tree it builds for each procedure. The tests map our tree to the
same form (`icontree_test.go`, mirroring the action macros in
`icont/tgrammar.c`) and compare:

- `TestOracle`: every corpus file. Both parsers accept or reject the same
  files, and all 7750 procedures produce identical trees, including leaf
  positions.
- `TestMutations`: random token deletions, duplications and swaps applied
  to corpus files (`MUTATIONS=n`, default 300). In a 30,000-mutant run,
  icont and we agreed on validity and trees in every case.


## Name resolution (`internal/sema`)

Follows icont (`tsym.c`, `lsym.c`, `lglob.c`). Within a procedure an
identifier is, in order: a parameter, local or static; a global (`global`,
procedure or record, in any linked file); a built-in function (a global of
the same name hides it); otherwise an implicit local, which `icont -u`
reports as an "undeclared identifier". Field names in `x.f` may denote
any record's field of that name.

Diagnostics, as icont: `redeclared identifier` (a name declared twice in
one procedure), `inconsistent redeclaration` (two procedures/records of
the same name, at the later one; a `global` may share a name with a
procedure or record), `invalid keyword`, and, as warnings, undeclared
identifiers (suppressed when some linked file cannot be found).

Preprocessor symbols (`$define`, through `$include`d files, and the
predefined `_UNIX` etc.) take precedence over everything, as icont
substitutes them before parsing; each is in force from its `$define` (or
the `$include`) to a `$undef` or redefinition.

One check icont does not make: assigning to a built-in function
(`name := ...`) is reported as a warning, since it replaces that function
throughout the program; usually it is a variable that happens to share
the function's name. Assigning to procedures and record constructors is
an Icon idiom (e.g. `InitProc := 1` to make a procedure a no-op, or
swapping procedures with `:=:`) and is not reported.

Unlike icont, undeclared identifiers are reported in every procedure: the
icont linker first discards procedures unreachable from `main` or an
`invocable` declaration, so it reports only reachable ones.

Verified with `icont -s -u` on the 561 corpus files that stand alone (no
`link`), comparing only reachable procedures, and ignoring graphics
functions (the oracle's icont is built without graphics).

## Loops: `next`, `break` and `suspend` (`tcode.c`, `N_Loop`)

icont compiles `suspend e1 do e2` as `every e1 do e2` (its loop type is
`EVERY`, "like every ... do for next"): it is the context of `break` and
`next` in both e1 and e2. `next` resumes e1; `break e` leaves the
suspend, which then produces e's results; exhausted, it fails. In the
control expression of `every` or `suspend`, `next` is icont's `efail`
with no `unmark`: the same as `&fail` there (`every write((1 to 2) |
next)` ends after 2; `if next then 1 else 2` is 2). In a body, and in
the control expression of `while` and `until`, `next` goes on to the
loop's next value or test. Found by icon-tests' `jcon/nextctl`
(2026-12-16); gcon's tests `vm/tests/programs/nextloop`.

## Lines (`tcode.c`, `setloc`; iconx's `findline`)

icont marks a line (`setloc`: ucode's `line` and `colm`) only before
certain operations, at a token of their own: an operator's token
(unary, binary, augmented, `to`, the section's `:`, `+:` or `-:`), a
call's `(`, a subscript's `[`, a list's `[`, a field's `.`, a
keyword's `&`, a case clause's `:` (its `===`), `create` (before
`coret`, after the body), limitation (the left operand's location,
after the count), scanning (the `?`, before `bscan` and before
`escan`), `return` (before `pret` and before `pfail`), `fail`,
`suspend` (after e1, before `psusp`), and `end` (before the final
`pfail`). Identifiers, literals, `!` (application), `|`, `&`, `not`,
`if` and the loops have none. A node's location is the grammar's
(`tgrammar.c`'s `treeN(..., loc, ...)`): unary `not`, `|`, `||`, `|||`
and limitation take the operand's; a parenthesis of one expression the
expression's, of several the `(`; a block of several its last `;`. The
line table has an entry per mark, at its pc.

iconx reports a call (`&trace`), an error ("Line N"), a traceback's
"from line" and `&line` at the ipc after the instruction: the line of
the mark that comes straight after it, if one does (no other op
between), and else the instruction's own. So `write(&line,` / `&line)`
on lines 11 and 12 writes 12 then 11: the first `&line` takes the second
one's mark, the second the call's `(`. Returns, failures,
suspensions and co-expression traces use ipc - 1, the instruction's
own line; "resumed" is the line of the instruction that failed (iconx
traces before restoring the ipc; below).

Gcon keeps an instruction's line in the instruction. The compiler
(`src/compile.c`) follows icont: `opline(t)` is `setloc` (the line
becomes t's), `pending(lo)` marks the operation's instructions just
emitted, and `plain` is any other op icont emits between (`var`,
`pnull`, `mark`, `unmark`, `pop`, ...). An `opline` that comes while
an operation is still pending gives it the new line, as iconx's ipc
after it would find. Checked against iconx by icon-tests' `messages`,
icon/tests/general traced (`TRACE=-1`), and
`vm/tests/programs/traceback/lines` (2026-12-16).

"resumed" (2026-12-17). iconx traces it at the ipc - 1 of the failure
that reaches the suspended procedure: the line of the instruction that
failed into it; none (an empty location) where the failure first left
one of icont's `mark0` frames, whose failure ipc is 0 (an `every`'s
control and body, a `suspend`'s, an `if`'s condition with no `else`, a
`while`'s condition, a `case`'s control, `|e`'s first evaluation); and
where an alternation resumes an alternative it suspended (`esusp`: all
but its last), the line of that `esusp`, where the alternative ends.
Gcon does the same at no cost at run time: the compiler gives each jump
to a resume from an instruction of another line a copy of the resume
with that line (`resumecopies`, which counts the `mark0` frames as icont
emits them), an `every`'s or `suspend`'s body ends in a goto (the
loader threads it away) as icont's `unmark`, `efail`, and a suspended
alternative's label is a copy whose line stands. An alternation's
resume, an igoto, goes where a label held in a temporary says, so
gcon-vm, tracing, notes the igoto that failed into a resume (`viaigoto`)
and traces "resumed" at its line: one test of `&trace` per igoto, which
runs only when an alternation or an `if` is resumed. Checked by
`vm/tests/programs/traceback/resumelines` and icon/tests/general traced.
