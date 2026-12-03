# Strings and Unicode

Strings are bytes, and csets are sets of the 256 byte values, exactly as
in Icon 9.5 (and as strings are in Go). Every string operation reads and
counts bytes, so text, binary data and Latin-1 behave as under iconx.
Positions, subscripts and `*s` are in bytes, unless a [`with`](#with-a-step)
names another step.

Unicode is kept to one addition, the **uset**, and everything
Unicode-aware follows from it. It comes in two modules of Gcon's
library, split as Go splits `unicode/utf8` from `unicode`:

- **`link gcon`** gives a file Gcon's own text primitives: usets,
  `${...}`, `$"..."`, `&U`, and the built-ins `uset`, `uchar`,
  `uord`, `uvalid`, `uimage` and `uwidth`.
- **`link unicode`** gives all of that too, and its library from the Unicode
  Character Database: `uclass`, the character classes, `uupper` and
  `ulower`, case mapping, and `unormal`, normalization. It is written in
  Gcon, on `gcon`.

Without either, the file is exactly Icon 9.5's (those names are
ordinary identifiers, and `${...}`, `$"..."` and `&U` are errors).
Each file that uses them links the module itself, as a Go file imports
what it uses.

[UTF-8 in Icon](utf8.md) shows it at work: Icon's scanning, generators
and substrings reading UTF-8, and the scanning functions defined in a
few lines of Gcon from the step over one character.

## Usets

- **A uset** is a set of strings, written `${...}`: strings, and ranges
  of strings in byte order (the order of `<<`), as in `${"é", "a".."z",
  "0".."9"}`. A range can say which ends it includes: `["a", "m")`
  stops short of "m", `("a", "m"]` begins just after "a", and `"z"..`,
  or `["z",)`, has no upper end. `uset(x)` converts a string, a cset or
  a list of strings, `uset(s1, s2)` is a range made at run time, `&U`
  is `~${}`, and `~`, `++`, `--` and `**` work as on csets.
- **The step gives the alphabet.** A uset says which strings; the step
  in force says what one element is, and a program sees a uset's
  *elements*: its members that are one element under the step. So a
  literal is ranges over the alphabet. Under `&codepoints`,
  `"α".."ω"` is the 25 Greek letters; under `&graphemes`, graphemes in
  byte order, an "e" with a combining accent lying between "a" and "z";
  outside a `with` bytes, as everywhere, a uset being the cset of its
  one-byte strings. `&U` is the whole alphabet. `image`, `===` and the
  algebra see the set of strings itself, whatever the step.
- **Members are tested as elements.** `any`, `many`, `upto`, `bal` and
  `trim` test each element of the subject, and `member(u, s)` succeeds
  if s is one element under the step and lies in u:
  `member(${"a".."z"}, "apple")` fails under every built-in step, and
  outside a `with` `member(${"é"}, "é")` fails too, "é" being two
  bytes. Under `&codepoints` and `&graphemes` a byte of invalid UTF-8,
  read as an element of its own, is tested as U+FFFD, the replacement
  character, as Go reads it: `many(&U)` passes every element, and
  `upto(${"\[fffd]"}, s)` finds damaged text. `gcon vet` reports a
  literal's member that the step where it is written cannot match: `"ab"`,
  or a decomposed `"e\[301]"` outside `with &graphemes do`.
- **A cset is a set of strings too**, its one-byte strings: `c ++ u` is
  a uset, and a cset given where a uset is wanted is taken so. Under a
  step, a string given for a set is the set of its elements:
  `with &codepoints do upto("éü", s)`.
- **Counted by the step.** `*u`, `!u`, `?u` and `string(u)` take the
  elements, in byte order. Outside a `with` they are the one-byte
  strings: `*${"a".."z"}` is 26, and `*&U` 256, as `*&cset` is. Under
  `&codepoints` they are code points: `*${"α".."ω"}` is 25, and `*&U`
  1,112,064, every Unicode scalar value. Bytes and code points are
  alphabets in the strict sense, finite. A grapheme is a sequence of
  code points, and there are infinitely many (a letter can carry any
  number of marks): under `&graphemes`, and under a step of your own,
  `*`, `!` and `?` of a uset with a range are run-time errors and
  `string(u)` fails, while a uset of single strings counts those that
  are one element (under your own step, all but ""). `cset(u)` is its
  one-byte strings.

```icon
link unicode

procedure main()
   letters := uclass("L")
   with &graphemes do
      "naïve café, 1 €" ? while tab(upto(letters)) do
         write(tab(many(letters)))
end
```

Output:

```
naïve
café
```

The letters, each a whole grapheme: the euro sign and the digit are not
letters.

## Code points

- `uord(s)` is the code point of `s`, which must be one UTF-8
  character: `uord("é")` is 233.
- `uchar(i)` is the UTF-8 encoding of the code point `i`: `uchar(233)`
  is `"é"`, two bytes. `char(i)` keeps its 9.5 meaning, one byte.
- `uvalid(s)` produces `s` if it is valid UTF-8, and fails otherwise.
- `uimage(x)` is `image(x)`, but a string's printable characters are
  written as themselves: `uimage("é")` is `"é"` where `image` gives
  `"\xc3\xa9"`. Invalid bytes and invisible characters keep their
  escapes.
- `uwidth(s, i)` is the width of `s` in a terminal's columns, a
  grapheme at a time, as modern terminals lay text out: `uwidth("日本")`
  is 4, a letter with combining marks is 1 however it is written, an
  emoji or a flag 2. East Asian Ambiguous characters (`½`, Greek and
  Cyrillic letters in a CJK font) take `i` columns, 1 (the default) or
  2, as a CJK terminal draws them. It fails if `s` holds a control
  character, a tab among them: `detab` first. Terminals still differ on
  a few (a text symbol followed by U+FE0F, some scripts' conjuncts);
  `uwidth` follows Unicode's tables of the version gcon carries.

A byte that is not part of valid UTF-8 is read as Go reads it: as a
step it is an element of one byte, and `uord` gives U+FFFD.

## A step over one character

One operation, in two directions, as Go's `utf8.DecodeRune` and
`DecodeLastRune`: [unext](ref/unicode.md#unext)`(s, i)` is the end of the
character that begins at `i`, and [uprev](ref/unicode.md#uprev)`(s, i)`
the start of the character that ends at `i`. They default as the
scanning functions do, to `&subject` and `&pos`; given `s`, to the end
each reads from. So the whole space is in mirror image:

| | |
|---|---|
| first character | `s[1:unext(s)]` |
| last character | `s[uprev(s):0]` |
| step forward in a scan | `tab(unext())` |
| step back in a scan | `tab(uprev())` |

As a step, `with unext do` reads a string by character, so there
`tab(any(&U))` is `tab(unext())`. In Icon `tab` to a lower position
produces the substring passed over, so stepping back reverses a
string's characters:

```icon
link gcon

procedure main()
   s := "naïve café"
   r := ""
   s ? { tab(0); while r ||:= tab(uprev()) }
   write(r)
end
```

Output:

```
éfac evïan
```

Strings are values, never changed in place: a list of the characters,
each a substring that copies nothing, is the buffer to change, with
`push`, `pop`, `put`, `pull` and `L[i] :=: L[j]`:

```icon
link gcon

procedure main()
   L := []
   "smörgåsbord" ? while put(L, tab(unext()))
   L[1] :=: L[-1]
   every (t := "") ||:= !L
   write(t)
end
```

Output:

```
dmörgåsbors
```

Reading UTF-8 in blocks, [ufull](ref/unicode.md#ufull)`(s)` is where a
character cut off at the end of a block begins (or `*s + 1`): the bytes
from there are carried to the next block. Lines need nothing, since a
newline is never inside a UTF-8 sequence.

## With a step

`with p do e` (a file that links `gcon`) reads strings within e by the
step p: `&codepoints`, by code point (valid UTF-8, or else a single
byte), `&graphemes`, by grapheme (an extended grapheme cluster, what
a reader takes for one character: a letter and its combining marks, a
flag, an emoji sequence; Unicode's UAX #29), `&bytes`, Icon 9.5's byte,
or a step of your own, a procedure p(s, i) giving the end of the
element that begins at i (slower: [`with`](ref/control.md#with-expr1-do-expr2)
says how it is called). Within e, `*s`, `s[i]`, `s[i:j]`, `!s`, `?s`
and the string functions that place or rearrange characters, `left`,
`right`, `center`, `reverse`, `map`, `trim`, `detab` and `entab`, work
on elements, and positions count them. The step is
lexical: it applies to the code written in e, not to the procedures e
calls, so a library written for bytes still reads bytes. A cset's
members stay bytes; `==`, `<<`, `ord`, `image` and I/O are bytes always.

```icon
link gcon

procedure main()
   s := "naïve"
   write(*s)
   with &codepoints do {
      write(*s, " ", s[3])
      write(reverse(s), " ", center(s, 9, "·"))
      every writes(!s, " ")
      write()
   }
end
```

Output:

```
6
5 ï
evïan ··naïve··
n a ï v e 
```

A scan reads its subject by the step in force where its `?` is
written, and while e runs, p is the step of the scan in progress too,
so the matching procedures e calls (the IPL's among them) read the
subject by it, as they share `&subject`. Under `&codepoints`, `&pos`,
`tab`, `move`, `upto`, `find`, `bal` and the rest count code points,
and `find` and `match` count only a match that begins and ends on
whole characters:

```icon
link gcon

procedure main()
   s := "naïve café"
   with &codepoints do s ? {
      write(tab(upto(' ')), " ", &pos)
      move(1)
      write(word(), " ", &pos)
   }
   write(find("\xa9", "éé\xa9"))
   with &codepoints do write(find("\xa9", "éé\xa9"))
end

# word is written for any step: it matches by the scan's.
procedure word()
   return tab(many(uset(&letters) ++ ${"é"}))
end
```

Output:

```
naïve 6
café 11
2
3
```

## String functions by character

Under `with &codepoints do`, Icon's string functions that place or
rearrange characters, `reverse`, `left`, `right`, `center`, `map`,
`trim`, `detab` and `entab`, work by character, a column a character
(Go's `fmt` pads so too): combining marks and wide characters are not
told apart. They are the built-ins themselves; Gcon 0.9's procedures
`ureverse`, `uleft`, ... `uentab` that did this are gone.

```icon
link gcon

procedure main()
   with &codepoints do {
      every s := "café" | "日本" | "naïve" do
         write("[", left(s, 6, "."), "] [", right(s, 6), "] [", reverse(s), "]")
      write(map("Grüße", "üß", "us"))
   }
end
```

Output:

```
[café..] [  café] [éfac]
[日本....] [    日本] [本日]
[naïve.] [ naïve] [evïan]
Gruse
```

## Character classes

Unicode character classes, given by `link unicode`, are a procedure,
not language: `uclass("L")`, `uclass("Nd")` or `uclass("Greek")` is
that general category or script as a uset, from the Unicode Character
Database Gcon was built with (Unicode 17.0.0). The names are those of
Go's `unicode` package; [the reference](ref/uclass.md) lists them all.
A class holds the strings that begin with one of its code points, so
that under `&graphemes` a letter with its marks is a letter.

`uupper(s)` and `ulower(s)` map the case of UTF-8 text by the
database's simple mappings, one character to one, as Go's
`unicode.ToUpper` does: `"ß"` stays `"ß"`, and the length in
characters never changes.

```icon
link unicode

procedure main()
   write(uupper("Grüße, Ωμέγα"), " ", ulower("ÀÉÎ İ"))
end
```

Output:

```
GRÜßE, ΩΜΈΓΑ àéî i
```

The module is Gcon's own `lib/gcon/unicode.icn`, written in Gcon on
`gcon`: its tables are uset and string literals, generated from the
database, and they travel only in programs that link `unicode`.

## Normalization

Text that looks the same can be spelled with different code points:
"é" is one, U+00E9, or two, an "e" and a combining acute accent,
U+0301. The two spellings are different bytes, so `==`, `find`,
tables and usets tell them apart, and text from different sources
mixes them: macOS stores file names decomposed, and most typed text is
composed. `unormal(s, form)` puts text in one of Unicode's
normalization forms (UAX #15), in which every spelling of the same
text is the same string. `"NFC"`, the default, composes what can be
composed; `"NFD"` decomposes. `"NFKC"` and `"NFKD"` also replace
compatibility characters by their plain equivalents, "ﬁ" by "fi" and
"²" by "2": for searching and comparing, not for display. Normalize
text once, as it is read, and compare it freely after.

```icon
link unicode

procedure main()
   a := $"caf\[e9]"
   b := $"cafe\[301]"
   write(a == b | "different bytes")
   write(unormal(a) == unormal(b))
   write(image(unormal(a, "NFD")))
   write(unormal($"\[fb01]le\[b2]", "NFKC"))
end
```

Output:

```
different bytes
café
"cafe\xcc\x81"
file2
```

ASCII is the same in every form, and is returned at once; a byte that
is not part of valid UTF-8 is kept, combining with nothing. `unormal`
is written in Gcon, from the database's decompositions, combining
classes and composition exclusions, and passes Unicode's own
`NormalizationTest.txt`.

## Literals

Strings and csets are written exactly as in 9.5; what Gcon adds are two
literals of its own, both marked by `$`.

- **Uset literals**, `${...}`: strings, each written as a `$"..."`
  string is, and ranges, `"a".."z"` or `"z"..`, or in interval
  notation, `["a", "m")`, `("a", "m"]`, `["z",)`. In a cset, as in 9.5,
  `..` is only the member `.`: `'a..z'` is the three members `.`, `a`
  and `z`.
- **`\[hex]` escapes** give a code point, in 1 to 6 hex digits closed
  by `]`: `$"caf\[e9]"` is `"café"`, and `${"\[1f600]"}` holds 😀. A
  surrogate or a value above `10ffff` is a compile-time error.
- **`$"..."` strings** are ordinary strings, of bytes, whose literal
  also takes `\[hex]`, giving the code point's UTF-8 bytes:
  `$"caf\[e9]"` is the same five bytes as `"café"`.
- In a plain string or cset, as in 9.5, `\[` is the character `[` and
  `\u` the letter `u` (`gcon vet` warns of `\u`): a plain string holds a
  character as its UTF-8 bytes, written as themselves in a UTF-8 source
  file, or made by `uchar`.

```icon
link gcon

procedure main()
   write("caf\u00e9")              # 9.5's: the letters u00e9
   s := $"caf\[e9]"
   write(s, ", ", *s, " bytes")
   if s == "café" then write("the same bytes as \"café\"")
   write(image(${"a".."f", "\[e9]", "\[1f600]"}))
end
```

Output:

```
cafu00e9
café, 5 bytes
the same bytes as "café"
${["a", "f"], "é", "😀"}
```

## image

**`image`** of a string or cset is exactly 9.5's: a literal of its
bytes, so `image("café")` is `"caf\xc3\xa9"`, as under iconx. A string
is bytes, whatever they encode. A uset's image is its `${...}` literal,
its ranges in interval notation and its single strings bare, a
printable code point written as itself: `image(${"café", "a".."z"})` is
`${["a", "z"], "café"}`.
