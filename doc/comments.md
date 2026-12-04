# Doc comments

A doc comment is the comment directly above a procedure, record or
global declaration, with no blank line between them. `gcon doc
prog.gcn` shows a file's doc comments, as `go doc` shows a package's;
`gcon doc prog.gcn name` shows one declaration's; and the language
server shows a declaration's doc comment when you hover over its name.
The comment at the top of a file, separated from the first declaration
by a blank line (or followed by code that is not a declaration), is the
file's own.

```gcon
# total adds up the numbers in L, which may be integers or reals.
#
# It fails for an empty list:
#
#     total([])   # fails
procedure total(L)
   local t
   every (/t := 0) +:= !L
   return \t
end
```

As in Go, doc comments are plain text, read by a few rules:

- A blank comment line separates paragraphs. Lines of a paragraph are
  joined, so write them as you would prose.
- Lines indented more than the rest of the comment are kept as they
  are, as code; blank lines between them stay in the code.
- A line beginning `-`, `*`, `+` or a number and `.` is a list item;
  lines indented under it continue it.
- A line `# Heading` (written `## Heading` in the source, after the
  comment's own `#`) is a heading.
- A rule, a line of `#`, `=`, `-` or `*`, is dropped, so the boxed
  headers of the Icon Program Library read cleanly.
- Everything else is text: stars, underscores and backquotes are shown
  as they are written.

Begin with a sentence that says what the declaration does, starting
with its name ("total adds up..."): it is the summary. The IPL's
convention, a `#:` comment on the procedure's own line
(`procedure total(L) #: sum of a list`), is read as the doc comment of
a procedure that has none above it.

`gcon vet` warns of a doc comment that will not read as you meant: one
that begins with the name of another declaration (whose own comment
begins with it), as a comment copied with its procedure does; a line
indented a little directly after text, which is shown as code; and a
line directly after a list item that is not indented, which ends the
list. They are warnings: they do not change `gcon vet`'s exit status,
and your editor shows them as it shows vet's other findings.

A procedure can also be documented as the [reference](ref/index.md)
documents Icon's built-in functions, in the form of the Icon book's
reference manual. A first line that is a synopsis, the call, a colon
and its result's type (in the reference's letters), and perhaps a short
tag, is shown as the synopsis, in place of the procedure's heading;
paragraphs that begin `Defaults:` or `Errors:` are shown as the
reference's tables, their items separated by semicolons or one to a
line, each an argument (or an error number) and what follows; and one
that begins `See also:` is the entry's See also line (and, as the
graphics book has, `Values:`, `Initial value:` and `Link:` are fields
of text too). `gcon fmt` lays such a comment out as the reference does:
the tag at the comment's column 40, one blank line between blocks, and
the fields together with their values aligned, a Default's or Error's
items one to a line:

```gcon
# ucount(s, c) : i                        count elements
#
# ucount(s, c) produces the number of elements of s, under the step in
# force, that are in c.
#
# Default:  c &uset
# Errors:   103 s not string
#           127 c not uset
# See also: unext()
procedure ucount(s, c)
```

`gcon doc` and your editor's hover then show it as they show `left` or
`find`. Gcon's own library documents its procedures so.
