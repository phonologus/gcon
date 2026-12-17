# Operations

Icon's operators: prefix, infix and the others, as Gcon gives them (Gcon adds usets to the cset operations: [Unicode](unicode.md)).

## Prefix operations

In a prefix operation, the operator symbol appears before the argument on which it operates. If evaluation of the argument fails, the operation is not performed. If the argument generates a sequence of results, the operation may be performed several times.

There are comparatively few prefix operations. They are listed in the order of the types of arguments: numeric, cset, string, co-expression, and then those that apply to arguments of several different types.

### +N

```
+N : N                                  compute positive
```

+N produces the numeric value of N.

| Error | |
|---|---|
| 102 | N not integer or real |

**See also:** N1 + N2

### -N

```
-N : N                                  compute negative
```

-N produces the negative of N.

| Errors | |
|---|---|
| 102 | N not integer or real |
| 203 | integer overflow |

**See also:** N1 - N2

### ~c1

```
~c1 : c2                                compute cset complement
```

~c1 produces the cset complement of c1 with respect to &cset.

| Error | |
|---|---|
| 104 | c1 not cset |

### =s

```
=s : s                                  match string in scanning
```

=s is equivalent to tab(match(s)).

| Error | |
|---|---|
| 103 | s1 not string |

**See also:** match(), tab(), and N1 = N2

### @C

```
@C : x                                  activate co-expression
```

@C produces the outcome of activating C.

| Error | |
|---|---|
| 118 | C not co-expression |

**See also:** x @ C

### ^C1

```
^C1 : C2                                create refreshed co-expression
```

^C1 produces a refreshed copy of C1.

| Error | |
|---|---|
| 118 | C1 not co-expression |

**See also:** N1 ^ N2

### \*x

```
*x : i                                  compute size
```

\*x produces the size of x.

| Error | |
|---|---|
| 112 | x not cset, string, co-expression, or a structure |

**See also:** N1 \* N2

### ?x1

```
?x1 : x2                                generate random value
```

If x1 is an integer, ?x1 produces a number from a pseudorandom sequence. If x1 > 0, it produces an integer in range 1 to x1, inclusive. If x1 = 0, it produces a real number in range 0.0 to 1.0.

If x1 is a string, ?x1 produces a randomly selected one-character substring of x1 that is a variable if x1 is a variable.

If x1 is a list or record, ?x1 produces a randomly selected element, which is a variable, from x1.

If x1 is a set, ?x1 produces a randomly selected member of x1.

If x1 is a table, ?x1 produces the value of a randomly selected element of x1 as a variable.

| Errors | |
|---|---|
| 113 | x1 not integer, string, or a structure |
| 205 | x1 \< 0 |

**See also:** s ? expr

### !x1

```
!x1 : x2, x3, ..., xn                   generate values
```

If x1 is a file, !x1 generates the remaining lines of x1.

If x1 is a string, !x1 generates the one-character substrings of x1, and produces variables if x1 is a variable.

If x1 is a list or record, !x1 generates the elements of x1, which are variables. The order of generation is from the beginning to the end.

If x1 is a set, !x1 generates the members of x1 in no predictable order.

If x1 is a table, !x1 generates the elements of x1 as variables in no predictable order.

| Errors | |
|---|---|
| 103 | x1 originally string, but type changed between resumptions |
| 116 | x1 not string, file, or a structure |
| 212 | x1 is file but not open for reading |

### /x

```
/x : x                                  check for null value
```

/x produces x if the value of x is the null value, but fails otherwise. It produces a variable if x is a variable.

**See also:** N1 / N2

### \\x

```
\x : x                                  check for non-null value
```

\\x produces x if the value of x is not the null value, but fails otherwise. It produces a variable if x is a variable.

**See also:** expr \\ i

### .x

```
.x : x                                  dereference variable
```

.x produces the value of x.

**See also:** R. f

## Infix operations

In an infix operation, an operator symbol stands between the two arguments on which it operates. If evaluation of an argument fails, the operation is not performed. If an argument generates a sequence of results, the operation may be performed several times.

There are many infix operations. They are listed first by those that perform computations (such as N1 + N2) and then by those that perform comparisons (such as N1 < N2). Assignment operations are listed last. See the index, if necessary.

### N1 + N2

```
N1 + N2 : N3                            compute sum
```

N1 + N2 produces the sum of N1 and N2.

| Errors | |
|---|---|
| 102 | N1 or N2 not integer or real |
| 203 | integer overflow |
| 204 | real overflow or underflow |

**See also:** +N

### N1 - N2

```
N1 - N2 : N3                            compute difference
```

N1 - N2 produces the difference of N1 and N2.

| Errors | |
|---|---|
| 102 | N1 or N2 not integer or real |
| 203 | integer overflow |
| 204 | real overflow or underflow |

**See also:** N

### N1 \* N2

```
N1 * N2 : N3                            compute product
```

N1 \* N2 produces the product of N1 and N2.

| Errors | |
|---|---|
| 102 | N1 or N2 not integer or real |
| 203 | integer overflow |
| 204 | real overflow or underflow |

**See also:** \*x

### N1 / N2

```
N1 / N2 : N3                            compute quotient
```

N1 / N2 produces the quotient of N1 and N2.

| Errors | |
|---|---|
| 102 | N1 or N2 not integer or real |
| 201 | N2 = 0 |
| 204 | real overflow or underflow |

**See also:** /x

### N1 % N2

```
N1 % N2 : N3                            compute remainder
```

N1 % N2 produces the remainder of N1 divided by N2. The sign of the result is the sign of N1.

| Errors | |
|---|---|
| 102 | N1 or N2 not integer or real |
| 202 | N2 = 0 |
| 204 | real overflow or underflow |

### N1 ^ N2

```
N1 ^ N2 : N3                            compute exponential
```

N1 ^ N2 produces N1 raised to the power N2.

| Errors | |
|---|---|
| 102 | N1 or N2 not integer or real |
| 204 | real overflow, underflow, or N1 = 0 and N2 \<= 0 |
| 206 | N1 \< 0 and N2 real |

**See also:** ^C, exp(), and sqrt()

### x1 ++ x2

```
x1 ++ x2 : x3                           compute cset or set union
```

x1 ++ x2 produces the cset or set union of x1 and x2.

| Error | |
|---|---|
| 120 | x1 and x2 not both cset or both set |

### x1 -- x2

```
x1 -- x2 : x3                           compute cset or set difference
```

x1 -- x2 produces the cset or set difference of x1 and x2.

| Error | |
|---|---|
| 120 | x1 and x2 not both cset or both set |

### x1 \*\* x2

```
x1 ** x2 : x3                           cset or set intersection
```

x1 \*\* x2 produces the cset or set intersection of x1 and x2.

| Error | |
|---|---|
| 120 | x1 and x2 not both cset or both set |

### s1 \|\| s2

```
s1 || s2 : s3                           concatenate strings
```

s1 \|\| s2 produces a string consisting of s1 followed by s2.

| Error | |
|---|---|
| 103 | s1 or s2 not string |

**See also:** L1 \|\|\| L2

### L1 \|\|\| L2

```
L1 ||| L2 : L3                          concatenate lists
```

L1 \|\|\| L2 produces a list consisting of the values in L1 followed by the values in L2.

| Error | |
|---|---|
| 108 | L1 or L2 not list |

**See also:** s1 \|\| s2

### R.f

```
R.f : x                                 get field of record
```

R.f produces a variable for the f field of record R.

| Errors | |
|---|---|
| 107 | R not a record type |
| 207 | R does not have field f |

**See also:** .x

### x1 @ C

```
x1 @ C : x2                             transmit value to co-expression
```

x1 @ C activates C, transmitting the value of x1 to it; it produces the outcome of activating C.

| Error | |
|---|---|
| 118 | C not co-expression |

**See also:** @C

### x1 & x2

```
x1 & x2 : x2                            evaluate in conjunction
```

x1 & x2 produces x2. It produces a variable if x2 is a variable.

### N1 > N2

```
N1 > N2 : N2                            numerically greater than
N1 >= N2 : N2                           numerically greater than or equal
N1 = N2 : N2                            numerically equal
N1 <= N2 : N2                           numerically less than or equal
N1 < N2 : N2                            numerically less than
N1 ~= N2 : N2                           numerically not equal
```

The numerical comparison operators produce N2 if the condition is satisfied, but fail otherwise.

| Error | |
|---|---|
| 102 | N1 or N2 not integer or real |

### s1 >> s2

```
s1 >> s2 : s2                           lexically greater than
s1 >>= s2 : s2                          lexically greater than or equal
s1== s2 : s2                            lexically equal
s1 <<= s2 : s2                          lexically less than or equal
s1 << s2 : s2                           lexically less than
s1 ~== s2 : s2                          lexically not equal
```

The lexical comparison operators produce s2 if the condition is satisfied, but fail otherwise.

| Error | |
|---|---|
| 103 | s1 or s2 not string |

### x1 === x2

```
x1 === x2 : x2                          value equal
x1 ~=== x2 : x2                         value not equal
```

The value comparison operators produce x2 if the condition is satisfied, but fail otherwise.

### v := x

```
v := x : v                              assign value
```

v := x assigns the value of x to v and produces the variable v.

| Errors | |
|---|---|
| 101 | v requires integer, but x not integer |
| 103 | v requires string, but x not string |
| 111 | v not a variable |

**See also:** v op:= x, v1 :=: v2, v \<- x2, and v1 \<-> v2

### v op:= x

```
v op:= x : v                            augmented assignment
```

v op:= x performs the operation v op x and assigns the result to v; it produces the variable v. For example, i1 +:= i2 produces the same result as i1 := i1 + i2. There are augmented assignment operators for all infix operations except assignment operations. The error conditions for augmented assignment operations are the same as for the basic operations.

| Errors | |
|---|---|
| 101 | v requires integer, but x not integer |
| 103 | v requires string, but x not string |
| 111 | v not variable |

**See also:** v := x

### v1 :=: v2

```
v1 :=: v2 : v1                          exchange values
```

v1 :=: v2 exchanges the values of v1 and v2 and produces the variable v1.

| Errors | |
|---|---|
| 101 | v1 or v2 requires integer, but other argument not integer |
| 103 | v1 or v2 requires string, but other argument not string |
| 111 | v1 or v2 not a variable |

**See also:** v := x and v1 \<-> v2

### v \<- x

```
v <- x : v                              assign value reversibly
```

v \<- x assigns the value of x to v and produces the variable v. It reverses the assignment if it is resumed.

| Errors | |
|---|---|
| 101 | v requires integer, but x not integer |
| 103 | v requires string, but x not string |
| 111 | v not a variable |

**See also:** v := x and v1 \<-> v2

### v1 \<-> v2

```
v1 <-> v2 : v1                          exchange values reversibly
```

v1 \<-> v2 exchanges the values v1 and v2 and produces the variable v1. It reverses the exchange if it is resumed.

| Errors | |
|---|---|
| 101 | v1 or v2 requires integer, but other argument not integer |
| 103 | v1 or v2 requires string, but other argument not string |
| 111 | v1 or v2 not a variable |

**See also:** v \<- x and v1 :=: v2

## Other operations

The operations on the following pages have varying types of syntax. Some have more than two arguments. If evaluation of an argument fails, the operation is not performed. If an argument generates a sequence of results, the operation may be performed several times.

### i1 to i2 by i3

```
i1 to i2 by i3 : i1, ..., in            generate integers in sequence
```

i1 to i2 by i3 generates the sequence of integers from i1 to i2 in increments of i3.

| Default | |
|---|---|
| `i3` | 1 if by clause is omitted |

| Errors | |
|---|---|
| 101 | i1, i2, or i3 not integer |
| 211 | i3 = 0 |

**See also:** seq()

### \[x1, x2, ..., xn]

```
[x1, x2, ..., xn] : L                   create list
```

\[x1, x2, ..., xn] produces a list containing the values x1, x2, ..., xn. \[ ] produces an empty list.

**See also:** list()

### x1\[x2]

```
x1[x2] : x3                             subscript
```

If x1 is a string, x1\[x2] produces a one-character string consisting of character x2 of x1. x1\[x2] produces a variable if x1 is a variable.

If x1 is a list or record, x1\[x2] produces element x2 of x1.

If x1 is a table, x1\[x2] produces the element corresponding to key x2 of x1.

In all cases, x2 may be nonpositive.

In all cases, the subscripting operation fails if the subscript is out of range.

| Errors | |
|---|---|
| 101 | x1 is string, list, or a record, but x2 not integer |
| 114 | x1 not string, list, table, or record |

**See also:** x\[x1, x2, ..., xn], x\[i1:i2], x\[i1+i2], and x\[i1-:i2]

### x\[x1, x2, ..., xn]

```
x[x1, x2, ..., xn] : Xn                 multiple subscript
```

x\[x1, x2, ..., xn] is equivalent to x\[x1, x2, ..., xn].

**See also:** x\[x1]

### x1\[i1:i2]

```
x1[i1:i2] : x2                          produce substring or list section
```

If x1 is a string, x1\[i1:i2] produces the substring of x1 between i1 and i2. x1\[i1:i2] produces a variable if x1 is a variable.

If x1 is a list, x1\[i1:i2] produces a list consisting of the values of x1 in the given range.

In either case, i1 and i2 may be nonpositive.

In either case, the subscripting operation fails if a subscript is out of range.

| Errors | |
|---|---|
| 101 | i1 or i2 not integer |
| 114 | x1 not string or list |

**See also:** x1\[x2], x\[i1+:i2], and x\[i1-:i2]

### x1\[i1+:i2]

```
x1[i1+:i2] : x2                         produce substring or list section
```

If x1 is a string, x1\[i1+:i2] produces the substring of x1 between i1 and i1 + i2. x1\[i1+:i2] produces a variable if x1 is a variable.

If x1 is a list, x1\[i1+:i2] produces a list consisting of the values of x1 in the given range.

In either case, i1 and i2 may be nonpositive.

That is, in the words of the book's Chapter 4, "The range specification i+:j specifies a substring starting at i of length j": i1 is the position the section starts at, and i2 is how many characters (or values) it takes from there. For example, line\[1+:60] is the first 60 characters of line, and line\[-1+:1] is its last character.

In either case, the subscripting operation fails if a subscript is out of range.

| Errors | |
|---|---|
| 101 | i1 or i2 not integer |
| 114 | x1 not string or list |

**Gcon:** as the book reads it, i1 is converted to a position first and i2 counted from there, so the section fails if it would run past either end: "abc"\[-3+:5] and "abc"\[0+:1] fail. icont (and gicon) adds i2 to i1 as written, before converting either to a position, so such a section is counted from the other end instead: "abc"\[-3+:5] is "abc"\[-3:2], which is "a", and "abc"\[0+:1] is all of "abc".

**See also:** x1\[x2], x\[i1:i2], and x\[i1-:i2]

### x1\[i1-:i2]

```
x1[i1-:i2] : x2                         produce substring or list section
```

If x1 is a string, x1\[i1-:i2] produces the substring of x1 between i1 and i1 - i2. x1\[i1-:i2] produces a variable if x1 is a variable.

If x1 is a list, x1\[i1-:i2] produces a list consisting of the values of x1 in the given range.

In either case, i1 and i2 may be nonpositive.

That is, in the words of the book's Chapter 4, "i-:j specifies a substring starting at i but consisting of the j characters to the left of i, rather than to the right". For example, line\[61-:60] is the first 60 characters of line, as line\[1+:60] is.

In either case, the subscripting operation fails if a subscript is out of range.

| Errors | |
|---|---|
| 101 | i1 or i2 not integer |
| 114 | x1 not string or list |

**Gcon:** as the book reads it, i1 is converted to a position first and i2 counted back from there, so the section fails if it would run past either end: "abc"\[2-:3] fails. icont (and gicon) subtracts i2 from i1 as written, before converting either to a position, so such a section is counted from the other end instead: "abc"\[2-:3] is "abc"\[2:-1], which is "b".

**See also:** x1\[x2], x\[i1:i2], and x\[i1+:i2]

### x(x1, x2, ..., xn)

```
x(x1, x2, ..., xn) : xm                 process argument list
```

If x is a function or procedure, x(x1, x2, ..., xn) produces the outcome of calling x with arguments x1, x2, ..., xn.

If x is an integer, x(x1, x2, ..., xn) produces the outcome of xi, but fails if i is out of the range 1, ..., n. In this case, it produces a variable if xi is a variable; i may be nonpositive.

| Default | |
|---|---|
| `x` | -1 |

| Errors | |
|---|---|
| 106 | x not procedure or integer |
| 117 | x is main, but there is no main procedure (during startup) |

**See also:** x ! X, x{...}

### x1 ! X

```
x1 ! X : x2                             process argument list
```

If x1 is a function or procedure, x1 ! X produces the outcome of calling x1 with the arguments in the list or record X. If x1 is an integer, x1 ! X produces X\[x1] but fails if x1 is out of range of X.

| Errors | |
|---|---|
| 106 | x not procedure or integer |
| 108 | X not list or record |

**See also:** x(...)

### x{x1, x2, ..., xn}

```
x{x1, x2, ..., xn} : xm                 process argument list as co-expressions
```

x{x1, x2, ..., xn} is equivalent to x(\[create x1, create x2, ..., create xn]).

| Error | |
|---|---|
| 106 | x not procedure or integer |

**See also:** x(...)
