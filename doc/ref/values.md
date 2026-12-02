# Values and types

Converting values from one type to another, finding out what a value
is, and the procedures and variables of a running program.

## args

```
args(p) : i                             get number of procedure arguments
```

args(p) produces the number of arguments for procedure p. For procedures with a variable number of arguments, the value returned is the negative of the number of formal parameters.

| Error | |
|---|---|
| 106 | p not procedure |

**Icon 9.5:** for a built-in function with a variable number of arguments, such as `write`, `args` produces -1.

```icon
record point(x, y)
procedure p(a, b)
end
procedure q(a, b[])
end
procedure main()
   write(args(p), " ", args(q), " ", args(left), " ", args(write), " ", args(point))
end
```

Output:

```
2 -2 3 -1 2
```

**See also:** [proc()](#proc)

## copy

```
copy(x1) : x2                           copy value
```

copy(x1) produces a copy of x1 if x1 is a structure; otherwise it produces x1.

```icon
procedure main()
   L := [1, [2]]
   M := copy(L)
   M[1] := 9
   M[2][1] := 8
   write(L[1], " ", L[2][1])
end
```

Output:

```
1 8
```

**See also:** [serial](#serial).

## cset

```
cset(x) : c                             convert to cset
```

cset(x) produces a cset resulting from converting x, but fails if the conversion is not possible.

**Gcon:** a uset converts if its members are all one-byte strings, else cset fails; [uset](unicode.md#uset) converts the other way.

```icon
procedure main()
   write(image(cset("hello")))
   write(image(cset(2026)))
   write(cset([]) | "no")
end
```

Output:

```
'ehlo'
'026'
no
```

**See also:** [string](#string), [uset](unicode.md#uset).

## function

```
function() : s1, s2, ..., sn            generate function names
```

function() generates the names of the Icon (built-in) functions.

```icon
procedure main()
   every writes(function() \ 3, " ")
   write()
end
```

Output:

```
Active Alert Bg 
```

**See also:** [proc](#proc).

## image

```
image(x) : s                            produce string image
```

image(x) produces the string image for x.

**Gcon:** a string's image is exactly Icon 9.5's, its bytes: `image("café")` is `"caf\xc3\xa9"`. A uset's image is a `${...}` literal.

```icon
record point(x, y)
procedure main()
   write(image("tab\there"), " ", image('ab'), " ", image(&null))
   write(image([1, 2]), " ", image(point(1, 2)), " ", image(point))
   write(image(write), " ", image(main), " ", image(1e20))
end
```

Output:

```
"tab\there" 'ab' &null
list_1(2) record point_1(2) record constructor point
function write procedure main 1e+20
```

**See also:** [type](#type), [string](#string).

## integer

```
integer(x) : i                          convert to integer
```

integer(x) produces the integer resulting from converting x, but fails if the conversion is not possible.

```icon
procedure main()
   write(integer("12"), " ", integer(" 16r1F "), " ", integer("3.7"), " ", integer(-2.9))
   write(integer("twelve") | "no")
end
```

Output:

```
12 31 3 -2
no
```

**See also:** [numeric()](#numeric) and [real()](#real)

## name

```
name(v) : s                             produce name
```

name(v) produces the name of the variable v. If v is an identifier or a keyword that is a variable, the name of the identifier or keyword is produced. If v is a record field reference, the record type and field name are produced with a separating period. If v is a string, the name of the string and the subscript range are shown. If v is a subscripted list or table, the type name followed by the subscripting expression is produced.

| Error | |
|---|---|
| 111 | v not a variable |

```icon
record point(x, y)
global total
procedure main()
   r := point(1, 2)
   L := [1]
   write(name(total), " ", name(r.x), " ", name(L[1]), " ", name(&pos))
end
```

Output:

```
total point.x L[1] &pos
```

**See also:** [variable()](#variable)

## numeric

```
numeric(x) : N                          convert to numeric
```

numeric(x) produces an integer or real number resulting from converting x, but fails if the conversion is not possible.

```icon
procedure main()
   write(numeric("12"), " ", type(numeric("12")), " ", numeric("1.5"))
   write(numeric("x") | "no")
end
```

Output:

```
12 integer 1.5
no
```

**See also:** [integer()](#integer) and [real()](#real)

## proc

```
proc(s, i) : p                          convert to procedure
```

proc(s, i) produces the procedure, function, or operator corresponding to s, but fails if s is not the name of one. If s is the string name of an operator, i specifies the number of arguments: 1 for unary (prefix), 2 for binary (infix), and 3 for ternary. proc(s, 0) produces the built-in function named s even if the global identifier having that name has been assigned another value. proc(s, 0) fails if s is not the name of a function.

The first argument of proc() may be a procedure, function, or operator, in which case proc() simply returns the first argument.

| Default | |
|---|---|
| `i` | 1 |

| Errors | |
|---|---|
| 101 | i not integer |
| 205 | i not 0, 1, 2, or 3 |

```icon
procedure main()
   write(image(proc("left")), " ", image(proc("-", 1)), " ", image(proc("...", 3)))
   write(proc("+", 2)(3, 4))
   write(proc("nosuch") | "no")
end
```

Output:

```
function left function - function ...
7
no
```

**See also:** [args()](#args)

## real

```
real(x) : r                             convert to real
```

real(x) produces a real number resulting from converting x, but fails if the conversion is not possible.

```icon
procedure main()
   write(real(2), " ", real("1e3"), " ", real(" .5 "))
   write(real("x") | "no")
end
```

Output:

```
2.0 1000.0 0.5
no
```

**See also:** [integer()](#integer) and [numeric()](#numeric)

## serial

```
serial(x) : i                           produce serial number
```

serial(x) produces the serial number of x if it is a type that has one but fails otherwise.

```icon
procedure main()
   L := []
   write(serial(L), " ", serial([]), " ", serial(table()))
   write(serial(3) | "no")
end
```

Output:

```
1 2 1
no
```

**See also:** [image](#image).

## string

```
string(x) : s                           convert to string
```

string(x) produces a string resulting from converting x, but fails if the conversion is not possible.

```icon
procedure main()
   write(string(12), " ", string(1.5), " ", string('cba'))
   write(string([]) | "no")
end
```

Output:

```
12 1.5 abc
no
```

**See also:** [image](#image), [integer](#integer).

## type

```
type(x) : s                             produce type name
```

type(x) produces a string corresponding to the type of x.

**Gcon:** a uset's type is `"uset"`.

```icon
link gcon

record point(x, y)
procedure main()
   every writes(type(1 | 1.0 | "s" | 'c' | ${"c"} | &null | [] | point(1, 2) | write), " ")
   write()
end
```

Output:

```
integer real string cset uset null list point procedure 
```

**See also:** [image](#image).

## variable

```
variable(s) : v                         produce variable
```

Produces the variable for the identifier or keyword named s, but it fails if there is no such variable. Local identifiers override global identifiers.

| Error | |
|---|---|
| 103 | s not string |

```icon
global total
procedure main()
   local count
   count := 1
   variable("count") +:= 1
   variable("total") := 10
   write(count, " ", total)
   write(variable("nosuch") | "no")
end
```

Output:

```
2 10
no
```

**See also:** [name()](#name)

