# Strings

The functions that build and rearrange strings. Strings are bytes, as in
Icon 9.5: lengths and positions count bytes, and a function that pads or
truncates does so by bytes. [Unicode](unicode.md) has the functions that
read UTF-8.

## center

```
center(s1, i, s2) : s3                  position string at center
```

center(s1, i, s2) produces a string of size i in which s1 is centered, with s2 used for padding at left and right as necessary.

| Defaults | |
|---|---|
| `i` | 1 |
| `s2` | " " (blank) |

| Errors | |
|---|---|
| 101 | i not integer |
| 103 | s1 or s2 not string |
| 205 | i \< 0 |

```gcon
procedure main()
   write("[", center("ab", 5), "]")
   write("[", center("title", 11, "-"), "]")
   write("[", center("abcdef", 3), "]")
end
```

Output:

```
[ ab  ]
[---title---]
[cde]
```

**See also:** [left()](#left) and [right()](#right)

## char

```
char(i) : s                             produce character
```

char(i) produces a one-character string whose internal representation is i.

| Errors | |
|---|---|
| 101 | i not integer |
| 205 | i not between 0 and 255, inclusive |

```gcon
procedure main()
   write(char(65), char(98))
   write(image(char(0)), " ", image(char(233)))
end
```

Output:

```
Ab
"\x00" "\xe9"
```

**See also:** [ord()](#ord)

## detab

```
detab(s1, i1, i2, ..., in) : s2         replace tabs by blanks
```

detab(s1, i1, i2, ..., in) produces a string based on s1 in which each tab character is replaced by one or more blanks. Tab stops are at i1, i2, ..., in, with additional stops obtained by repeating the last interval.

| Default | |
|---|---|
| `i1` | 9 |

| Errors | |
|---|---|
| 101 | i1, i2, ..., in not integer |
| 103 | s1 not string |
| 210 | i1, i2, ..., in not positive or in increasing sequence |

```gcon
procedure main()
   write(image(detab("a\tb\tc")))
   write(image(detab("a\tbc\td", 5)))
end
```

Output:

```
"a       b       c"
"a   bc  d"
```

**See also:** [entab()](#entab)

## entab

```
entab(s1, i1, i2, ..., in) : s2         replace blanks by tabs
```

entab(s1, i1, i2, ..., in) produces a string based on s1 in which runs of blanks are replaced by tabs. Tab stops are at i1, i2, ..., in, with additional stops obtained by repeating the last interval.

| Default | |
|---|---|
| `i1` | 9 |

| Errors | |
|---|---|
| 101 | i1, i2, ..., in not integer |
| 103 | s1 not string |
| 210 | i1, i2, ..., in not positive or in increasing sequence |

```gcon
procedure main()
   write(image(entab("a       b")))
   write(image(entab("ab  cd", 3)))
end
```

Output:

```
"a\tb"
"ab\tcd"
```

**See also:** [detab()](#detab)

## left

```
left(s1, i, s2) : s3                    position string at left
```

left(s1, i, s2) produces a string of size i in which s1 is positioned at the left, with s2 used for padding at the right as necessary.

| Defaults | |
|---|---|
| `i` | 1 |
| `s2` | " " (blank) |

| Errors | |
|---|---|
| 101 | i not integer |
| 103 | s1 or s2 not string |
| 205 | i \< 0 |

```gcon
procedure main()
   write("[", left("ab", 5, "."), "]")
   write("[", left("abcdef", 3), "]")
   write("[", left("a", 6, "xyz"), "]")
end
```

Output:

```
[ab...]
[abc]
[ayzxyz]
```

**See also:** [center()](#center) and [right()](#right)

## map

```
map(s1, s2, s3) : s4                    map characters
```

map(s1, s2, s3) produces a string of size \*s1 obtained by mapping characters of s1 that occur in s2 into corresponding characters in s3.

| Defaults | |
|---|---|
| `s2` | string(&ucase) |
| `s3` | string(&lcase) |

| Errors | |
|---|---|
| 103 | s1, s2, or s3 not string |
| 208 | \*s2 ~= \*s3 |

```gcon
procedure main()
   write(map("Hello, World"))
   write(map("hello", "lo", "01"))
   write(map("21", "12", "ab"))
end
```

Output:

```
hello, world
he001
ba
```

**See also:** [string](values.md#string).

## ord

```
ord(s) : i                              produce ordinal
```

ord(s) produces an integer (ordinal) between 0 and 255 that is the character code for the one-character string s.

| Errors | |
|---|---|
| 103 | s not string |
| 205 | \*s not 1 |

```gcon
procedure main()
   write(ord("A"), " ", ord("\n"))
end
```

Output:

```
65 10
```

**See also:** [char()](#char)

## repl

```
repl(s1, i) : s2                        replicate string
```

repl(s1, i) produces a string consisting of i concatenations of s1.

| Errors | |
|---|---|
| 101 | i not integer |
| 103 | s1 not string |
| 205 | i \< 0 |

```gcon
procedure main()
   write(repl("ab", 3))
   write(repl("-", 20))
end
```

Output:

```
ababab
--------------------
```

**See also:** [left](#left).

## reverse

```
reverse(s1) : s2                        reverse string
```

reverse(s1) produces a string consisting of the reversal of s1.

| Error | |
|---|---|
| 103 | s1 not string |

```gcon
procedure main()
   write(reverse("stressed"))
end
```

Output:

```
desserts
```

## right

```
right(s1, i, s2) : s3                   position string at right
```

right(s1, i, s2) produces a string of size i in which s1 is positioned at the right, with s2 used for padding at the left as necessary.

| Defaults | |
|---|---|
| `i` | 1 |
| `s2` | " " (blank) |

| Errors | |
|---|---|
| 101 | i not integer |
| 103 | s1 or s2 not string |
| 205 | i \< 0 |

```gcon
procedure main()
   every write(right(1 to 3, 4, "0"))
   write("[", right("abcdef", 3), "]")
end
```

Output:

```
0001
0002
0003
[def]
```

**See also:** [center()](#center) and [left()](#left)

## sha256

```
sha256(s1) : s2                         SHA-256 digest
```

sha256(s1) produces the SHA-256 digest (FIPS 180-4) of the bytes of
s1, as 64 lower-case hexadecimal digits, as `shasum -a 256` writes
it: to check that a file is the one expected, or to name a thing by
its content. A Gcon addition, not in Icon 9.5.

| Error | |
|---|---|
| 103 | s1 not string |

```gcon
procedure main()
   write(sha256("abc"))
   write(*sha256(""))
end
```

Output:

```
ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad
64
```

**See also:** [reads()](files.md#reads)

## trim

```
trim(s1, c) : s2                        trim string
```

trim(s1, c) produces a string consisting of the characters of s1 up to the trailing characters contained in c.

| Default | |
|---|---|
| `c` | ' ' (blank) |

| Errors | |
|---|---|
| 103 | s1 not string |
| 104 | c not cset |

**Gcon:** given a uset, `trim` removes whole UTF-8 characters; given a kset, under any step, the trailing elements that are members, each as a string. Under `&graphemes` or a step of your own, a cset or uset is run-time error 157 (a
grapheme is a string, not a letter a cset or uset could hold), and `c` defaults to `kset([" "])`.

```gcon
procedure main()
   write("[", trim("abc   "), "]")
   write("[", trim("12.5000", '0'), "]")
   write("[", trim("café", $'é'), "]")
end
```

Output:

```
[abc]
[12.5]
[caf]
```

**See also:** [left](#left).

