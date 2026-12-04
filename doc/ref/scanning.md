# String scanning

The functions that analyse a string, and the scanning functions that
move through `&subject`. A function that analyses a string takes it,
and the range to look in, as its last three arguments; omitting the
string means `&subject` from `&pos`, so in a scanning expression they
look at the rest of the subject.

**Gcon:** in a file that links gcon, a scan reads its subject by a
step: by the step in force where its `?` is written, and, while the
body of a `with` runs, by that `with`'s step
([`with`](control.md#with-expr1-do-expr2)). These functions read
`&subject` by the scan's step, and a string given to them by the step
where the call is written. Under any step but `&bytes`, positions,
`&pos` among them, count elements, and `find` and `match` count only a
match that begins and ends on boundaries. A cset's members stay bytes,
so under `&codepoints` a cset matches only single-byte characters;
give a uset for the rest.
`&graphemes` and a step of your own cut a string into strings, not
into the letters of an alphabet, so under them a cset or uset given
`any`, `many`, `upto`, `bal` or `trim` is run-time error 157. They take
a [kset](unicode.md#kset), a set of strings, instead, under any step:
each element is tested as a string, a grapheme under `&graphemes`.

## any

```
any(c, s, i1, i2) : i3                  locate initial character
```

any(c, s, i1, i2) succeeds and produces the position of the first character in s\[i1:i2] if that character is in c; otherwise it fails.

| Defaults | |
|---|---|
| `s` | &subject |
| `i1` | &pos if s is defaulted, otherwise 1 |
| `i2` | 0 |

| Errors | |
|---|---|
| 101 | i1 or i2 not integer |
| 103 | s not string |
| 104 | c not cset |

**Gcon:** given a uset, `any` takes one whole UTF-8 character, and produces the position after it. Given a kset, it takes one element of the step in force (a byte under `&bytes`) if that element, as a string, is a member.

```icon
link gcon

procedure main()
   write(any('ab', "banana"))
   write(any('xy', "banana") | "no")
   "é!" ? write(tab(any($'é')))
end
```

Output:

```
2
no
é
```

**See also:** [many()](#many) and [match()](#match)

## bal

```
bal(c1, c2, c3, s, i1, i2) : i3, i4, ..., in  locate balanced characters
```

bal(c1, c2, c3, s, i1, i2) generates the sequence of integer positions in s preceding a character of c1 in s\[i1:i2] that is balanced with respect to characters in c2 and c3, but fails if there is no such position.

| Defaults | |
|---|---|
| `c1` | &cset |
| `c2` | '(' |
| `c3` | ')' |
| `s` | &subject |
| `i1` | &pos if s is defaulted, otherwise 1 |
| `i2` | 0 |

| Errors | |
|---|---|
| 101 | i1 or i2 not integer |
| 103 | s not string |
| 104 | c1, c2, or c3 not cset |

**Gcon:** given a uset among `c1`, `c2` and `c3`, `bal` steps over whole UTF-8 characters; then all three are usets (a cset among them is run-time error 128), and `c1` defaults to `&uset`. Under `&codepoints`, each of the three is tested against each element, cset or uset alike, and `c1` defaults to any element; given a kset among the three, under any step, each element is tested as a string. Under `&graphemes` or a step of your own, a cset or uset among them is run-time error 157, and `c2` and `c3` default to `kset(["("])` and `kset([")"])`.

```icon
procedure main()
   every writes(bal('+', '(', ')', "a+(b+c)+d"), " ")
   write()
   "f(x, g(y, z)), w" ? write(tab(bal(',')))
end
```

Output:

```
2 8 
f(x, g(y, z))
```

**See also:** [find()](#find) and [upto()](#upto)

## find

```
find(s1, s2, i1, i2) : i3, i4, ..., in  find string
```

find(s1, s2, i1, i2) generates the sequence of integer positions in s2 at which s1 occurs as a substring in s2\[i1:i2], but fails if there is no such position.

| Defaults | |
|---|---|
| `s2` | &subject |
| `i1` | &pos if s2 is defaulted, otherwise 1 |
| `i2` | 0 |

| Errors | |
|---|---|
| 101 | i1 or i2 not integer |
| 103 | s1 or s2 not string |

```icon
procedure main()
   every writes(find("an", "banana"), " ")
   write()
   "banana" ? {
      move(3)
      every writes(find("a"), " ")
   }
   write()
end
```

Output:

```
2 4 
4 6 
```

**See also:** [bal()](#bal), [match()](#match), and [upto()](#upto)

## many

```
many(c, s, i1, i2) : i3                 locate many characters
```

many(c, s, i1, i2) succeeds and produces the position in s after the longest initial sequence of characters in c within s\[i1:i2]. It fails if s\[i1] is not in c.

| Defaults | |
|---|---|
| `s` | &subject |
| `i1` | &pos if s is defaulted, otherwise 1 |
| `i2` | 0 |

| Errors | |
|---|---|
| 101 | i1 or i2 not integer |
| 103 | s not string |
| 104 | c not cset |

**Gcon:** given a uset, `many` steps over whole UTF-8 characters; given a kset, over the elements of the step in force that are members, each as a string.

```icon
procedure main()
   write(many('ab', "abba cab"))
   "hello world" ? write(tab(many(&letters)))
end
```

Output:

```
5
hello
```

**See also:** [any()](#any) and [match()](#match)

## match

```
match(s1, s2, i1, i2) : i3              match initial string
```

match(s1, s2, i1, i2) produces the position beyond the initial substring of s2\[i1:i2], if any, that is equal to s1; otherwise it fails.

| Defaults | |
|---|---|
| `s2` | &subject |
| `i1` | &pos if s2 is defaulted, otherwise 1 |
| `i2` | 0 |

| Errors | |
|---|---|
| 101 | i1 or i2 not integer |
| 103 | s1 or s2 not string |

```icon
procedure main()
   write(match("ban", "banana"))
   write(match("nan", "banana") | "no match")
end
```

Output:

```
4
no match
```

**See also:** =s, [any()](#any), and [many()](#many)

## move

```
move(i) : s                             move scanning position
```

move(i) produces &subject\[&pos:&pos + i] and assigns &pos + i to &pos, but fails if i is out of range. move(i) reverses the assignment to &pos if it is resumed.

| Error | |
|---|---|
| 101 | i not integer |

```icon
procedure main()
   "hello" ? {
      write(move(2))
      write(move(-1))
      write(move(10) | "too far")
      write(&pos)
   }
end
```

Output:

```
he
e
too far
2
```

**See also:** [tab()](#tab)

## pos

```
pos(i1) : i2                            test scanning position
```

pos(i1) produces &pos if i1 or its positive equivalent is equal to &pos, but fails otherwise.

| Error | |
|---|---|
| 101 | i1 not integer |

```icon
procedure main()
   "hello" ? {
      write(pos(1))
      write(pos(0) | "not at the end")
      tab(0)
      write(pos(0))
   }
end
```

Output:

```
1
not at the end
6
```

**See also:** [&pos](keywords.md#pos) and [&subject](keywords.md#subject)

## tab

```
tab(i) : s                              set scanning position
```

tab(i) produces &subject\[&pos:i] and assigns i to &pos, but fails if i is out of range. It reverses the assignment to &pos if it is resumed.

| Error | |
|---|---|
| 101 | i not integer |

```icon
procedure main()
   "hello world" ? {
      write(tab(upto(' ')))
      move(1)
      write(tab(0))
   }
end
```

Output:

```
hello
world
```

**See also:** [move()](#move)

## upto

```
upto(c, s, i1, i2) : i3, i4, ... in     locate characters
```

upto(c, s, i1, i2) generates the sequence of integer positions in s preceding a character of c in s\[i1:i2]. It fails if there is no such position.

| Defaults | |
|---|---|
| `s` | &subject |
| `i1` | &pos if s is defaulted, otherwise 1 |
| `i2` | 0 |

| Errors | |
|---|---|
| 101 | i1 or i2 not integer |
| 103 | s not string |
| 104 | c not cset |

**Gcon:** given a uset, `upto` reads whole UTF-8 characters; given a kset, the elements of the step in force, each tested as a string.

```icon
procedure main()
   every writes(upto('aeiou', "education"), " ")
   write()
end
```

Output:

```
1 3 5 7 8 
```

**See also:** [bal()](#bal) and [find()](#find)

