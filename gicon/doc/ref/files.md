# Files

Opening, reading and writing files and pipes, and the file system.
`&input`, `&output` and `&errout` are the standard streams. Positions in
a file count bytes from 1, as positions in a string do. (`fattrib`,
which Icon 9.5 provides only on some systems, is not provided.)

## chdir

```
chdir(s) : n                            change directory
```

chdir(s) changes the current directory to s but fails if there is no such directory or if the change cannot be made. Whether the change in directory persists after program termination depends on the operating system.

| Error | |
|---|---|
| 103 | s not string |

```icon
procedure main()
   write(chdir("/") & "changed")
   write(chdir("/no/such/directory") | "cannot")
end
```

Output:

```
changed
cannot
```

## close

```
close(f) : x                            close file
```

close(f) closes f. If f is an ordinary file, the value returned is f. If f is a pipe, the value returned is the exit code.

| Error | |
|---|---|
| 105 | f not file |

```icon
procedure main()
   p := open("echo hello; exit 3", "p")
   write(read(p))
   write(close(p))
end
```

Output:

```
hello
3
```

**See also:** [flush()](#flush) and [open()](#open)

## flush

```
flush(f) : f                            flush output
```

flush() flushes any accumulated output for file f.

```icon
procedure main()
   writes("working...")
   flush(&output)
   write(" done")
end
```

Output:

```
working... done
```

**See also:** [close()](#close)

## open

```
open(s1, s2) : f                        open file
```

open(s1, s2) produces a file resulting from opening s1 according to options given in s2, but fails if the file cannot be opened. The options are:

| Character | Effect |
|---|---|
| "r" | open for reading |
| "w" | open for writing |
| "a" | open for writing in append mode |
| "b" | open for reading and writing |
| "p" | open a pipe |
| "c" | create |
| "t" | translate line termination sequences to linefeeds |
| "u" | do not translate line termination sequences to linefeeds |

The default mode is to translate line termination sequences to linefeeds on input and conversely on output. The untranslated mode should be used when reading and writing binary files.

| Default | |
|---|---|
| `s2` | "rt" |

| Errors | |
|---|---|
| 103 | s1 or s2 not string |
| 209 | invalid option |

**Icon 9.5:** the files in a directory can be listed by opening the directory as a file. Subsequent reads return the names of the files contained in the directory. The names are returned in no particular order, and for Unix, the directories "." and ".." are included.

**gicon:** `"g"` opens a window ([Graphics](graphics.md#opening-a-window)).

```icon
procedure main()
   f := open("/tmp/gicon-doc-open.txt", "w") | stop("cannot write")
   write(f, "first")
   close(f)
   f := open("/tmp/gicon-doc-open.txt")
   write(read(f))
   close(f)
   remove("/tmp/gicon-doc-open.txt")
   write(open("/no/such/file") | "cannot open")
end
```

Output:

```
first
cannot open
```

**See also:** [close()](#close)

## read

```
read(f) : s                             read line
```

read(f) produces the next line from f but fails on an end of file.

| Default | |
|---|---|
| `f` | &input |

| Errors | |
|---|---|
| 105 | f not file |
| 212 | f not open for reading |

**Icon 9.5:** read() recognizes three kinds of line terminators when reading a file opened in translated mode: Windows (CR+LF), Macintosh (CR), or Unix (LF).

```icon
procedure main()
   p := open("printf 'one\\ntwo\\nthree'", "p")
   while line := read(p) do write("[", line, "]")
   close(p)
end
```

Output:

```
[one]
[two]
[three]
```

**See also:** [reads()](#reads)

## reads

```
reads(f, i) : s                         read string
```

reads(f, i) produces a string consisting of the next i characters from f, or the remaining characters of f if fewer remain, but fails on an end of file. In reads(), unlike read(), line termination sequences have no special significance. reads() should be used for reading binary data.

| Defaults | |
|---|---|
| `f` | &input |
| `i` | 1 |

| Errors | |
|---|---|
| 101 | i not integer |
| 105 | f not file |
| 205 | i \<= 0 |
| 212 | f not open for reading |

```icon
procedure main()
   p := open("printf 'one\\ntwo'", "p")
   write(image(reads(p)), " ", image(reads(p, 4)), " ", image(reads(p, 10)))
   write(reads(p) | "at the end")
   close(p)
end
```

Output:

```
"o" "ne\nt" "wo"
at the end
```

**See also:** [read()](#read)

## remove

```
remove(s) : n                           remove file
```

remove(s) removes (deletes) the file named s, but fails if s cannot be removed.

| Error | |
|---|---|
| 103 | s not string |

```icon
procedure main()
   close(open("/tmp/gicon-doc-remove.txt", "w"))
   write(remove("/tmp/gicon-doc-remove.txt") & "removed")
   write(remove("/tmp/gicon-doc-remove.txt") | "already gone")
end
```

Output:

```
removed
already gone
```

**See also:** [rename()](#rename)

## rename

```
rename(s1, s2) : n                      rename file
```

rename(s1, s2) renames the file named s1 to be s2, but fails if the renaming cannot be done.

| Error | |
|---|---|
| 103 | s1 or s2 not string |

```icon
procedure main()
   close(open("/tmp/gicon-doc-old.txt", "w"))
   write(rename("/tmp/gicon-doc-old.txt", "/tmp/gicon-doc-new.txt") & "renamed")
   write(rename("/tmp/gicon-doc-old.txt", "/tmp/x") | "no such file")
   remove("/tmp/gicon-doc-new.txt")
end
```

Output:

```
renamed
no such file
```

**See also:** [remove()](#remove)

## seek

```
seek(f, i) : f                          seek to position in file
```

seek(f, i) seeks to position i in f but fails if the seek cannot be performed. The first byte in the file is at position 1. seek(f, 0) seeks to the end of file f.

| Errors | |
|---|---|
| 101 | i not integer |
| 105 | f not file |

```icon
procedure main()
   f := open("/tmp/gicon-doc-seek.txt", "w")
   writes(f, "abcdef")
   close(f)
   f := open("/tmp/gicon-doc-seek.txt")
   seek(f, 3)
   write(reads(f, 2), " ", where(f))
   seek(f, -2)
   write(reads(f, 9))
   close(f)
   remove("/tmp/gicon-doc-seek.txt")
end
```

Output:

```
cd 5
ef
```

**See also:** [where()](#where)

## where

```
where(f) : i                            produce position in file
```

where(f) produces the current byte position in f. The first byte in the file is at position 1.

| Error | |
|---|---|
| 105 | f not file |

```icon
procedure main()
   f := open("/tmp/gicon-doc-where.txt", "w")
   write(where(f))
   writes(f, "abc")
   write(where(f))
   close(f)
   remove("/tmp/gicon-doc-where.txt")
end
```

Output:

```
1
4
```

**See also:** [seek()](#seek)

## write

```
write(x1, x2, ..., xn) : xn             write line
```

write(x1, x2, ..., xn) writes strings x1, x2, ..., xn with a line termination sequence added at the end or when switching files. If xi is a file, subsequent output is to xi. Initial output is to standard output.

| Default | |
|---|---|
| `xi` | "" (empty string) |

| Errors | |
|---|---|
| 109 | xi not string or file |
| 213 | xi file not open for writing |

```icon
procedure main()
   write("total: ", 3 + 4)
   x := write("a", "b")
   write(x)
end
```

Output:

```
total: 7
ab
b
```

**See also:** [writes()](#writes)

## writes

```
writes(x1, x2, ..., xn) : xn            write string
```

writes(x1, x2, ..., xn) writes strings x1, x2, ..., xn without a line termination sequence added at the end. If xi is a file, subsequent output is to xi. Initial output is to standard output.

| Default | |
|---|---|
| `xi` | "" (empty string) |

| Errors | |
|---|---|
| 109 | xi not string or file |
| 213 | xi file not open for writing |

```icon
procedure main()
   every writes(1 to 5, " ")
   writes("\n")
end
```

Output:

```
1 2 3 4 5 
```

**See also:** [write()](#write)

