# JSON

JSON text read into Gcon's values, and written from them, for a `.gcn`
file: `link json`. The module is Gcon's own (`lib/gcon/json.gcn`), in
Gcon. It reads exactly the language of RFC 8259, no less and no more: a
comment, or a comma too many, is an error.

```gcon
link json

procedure main()
   x := jsondecode("{\"name\": \"Gcon\", \"year\": 2026, \"free\": true}")
   write(x["name"], " ", x["year"])
   x["tags"] := ["icon", "unicode"]
   write(jsonencode(x))
end
```

Output:

```
Gcon 2026
{"free":true,"name":"Gcon","tags":["icon","unicode"],"year":2026}
```

## How values correspond

| JSON | Gcon |
|---|---|
| object | table, with strings for keys |
| array | list |
| string | string, in UTF-8 |
| number | integer, of any size; or real, if it is written with a point or an exponent |
| `true`, `false` | the values `jsontrue` and `jsonfalse` |
| `null` | the null value |

- **true and false** have values of their own, as Icon has no type for them. To
  write one, use its name: T["ok"] := jsontrue. To test one that has been
  read: if jsontrue(T["ok"]) then expr.
- **null and absent** look the same by T["x"]; member(T, "x") tells them apart.
- **A record** is written as an object, its fields in order. What is read
  is always a table.
- **The order of an object's members** is not kept: a table has none. They are
  written in the order of their keys, so the same value always gives the
  same text. Of two with the same key, the last is read.
- **Strings are UTF-8.** What is not, whether read or written, becomes
  U+FFFD, the replacement character, as does half of a surrogate pair.
- **Reals** are written so that they are read back the same, in as few
  digits as do that: 0.1, not 0.1000000000000000055. A real too large to
  be held is an error when read.

## jsondecode

```
jsondecode(s) : x                       value of JSON text
```

jsondecode(s) produces the value that the JSON text s stands for. It fails if s is not JSON, and then the global variable `jsonerror` is a string that says what is wrong and where; otherwise `jsonerror` is null. The value of `null` is the null value, so that jsondecode() succeeds and produces it.

| Error | |
|---|---|
| 103 | s not string |

```gcon
link json

procedure main()
   every write(!jsondecode("[1, 2.50, \"three\"]"))
   jsondecode("[1,\n 2,\n 3") | write(jsonerror)
end
```

Output:

```
1
2.5
three
line 3, column 3: "," or "]" expected
```

**See also:** [jsonencode()](#jsonencode) and [jsonget()](#jsonget)

## jsonencode

```
jsonencode(x, i) : s                    value as JSON text
```

jsonencode(x, i) produces x as JSON text. If i is given, each element is on a line of its own, indented by i blanks for each level; otherwise the text has no blanks and no newlines but those in strings, where they are escaped.

| Errors | |
|---|---|
| 101 | i not integer |
| 103 | a key of a table not string |
| 123 | a value of a type that JSON has not, such as a cset or a set |
| 205 | i < 0, or a structure that is within itself |

```gcon
link json

record place(line, column)

procedure main()
   write(jsonencode([place(3, 7), 0.1, &null]))
   write(jsonencode(place(3, [7, 8]), 2))
end
```

Output:

```
[{"line":3,"column":7},0.1,null]
{
  "line": 3,
  "column": [
    7,
    8
  ]
}
```

**See also:** [jsondecode()](#jsondecode)

## jsonfalse

```
jsonfalse(x1) : x2                      whether false
```

jsonfalse(x1) produces x1 if it is JSON's false, and otherwise fails. Its name is that value: jsonfalse is what jsondecode("false") produces.

**See also:** [jsontrue()](#jsontrue)

## jsonget

```
jsonget(x1, k1, k2, ..., kn) : x2       value within value
```

jsonget(x1, k1, k2, ..., kn) produces `x1[k1][k2]...[kn]`, where x1 is what jsondecode() produced: each ki is a key of a table or a position in a list. It fails if any of them is not there, or if what is there is neither a table nor a list, instead of the error that subscripting would be.

```gcon
link json

procedure main()
   x := jsondecode("{\"result\": {\"items\": [{\"label\": \"write\"}]}}")
   write(jsonget(x, "result", "items", 1, "label"))
   write(jsonget(x, "error", "message") | "no error")
end
```

Output:

```
write
no error
```

**See also:** [jsondecode()](#jsondecode)

## jsontrue

```
jsontrue(x1) : x2                       whether true
```

jsontrue(x1) produces x1 if it is JSON's true, and otherwise fails. Its name is that value: jsontrue is what jsondecode("true") produces.

```gcon
link json

procedure main()
   x := jsondecode("[true, false, null]")
   every i := 1 to 3 do
      write(i, if jsontrue(x[i]) then " is true" else if jsonfalse(x[i]) then " is false" else " is neither")
end
```

Output:

```
1 is true
2 is false
3 is neither
```

**See also:** [jsonfalse()](#jsonfalse)
