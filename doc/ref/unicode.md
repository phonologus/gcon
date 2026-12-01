# Unicode

Gcon's additions for UTF-8 text, which Icon 9.5 lacks, in a file that
says `link utf8` or `link unicode` ([Strings and Unicode](../unicode.md)
explains them). Strings stay bytes; a uset is what reads UTF-8, in the
scanning functions ([any](scanning.md#any), [bal](scanning.md#bal),
[many](scanning.md#many), [upto](scanning.md#upto)) and in
[trim](strings.md#trim). `gcon vet -icon95` reports their use, for code
that must also run under Arizona Icon. The Unicode character classes,
`uclass("L")` or `uclass("Greek")`, given by `link unicode` alone, have
[a page of their own](uclass.md).

## uchar

```
uchar(i)
```

Produces the UTF-8 encoding of the code point `i`: one to four bytes.
A value that is not a code point (negative, a surrogate, or above
0x10FFFF) gives U+FFFD, the replacement character. [char](strings.md#char)
keeps its Icon 9.5 meaning, one byte.

**Errors:** 101 if `i` is not an integer.

```icon
link utf8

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

**See also:** [uord](#uord), [char](strings.md#char).

## uend

```
uend(s, i)
```

Produces the end of the character that begins at position `i` of `s`:
the step forward over one UTF-8 character, as Go's
`utf8.DecodeRune`. `s` defaults to `&subject` and then `i` to `&pos`,
else to 1. A byte that is not part of valid UTF-8, or a position inside
a character, is a character of one byte. Fails at the end of `s`, or if
`i` is out of range. [ustart](#ustart) is its mirror, the step back;
with a uset, the scanning functions step by `uend`, so
`tab(any(&uset))` is `tab(uend())`.

**Errors:** 101 if `i` is not an integer; 103 if `s` is not a string.

```icon
link utf8

procedure main()
   s := "aé世😀"
   write(s[1:uend(s)], " ", uend(s, 2))
   s ? while writes("<", tab(uend()), ">")
   write()
end
```

Output:

```
a 4
<a><é><世><😀>
```

**See also:** [ustart](#ustart), [any](scanning.md#any).

## ufull

```
ufull(s)
```

Produces the position where a character cut off at the end of `s`
begins, or `*s + 1` if none is: the start of a valid UTF-8 sequence
that the end of `s` cuts short, as Go's `utf8.FullRune` asked of the
end. `s` defaults to `&subject`. It is what reading UTF-8 in blocks
needs: `s[1:ufull(s)]` holds only whole characters, and `s[ufull(s):0]`,
at most three bytes, is carried to the next block. Lines need nothing:
a newline is never inside a UTF-8 sequence.

**Errors:** 103 if `s` is not a string.

```icon
link utf8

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

**See also:** [uend](#uend), [uvalid](#uvalid).

## umember

```
umember(u, s)
```

Produces `s` if `s`, one UTF-8 character, is a member of the uset `u`;
fails otherwise. A byte that is not part of valid UTF-8 is that byte.
With [uend](#uend), it is all the uset scanning functions are made of:
`any(u, s, i)` is `uend(s, i)` when `umember(u, s[i:uend(s, i)])`
succeeds.

**Errors:** 103 if `s` is not a string; 127 if `u` is not a uset (128
if it is a cset); 205 if `s` is not one character.

```icon
link utf8

procedure main()
   write(umember($'α..ω', "β") | "no", " ", umember($'α..ω', "b") | "no")
   s := "naïve"
   s ? while c := tab(uend()) do writes(if umember($'aeiouï', c) then "*" else c)
   write()
end
```

Output:

```
β no
n**v*
```

**See also:** [any](scanning.md#any), [uset](#uset).

## uord

```
uord(s)
```

Produces the code point of `s`, which must be one UTF-8 character. A
byte that is not part of valid UTF-8 gives 65533 (U+FFFD), as Go reads
it; [ord](strings.md#ord) gives a byte's value.

**Errors:** 103 if `s` is not a string; 205 if it is not one character.

```icon
link utf8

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

**See also:** [uchar](#uchar), [ord](strings.md#ord).

## uset

```
uset(x)
```

Produces `x` as a uset, a set of characters drawn from the ASCII
characters, the 128 bytes from 0x80 and every Unicode code point. A
string's characters are read as UTF-8 (a byte that is not part of valid
UTF-8 is that byte); a cset converts exactly. Fails if `x` cannot be
converted to a string. A uset literal is written `$'...'`, with ranges
(`$'α..ω'`), and `~`, `++`, `--`, `**` and `*` work on usets as on
csets; a cset and a uset never mix (run-time error 128).

```icon
link utf8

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

**See also:** [&uset](keywords.md#uset), [cset](values.md#cset).

## ustart

```
ustart(s, i)
```

Produces the start of the character that ends at position `i` of `s`:
the step back over one UTF-8 character, as Go's
`utf8.DecodeLastRune`, and the mirror of [uend](#uend). `s` defaults to
`&subject` and then `i` to `&pos`, else to 0, the end. A byte that is
not part of valid UTF-8, or a position inside a character, is a
character of one byte, as `uend` reads it, so the two split any string
into the same characters. Fails at the start of `s`, or if `i` is out
of range.

**Errors:** 101 if `i` is not an integer; 103 if `s` is not a string.

```icon
link utf8

procedure main()
   s := "aé世😀"
   write(s[ustart(s):0], " ", ustart(s, 4))
   r := ""
   s ? { tab(0); while r ||:= tab(ustart()) }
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

**See also:** [uend](#uend), [tab](scanning.md#tab).

## uvalid

```
uvalid(s)
```

Produces `s` if it is valid UTF-8; fails otherwise.

**Errors:** 103 if `s` is not a string.

```icon
link utf8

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

**See also:** [uord](#uord).
