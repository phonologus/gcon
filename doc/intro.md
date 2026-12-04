# Introduction to Gcon

Gcon is a dialect of Icon 9.5. If you know Icon 9.5 you will feel
right at home, but Gcon adds a few things of its own to the language,
in a source file named `.gcn`. An Icon program runs under Gcon
unchanged, as a `.icn` file, and means what it meant under iconx: the
same strings, the same generators, the same output. A `.icn` file is
exactly Icon 9.5's, whatever the files around it do.

## Icon 9.5 at heart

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
third is half of the "ï". `gcon run file.gcn` runs it; `gcon build
file.gcn` writes a program to run later ([Getting started](start.md)).
The Icon books, and everything else written about Icon 9.5, hold for
Gcon.

A `.gcn` file is Gcon source. Beyond Icon 9.5, it has:

- **steps**, `with p do e` and the steps `&bytes`, `&codepoints` and
  `&graphemes`: what one element of a string is (below); `with` is a
  reserved word there;
- **usets**, sets of characters (code points), written `$'...'`, with
  ranges, `$'a..z'`
  ([Strings and Unicode](unicode.md));
- **`$"..."` strings**, whose literal takes code points as `\[hex]`:
  `$"caf\[e9]"`;
- **the keyword `&uset`**, every character, as `&cset` is every byte;
- **the built-ins** `uchar`, `uord`, `uset`, `uvalid`, `uimage`,
  `uwidth`, `ufull`, and the steps by hand, `unext`, `uprev`, `gnext`
  and `gprev` ([the reference](ref/unicode.md));
- **private names:** a procedure or global whose name begins with `_`
  is its own file's, and a global is declared in one file, the others
  seeing it without declaring it again
  ([Differences from Icon 9.5](icon95.md#names-across-files-in-gcn-files)).

In a `.gcn` file, `link unicode` adds what needs the Unicode
Character Database: `uclass`, the character classes, `uupper` and
`ulower`, case mapping, and `unormal`, normalization (below). A `.gcn`
file links only `.gcn` files, and a `.icn` file only `.icn` ones; in a
`.icn` file those names are ordinary identifiers. [Differences from
Icon 9.5](icon95.md) has the rest: graphics, the toolchain, and the few
corners where running differs.

## Stepping

A string is bytes, always: it is stored as bytes, and `==`, `ord`,
`image` and I/O see bytes. A **step** says what one *element* of a
string is, for the code written inside `with p do e`. Within e, `*s`,
`s[i]`, `!s`, scanning and the string functions work on elements, and
positions count elements:

```icon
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

### Reversing

`reverse(s)` reverses s's elements, so what it reverses is up to the
step. Here are a decomposed "ï", a flag (two regional indicators), a
family (three people joined by zero-width joiners) and a waving hand
with a skin tone:

```icon
procedure main()
   s := $"nai\[308]ve \[1f1ef]\[1f1f5] \[1f469]\[200d]\[1f469]\[200d]\[1f467] \[1f44b]\[1f3fd]!"
   write(*s, " ", s)
   with &codepoints do write(*s, " ", reverse(s))
   with &graphemes do {
      write(*s, " ", reverse(s))
      s ? { r := ""; tab(0); while r ||:= move(-1) }
      write(*r, " ", r)
   }
end
```

Output:

```
45 naïve 🇯🇵 👩‍👩‍👧 👋🏽!
19 !🏽👋 👧‍👩‍👩 🇵🇯 ev̈ian
12 !👋🏽 👩‍👩‍👧 🇯🇵 evïan
12 !👋🏽 👩‍👩‍👧 🇯🇵 evïan
```

By bytes, Icon 9.5's `reverse` would turn each UTF-8 sequence back to
front, and the result would not be text at all. By code points, each
character survives, but what was built from several comes apart: the
diaeresis lands on the "v", the flag's two letters swap and spell a
code no country has, the family is rejoined in the wrong order, and
the skin tone comes loose from the hand. By graphemes, each comes
through whole. The last line is Icon's own reversal by scanning,
`tab(0)` and then `move(-1)` back to the start, unchanged: under
`&graphemes` it moves a grapheme at a time.

### Scanning text

Icon's string scanning carries over to steps unchanged: under a
`with`, `tab`, `move`, `find` and the rest count elements. Under
`&codepoints` the elements are characters, the letters of an alphabet,
and a uset says which to look for with `upto`, `many`, `any`, `bal` and
`trim`. Graphemes are not letters but strings, so those five are an
error under `&graphemes` ([below](#your-own-matching-procedures)). The
classic idioms read the same; they now read characters.

Words, and how often each occurs: a uset of letters, from ranges
(`\[c0]..\[24f]` is the Latin letters with accents, and a couple of
signs taken out with `--`), and `upto` and `many` to pick the words out
of each line:

```icon
link unicode

procedure main()
   letters := $'a..zA..Z\[c0]..\[24f]' -- $'×÷'
   count := table(0)
   lines := ["Ich weiß, daß Ödön Käse aß.", $"Käse? Ja, Ka\[308]se!"]
   with &codepoints do
      every unormal(!lines, "NFC") ? while tab(upto(letters)) do
         count[tab(many(letters))] +:= 1
   every w := !sort(count) do write(w[1], " ", w[2])
end
```

Output:

```
Ich 1
Ja 1
Käse 3
aß 1
daß 1
weiß 1
Ödön 1
```

The second line spells one "Käse" decomposed, an "a" and a combining
diaeresis, and by code point the diaeresis, not a letter, would end
the word. [Normalizing](#one-text-two-spellings) to `"NFC"` first
composes it into one code point, "ä", and the two spellings count as
one word.

Fields, split at a separator, and set in columns. Splitting needs no
step, since a comma is never part of a UTF-8 sequence; padding does,
since `left` counts what it pads. By graphemes, each column lines up
however the accents are spelled:

```icon
procedure main()
   lines := ["Zoë,Brontë,1847", $"Cafe\[301],Mu\[308]ller,9.50", "Ana,Ruiz,12"]
   every line := !lines do {
      L := []
      line ? while put(L, tab(upto(',') | 0)) do move(1) | break
      with &graphemes do write(left(L[1], 8), left(L[2], 8), L[3])
   }
end
```

Output:

```
Zoë     Brontë  1847
Café    Müller  9.50
Ana     Ruiz    12
```

Replacing a substring, the book's way. The step can be a parameter,
so one procedure serves any step, and under `&graphemes` `find` passes
over an "e" that is only the start of an "é":

```icon
procedure main()
   s := $"cafe\[301] ole\[301], ce\[301]pe"
   write(replace(s, "e", "E", &bytes))
   write(replace(s, "e", "E", &graphemes))
end

# replace replaces each old in s by new, reading s by step.
procedure replace(s, old, new, step)
   local r
   r := ""
   with step do s ? {
      while r ||:= tab(find(old)) do {
         r ||:= new
         move(*old)
      }
      return r || tab(0)
   }
end
```

Output:

```
cafÉ olÉ, cÉpE
café olé, cépE
```

By bytes, each accent lands on the capital. The `with` is written in
`replace` itself: the step is lexical, so a `with` around the call
would not reach the scan inside.

Balanced brackets, with `bal`: here guillemets bracket as parentheses
do, a uset holding both. A uset reads whole characters, so "«", two
bytes, is one; the comma is a uset too, since one call does not mix
csets and usets:

```icon
procedure main()
   open := $'(«'
   close := $')»'
   "f(a, b), «x, y», z" ? {
      while write(tab(bal($',', open, close))) do {
         move(1)
         tab(many(' '))
      }
      write(tab(0))
   }
end
```

Output:

```
f(a, b)
«x, y»
z
```

### Your own matching procedures

Icon extends its scanning by procedures: a *matching procedure* moves
`&pos` with `move` and `tab` and returns a position, as `many` does.
Here the step works for you. The `with` in `replace` had to be written
inside it, but a matching procedure has no scan of its own: it moves
through the scan it is called in, and `move(1)` there takes one element
of *that* scan's step. Written once, `manyp` below walks bytes, code
points or graphemes, whichever its caller scans by:

```icon
procedure main()
   with &graphemes do
      $"Ka\[308]se, Zoë und Mu\[308]ller!" ? until pos(0) do
         write(tab(manyp(letter))) | move(1)
end

# manyp is many with a test: the position after the elements, one or
# more, for which p succeeds.
procedure manyp(p)
   local i, j
   i := &pos
   while p(move(1))
   j := &pos
   &pos := i
   if j > i then return j
end

# letter succeeds if g begins with a letter.
procedure letter(g)
   static letters
   initial letters := $'a..zA..Z\[c0]..\[24f]' -- $'×÷'
   with &codepoints do return any(letters, g)
end
```

Output:

```
Käse
Zoë
und
Müller
```

`manyp` has no `with` and knows nothing of Unicode; called under
`&graphemes`, it hands `letter` a whole grapheme, the decomposed "ä"
as one, and `letter` looks at its first code point. A test that is a
procedure can be anything Icon can say, and the scan still walks by
the step.

A grapheme is a string, not a letter of an alphabet, so a cset or
uset cannot hold one: under `&graphemes`, as under a step of your own,
`any`, `many`, `upto`, `bal` and `trim` given one are run-time error
157. They take a *kset*, a set of strings, instead, and test each
element as a string. `prefix(x)` is every string that begins with one
of x's members, so `prefix(letters)` holds every grapheme that begins
with a letter, and `manyp` above becomes `many`:

```icon
procedure main()
   letters := prefix($'a..zA..Z\[c0]..\[24f]' -- $'×÷')
   with &graphemes do
      $"Ka\[308]se, Zoë und Mu\[308]ller!" ? until pos(0) do
         write(tab(many(letters))) | move(1)
end
```

Output:

```
Käse
Zoë
und
Müller
```

A procedure is still the way to ask what a set cannot say; a set of
exact strings is `kset(["ch", "ll"])` ([Ksets](unicode.md#ksets)).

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

Decomposed, a letter's accents follow it as code points of their own.
A search that ignores accents normalizes to `"NFD"`, finds the bare
vowel by code point, and then takes the whole grapheme, its marks
with it:

```icon
link unicode

procedure main()
   vowels := $'aeiou'
   s := unormal("Zoë und Jürgen öffnen die Tür", "NFD")
   with &codepoints do {
      n := 0
      every upto(vowels, s) do n +:= 1
      write(n, " vowels")
      s ? while tab(upto(vowels)) do
         with &graphemes do writes("[", move(1), "]")
      write()
   }
end
```

Output:

```
10 vowels
[o][ë][u][ü][e][ö][e][i][e][ü]
```

### Stepping by hand

Outside a `with`, the steps are there as functions, which take and give
byte positions: `unext(s, i)` is the end of the code point that begins
at i, `uprev(s, i)` the start of the one that ends there, and `gnext`
and `gprev` do the same for graphemes. In a scan they move by one
element:

```icon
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
