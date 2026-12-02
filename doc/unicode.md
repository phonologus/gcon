# Strings and Unicode

Strings are bytes, and csets are sets of the 256 byte values, exactly as
in Icon 9.5 (and as strings are in Go). Every string operation reads and
counts bytes, so text, binary data and Latin-1 behave as under iconx.
Positions, subscripts and `*s` are always in bytes.

Unicode is kept to one addition, the **uset**, and everything
Unicode-aware follows from it. It comes in two modules of Gcon's
library, split as Go splits `unicode/utf8` from `unicode`:

- **`link utf8`** gives a file whatever needs no Unicode tables: usets,
  `$'...'`, `$"..."`, `&uset`, and the built-ins `uset`, `uchar`,
  `uord`, `uvalid` and `uimage`.
- **`link unicode`** gives all of that too, and what needs the Unicode
  Character Database: `uclass`, the character classes, and `uupper` and
  `ulower`, case mapping. It is written in Gcon, on `utf8`.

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
  exactly what it always was. Positions stay byte positions.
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

A byte that is not part of valid UTF-8 is read as Go reads it: in a
uset it is that byte, and `uord` gives U+FFFD.

## A step over one character

One operation, in two directions, as Go's `utf8.DecodeRune` and
`DecodeLastRune`: [uend](ref/unicode.md#uend)`(s, i)` is the end of the
character that begins at `i`, and [ustart](ref/unicode.md#ustart)`(s, i)`
the start of the character that ends at `i`. They default as the
scanning functions do, to `&subject` and `&pos`; given `s`, to the end
each reads from. So the whole space is in mirror image:

| | |
|---|---|
| first character | `s[1:uend(s)]` |
| last character | `s[ustart(s):0]` |
| step forward in a scan | `tab(uend())` |
| step back in a scan | `tab(ustart())` |

With [umember](ref/unicode.md#umember)`(u, s)`, whether the one
character `s` is in the uset `u`, they are what the uset scanning
functions are made of: `tab(any(&uset))` is `tab(uend())`. In Icon `tab`
to a lower position produces the substring passed over, so stepping
back reverses a string's characters:

```icon
link utf8

procedure main()
   s := "naïve café"
   r := ""
   s ? { tab(0); while r ||:= tab(ustart()) }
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
link utf8

procedure main()
   L := []
   "smörgåsbord" ? while put(L, tab(uend()))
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

## String functions by character

`link utf8` also gives Icon's string functions that place or rearrange
characters, by character: `ureverse`, `uleft`, `uright`, `ucenter` and
`umap`, with `uchars`, which generates the characters of a string. What
a character is, is the *step*, the keyword `&step`: a procedure `p`
such that `p(s, i)` is the end of the character that begins at `i`,
failing at the end of `s`. `uend` is one (code points), and a program
may bring its own (a word, a line). They are written in Gcon, on the
step and usets (`gcon doc lib/gcon/utf8.icn`); a program's own
declaration of one of their names wins, as a declaration hides a
built-in.

Each procedure call has its own `&step`, `&null` (the byte) until it is
assigned, and these procedures take their caller's: with `&step`
`&null` they are exactly 9.5's `reverse`, `left` and the rest, and
after `&step := uend` they work by code point, a column a code point
(Go's `fmt` pads so too: combining marks and wide characters are not
told apart).

```icon
link utf8

procedure main()
   &step := uend
   every s := "café" | "日本" | "naïve" do
      write("[", uleft(s, 6, "."), "] [", uright(s, 6), "] [", ureverse(s), "]")
   write(umap("Grüße", "üß", "us"))
end
```

Output:

```
[café..] [  café] [éfac]
[日本....] [    日本] [本日]
[naïve.] [ naïve] [evïan]
Gruse
```

A procedure of your own takes its caller's step by naming `&step` as a
parameter: called without that argument (or with `&null`), its `&step`
is its caller's. A procedure without the parameter starts at `&null`,
whatever its caller's step, so a step reaches only the procedures that
ask for it. A step of your own is a procedure like any other:

```icon
link utf8

procedure main()
   &step := word
   show("the quick brown fox")
   write(ureverse("the quick brown fox"))
end

# show writes the characters of s by its caller's step.
procedure show(s, &step)
   every writes("<", uchars(s), ">")
   write()
end

# word steps over a run of letters, else one character.
procedure word(s, i)
   return many(&letters, s, i) | uend(s, i)
end
```

Output:

```
<the>< ><quick>< ><brown>< ><fox>
fox brown quick the
```

`udetab` and `uentab` take no step: they work by code point, a column a
code point.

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
`utf8`: its tables are uset and string literals, generated from the
database, and they travel only in programs that link `unicode`.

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
link utf8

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
