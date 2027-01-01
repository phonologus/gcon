# The reference

The built-in functions and keywords, as Gcon gives them. `gcon doc
NAME` shows one entry: `gcon doc find`, `gcon doc '&subject'`.

## The pages

- [Strings](strings.md): `center`, `char`, `detab`, `entab`, `left`, `map`,
  `ord`, `repl`, `reverse`, `right`, `trim`; `sha256` (Gcon's)
- [String scanning](scanning.md): `any`, `bal`, `find`, `many`, `match`,
  `move`, `pos`, `tab`, `upto`
- [Unicode](unicode.md): `gnext`, `gprev`, `uchar`, `ufull`, `uimage`, `umember`,
  `unext`, `uord`, `uprev`, `uset`, `uvalid`, `uwidth` (Gcon's)
- [Unicode character classes](uclass.md): `uclass` and its categories and
  scripts (Gcon's library module)
- [Regular expressions](regex.md): `regex`, `refind`, `rematch`, `resub`,
  `respan`, `rescan`, `reback` (Gcon's library module)
- [JSON](json.md): `jsondecode`, `jsonencode`, `jsonget`, `jsontrue`,
  `jsonfalse` (Gcon's library module)
- [Tasks and channels](chan.md): `go`, `ended`, `yield`, `chan`, `send`,
  `recv`, `finish`, `poll`, `offer`, `select`, `after`, `waitfor`, `sent`,
  `reader`, `line`, `bytes` (Gcon's library module)
- [Values and types](values.md): `args`, `copy`, `cset`, `function`,
  `image`, `integer`, `name`, `numeric`, `proc`, `real`, `serial`,
  `string`, `type`, `variable`
- [Structures](structures.md): `delete`, `get`, `insert`, `key`, `list`,
  `member`, `pop`, `pull`, `push`, `put`, `set`, `sort`, `sortf`, `table`
- [Numbers](numbers.md): `abs`, the trigonometric functions, `exp`, `log`,
  `sqrt`, the bit operations (`iand`, `ior`, `ixor`, `icom`, `ishift`),
  `seq`
- [Files](files.md): `open`, `close`, `read`, `reads`, `write`, `writes`,
  `seek`, `where`, `flush`, `remove`, `rename`, `chdir`; `arrived`, `kill`, `ttysize`,
  `wait` (Gcon's)
- [The program and its system](system.md): `exit`, `stop`, `runerr`,
  `errorclear`, `display`, `system`, `getenv`, `delay`, `collect`,
  `loadfunc`, the keyboard (`getch`, `getche`, `kbhit`);
  `switch` (Gcon's)
- [Operations](operators.md): the prefix, infix and other operations
- [Keywords](keywords.md): every keyword but the graphics keywords
- [Errors](errors.md): the messages of the preprocessor, the translator,
  the linker and a running program
- [Control structures](control.md): `every`, `if`, `while`, ..., and the
  generators
- [Graphics](graphics.md): opening windows, the attributes, the graphics
  functions and keywords; `ScaleArea`, `ToneArea` (Gcon's)

## Reading an entry

The entries for Icon 9.5's functions, operations, keywords and control
structures are the text of Appendix D, "Language Reference Manual", of
*The Icon Programming Language*, third edition, by Ralph E. Griswold
and Madge T. Griswold, which its authors placed in the public domain.
Where Icon has changed since the book (it describes version 9.3), an
**Icon 9.5:** paragraph says so; where Gcon differs from Icon 9.5, or
adds to it, a **Gcon:** paragraph does. The graphics entries are
likewise the text of *Graphics Programming in Icon* ([Graphics](graphics.md)
says how). The books' few plain slips are corrected silently, as a
reprint would (&region for &regions, a row described as a column). Each
entry ends with an example
of Gcon's, with the output it gives: `gcon doc -test` runs every example
and checks that output, so the entries are verified as the code is.

The book introduces its reference so (the rest of this section is the
book's, with `u` added for Gcon's usets):

The operations fall into four main categories: functions, operators,
keywords, and control structures. Functions, operators, and keywords
perform computations; control structures determine the order of
expression evaluation. Function names provide a vocabulary with a common
syntax in which computations are performed on argument lists. Different
operators, on the other hand, have different syntactic forms. They are
divided into prefix (unary) operators, infix (binary) operators, and
operators with distinctive syntax. Keywords all have a common syntax.

Data types are important in Icon, especially the types of data a
function or operator expects and the type it returns. Types are
indicated by letters as follows:

| Letter | Type | Letter | Type |
|---|---|---|---|
| c | cset | C | co-expression |
| f | file | L | list |
| i | integer | N | numeric (i or r) |
| n | null | R | record (any record type) |
| p | procedure | S | set |
| r | real | T | table |
| s | string | X | any structure type (R, L, S, or T) |
| x | any type | u | uset (Gcon's) |

In addition, the symbol v indicates a situation in which a variable is
required or always produced.

Numeric suffixes are used to distinguish different arguments of the same
type. For example, `center(s1, i, s2)` indicates that center() has three
arguments. The first and third are strings; the second is an integer.

The type of the result produced by a function follows the function
prototype, with a separating colon. For example, `center(s1, i, s2) :
s3` indicates that center() produces a string. The format of entries
for operators and keywords is similar.

The results for generators are indicated by a sequence, as in
`!s : s1, s2, ..., sn`.

Icon performs type conversion automatically if an argument does not have
the expected type, so the types of arguments may be different from the
expected type and still be acceptable. For example, center(s1, 10, s2)
and center(s1, "10", s2) produce the same result, since the string "10"
is converted to the integer 10.

Default values are provided automatically in some cases when an argument
is omitted (or has the null value). For example, the default for the
second argument of center() is 1, while the third argument defaults to a
single blank. Consequently, center(s1) is equivalent to center(s1, 1,
" "). Refer to the entry for [center()](strings.md#center) to see how
this information is shown.

Errors may occur for a variety of reasons. The possible errors and their
causes are listed for each function and operation. Again, see the entry
for center() for examples. In particular, note that a phrase such as "s
not string" means s is neither a string nor a type that can be converted
to a string.

In addition to the errors listed in the entries that follow, an error
also can occur if there is not enough memory to convert an argument to
the expected type. For example, converting a very long string to an
integer for use in a numerical computation conceivably could run out of
memory. Such errors are unlikely and are not listed.

Cross references among entries have two forms. Most cross references
refer to functions and operators that perform related computations, such
as center(), left(), and right(). There also are cross references among
operators and control structures with similar syntax, such as \*x and N1
\* N2, even though the computations performed are not related.

A list of generators appears at the end of [Control
structures](control.md#generators).

## Positions

Positions in strings are between characters, from 1 before the first
to `*s + 1` after the last; 0 and negative positions count from the
end (0 is after the last character). A range `s[i1:i2]` is taken in
either order. In Gcon, as in Icon 9.5, a position counts bytes.
