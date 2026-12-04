# Strings and Unicode

Strings are bytes, and csets are sets of the 256 byte values, exactly as
in Icon 9.5 (and as strings are in Go). Every string operation reads and
counts bytes, so text, binary data and Latin-1 behave as under iconx.
Positions, subscripts and `*s` are in bytes, unless a [`with`](#with-a-step)
names another step.

Unicode is kept to two additions, the **uset**, a set of characters,
and the **kset**, a set of strings, and everything Unicode-aware
follows from them. They come in two modules of Gcon's
library, split as Go splits `unicode/utf8` from `unicode`:

- **`link gcon`** gives a file Gcon's own text primitives: usets,
  `$'...'`, `$"..."`, `&uset`, ksets (`kset`, `prefix`, `&kset`), the
  step (`with`), and the built-ins `uset`, `uchar`,
  `uord`, `uvalid`, `uimage` and `uwidth`.
- **`link unicode`** gives all of that too, and its library from the Unicode
  Character Database: `uclass`, the character classes, `uupper` and
  `ulower`, case mapping, and `unormal`, normalization. It is written in
  Gcon, on `gcon`.

Without either, the file is exactly Icon 9.5's (those names are
ordinary identifiers, and `$'...'`, `$"..."` and `&uset` are errors).
Each file that uses them links the module itself, as a Go file imports
what it uses.

[UTF-8 in Icon](utf8.md) shows it at work: Icon's scanning, generators
and substrings reading UTF-8, and the scanning functions defined in a
few lines of Gcon from the step over one character.

## Usets

- **A uset** is a set of characters for UTF-8 text: the ASCII
  characters, the 128 bytes from `\x80`, and every Unicode code point.
  It is written `$'...'`, with ranges (`$'é'`, `$'α..ω'`, `$'a..zA..Z_'`);
  `uset(x)` converts a string (read as UTF-8) or a cset, and `&uset` is
  every character.
- **Scanning with a uset reads UTF-8.** Given a uset, `any`, `many`,
  `upto`, `bal` and `trim` step over whole UTF-8 characters; given a
  cset, they step over bytes, as in 9.5. So `tab(any(&uset))` is the
  next character of the subject, and `tab(many(c))` with a cset is
  exactly what it always was. Positions stay byte positions, unless a
  `with` names another step.
- **Csets and usets never mix.** There is no silent conversion between
  them, as there is none between types in Go: `c ++ u`, `cset(u)`, or a
  cset and a uset in one `bal` is run-time error 128 (Gcon's), and
  `gcon vet` reports the mixes it can see. `uset(c)` is the one
  conversion.

```icon
link unicode

procedure main()
   letters := uclass("L")
   "naïve café, 1 €" ? while tab(upto(letters)) do
      write(tab(many(letters)))
end
```

Output:

```
naïve
café
```

The letters, each a whole UTF-8 character: the euro sign and the digit
are not letters.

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

A byte that is not part of valid UTF-8 is read as Go reads it: in a
uset it is that byte, and `uord` gives U+FFFD.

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

With [umember](ref/unicode.md#umember)`(u, s)`, whether the one
character `s` is in the uset `u`, they are what the uset scanning
functions are made of: `tab(any(&uset))` is `tab(unext())`. In Icon `tab`
to a lower position produces the substring passed over, so stepping
back reverses a string's characters:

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
calls, so a library written for bytes still reads bytes. `&bytes` and
`&codepoints` cut a string into the letters of an alphabet, which a
cset or uset may hold; `&graphemes` and a step of your own only
segment it, into strings, so under them a cset or uset given `any`,
`many`, `upto`, `bal` or `trim` is run-time error 157: give a
[kset](#ksets), a set of strings, instead. A cset's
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
   return tab(many(uset(&letters) ++ $'é'))
end
```

Output:

```
naïve 6
café 11
2
3
```

## Ksets

A uset holds characters; a **kset** holds strings, any strings. It is
what tests the elements `&graphemes` and a step of your own cut, which
are strings, not the letters of an alphabet:

- **Made by functions; no literal.** `kset(x)` is exactly x's members:
  a list's or a set's strings, a uset's characters, a cset's bytes
  (a string alone is run-time error 158: the kset of it, or of its
  characters, would be a guess). `prefix(x)` is every string that
  begins with x, or with one of x's members; `prefix("")` is `&kset`,
  every string.
- **A set's algebra.** `++`, `**`, `--`, `~` (within `&kset`), `===`
  by value, and `member(K, s)`. A kset may be infinite, `prefix("un")`
  or `~kset(["x"])`: membership always works, but `*`, `?` and `!` of an
  infinite one are run-time errors 112, 113 and 116. Of a finite one,
  `*K` counts its strings and `!K` generates them in byte order.
- **Scanning tests elements as strings.** Given a kset, `any`, `many`,
  `upto`, `bal` and `trim` test each element of the step in force as
  a string, under any step: a grapheme under `&graphemes`, a one-byte
  string under `&bytes`. Under `&graphemes`, `trim`'s and `bal`'s
  omitted sets are ksets, `kset([" "])`, `kset(["("])` and
  `kset([")"])`.
- **No mixing.** A kset combines only with ksets (anything else is
  run-time error 158, kset expected). `uset(K)` and `cset(K)` are its
  members of one character, or of one byte.
- **`image(K)` reads back**: it is an expression that makes K again,
  the same for equal ksets, such as `prefix("a") -- kset(["a"])`.

`prefix` of a uset holds every grapheme that begins with one of its
characters, whatever combining marks follow:

```icon
link unicode

procedure main()
   letters := prefix(uclass("L"))
   with &graphemes do
      $"Zoe\[308], nai\[308]ve, 2 €" ? while tab(upto(letters)) do
         write(*tab(many(letters)))
   write(image(kset(["the", "a", "an"])), " ", image(~prefix("un")))
end
```

Output:

```
3
5
kset(["a", "an", "the"]) ~prefix("un")
```

Each word is counted in graphemes, its decomposed letters whole; the
digit and the euro sign are not letters.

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

- **Uset literals**, `$'...'`, with **ranges** in Pascal's `..`:
  `$'a..zA..Z_'`, `$'α..ω'`. In a cset, as in 9.5, `..` is only the
  member `.`: `'a..z'` is the three members `.`, `a` and `z`. `uset(c)`
  converts a cset to a uset.
- **`\[hex]` escapes** give a code point, in 1 to 6 hex digits closed
  by `]`: `$'caf\[e9]'` is `$'café'`, and `$'\[1f600]'` is 😀. A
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
   write(image($'a..f\[e9]\[1f600]'))
end
```

Output:

```
cafu00e9
café, 5 bytes
the same bytes as "café"
$'abcdefé😀'
```

## image

**`image`** of a string or cset is exactly 9.5's: a literal of its
bytes, so `image("café")` is `"caf\xc3\xa9"`, as under iconx. A string
is bytes, whatever they encode. A uset's members are characters, so its
image shows a printable code point as itself: `image($'café')` is
`$'acfé'`.
