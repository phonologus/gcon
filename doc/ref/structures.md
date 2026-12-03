# Structures

Lists, sets and tables: making them, adding and removing elements, and
sorting. Records are made by their constructors (`point(1, 2)`); the
operators `*`, `!`, `?` and subscripting work on all of them.

## delete

```
delete(X, x) : X                        delete element
```

If X is a set, delete(X, x) deletes x from X. If X is a table, delete(X, x) deletes the element for key x from X. delete(X, x) produces X.

| Error | |
|---|---|
| 122 | X not set or table. |

```icon
procedure main()
   S := set(["a", "b", "c"])
   delete(S, "b")
   write(*S, " ", member(S, "b") | "gone")
end
```

Output:

```
2 gone
```

**See also:** [insert()](#insert) and [member()](#member)

## get

```
get(L) : x                              get value from list
```

get(L) produces the leftmost element of L and removes it from L, but fails if L is empty. get is a synonym for pop.

| Error | |
|---|---|
| 108 | L not list |

```icon
procedure main()
   Q := []
   put(Q, "first", "second")
   write(get(Q), " ", get(Q))
   write(get(Q) | "empty")
end
```

Output:

```
first second
empty
```

**See also:** [pop()](#pop), [pull()](#pull), [push()](#push), and [put()](#put)

## insert

```
insert(X, x1, x2) : X                   insert element
```

If X is a table, insert(X, x1, x2) inserts key x1 with value x2 into X. If X is a set, insert(X, x1) inserts x1 into X. insert(X, x1, x2) produces X.

| Default | |
|---|---|
| `x2` | &null |

| Error | |
|---|---|
| 122 | X not set or table |

```icon
procedure main()
   T := table()
   insert(T, "x", 10)
   insert(T, "x", 20)
   write(*T, " ", T["x"])
end
```

Output:

```
1 20
```

**See also:** [delete()](#delete) and [member()](#member)

## key

```
key(T) : x1, x2, ..., xn                generate keys from table
```

key(T) generates the keys in table T.

| Error | |
|---|---|
| 124 | T not table |

```icon
procedure main()
   T := table()
   T["one"] := 1
   T["two"] := 2
   K := []
   every put(K, key(T))
   every k := !sort(K) do write(k, " ", T[k])
end
```

Output:

```
one 1
two 2
```

**See also:** [sort](#sort), [table](#table).

## list

```
list(i, x) : L                          create list
```

list(i, x) produces a list of size i in which each value is x.

| Defaults | |
|---|---|
| `i` | 0 |
| `x` | &null |

| Errors | |
|---|---|
| 101 | i not integer |
| 205 | i \< 0 |

```icon
procedure main()
   L := list(3, 0)
   L[2] := 5
   every writes(!L, " ")
   write()
   write(*list())
end
```

Output:

```
0 5 0 
0
```

**See also:** [put](#put), [table](#table).

## member

```
member(X, x) : x                        test for membership
```

If X is a set, member(X, x) succeeds if x is a member of X but fails otherwise. If X is a table, member(X, x) succeeds if x is a key of an element in X but fails otherwise. member(X, x) produces x if it succeeds.

| Error | |
|---|---|
| 122 | X not set or table |

**Gcon:** X may also be a uset: x, a string, is a member if it is one
element under the step in force and the uset holds it (a byte of
invalid UTF-8 under `&codepoints` or `&graphemes` as U+FFFD), so
member(${"a".."z"}, "apple") fails ([uset()](unicode.md#uset)). X may also be a
predicate, a procedure or built-in function p: x is a member if p(x)
succeeds (its first result). A cset
is error 122, as in 9.5.

```icon
procedure main()
   S := set([1, 2, 3])
   write(member(S, 2))
   write(member(S, 5) | "not a member")
end
```

Output:

```
2
not a member
```

**See also:** [delete()](#delete) and [insert()](#insert)

## pop

```
pop(L) : x                              pop from list
```

pop(L) produces the leftmost element of L and removes it from L, but fails if L is empty. pop is a synonym for get.

| Error | |
|---|---|
| 108 | L not list |

```icon
procedure main()
   stack := []
   push(stack, 1)
   push(stack, 2)
   write(pop(stack), " ", pop(stack))
end
```

Output:

```
2 1
```

**See also:** [get()](#get), [pull()](#pull), [push()](#push), and [put()](#put)

## pull

```
pull(L) : x                             pull from list
```

pull(L) produces the rightmost element of L and removes it from L, but fails if L is empty.

| Error | |
|---|---|
| 108 | L not list |

```icon
procedure main()
   L := [1, 2, 3]
   write(pull(L), " ", *L)
end
```

Output:

```
3 2
```

**See also:** [get()](#get), [pop()](#pop), [push()](#push), and [put()](#put)

## push

```
push(L, x1, x2, ..., xn) : L            push onto list
```

push(L, x1, x2, ..., xn) pushes x1, x2, ..., onto the left end of L. Values are pushed in order from left to right, so xn becomes the first (leftmost) value of L. push(L) with no second argument pushes a null value onto L.

| Error | |
|---|---|
| 108 | L not list |

```icon
procedure main()
   L := [1, 2]
   push(L, 3, 4)
   every writes(!L, " ")
   write()
end
```

Output:

```
4 3 1 2 
```

**See also:** [get()](#get), [pop()](#pop), [pull()](#pull), and [put()](#put)

## put

```
put(L, x1, x2, ..., xn) : L             put onto list
```

put(L, x1, x2, ..., xn) puts x1, x2, ..., xn onto the right end of L. Values are added in order from left to right, so xn becomes the last (rightmost) value of L. put(L) with no second argument puts a null value onto L.

| Error | |
|---|---|
| 108 | L not list |

```icon
procedure main()
   L := [1, 2]
   put(L, 3, 4)
   every writes(!L, " ")
   write()
end
```

Output:

```
1 2 3 4 
```

**See also:** [get()](#get), [pop()](#pop), [pull()](#pull), and [push()](#push)

## set

```
set(L) : S                              create set
```

set(L) produces a set whose members are the distinct values in the list L.

| Default | |
|---|---|
| `L` | \[ ] |

| Error | |
|---|---|
| 108 | L not list |

```icon
procedure main()
   S := set([3, 1, 3, 2, 1])
   write(*S)
   every writes(!sort(S), " ")
   write()
end
```

Output:

```
3
1 2 3 
```

**See also:** [insert](#insert), [member](#member).

## sort

```
sort(X, i) : L                          sort structure
```

sort(X, i) produces a list containing values from x. If X is a record, list, or set, sort(X, i) produces the values of X in sorted order. If X is a table, sort(X, i) produces a list obtained by sorting the elements of X, depending on the value of i. For i = 1 or 2, the list elements are two-element lists of key/value pairs. For i = 3 or 4, the list elements are alternative keys and values. Sorting is by keys for i odd, by values for i even.

| Default | |
|---|---|
| `i` | 1 |

| Errors | |
|---|---|
| 101 | i not integer |
| 115 | X not list, set, table, or a record |
| 205 | i not 1, 2, 3, or 4 |

**Gcon:** usets sort after csets.

```icon
procedure main()
   every writes(image(!sort([3, "a", 1.5, 2, &null, "B"])), " ")
   write()
   T := table()
   T["b"] := 1
   T["a"] := 2
   every p := !sort(T) do writes(p[1], "=", p[2], " ")
   write()
   every writes(!sort(T, 4), " ")
   write()
end
```

Output:

```
&null 2 3 1.5 "B" "a" 
a=2 b=1 
b 1 a 2 
```

**See also:** [sortf()](#sortf)

## sortf

```
sortf(X, i) : L                         sort structure by field
```

sortf(X, i) produces a sorted list of the values from the record, list, or set X. List and record values in X are ordered by comparing the values of their ith fields. The value of i can be negative but not zero. Two structure values in X having equal ith fields are ordered as they would be in regular sorting, but structures lacking an ith field appear before structures having them.

| Default | |
|---|---|
| `i` | 1 |

| Errors | |
|---|---|
| 101 | i not integer |
| 125 | X not list, set, or a record |
| 205 | i = 0 |

```icon
record point(x, y)
procedure main()
   pts := [point(3, "c"), point(1, "b"), point(2, "a")]
   every writes((!sortf(pts, 1)).x, " ")
   write()
   every writes((!sortf(pts, 2)).y, " ")
   write()
end
```

Output:

```
1 2 3 
a b c 
```

**See also:** [sort()](#sort)

## table

```
table(x) : T                            create table
```

table(x) produces a table with a default value x.

| Default | |
|---|---|
| `x` | &null |

```icon
procedure main()
   count := table(0)
   every count[!"banana"] +:= 1
   every p := !sort(count) do writes(p[1], p[2], " ")
   write()
end
```

Output:

```
a3 b1 n2 
```

**See also:** [insert](#insert), [key](#key), [sort](#sort).

