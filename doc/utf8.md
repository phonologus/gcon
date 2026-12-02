# UTF-8 in Icon

Gcon reads UTF-8 with Icon's own means: string scanning, generators,
failure, and substrings that cost nothing. What it adds is small: the
uset, a set of characters for UTF-8 text, and a step over one character
in each direction, [uend](ref/unicode.md#uend) and
[ustart](ref/unicode.md#ustart). Everything below is built from those,
in a file that says `link utf8` (or `link unicode`, which gives all of
utf8 and the Unicode Character Database). Strings stay bytes, as in
Icon 9.5 and Go: [Strings and Unicode](unicode.md) says why.

## A character at a time

`tab(uend())` is the next character of the subject, `tab(ustart())` the
one before; in Icon, `tab` to a lower position produces the substring
passed over, so stepping back from the end reverses a string's
characters. `s[1:uend(s)]` is the first character and `s[ustart(s):0]`
the last.

```icon
link utf8

procedure main()
   s := "Ἐν ἀρχῇ ἦν ὁ λόγος"
   s ? while writes("[", tab(uend()), "]")
   write()
   r := ""
   s ? { tab(0); while r ||:= tab(ustart()) }
   write(r)
   write(s[1:uend(s)], " ... ", s[ustart(s):0])
end
```

Output:

```
[Ἐ][ν][ ][ἀ][ρ][χ][ῇ][ ][ἦ][ν][ ][ὁ][ ][λ][ό][γ][ο][ς]
ςογόλ ὁ νἦ ῇχρἀ νἘ
Ἐ ... ς
```

## The scanning functions, defined

Given a uset, `any`, `many`, `upto`, `bal` and `trim` read whole UTF-8
characters. They are built into gcon-vm, being hot, but each is a few
lines of Gcon from the step and [umember](ref/unicode.md#umember),
whether one character is in a uset; Icon 9.5's cset scanning has the
same shape, with a byte as the step. These definitions take their
arguments, defaults and ranges as the built-ins do, and agree with them
on every range of positions over UTF-8 text, an invalid byte included:

```icon
link utf8

record span(t, i, j)

# region gives the text a scanning function reads, and its range, as
# the built-ins take them: s defaults to &subject and then i1 to &pos,
# else to 1, and i2 to 0; the range may be given either way round; out
# of range, it fails. The text ends where the range does, so that a
# character the range's end cuts is read as bytes.
procedure region(s, i1, i2)
   local i, j
   if /s then { s := &subject; /i1 := &pos } else /i1 := 1
   /i2 := 0
   i := *s[1:i1] + 1 | fail
   j := *s[1:i2] + 1 | fail
   if i > j then i :=: j
   return span(s[1:j], i, j)
end

procedure Any(c, s, i1, i2)
   local r, e
   r := region(s, i1, i2) | fail
   e := uend(r.t, r.i) | fail
   if umember(c, r.t[r.i:e]) then return e
end

procedure Many(c, s, i1, i2)
   local r, p, e
   r := region(s, i1, i2) | fail
   p := r.i
   while e := uend(r.t, p) & umember(c, r.t[p:e]) do p := e
   if p > r.i then return p
end

procedure Upto(c, s, i1, i2)
   local r, p, e
   r := region(s, i1, i2) | fail
   p := r.i
   while e := uend(r.t, p) do {
      if umember(c, r.t[p:e]) then suspend p
      p := e
   }
end

procedure Bal(c1, c2, c3, s, i1, i2)
   local r, p, e, ch, n, here
   /c1 := &uset; /c2 := $'('; /c3 := $')'
   r := region(s, i1, i2) | fail
   p := r.i
   n := 0
   while e := uend(r.t, p) do {
      ch := r.t[p:e]
      here := &null
      if n = 0 & umember(c1, ch) then here := p
      if umember(c2, ch) then n +:= 1
      else if umember(c3, ch) then n -:= 1
      if \here then {
         suspend here
         if n < 0 then fail
      }
      else if n < 0 then fail
      p := e
   }
end

procedure Trim(s, c)
   local j, b
   /c := $' '
   j := *s + 1
   while b := ustart(s, j) & umember(c, s[b:j]) do j := b
   return s[1:j]
end

procedure main()
   local u, s, i1, i2, n, bad
   n := bad := 0
   every s := "naïve café" | "(α+β)×γ, (δ)" | "é)(ü)" | "x\xffy" | "" &
         u := $'aeiouïé' | $'α..ω' | ~$' ' | $'(' &
         i1 := -3 to 12 & i2 := -3 to 12 do {
      n +:= 4
      if Any(u, s, i1, i2) ~=== any(u, s, i1, i2) then bad +:= 1
      if Many(u, s, i1, i2) ~=== many(u, s, i1, i2) then bad +:= 1
      if all{Upto(u, s, i1, i2)} ~== all{upto(u, s, i1, i2)} then bad +:= 1
      if all{Bal(u, $'(', $')', s, i1, i2)} ~== all{bal(u, $'(', $')', s, i1, i2)} then bad +:= 1
   }
   every s := "naïve café   " | "1.50€€" | "" & u := $' ' | $'€' do {
      n +:= 1
      if Trim(s, u) ~== trim(s, u) then bad +:= 1
   }
   write(n, " results, ", bad, " differ")
   "naïve café" ? write(tab(Upto($'é')), "|", tab(Many($'é')), "|", tab(0))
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
20486 results, 0 differ
naïve caf|é|
```

`region` finds the range with Icon's own subscripting: `*s[1:i1] + 1`
converts a position as the built-ins do (0 and negative ones count from
the end), and fails if it is out of range. The text ends where the
range does, so that a character the range cuts is read as bytes, as by
the built-ins.

## Reading UTF-8 in blocks

`reads(f, n)` reads bytes, and a block can end inside a character.
[ufull](ref/unicode.md#ufull)`(b)` is where a character cut off at the
end of `b` begins: what is before it is whole characters, and the rest,
at most three bytes, goes to the next block. (Reading by lines needs
nothing: a newline is never inside a UTF-8 sequence.)

```icon
link utf8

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
link utf8

procedure main()
   L := []
   "naïev" ? while put(L, tab(uend()))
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
link utf8

# lastword is the last word of s: back from its end, a character at a
# time, to the space before it.
procedure lastword(s)
   local j, b
   s := trim(s, $' ')
   j := *s + 1
   while b := ustart(s, j) & s[b:j] ~== " " do j := b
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

`left`, `right` and `center` count bytes, as in Icon 9.5; `uleft`,
`uright` and `ucenter` count characters by the step, `&step`: after
`&step := uend`, a column a code point (as Go's `fmt` pads):

```icon
link utf8

procedure main()
   &step := uend
   every s := "Zoë" | "Đorđe" | "Σωκράτης" do
      write("|", left(s, 10, "."), "|", uleft(s, 10, "."), "|", uright(s, 10), "|")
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
the Unicode Character Database as a uset, for the scanning functions,
and `uupper` and `ulower` map case:

```icon
link unicode

procedure main()
   L := uclass("L")
   r := ""
   "élan vital, ωμέγα" ? while r ||:= tab(upto(L)) do {
      w := tab(many(L))
      r ||:= uupper(w[1:uend(w)]) || w[uend(w):0]
   }
   write(r)
   s := "Zoë, Σωκράτης, 李白"
   every n := "Latin" | "Greek" | "Han" do {
      c := 0
      s ? while tab(upto(uclass(n))) do {
         tab(uend())
         c +:= 1
      }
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

`link unicode` is itself written in Gcon, on `utf8`:
`lib/gcon/unicode.icn`, generated from the database. Its classes are
uset literals, as readable as the ranges they hold:

```
t["Lu"] := $'\[41]..\[5a]\[c0]..\[d6]\[d8]..\[de]\[100]\[102]\[104]_
   \[106]\[108]\[10a]\[10c]\[10e]\[110]\[112]\[114]\[116]\[118]_
```

and its case mapping is a table built a character at a time, with the
step:

```
procedure _casemap(from, into)
   local t, i, j, k, l
   t := table()
   i := j := 1
   while k := uend(from, i) & l := uend(into, j) do {
      t[from[i:k]] := into[j:l]
      i := k
      j := l
   }
   return t
end
```
