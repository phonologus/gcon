# Regular expressions

Plan 9's regular expressions, as its editor sam has them, for a `.gcn`
file: `link regex`. The module is Gcon's own (`lib/gcon/regex.gcn`), in
Gcon. A match is the leftmost, and of those the longest, and to find one
takes time proportional to the text, whatever the expression.

## The notation

| Expression | Matches |
|---|---|
| `c` | the character c, if it is not one of those below |
| `\c` | the character c, whatever it is, but `\n`, a newline |
| `.` | any character but a newline |
| `[a-z_]` | one of the characters listed, singly or as a range |
| `[^a-z_]` | one character not listed, nor a newline |
| `^` | nothing, at the start of a line or of the text |
| `$` | nothing, at the end of a line or of the text |
| `e*`, `e+`, `e?` | e none or more times, one or more, none or one |
| `ef` | e, then f |
| e, a vertical bar, f | either |
| `(e)` | e, a group |

Between brackets, `\` goes before `-`, `]` and `\`, and before `^` if it is
first. In a Gcon string, `\` is written `\\`.

## Characters are the step's

refind() and rematch() are matching procedures: they read
[&subject](keywords.md#subject) from [&pos](keywords.md#pos), by the step
of its scan ([`with`](control.md#with-expr1-do-expr2)). A character is a
byte; or under `with &codepoints` a code point; or under `with &graphemes`
a grapheme, a letter with its marks. The expression is cut into characters
the same way. Under `&graphemes`, and only there, the two spellings of a
character, composed and decomposed, are the same, and a CR LF is a
newline.

```gcon
link regex

procedure main()
   s := $"caf\[e9], cafe\[301]!"        # two spellings
   with &graphemes do
      s ? every write("grapheme ", refind("é"))
   with &codepoints do
      s ? every write("code point ", refind("é"))
   s ? every write("byte ", refind("é"))
end
```

Output:

```
grapheme 4
grapheme 10
code point 4
byte 4
```

## regex

```
regex(s) : r                            compile regular expression
```

regex(s) produces the regular expression s, compiled, for the other
procedures here. It fails if s is malformed, and then the global variable
`regexerror` is a string that says how.

| Error | |
|---|---|
| 103 | s not string |

```gcon
link regex

procedure main()
   if r := regex("[a-z]+(=[0-9]+)?") then
      "width=40 tall depth=7" ? while tab(refind(r)) do
         write(tab(rematch(r)))
   regex("a(b") | write(regexerror)
end
```

Output:

```
width=40
tall
depth=7
unmatched (
```

**See also:** [refind()](#refind), [rematch()](#rematch) and [resub()](#resub)

## refind

```
refind(r) : i1, i2, ..., in             find regular expression
```

refind(r) generates the positions in &subject, from &pos on, at which a
match of r begins, as find(s) does those of a string. The match at each is
the longest there. r may also be a string, which is then compiled at each
call.

| Errors | |
|---|---|
| 103 | r not a regular expression |
| 205 | r a malformed string |

```gcon
link regex

procedure main()
   "one two three" ? every write(refind("t[a-z]+"))
   write("one two three" ? tab(refind(" t.*")))
end
```

Output:

```
5
9
one
```

**See also:** [rematch()](#rematch), [resub()](#resub) and
[find()](scanning.md#find)

## rematch

```
rematch(r) : i                          match regular expression
```

rematch(r) produces the position after the longest match of r that begins
at &pos, as match(s) does the position after a string, but fails if there
is none. r may also be a string, as refind's.

| Errors | |
|---|---|
| 103 | r not a regular expression |
| 205 | r a malformed string |

```gcon
link regex

procedure main()
   "2026-12-31 and on" ? {
      write(tab(rematch("[0-9]+(-[0-9]+)*")))
      write(rematch("[0-9]+") | "no number here")
   }
end
```

Output:

```
2026-12-31
no number here
```

**See also:** [refind()](#refind), [resub()](#resub) and
[match()](scanning.md#match)

## resub

```
resub(r, i) : s                         part of last match
```

resub(r, i) produces the string the i'th group of r matched in r's last
match, or that all of r matched if i is 0. Groups are counted by their left
parentheses. It fails if the group took no part in the match, if there is
no such group, or if r has not matched.

| Default | |
|---|---|
| `i` | 0 |

```gcon
link regex

procedure main()
   r := regex("([a-z]+)=([0-9]+)?")
   "depth=7 width=" ? while tab(refind(r)) do {
      tab(rematch(r))
      write(resub(r), ": ", resub(r, 1), " ", resub(r, 2) | "none")
   }
end
```

Output:

```
depth=7: depth 7
width=: width none
```

**See also:** [respan()](#respan)

## respan

```
respan(r, i) : L                        positions of part of last match
```

respan(r, i) produces a list of two positions, where the string that
resub(r, i) produces begins and where it ends. It fails as resub() does.

| Default | |
|---|---|
| `i` | 0 |

```gcon
link regex

procedure main()
   r := regex("=([0-9]+)")
   "depth=7 width=40" ? every refind(r) do {
      L := respan(r, 1)
      write(L[1], " to ", L[2])
   }
end
```

Output:

```
7 to 8
15 to 17
```

**See also:** [resub()](#resub)

## rescan

```
rescan(r, t, x1, x2) : L                search text forward
```

rescan(r, t, x1, x2) finds the first match of r in the text t that begins
at position x1 or after, and produces a list of the positions at which it
begins and ends, but fails if there is none. If x2 is given, an integer as
the text's positions must then be, the match also ends at x2 or before,
though `^` and `$` see the characters around it as they are. The text need not be a
string, nor its positions integers: t is a record that says how to read
it, `retext(data, step, after, before, part, rest)`:

- `data`, the text, whatever holds it;
- `step`, the step that cuts the expression as the text is cut:
  `&bytes`, `&codepoints`, `&graphemes` or a procedure;
- `after(data, x)`, the position after the character at x, failing at the
  end;
- `before(data, x)`, the position before the character that ends at x,
  failing at the start;
- `part(data, x1, x2)`, the text between two positions, as a string;
- `rest(data, x)`, a list: the text from x to the end of its line, the
  newline with it, as a string; and the position after that, null at the
  end of the text. It fails if x is the end. Positions must then be
  integers, and within a line count bytes. It may be omitted: it makes
  rescan() several times faster.

`retext(s, step)` is enough for a string s and one of the three steps; its
positions are then in bytes.

| Errors | |
|---|---|
| 103 | r not a regular expression |
| 205 | r malformed, or no `before` for a step that needs one |

```gcon
link regex

# An editor's text, a list of lines; a position is a line and a place in
# it, the newline the character after the line's last.
procedure main()
   lines := ["the first", "line, the", "last"]
   t := retext(lines, &graphemes, after, before, part)
   r := regex("the\\nl.")
   L := rescan(r, t, [1, 1])
   write(L[1][1], ":", L[1][2], " to ", L[2][1], ":", L[2][2], " ", image(resub(r)))
end

procedure after(x, p)
   return [p[1], gnext(x[p[1]], p[2])] | (p[1] < *x & [p[1] + 1, 1])
end

procedure before(x, p)
   return [p[1], gprev(x[p[1]], p[2])] | [p[1] - 1, *x[0 < p[1] - 1] + 1]
end

procedure part(x, p, q)
   if p[1] = q[1] then
      return x[p[1]][p[2]:q[2]]
   s := x[p[1]][p[2]:0]
   every s ||:= "\n" || x[p[1] + 1 to q[1] - 1]
   return s || "\n" || x[q[1]][1:q[2]]
end
```

Output:

```
2:7 to 3:3 "the\nla"
```

**See also:** [reback()](#reback) and [refind()](#refind)

## reback

```
reback(r, t, x) : L                     search text backward
```

reback(r, t, x) finds the match of r in the text t that ends last, at
position x or before, and of those the longest. It produces what rescan()
does. The expression is matched from its end to its beginning, so nothing
before the match is read.

| Errors | |
|---|---|
| 103 | r not a regular expression |
| 205 | r malformed, or no `before` for a step that needs one |

```gcon
link regex

procedure main()
   s := "ab aab b"
   t := retext(s, &bytes)
   r := regex("a+b")
   p := *s + 1
   while L := reback(r, t, p) do {
      write(L[1], "-", L[2], " ", resub(r))
      p := L[1]
   }
end
```

Output:

```
4-7 aab
1-3 ab
```

**See also:** [rescan()](#rescan)
