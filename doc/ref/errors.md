# Errors

The messages of Icon's errors, as Gcon gives them: those of the
preprocessor and the translator are icont's (`src/tests/oracle.sh` holds
`gcon build` to them), and those of a running program iconx's. The lists
are the text of Appendix G, "Error Messages", of *The Icon Programming
Language*, third edition (public domain, as the [reference](index.md)
says), with **Icon 9.5:** and **Gcon:** paragraphs where they differ.

The book introduces them so: the error messages are designed to be
self-explanatory. They are listed here for reference.

## Preprocessor errors

The messages for preprocessor errors are:

- \$define: "(" after name requires preceding space
- \$define: missing name
- \$define: unterminated literal
- \$ifdef/\$ifndef: missing name
- \$ifdef/\$ifndef: too many arguments
- \$include: invalid file name
- \$include: too many arguments
- \$line: invalid file name
- \$line: no line number
- \$line: too many arguments
- \$undef: missing name
- \$undef: too many arguments
- circular include
- explicit \$error
- extraneous arguments on \$else/\$endif
- filename: cannot open
- invalid preprocessing directive
- unexpected \$else
- unexpected \$endif
- unterminated \$if
- value redefined

## Syntax errors

There are many possible syntax errors. The actual source of an error may
precede the place where an erroneous construction is detected. The
messages for syntax errors are:

- end of file expected
- global, record, or procedure declaration expected
- invalid argument list
- invalid by clause
- invalid case clause
- invalid case control expression
- invalid create expression
- invalid declaration
- invalid default clause
- invalid do clause
- invalid else clause
- invalid every control expression
- invalid field name
- invalid global declaration
- invalid if control expression
- invalid initial expression
- invalid keyword construction
- invalid local declaration
- invalid argument
- invalid argument for unary operator
- invalid argument in alternation
- invalid argument in assignment
- invalid argument in augmented assignment
- invalid repeat expression
- invalid section
- invalid then clause
- invalid to clause
- invalid until control expression
- invalid while control expression
- link list expected
- missing colon
- missing colon or ampersand
- missing end
- missing field list in record declaration
- missing identifier
- missing left brace
- missing link file name
- missing of
- missing parameter list in procedure declaration
- missing procedure name
- missing record name
- missing right brace
- missing right brace or semicolon
- missing right bracket
- missing right bracket or ampersand
- missing right parenthesis
- missing semicolon
- missing semicolon or operator
- missing then
- syntax error

If any of these errors occurs in a program, no ucode files are produced
and the program is not linked.

**Gcon:** `gcon build` produces no ucode, but the same holds: a program
with an error is not built. Gcon's own literals add errors of their
own, each naming what is wrong: in a uset literal, a range without a
character on each side, three dots, a descending range, or one that
mixes a code point and a byte; a `\[hex]` escape without 1 to 6 hex
digits and a closing `]`, or naming no code point; `\u` and
`\U`, which name their new forms; and a uset literal, `$"..."` string or
`&uset` in a file that links neither `gcon` nor `unicode`.

## Linking error

There is one error that can occur during linking:

- inconsistent redeclaration

If this error occurs, no icode file is produced.

**Gcon:** a link that names no file is an error too ("cannot resolve
reference to file"), as it is for icont.

## Run-time errors

Run-time error messages are numbered and divided into categories,
depending on the nature of the error.

### Category 1: Invalid Type or Form

| Number | Message |
|---|---|
| 101 | integer expected or out of range |
| 102 | numeric expected |
| 103 | string expected |
| 104 | cset expected |
| 105 | file expected |
| 106 | procedure or integer expected |
| 107 | record expected |
| 108 | list expected |
| 109 | string or file expected |
| 110 | string or list expected |
| 111 | variable expected |
| 112 | invalid type to size operation |
| 113 | invalid type to random operation |
| 114 | invalid type to subscript operation |
| 115 | structure expected |
| 116 | invalid type to element generator |
| 117 | missing main procedure |
| 118 | co-expression expected |
| 119 | set expected |
| 120 | two csets or two sets expected |
| 121 | function not supported |
| 122 | set or table expected |
| 123 | invalid type |
| 124 | table expected |
| 125 | list, record, or set expected |
| 126 | list or record expected |

**Icon 9.5:** external values (see [loadfunc](system.md#loadfunc)) add
131, external expected; 132, incorrect external type; 133, invalid
external value; and 134, malformed external value. The graphics
facilities add 140, window expected; 141, program terminated by window
manager; 142, attempt to read/write on closed window; 143, malformed
event queue; 144, window system error; 145, bad window attribute; 146,
incorrect number of arguments to drawing function; and 147, window
attribute cannot be read or written as requested. 160, bad file
attribute, is `fattrib`'s, which Gcon does not provide.

**Gcon:** usets add 127, uset expected, and 128, cset and uset mixed;
`with` adds 156, step expected ([`with`](control.md#with-expr1-do-expr2)), and
157, kset expected under this step: a cset or uset given `any`, `many`,
`upto`, `bal` or `trim` under `&graphemes` or a procedure's step, which
cut a string into strings, not into letters a cset or uset could hold
(give a kset); and ksets add 158, kset expected: a kset combined with
a cset or uset, or `kset(x)` of a string ([kset](unicode.md#kset)).
Processes add 159, process expected: `kill(f)` or `close(f, "w")` of a file
not opened with `"pb"` ([kill](files.md#kill)).
Co-expressions add 160, co-expression neither new nor parked, 161,
activation of a parked co-expression, and 162, co-expression begun by
switch has ended ([switch](system.md#switch)).

### Category 2: Invalid Value or Computation

| Number | Message |
|---|---|
| 201 | division by zero |
| 202 | remaindering by zero |
| 203 | integer overflow |
| 204 | real overflow, underflow, or division by zero |
| 205 | invalid value |
| 206 | negative first argument to real exponentiation |
| 207 | invalid field name |
| 208 | second and third arguments to map of unequal length |
| 209 | invalid second argument to open |
| 210 | non-ascending arguments to detab/entab |
| 211 | by value equal to zero |
| 212 | attempt to read file not open for reading |
| 213 | attempt to write file not open for writing |
| 214 | input/output error |
| 215 | attempt to refresh &main |
| 216 | external function not found |

**Gcon:** `with` adds 220, position not on a boundary: a position that
falls inside an element of the step in force; and 221, step does not
segment the string: a step written in Gcon that fails before the end
of a string, or produces an end that is not after the last or past
the string's end (the offending value is the string).

### Category 3: Capacity Exceeded

| Number | Message |
|---|---|
| 301 | evaluation stack overflow |
| 302 | memory violation |
| 303 | inadequate space for evaluation stack |
| 304 | inadequate space in qualifier list |
| 305 | inadequate space for static allocation |
| 306 | inadequate space in string region |
| 307 | inadequate space in block region |
| 308 | system stack overflow in co-expression |
| 316 | interpreter stack too large |
| 318 | co-expression stack too large |

**Icon 9.5:** adds 300, interrupted, raised when the program receives a
quit signal (control-backslash); 316 and 318 are no longer raised.

**Gcon:** a quit signal ends the program as the system does, without
error 300.

### Category 4: Feature Not Implemented

| Number | Message |
|---|---|
| 401 | co-expressions not implemented |

**Icon 9.5:** co-expressions are always implemented, so 401 is no longer
raised. 402, program not compiled with debugging option, is raised by
`display` and `name` in a program compiled by Icon's optimizing compiler
without its debugging option; never in Gcon.

### Category 5: Programmer-Specified Error

| Number | Message |
|---|---|
| 500 | program malfunction |

**Icon 9.5:** adds 600, vidget usage error, which the IPL's visual
interface procedures raise (`vstd`).
