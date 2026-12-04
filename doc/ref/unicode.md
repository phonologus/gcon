# Unicode

Gcon's additions for UTF-8 text, which Icon 9.5 lacks, in a file that
says `link gcon` or `link unicode` ([Strings and Unicode](../unicode.md)
explains them). Strings stay bytes; a uset is what reads UTF-8, in the
scanning functions ([any](scanning.md#any), [bal](scanning.md#bal),
[many](scanning.md#many), [upto](scanning.md#upto)) and in
[trim](strings.md#trim); a kset, a set of strings, is what tests the
elements `&graphemes` cuts, there and under any step ([kset](#kset),
[prefix](#prefix)). `gcon vet -icon95` reports their use, for code
that must also run under Arizona Icon. The Unicode character classes,
`uclass("L")` or `uclass("Greek")`, given by `link unicode` alone, have
[a page of their own](uclass.md).

## gnext

```
gnext(s, i1) : i2                       step forward one grapheme
```

gnext(s, i1) produces the end of the grapheme that begins at position
i1 of s, the step forward over one grapheme, but fails at the end of s
or if i1 is out of range. A grapheme is an extended grapheme cluster,
Unicode's user-perceived character (UAX #29): a letter and its
combining marks, a CR LF, a flag's two regional indicators, an emoji
sequence joined by ZWJs. A byte that is not part of valid UTF-8 is a
character of one byte, as unext reads it. gnext is &graphemes's step, as
[unext()](#unext) is &codepoints's; [gprev()](#gprev) is its mirror,
the step back. Positions are bytes, as unext's.

| Defaults | |
|---|---|
| `s` | &subject |
| `i1` | &pos if s is defaulted, otherwise 1 |

| Errors | |
|---|---|
| 101 | i1 not integer |
| 103 | s not string |

```icon
link gcon

procedure main()
   s := $"e\[301]\[1f1ec]\[1f1e7]!"
   write(gnext(s), " ", gnext(s, 4))
   s ? while writes("<", tab(gnext()), ">")
   write()
end
```

Output:

```
4 12
<é><🇬🇧><!>
```

**See also:** [gprev()](#gprev), [&graphemes](keywords.md#graphemes) and [unext()](#unext)

## gprev

```
gprev(s, i1) : i2                       step back one grapheme
```

gprev(s, i1) produces the start of the grapheme that ends at position
i1 of s, s read as if it ended there: the step back over one grapheme,
[gnext()](#gnext)'s mirror. It fails at the start of s or if i1 is out
of range.

| Defaults | |
|---|---|
| `s` | &subject |
| `i1` | &pos if s is defaulted, otherwise 0 |

| Errors | |
|---|---|
| 101 | i1 not integer |
| 103 | s not string |

```icon
link gcon

procedure main()
   s := $"cafe\[301]"
   write(gprev(s), " ", s[gprev(s):0])
   s ? { tab(0); while writes("<", tab(gprev()), ">") }
   write()
end
```

Output:

```
4 é
<é><f><a><c>
```

**See also:** [gnext()](#gnext) and [uprev()](#uprev)

## kset

```
kset(x) : K                             convert to kset
```

kset(x) produces the kset of exactly x's members: the strings of a
list or a set, the one-character strings of a uset, the one-byte
strings of a cset; a kset is itself. A kset is a set of strings
([Ksets](../unicode.md#ksets)): ~, ++, --, \*\* and === work on ksets as
on csets, member(K, s) tests the string s, and \*K, !K and ?K count,
generate (in byte order) and choose its strings. There is no kset
literal: image(K) is an expression that makes K again, the same for
equal ksets.

| Errors | |
|---|---|
| 103 | a member of x not string |
| 158 | x not list, set, cset, uset or kset (a string among them) |

```icon
link gcon

procedure main()
   k := kset(["the", "a", "an"])
   write(image(k), " ", *k)
   every writes(!k, " ")
   write()
   write(member(k, "an") | "no", " ", member(k, "and") | "no")
   write(image(kset($'aeiou') ++ kset(["y"])))
end
```

Output:

```
kset(["a", "an", "the"]) 3
a an the 
an no
kset($'aeiouy')
```

**See also:** [prefix()](#prefix), [&kset](keywords.md#kset) and
[uset()](#uset)

## prefix

```
prefix(x) : K                           kset of strings beginning with x
```

prefix(x) produces the kset of every string that begins with x, if x
is a string, or with one of x's members, if x is a list or a set of
strings, a uset or a cset. prefix("") is &kset. Such a kset is
infinite: \*, ! and ? of it are run-time errors 112, 116 and 113, but
membership, the algebra and the scanning functions work. Under
&graphemes, prefix(u) holds every grapheme that begins with a member
of the uset u, whatever combining marks follow it.

| Errors | |
|---|---|
| 103 | x not string, list, set, cset or uset; or a member of x not string |

```icon
link gcon

procedure main()
   p := prefix(["re", "un"])
   write(member(p, "undo") | "no", " ", member(p, "do") | "no")
   write(image(p -- kset(["re", "un"])))
   s := $"nai\[308]ve"
   with &graphemes do {
      s ? write(*tab(many(prefix($'a..z'))), " of ", *s)
      s ? write(*tab(many(kset($'a..z'))))
   }
end
```

Output:

```
undo no
prefix(["re", "un"]) -- kset(["re", "un"])
5 of 5
2
```

**See also:** [kset()](#kset) and [any()](scanning.md#any)

## uchar

```
uchar(i) : s                            produce UTF-8 character
```

uchar(i) produces the UTF-8 encoding of the code point i: one to four
bytes. A value that is not a code point (negative, a surrogate, or
above 0x10FFFF) gives U+FFFD, the replacement character.
[char()](strings.md#char) keeps its Icon 9.5 meaning, one byte.

| Error | |
|---|---|
| 101 | i not integer |

```icon
link gcon

procedure main()
   write("h", uchar(233), "llo")
   write(*uchar(233), " ", *uchar(128512))
end
```

Output:

```
héllo
2 4
```

**See also:** [uord()](#uord) and [char()](strings.md#char)

## ufull

```
ufull(s) : i                            locate cut-off character
```

ufull(s) produces the position where a character cut off at the end of
s begins, or \*s + 1 if none is: the start of a valid UTF-8 sequence
that the end of s cuts short (Go's utf8.FullRune, asked of the end). It
is what reading UTF-8 in blocks needs: s\[1:ufull(s)] holds only whole
characters, and s\[ufull(s):0], at most three bytes, is carried to the
next block. Lines need nothing: a newline is never inside a UTF-8
sequence.

| Default | |
|---|---|
| `s` | &subject |

| Error | |
|---|---|
| 103 | s not string |

```icon
link gcon

procedure main()
   b := "café" || "\xe2\x82"     # "café" and the start of "€"
   write(ufull(b), " ", *b, " ", ufull("café"))
   carry := b[ufull(b):0]
   write(carry || "\xac")
end
```

Output:

```
6 7 6
€
```

A block reader:

```
carry := ""
while b := carry || reads(f, 4096) do {
    scan(b[1:k := ufull(b)])
    carry := b[k:0]
}
scan(carry)      # at the end of the file, a cut-off tail is invalid bytes
```

**See also:** [unext()](#unext) and [uvalid()](#uvalid)

## uimage

```
uimage(x) : s                           produce UTF-8 string image
```

uimage(x) produces a string image of x, as image() does, except that
in the image of a string a printable UTF-8 character (as Go's
strconv.IsPrint) is written as itself instead of as escapes of its
bytes. A byte that is not part of valid UTF-8 and a character that is
not printable (a control or format character, a bidirectional
override, a zero-width joiner) keep image()'s escapes, so the image is
still a 9.5 string literal for the same bytes, and nothing invisible is
hidden. The image of any other value is image()'s.

```icon
link gcon

procedure main()
   s := "naïve café"
   write(image(s))
   write(uimage(s))
   write(uimage("caf\xe9"), " ", uimage($"a\[202e]b"), " ", uimage(42))
end
```

Output:

```
"na\xc3\xafve caf\xc3\xa9"
"naïve café"
"caf\xe9" "a\xe2\x80\xaeb" 42
```

**See also:** [image()](values.md#image) and [uvalid()](#uvalid)

## umember

```
umember(u, s) : s                       test character for membership
```

umember(u, s) produces s if s, one UTF-8 character, is a member of the
uset u, but fails otherwise. A byte that is not part of valid UTF-8 is
that byte. With [unext()](#unext), it is all the uset scanning functions
are made of: any(u, s, i) is unext(s, i) when umember(u, s\[i:unext(s,
i)]) succeeds.

| Errors | |
|---|---|
| 103 | s not string |
| 127 | u not uset |
| 128 | u a cset |
| 205 | s not one character |

```icon
link gcon

procedure main()
   write(umember($'α..ω', "β") | "no", " ", umember($'α..ω', "b") | "no")
   s := "naïve"
   s ? while c := tab(unext()) do writes(if umember($'aeiouï', c) then "*" else c)
   write()
end
```

Output:

```
β no
n**v*
```

**See also:** [any()](scanning.md#any) and [uset()](#uset)

## unext

```
unext(s, i1) : i2                       step forward one character
```

unext(s, i1) produces the end of the UTF-8 character that begins at
position i1 of s, the step forward over one character (as Go's
utf8.DecodeRune), but fails at the end of s or if i1 is out of range.
A byte that is not part of valid UTF-8, or a position inside a
character, is a character of one byte. [uprev()](#uprev) is its
mirror, the step back. With a uset, the scanning functions step by
unext(), so tab(any(&uset)) is tab(unext()); as a step, `with unext do`
reads text by character.

| Defaults | |
|---|---|
| `s` | &subject |
| `i1` | &pos if s is defaulted, otherwise 1 |

| Errors | |
|---|---|
| 101 | i1 not integer |
| 103 | s not string |

```icon
link gcon

procedure main()
   s := "aé世😀"
   write(s[1:unext(s)], " ", unext(s, 2))
   s ? while writes("<", tab(unext()), ">")
   write()
end
```

Output:

```
a 4
<a><é><世><😀>
```

**See also:** [uprev()](#uprev) and [any()](scanning.md#any)


## uord

```
uord(s) : i                             produce code point
```

uord(s) produces the code point of s, which must be one UTF-8
character. A byte that is not part of valid UTF-8 gives 65533 (U+FFFD),
as Go reads it; [ord()](strings.md#ord) gives a byte's value.

| Errors | |
|---|---|
| 103 | s not string |
| 205 | s not one character |

```icon
link gcon

procedure main()
   write(uord("é"), " ", uord("A"))
   write(uord("\xff"))
end
```

Output:

```
233 65
65533
```

**See also:** [uchar()](#uchar) and [ord()](strings.md#ord)

## uprev

```
uprev(s, i1) : i2                       step back one character
```

uprev(s, i1) produces the start of the UTF-8 character that ends at
position i1 of s, the step back over one character (as Go's
utf8.DecodeLastRune) and the mirror of [unext()](#unext), but fails at
the start of s or if i1 is out of range. A byte that is not part of
valid UTF-8, or a position inside a character, is a character of one
byte, as unext() reads it, so the two split any string into the same
characters.

| Defaults | |
|---|---|
| `s` | &subject |
| `i1` | &pos if s is defaulted, otherwise 0 |

| Errors | |
|---|---|
| 101 | i1 not integer |
| 103 | s not string |

```icon
link gcon

procedure main()
   s := "aé世😀"
   write(s[uprev(s):0], " ", uprev(s, 4))
   r := ""
   s ? { tab(0); while r ||:= tab(uprev()) }
   write(r)
end
```

Output:

```
😀 2
😀世éa
```

In Icon `tab` to a lower position produces the substring passed over,
so stepping back from the end reverses the characters.

**See also:** [unext()](#unext) and [tab()](scanning.md#tab)

## uset

```
uset(x) : u                             convert to uset
```

uset(x) produces a uset resulting from converting x, but fails if the
conversion is not possible. A uset is a set of characters drawn from
the ASCII characters, the 128 bytes from 0x80 and every Unicode code
point. A string's characters are read as UTF-8 (a byte that is not part
of valid UTF-8 is that byte); a cset converts exactly. A uset literal is
written `$'...'`, with ranges (`$'α..ω'`), and ~, ++, --, \*\* and \*
work on usets as on csets; a cset and a uset never mix (run-time error
128).

```icon
link gcon

procedure main()
   u := uset("héllo")
   write(image(u), " ", *u)
   write(image(uset('abc') ++ $'é'))
end
```

Output:

```
$'hloé' 4
$'abcé'
```

**See also:** [&uset](keywords.md#uset) and [cset()](values.md#cset)

## uvalid

```
uvalid(s) : s                           test for valid UTF-8
```

uvalid(s) produces s if it is valid UTF-8, but fails otherwise.

| Error | |
|---|---|
| 103 | s not string |

```icon
link gcon

procedure main()
   write(uvalid("café"))
   write(uvalid("caf\xe9") | "not UTF-8")
end
```

Output:

```
café
not UTF-8
```

**See also:** [uord()](#uord) and [uwidth()](#uwidth)

## uwidth

```
uwidth(s, i) : i2                       width in terminal columns
```

uwidth(s, i) produces the width of s in a terminal's columns, a
grapheme at a time, as modern terminals lay text out: a grapheme is as
wide as its widest code point (East Asian Wide and Fullwidth
characters two columns, marks and format characters none), but a flag,
or any grapheme holding U+FE0F (emoji presentation), is two. East
Asian Ambiguous characters take i columns, 1 or 2 (as a CJK terminal
draws them). A byte that is not part of valid UTF-8 is one column. It
fails if s holds a control character (C0, DEL, C1, U+2028 or U+2029):
tab and newline are the caller's to place, as after
[detab()](strings.md#detab). The widths follow the Unicode tables gcon
carries; they are also C, in gcon's `vm/src/wcwidth.c`, for any
program to copy.

| Defaults | |
|---|---|
| `i` | 1 |

| Errors | |
|---|---|
| 101 | i not integer |
| 103 | s not string |
| 205 | i not 1 or 2 |

```icon
link gcon

procedure main()
   write(uwidth("abc"), " ", uwidth("日本語"), " ", uwidth($"cafe\[301]"))
   write(uwidth($"\[1f1ec]\[1f1e7]"), " ", uwidth($"\[2764]"), " ", uwidth($"\[2764]\[fe0f]"))
   write(uwidth("½"), " ", uwidth("½", 2))
   write(uwidth("a\tb") | "a tab: no width")
end
```

Output:

```
3 6 4
2 1 2
1 2
a tab: no width
```

**See also:** [gnext()](#gnext) and [detab()](strings.md#detab)
