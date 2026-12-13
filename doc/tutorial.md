# A tutorial: steps and ksets

Gcon's steps and ksets are made for each other. A *step* says what one
element of a string is; a *kset*, a set of strings, says which
elements are which. Together they make text processing a matter of
two questions: where does each piece end, and what kind of piece is
it? This tutorial answers them by building a tokenizer for a small
language, the way Gcon's own lexer in Gcon is built (`self/lexer.gcn`
in Gcon's source: a step and a few ksets, where nothing but the step
reads bytes).

It assumes the [Introduction](intro.md#stepping): `with p do e`, and
the steps `&codepoints` and `&graphemes`.

## A step of your own

A step is a procedure `p(s, i)` that returns the position just after
the element of `s` that begins at byte position `i`. Gcon calls it as
it needs element boundaries, and caches what it learns about each
string. The procedure itself is ordinary code that reads bytes: the
step of `with p do e` applies to the code written in `e`, not to `p`.

Here is a step that makes each token of a little language one
element: a run of blanks, a name, a number, a two-character operator,
or else one character (`unext` takes a whole UTF-8 character, so a
stray "é" is one element, not two):

```gcon
# token is a step: the end of the token of s that begins at i.
procedure token(s, i)
   static twochars
   initial twochars := kset([":=", "<=", ">=", "~="])
   s ? {
      tab(i)
      if any(' \t') then return many(' \t')
      if any(&letters) then return many(&letters ++ &digits)
      if any(&digits) then return many(&digits)
      if member(twochars, s[i+:2]) then return i + 2
      return unext(s, i)
   }
end

procedure main()
   src := "if x1 >= 42 then y := thence"
   with token do {
      write(*src, " tokens; the third is ", src[3])
      every writes("[", !src, "]")
      write()
      write(reverse(src))
      src ? every write("then at ", find("then"))
   }
end
```

Output:

```
15 tokens; the third is x1
[if][ ][x1][ ][>=][ ][42][ ][then][ ][y][ ][:=][ ][thence]
thence := y then 42 >= x1 if
then at 9
```

Under `token`, everything Icon does with a string's characters it does
with tokens: `*src` counts them, `src[3]` is the third, `!src`
generates them and `reverse` reverses their order. Scanning counts
tokens too: `find("then")` matches only where a match begins and ends
on token boundaries, so it finds the word "then" at the ninth token
and not the start of "thence".

## A step covers the whole string

A step is not a matching procedure. A matching procedure fails where
what it looks for is not there; a step says where each element ends,
and every part of the string is in some element. The first time an
operation reads a string by the step, Gcon calls the step at position
1, then at each position it returns, until it returns `*s + 1`, the
end. So a step must not fail before the end, whatever it finds: if it
does, part of the string is in no element, and the operation is
run-time error 221 (step does not segment the string), with the string
as its offending value. That is why `token` ends with `return unext(s,
i)`: whatever is not a blank, a name, a number or an operator is still
an element, one character. Gcon calls the step on the whole string
even when the program only uses part of it.

```gcon
# letters is not a step: at a character that is not a letter it fails.
procedure letters(s, i)
   s ? {
      tab(i)
      return many(&letters)
   }
end

# words is: a run of letters, or else one character.
procedure words(s, i)
   s ? {
      tab(i)
      return many(&letters) | unext(s, i)
   }
end

procedure main()
   s := "two words"
   &error := 1
   with letters do write(*s)
   write("error ", &errornumber, ": ", &errortext, ": ", image(&errorvalue))
   with words do write(*s)
end
```

Output:

```
error 221: step does not segment the string: "two words"
3
```

A step decides where elements end. Which elements are interesting is
for ksets to say, as the next section shows.

## Telling tokens apart with ksets

A step cuts the text up; a kset says what each piece is. `kset(L)` is
the set of the strings in the list L, and `prefix(x)` the set of every
string that begins with one of x's characters (a cset) or strings (a
list). Ksets combine with `++`, `--` and `**`, as csets do, and
`member(k, s)` tests a string. So the classes of a language are a few
lines:

```gcon
global blanks, reserved, names, numbers, operators

# token is a step: the end of the token of s that begins at i.
procedure token(s, i)
   static twochars
   initial twochars := kset([":=", "<=", ">=", "~="])
   s ? {
      tab(i)
      if any(' \t') then return many(' \t')
      if any(&letters) then return many(&letters ++ &digits)
      if any(&digits) then return many(&digits)
      if member(twochars, s[i+:2]) then return i + 2
      return unext(s, i)
   }
end

procedure classes()
   blanks := prefix(' \t')
   reserved := kset(["if", "then", "else", "while", "do"])
   names := prefix(&letters) -- reserved
   numbers := prefix(&digits)
   operators := kset([":=", "<=", ">=", "~=", "<", ">", "=", "+", "-", "*", "/"])
end

# kind is what the token t is.
procedure kind(t)
   if member(reserved, t) then return "reserved"
   if member(names, t) then return "name"
   if member(numbers, t) then return "number"
   if member(operators, t) then return "operator"
   return "error"
end

# lex generates the tokens of src, but blanks, as [kind, text, column].
procedure lex(src)
   local t, col
   col := 1
   every t := (with token do !src) do {
      if not member(blanks, t) then suspend [kind(t), t, col]
      col +:= *t
   }
end

procedure main()
   classes()
   every t := lex("while n >= 10 do  n := n / 2 ?") do
      write(left(t[1], 10), left(t[2], 6), t[3])
end
```

Output:

```
reserved  while 1
name      n     7
operator  >=    9
number    10    12
reserved  do    15
name      n     19
operator  :=    21
name      n     24
operator  /     26
number    2     28
error     ?     30
```

`names` is every string that begins with a letter, less the reserved
words: a kset can be infinite, and subtracting a finite one from it is
still exact. Classifying is only membership, so the classes can be
read off as the language's definition, and a new reserved word is one
more string in a list.

Notice where the `with` is: around `!src` alone. The loop's body works
on each token as an ordinary string of bytes, so `col +:= *t` adds the
token's length in bytes, and the columns come out right.
[Where to put `with`](#where-to-put-with) says why that matters.

## Scanning by token

Under a step, the scanning functions that test elements against a set,
`upto`, `many`, `any` and `bal`, take a kset, not a cset: an element
of a step of your own is a string, which a cset, a set of single
characters, cannot test (a cset there is run-time error 157). With
ksets, scanning picks out tokens by kind:

```gcon
# token is a step: the end of the token of s that begins at i.
procedure token(s, i)
   s ? {
      tab(i)
      if any(' \t') then return many(' \t')
      if any(&letters) then return many(&letters ++ &digits)
      if any(&digits) then return many(&digits)
      return unext(s, i)
   }
end

procedure main()
   names := prefix(&letters) -- kset(["if", "then"])
   numbers := prefix(&digits)
   src := "if x1 > 42 then y = thence + 7"
   with token do src ? {
      every write("a number at token ", upto(numbers))
      while tab(upto(names)) do write("name ", move(1))
   }
end
```

Output:

```
a number at token 7
a number at token 19
name x1
name y
name thence
```

## Where to put `with`

The step is lexical: every operation written inside `with p do e`
takes it, the body of an `every` or `while` in e included. So the
place of a `with` decides what each `*`, subscript and search in your
code means. A few rules of thumb:

- **Put `with` around what should see the step,** usually the
  generator or the one measurement: `every t := (with token do !src)
  do ...`, or `n := with &graphemes do *s`.
- **Keep the consumer outside,** unless it too should count by that
  step. A wide `with` changes the meaning of `*`, subscripts, `find`,
  `trim` and the rest in everything it encloses, silently.
- **Mind a scan in progress.** While e runs, the step is also the step
  of any scan already in progress, in the procedures e calls too. A
  `with` around calls reaches further than its text shows.
- **A narrow `with` costs nothing.** Leaving and re-entering it as a
  generator is resumed is cheap, and the boundaries of the string it
  steps through are worked out once and cached.

The two shapes of the tokenizer's loop show the difference. Narrow,
each token is a string of bytes in the body; wide, the body measures
each token by the step too, and a token is one element long:

```gcon
# token is a step: the end of the token of s that begins at i.
procedure token(s, i)
   s ? {
      tab(i)
      if any(' \t') then return many(' \t')
      if any(&letters) then return many(&letters ++ &digits)
      if any(&digits) then return many(&digits)
      return unext(s, i)
   }
end

procedure main()
   src := "while n > 10"
   every t := (with token do !src) do writes(*t, " ")
   write("  narrow")
   with token do every t := !src do writes(*t, " ")
   write("  wide")
end
```

Output:

```
5 1 1 1 1 1 2   narrow
1 1 1 1 1 1 1   wide
```

In the lexer above, the wide shape would make every column count
tokens instead of bytes, and a test such as `t[1:3] == "/*"` would ask
for the first two tokens of a one-token string. When a loop's body
should count by the step, the wide shape is right; otherwise keep the
`with` narrow.

## Further

- [Strings and Unicode](unicode.md#ksets): ksets in full, and how they
  combine with usets.
- [Your own steps](intro.md#your-own-steps): the step's contract, and
  stepping back as well as forward.
- [The reference](ref/index.md): `kset`, `prefix`, `member` and the
  scanning functions.
