# UTF-8 in Icon

Gcon reads UTF-8 with Icon's own means: string scanning, generators,
failure, and substrings that cost nothing. What it adds is small: the
uset, a set of strings, and a step over one character
in each direction, [unext](ref/unicode.md#unext) and
[uprev](ref/unicode.md#uprev). Everything below is built from those,
in a file that says `link gcon` (or `link unicode`, which gives all of
gcon and the Unicode Character Database). Strings stay bytes, as in
Icon 9.5 and Go: [Strings and Unicode](unicode.md) says why.

## A character at a time

`tab(unext())` is the next character of the subject, `tab(uprev())` the
one before; in Icon, `tab` to a lower position produces the substring
passed over, so stepping back from the end reverses a string's
characters. `s[1:unext(s)]` is the first character and `s[uprev(s):0]`
the last.

```icon
link gcon

procedure main()
   s := "Ἐν ἀρχῇ ἦν ὁ λόγος"
   s ? while writes("[", tab(unext()), "]")
   write()
   r := ""
   s ? { tab(0); while r ||:= tab(uprev()) }
   write(r)
   write(s[1:unext(s)], " ... ", s[uprev(s):0])
end
```

Output:

```
[Ἐ][ν][ ][ἀ][ρ][χ][ῇ][ ][ἦ][ν][ ][ὁ][ ][λ][ό][γ][ο][ς]
ςογόλ ὁ νἦ ῇχρἀ νἘ
Ἐ ... ς
```

## The scanning functions, defined

Under a step, `any`, `many` and `upto` take each element of the subject
and ask whether that string is in the set: [member](ref/structures.md#member),
under the same step.
They are built into gcon-vm, being hot, but each is a few lines of Gcon
from the elements; Icon 9.5's cset scanning has the same shape, with a
byte as the element. Over a list of the elements, positions counting
them, these definitions agree with the built-ins under `with unext do`,
an invalid byte included:

```icon
link gcon

# chars is the list of the characters of s, by the step unext.
procedure chars(s)
   local L
   L := []
   s ? while put(L, tab(unext()))
   return L
end

procedure Any(c, L, i)
   if with unext do member(c, L[i]) then return i + 1
end

procedure Many(c, L, i)
   local j
   j := i
   while with unext do member(c, L[j]) do j +:= 1
   if j > i then return j
end

procedure Upto(c, L, i)
   every i := i to *L do
      if with unext do member(c, L[i]) then suspend i
end

procedure main()
   local n, bad, s, c, L, i
   n := bad := 0
   every s := "naïve café" | "(α+β)×γ, (δ)" | "x\xffy" | "" &
         c := ${"a", "e", "i", "o", "u", "ï", "é"} | ${"α".."ω"} | ~${" "} do {
      L := chars(s)
      with unext do
         every i := 1 to *L + 1 do {
            n +:= 3
            if Any(c, L, i) ~=== any(c, s, i) then bad +:= 1
            if Many(c, L, i) ~=== many(c, s, i) then bad +:= 1
            if all{Upto(c, L, i)} ~== all{upto(c, s, i)} then bad +:= 1
         }
   }
   write(n, " results, ", bad, " differ")
   with unext do "naïve café" ? write(tab(upto(${"é"})), "|", tab(many(${"é"})), "|", tab(0))
end

procedure all(c)
   local r
   r := ""
   while r ||:= @c[1] || " "
   return r
end
```

Output:

```
261 results, 0 differ
naïve caf|é|
```

Outside a `with` the same functions read bytes, and a uset is the cset
of its one-byte strings: `upto(${"é"}, s)` finds nothing, "é" being two
bytes.

## Reading UTF-8 in blocks

`reads(f, n)` reads bytes, and a block can end inside a character.
[ufull](ref/unicode.md#ufull)`(b)` is where a character cut off at the
end of `b` begins: what is before it is whole characters, and the rest,
at most three bytes, goes to the next block. (Reading by lines needs
nothing: a newline is never inside a UTF-8 sequence.)

```icon
link gcon

procedure main()
   f := open("/tmp/gcon-doc-blocks.txt", "w")
   writes(f, "Zoë, Đorđe, Σωκράτης, 李白")
   close(f)
   # blocks of 5 bytes cut characters; ufull keeps each whole
   f := open("/tmp/gcon-doc-blocks.txt")
   carry := ""
   while b := carry || reads(f, 5) do {
      writes(b[1:k := ufull(b)], "|")
      carry := b[k:0]
   }
   write(carry)
   close(f)
   remove("/tmp/gcon-doc-blocks.txt")
end
```

Output:

```
Zoë,| Đor|đe, |Σω|κρά|τη|ς, |李白|
```

## Changing text

Strings are values, never changed in place: a list of the characters,
each a substring that copies no text, is the buffer to change, with
Icon's list operations, and `:=:` to swap two:

```icon
link gcon

procedure main()
   L := []
   "naïev" ? while put(L, tab(unext()))
   L[-2] :=: L[-1]
   every (t := "") ||:= !L
   write(t, " ", *L, " characters in ", *t, " bytes")
end
```

Output:

```
naïve 5 characters in 6 bytes
```

## Back from the end

The step back reads a string from its end, a character at a time, with
no scan from the start:

```icon
link gcon

# lastword is the last word of s: back from its end, a character at a
# time, to the space before it.
procedure lastword(s)
   local j, b
   s := trim(s)
   j := *s + 1
   while b := uprev(s, j) & s[b:j] ~== " " do j := b
   return s[j:0]
end

procedure main()
   write(lastword("Ἐν ἀρχῇ ἦν ὁ λόγος  "))
   write(lastword("Stráße"))
end
```

Output:

```
λόγος
Stráße
```

## Columns

`left`, `right` and `center` count bytes, as in Icon 9.5; under `with
&codepoints do` they count characters, a column a character (as Go's
`fmt` pads):

```icon
link gcon

procedure main()
   every s := "Zoë" | "Đorđe" | "Σωκράτης" do
      write("|", left(s, 10, "."), "|", with &codepoints do left(s, 10, "."), "|",
         with &codepoints do right(s, 10), "|")
end
```

Output:

```
|Zoë......|Zoë.......|       Zoë|
|Đorđe...|Đorđe.....|     Đorđe|
|Σωκρά|Σωκράτης..|  Σωκράτης|
```

## Classes and case

With `link unicode`, [uclass](ref/uclass.md#uclass) gives a class of
the Unicode Character Database as a uset, for the scanning functions
under a step, and `uupper` and `ulower` map case:

```icon
link unicode

procedure main()
   L := uclass("L")
   r := ""
   with &graphemes do
      "élan vital, ωμέγα" ? while r ||:= tab(upto(L)) do {
         w := tab(many(L))
         r ||:= uupper(w[1]) || w[2:0]
      }
   write(r)
   s := "Zoë, Σωκράτης, 李白"
   every n := "Latin" | "Greek" | "Han" do {
      c := 0
      with &graphemes do every upto(uclass(n), s) do c +:= 1
      writes(n, " ", c, "  ")
   }
   write()
end
```

Output:

```
Élan Vital, Ωμέγα
Latin 3  Greek 8  Han 2  
```

## Unicode in Gcon

`link unicode` is itself written in Gcon, on `gcon`:
`lib/gcon/unicode.icn`, generated from the database. Its classes are
uset literals, each range of code points the strings that begin with
one of them (so that a letter with its marks is a letter):

```
t["Lu"] := ${["\[41]", "\[5b]"), ["\[c0]", "\[d7]"),
   ["\[d8]", "\[df]"), ["\[100]", "\[101]"), ["\[102]", "\[103]"),
```

and its case mapping is a table built a character at a time, with the
step:

```
procedure _casemap(from, into)
   local t, i, j, k, l
   t := table()
   i := j := 1
   while k := unext(from, i) & l := unext(into, j) do {
      t[from[i:k]] := into[j:l]
      i := k
      j := l
   }
   return t
end
```
