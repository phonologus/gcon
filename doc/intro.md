# Introduction to Gcon

Gcon is Arizona's Icon, version 9.5. An Icon program runs under Gcon
unchanged, and means what it meant under iconx: the same strings, the
same generators, the same output. What Gcon adds, it adds only to a
file that says so, with `link gcon`. A file without that line is
exactly Icon 9.5's, whatever the files around it do.

## It's Icon 9.5

This is an Icon 9.5 program, and a Gcon one:

```icon
procedure main()
   s := "naïve"
   write(*s, " ", image(s[3]))
   every writes(!"Icon", " ")
   write()
end
```

Output:

```
6 "\xc3"
I c o n 
```

Strings are bytes, as in Icon 9.5: "naïve" is six bytes long, and its
third is half of the "ï". `gcon run file.icn` runs it; `gcon build
file.icn` writes a program to run later ([Getting started](start.md)).
The Icon books, and everything else written about Icon 9.5, hold for
Gcon.

`link gcon` makes a file Gcon source. Only in that file, it gives:

- **steps**, `with p do e` and the steps `&bytes`, `&codepoints` and
  `&graphemes`: what one element of a string is (below); `with` is a
  reserved word there;
- **usets**, sets of strings, written `${...}`, with ranges, `"a".."z"`
  ([Strings and Unicode](unicode.md));
- **`$"..."` strings**, whose literal takes code points as `\[hex]`:
  `$"caf\[e9]"`;
- **the keyword `&U`**, every string;
- **the built-ins** `uchar`, `uord`, `uset`, `uvalid`, `uimage`,
  `uwidth`, `ufull`, and the steps by hand, `unext`, `uprev`, `gnext`
  and `gprev` ([the reference](ref/unicode.md)).

`link unicode` gives all of that too, and what needs the Unicode
Character Database: `uclass`, the character classes, `uupper` and
`ulower`, case mapping, and `unormal`, normalization (below). The link
is per file: a library written for Icon 9.5 stays 9.5's when a Gcon
file links it, and in a file without the link those names are ordinary
identifiers. [Differences from Icon 9.5](icon95.md) has the rest:
graphics, the toolchain, and the few corners where running differs.

## Stepping

A string is bytes, always: it is stored as bytes, and `==`, `ord`,
`image` and I/O see bytes. A **step** says what one *element* of a
string is, for the code written inside `with p do e`. Within e, `*s`,
`s[i]`, `!s`, scanning and the string functions work on elements, and
positions count elements:

```icon
link gcon

procedure main()
   s := "naïve"
   with &codepoints do write(*s, " ", s[3])
   s := $"nai\[308]ve"
   with &codepoints do write(*s, " ", s[3:5])
   with &graphemes do write(*s, " ", s[3])
end
```

Output:

```
5 ï
6 ï
5 ï
```

`&codepoints` reads a code point of UTF-8 (or else one byte), and
`&graphemes` an extended grapheme cluster, what a reader takes for one
character: the second "naïve" spells its "ï" as an "i" and a combining
diaeresis, two code points but one grapheme. `&bytes` is Icon 9.5's
own byte. The step is lexical: it applies to the code written in e,
not to the procedures e calls, so a library written for bytes still
reads bytes.

### One text, two spellings

`&graphemes` counts both spellings of "ï" as one element, but they are
still different strings: `==`, `find`, tables and usets compare bytes.
Text from outside a program can come either way (macOS stores file
names decomposed; most typed text is composed), so normalize it as it
is read, with `unormal` from `link unicode`, and the spellings become
one ([Normalization](unicode.md#normalization)):

```icon
link unicode

procedure main()
   a := $"na\[ef]ve"
   b := $"nai\[308]ve"
   with &graphemes do write(*a, " ", *b)
   write(a == b | "different strings")
   write(unormal(a) == unormal(b))
   write(image(unormal(a)), " ", image(unormal(b, "NFD")))
end
```

Output:

```
5 5
different strings
naïve
"na\xc3\xafve" "nai\xcc\x88ve"
```

### Stepping by hand

Outside a `with`, the steps are there as functions, which take and give
byte positions: `unext(s, i)` is the end of the code point that begins
at i, `uprev(s, i)` the start of the one that ends there, and `gnext`
and `gprev` do the same for graphemes. In a scan they move by one
element:

```icon
link gcon

procedure main()
   s := $"nai\[308]ve"
   s ? while writes("[", tab(unext()), "]")
   write()
   s ? while writes("[", tab(gnext()), "]")
   write()
   s ? { tab(0); while writes("[", tab(gprev()), "]") }
   write()
end
```

Output:

```
[n][a][i][̈][v][e]
[n][a][ï][v][e]
[e][v][ï][a][n]
```

### Your own steps

A step can be a procedure of your own, p(s, i), which produces the
end of the element of s that begins at i. It works in **byte
positions**, whatever step its caller is under: i is a byte position,
the result is one, and within p strings are read by bytes (unless p
says otherwise). Its mirror, for stepping back by hand, works in byte
positions too. Here `"\r\n"` is one element, and anything else a code
point:

```icon
link gcon

procedure main()
   s := "line\r\nnext\r\n"
   with crlf do write(*s, " ", image(s[5]))
   s ? { tab(0); write(image(tab(crlfprev()))) }
end

# crlf is a step: "\r\n" is one element, else a code point.
procedure crlf(s, i)
   if s[i+:2] == "\r\n" then return i + 2
   return unext(s, i)
end

# crlfprev is its mirror, for stepping back by hand.
procedure crlfprev(s, i)
   /s := &subject
   /i := &pos
   if s[i-:2] == "\r\n" then return i - 2
   return uprev(s, i)
end
```

Output:

```
10 "\r\n"
"\r\n"
```

`with` calls the step along a string once and keeps the boundaries,
so a step in Gcon costs about a procedure call per element, the first
time a string is read by it; the built-in steps are in C. A step must
cut the string into elements: each end after the last, the last
`*s + 1` ([`with`](ref/control.md#with-expr1-do-expr2) has the rules).

### Reading in blocks

Text read in blocks (`reads(f, 4096)`) can end in the middle of an
element. `ufull(s)` is where a code point that the end of s cuts short
begins, or `*s + 1`: `s[1:ufull(s)]` holds only whole code points, and
the rest is carried to the next block. Graphemes need more care, since
the next block can always extend the last one (a combining mark, the
rest of an emoji sequence). So `gfull` sets aside a cut-off code point,
and then the last grapheme:

```icon
link gcon

procedure main()
   blocks := ["cafe\xcc", "\x81 nai", "\xcc\x88ve"]
   every full := ufull | gfull do {
      carry := ""
      every s := carry || !blocks do {
         i := full(s)
         show(s[1:i])
         carry := s[i:0]
      }
      show(carry)
      write()
   }
end

procedure show(s)
   with &graphemes do every writes("[", !s, "]")
end

# gfull is where a grapheme the end of s may cut short begins.
procedure gfull(s)
   return gprev(s, ufull(s)) | 1
end
```

Output:

```
[c][a][f][e][́][ ][n][a][i][̈][v][e]
[c][a][f][é][ ][n][a][ï][v][e]
```

With `ufull` alone, each accent is split from its letter at a block's
end; with `gfull`, every grapheme arrives whole.

Holding back the last element can be derived from any step, as
`myfull` does. But it is right only for a step that can tell where an
element ends from the bytes up to it and the element after: appending
more must change nothing but the last element. Graphemes over whole
code points are such a step. A cut-off code point is not: `unext` and
`gnext` read an invalid or unfinished sequence a byte at a time, so
`myfull` holds back only its last byte, where `ufull`, which knows
UTF-8, holds back all of it. That is why `gfull` is built on `ufull`:

```icon
link gcon

procedure main()
   s := "ab\xe2\x82"                 # "ab", then a cut-off "€"
   write(myfull(s, unext), " ", ufull(s))
   s := "cafe\xcc"                    # "cafe", then a cut-off accent
   write(myfull(s, gnext), " ", gfull(s))
end

# myfull holds back the last element by step.
procedure myfull(s, step)
   local i, j
   i := 1
   while (j := step(s, i)) <= *s do i := j
   return i
end

# gfull is where a grapheme the end of s may cut short begins.
procedure gfull(s)
   return gprev(s, ufull(s)) | 1
end
```

Output:

```
4 3
5 4
```

A step of your own over UTF-8 can do as `gfull` does, setting aside
the cut-off code point first: `myfull(s[1:ufull(s)], mystep)`. That is
right if each of its boundaries depends on nothing past the element
after it, as `crlf`'s do; a step that looks further ahead needs a full
of its own.
