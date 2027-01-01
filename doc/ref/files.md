# Files

Opening, reading and writing files and pipes, and the file system.
`&input`, `&output` and `&errout` are the standard streams. Positions in
a file count bytes from 1, as positions in a string do. (`fattrib`,
which Icon 9.5 provides only on some systems, is not provided.)

## arrived

```
arrived(f, i) : s                       what a file has now
```

arrived(f, i) produces what f has to be read now, at most i bytes of it, without waiting for more. If there is nothing yet it produces the empty string; at the end of the file it fails. There may be more than it produces: ask again. It is meant for a process or a terminal, where reads() would wait until there were i bytes. What it produces is bytes, as they came: a character in UTF-8 can be cut, the rest of it coming next time. A Gcon addition, not in Icon 9.5.

| Defaults | |
|---|---|
| `f` | `&input` |
| `i` | all it has to hand |

| Errors | |
|---|---|
| 105 | f not file |
| 205 | i < 1 |
| 212 | f not open for reading |

```gcon
procedure main()
   p := open("echo ready; cat", "pb")
   write(read(p))
   write(image(arrived(p)))
   close(p, "w")
   while arrived(p)
   write("the end")
   close(p)
end
```

Output:

```
ready
""
the end
```

**See also:** [open()](#open), [read()](#read) and [reads()](#reads)

## chdir

```
chdir(s) : n                            change directory
```

chdir(s) changes the current directory to s but fails if there is no such directory or if the change cannot be made. Whether the change in directory persists after program termination depends on the operating system.

| Error | |
|---|---|
| 103 | s not string |

```gcon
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

**Gcon:** `close(f, "w")`, of a process opened with `"pb"`, ends its input alone, once all that was written has gone to it; its output is still to be read. `close(f)` of a process waits for it to end, however long ([kill()](#kill)); ended by a signal, its exit code is 128 more than the signal's number, as the shell's.

| Error | |
|---|---|
| 105 | f not file |

```gcon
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

```gcon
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

## kill

```
kill(f) : f                             end a process
```

kill(f) ends at once the process f, opened with `"pb"`, and all that it began, whatever they are doing. f is left open: what it had sent can still be read, and close(f) then does not wait. If it has ended already, or f is closed, there is nothing to do. A Gcon addition, not in Icon 9.5.

| Errors | |
|---|---|
| 105 | f not file |
| 159 | f not a process |

```gcon
procedure main()
   p := open("echo started; sleep 1000", "pb")
   write(read(p))
   kill(p)
   write(close(p))
end
```

Output:

```
started
137
```

**See also:** [close()](#close) and [open()](#open)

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

**Gcon:** `"g"` opens a window ([Graphics](graphics.md#opening-a-window)).

`open("/dev/tty", "k", s)` opens the terminal for its keys (209 in Icon 9.5); it fails if there is none. While it is open each key comes as it is typed, unseen, and every one of them is a key: Ctrl-C and Ctrl-Z too. What is written goes to it as it is, so a new line is `"\r\n"`. By close(), or as the program ends, by an error, [stop()](system.md#stop) or a signal as well, s is written to it and it is put back as it was. [wait()](#wait) finds it ready when a key has been typed, and when its size has changed, for which [arrived()](#arrived) then produces the empty string. One can be open at a time. The library `curses` is a whole screen made with it.

`"pb"` (or `"prw"`) runs the command s1 as a process both read and written: error 209 in Icon 9.5. Writing to it never waits: what it does not take at once is kept, and sent while the program waits, for input or in delay(), or by flush(), which waits until all has gone. So each can write as much as it likes without stopping the other. `close(f, "w")` ends its input ([close()](#close)), which a command like `sort` waits for; [arrived()](#arrived) reads what it has sent so far; [kill()](#kill) ends it. As the program ends, a process still open is sent what was written to it, its input and output are closed, and it is not waited for.

```gcon
procedure main()
   p := open("sort", "pb")
   every write(p, "pear" | "apple" | "fig")
   close(p, "w")
   while write(read(p))
   close(p)
end
```

Output:

```
apple
fig
pear
```

```gcon
procedure main()
   f := open("/tmp/gcon-doc-open.txt", "w") | stop("cannot write")
   write(f, "first")
   close(f)
   f := open("/tmp/gcon-doc-open.txt")
   write(read(f))
   close(f)
   remove("/tmp/gcon-doc-open.txt")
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

```gcon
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

```gcon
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

```gcon
procedure main()
   close(open("/tmp/gcon-doc-remove.txt", "w"))
   write(remove("/tmp/gcon-doc-remove.txt") & "removed")
   write(remove("/tmp/gcon-doc-remove.txt") | "already gone")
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

```gcon
procedure main()
   close(open("/tmp/gcon-doc-old.txt", "w"))
   write(rename("/tmp/gcon-doc-old.txt", "/tmp/gcon-doc-new.txt") & "renamed")
   write(rename("/tmp/gcon-doc-old.txt", "/tmp/x") | "no such file")
   remove("/tmp/gcon-doc-new.txt")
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

```gcon
procedure main()
   f := open("/tmp/gcon-doc-seek.txt", "w")
   writes(f, "abcdef")
   close(f)
   f := open("/tmp/gcon-doc-seek.txt")
   seek(f, 3)
   write(reads(f, 2), " ", where(f))
   seek(f, -2)
   write(reads(f, 9))
   close(f)
   remove("/tmp/gcon-doc-seek.txt")
end
```

Output:

```
cd 5
ef
```

**See also:** [where()](#where)

## ttysize

```
ttysize(f) : L                          size of a terminal
```

ttysize(f) produces a list of two integers, the rows and the columns of the terminal f. It fails if f is not a terminal, or is one that does not know its size. A Gcon addition, not in Icon 9.5.

| Default | |
|---|---|
| `f` | `&output` |

| Errors | |
|---|---|
| 105 | f not file |
| 212 | f closed |

```gcon
procedure main()
   f := open("/dev/null")
   write(ttysize(f)[2] | "no terminal")
end
```

Output:

```
no terminal
```

**See also:** [open()](#open), [wait()](#wait) and [arrived()](#arrived)

## wait

```
wait(L1, i, L2) : f1, f2, ...           wait for files, processes and windows
```

wait(L1, i, L2) waits until at least one of the files in L1 has something to be read, and generates those that have, in the list's order. A file is a file, a terminal, a pipe, a process or a window. A file at its end counts, since reading it need not wait, and so does an ordinary file, always. A window counts when it has an event. If i milliseconds pass and there is still nothing, wait() fails; if i is 0 it does not wait at all.

L2 is a list of processes that are written to, opened with "b". One counts once it has taken all that was written to it, or has ended; those are generated after L1's. Writing to a process never waits, so a program with a great deal to send uses L2 to send it no faster than it is read.

Something to be read may be less than a line, and read() would wait for the rest; arrived() never waits. A hidden canvas gets no events, and counts only if the program has put some in its list (see Pending()). A window in L1 that the user has closed counts too, and the next Event() is error 141; if it is another window, wait() itself is. A Gcon addition, not in Icon 9.5.

| Defaults | |
|---|---|
| `L1` | an empty list |
| `i` | no limit |
| `L2` | an empty list |

| Errors | |
|---|---|
| 105 | an element of L1 or L2 not file |
| 108 | L1 or L2 not list |
| 142 | a window in L1 closed |
| 159 | an element of L2 not process |
| 205 | i < 0, or no i and nothing that could ever be ready |
| 212 | an element of L1 not open for reading |
| 213 | a process in L2 closed |

```gcon
procedure main()
   slow := open("sleep 0.4; echo slow", "pb")
   quick := open("echo quick", "pb")
   write(read(wait([slow, quick])))
   close(quick)
   write(read(wait([slow], 50)) | "not yet")
   write(read(wait([slow])))
   close(slow)
end
```

Output:

```
quick
not yet
slow
```

**See also:** [arrived()](#arrived), [open()](#open), [delay()](system.md#delay), [Event()](graphics.md#event) and [Pending()](graphics.md#pending)

## where

```
where(f) : i                            produce position in file
```

where(f) produces the current byte position in f. The first byte in the file is at position 1.

| Error | |
|---|---|
| 105 | f not file |

```gcon
procedure main()
   f := open("/tmp/gcon-doc-where.txt", "w")
   write(where(f))
   writes(f, "abc")
   write(where(f))
   close(f)
   remove("/tmp/gcon-doc-where.txt")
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

```gcon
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

```gcon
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

