# The program and its system

Ending the program, run-time errors, the environment, commands, time,
the keyboard and the collector.

## collect

```
collect(i1, i2) : n                     perform garbage collection
```

collect(i1, i2) causes a garbage collection in region i1, requesting i2 bytes of space in that region. It fails if the requested space is not available. The regions are identified as follows:

| i1 | region |
|---|---|
| 1 | static |
| 2 | string |
| 3 | block |

If i1 is 0, a collection is done, but no region is identified and i2 has no effect. The value of i2 is ignored for the static region.

| Defaults | |
|---|---|
| `i1` | 0 |
| `i2` | 0 |

| Errors | |
|---|---|
| 101 | i1 or i2 not integer |
| 205 | i1 not between 0 and 3 inclusive or i2 \< 0. |
**Gcon:** Gcon has one heap: every call collects it all, once the call returns. The region `i1` is counted in [&collections](keywords.md#collections), and for the string and block regions (2 and 3) collect() fails if the system cannot give `i2` bytes, as Icon's fails if it cannot reserve them.

```gcon
procedure main()
   collect()
   write(&collections > 0 & "collected")
end
```

Output:

```
collected
```

**See also:** [&collections](keywords.md#collections).

## delay

```
delay(i) : n                            delay execution
```

delay() delays program execution i milliseconds.

| Error | |
|---|---|
| 101 | i not integer |

```gcon
procedure main()
   t := &time
   delay(50)
   write(&time - t >= 0 & "waited")
end
```

Output:

```
waited
```

## display

```
display(i, f) : n                       display variables
```

display(i, f) writes the image of the current co-expression and the values of the local variables in the current procedure call. If i is greater than 0, the local variables in the i preceding procedure calls are displayed as well. After all local variables are displayed, the values of global variables are displayed. Output is written to f.

| Defaults | |
|---|---|
| `i` | &level |
| `f` | &errout |

| Errors | |
|---|---|
| 101 | i not integer |
| 105 | f not file |
| 205 | i \< 0 |
| 213 | f not open for writing |

```gcon
global count
procedure tally(n)
   local seen
   seen := "yes"
   display(1, &output)
end
procedure main()
   count := 3
   tally(5)
end
```

Output:

```
co-expression_1(1)

tally local identifiers:
   n = 5
   seen = "yes"

global identifiers:
   count = 3
   display = function display
   main = procedure main
   tally = procedure tally
```

**See also:** [&level](keywords.md#level).

## errorclear

```
errorclear() : n                        clear error indication
```

errorclear() clears the indications of the last error.

```gcon
procedure main()
   &error := 1
   [] + 1 | write(&errornumber)
   errorclear()
   write(&errornumber | "cleared")
end
```

Output:

```
102
cleared
```

**See also:** [&error](keywords.md#error)

## exit

```
exit(i)                                 exit program
```

exit(i) terminates program execution with exit status i.

| Default | |
|---|---|
| `i` | normal exit (machine dependent) |

| Error | |
|---|---|
| 101 | i not integer |

```gcon
procedure main()
   write("done")
   exit(0)
   write("never")
end
```

Output:

```
done
```

**See also:** [stop()](#stop)

## getch

```
getch() : s                             get character
```

getch() waits until a character has been entered from the keyboard and then produces the corresponding one-character string. The character is not displayed. The function fails on an end of file.

```gcon
procedure main()
   write(getch() | "no input")
end
```

Output:

```
no input
```

**See also:** [getche()](#getche) and [kbhit()](#kbhit)

## getche

```
getche() : s                            get and echo character
```

getche() waits until a character has been entered from the keyboard and then produces the corresponding one-character string. The character is displayed. The function fails on an end of file.

```gcon
procedure main()
   write(getche() | "no input")
end
```

Output:

```
no input
```

**See also:** [getch()](#getch) and [kbhit()](#kbhit)

## getenv

```
getenv(s1) : s2                         get value of environment variable
```

getenv(s1) produces the value of the environment variable s1, but fails if s1 is not set.

| Error | |
|---|---|
| 103 | s1 not string |

```gcon
procedure main()
   write(getenv("NO_SUCH_VARIABLE_FOR_GCON") | "not set")
end
```

Output:

```
not set
```

## kbhit

```
kbhit() : n                             check for keyboard character
```

kbhit() succeeds if a character is available for getch() or getche() but fails otherwise.

```gcon
procedure main()
   if kbhit() then
      write("a key is waiting: ", getch())
   else
      write("no key yet")
end
```

Whether a key is waiting depends on how the program is run (at the end of
redirected input, `kbhit` succeeds), so this example is not run.

**See also:** [getch()](#getch) and [getche()](#getche)

## loadfunc

```
loadfunc(s1, s2) : p                    load external function
```

loadfunc(s1, s2) loads the function named s2 from the library file s1 and produces a procedure for it. s2 must be a C or compatible function that provides a particular interface expected by loadfunc().

| Errors | |
|---|---|
| 216 | function not found |
| 103 | s1 or s2 not string |

**Icon 9.5:** external code incorporated by loadfunc() can create and return to Icon code opaque values that can be stored and passed on subsequent calls. [C functions](../internals/loadfunc.md) describes the interface, as Gcon gives it.

```gcon
procedure main()
   f := loadfunc("/usr/local/lib/mylib.so", "myfunc")
   write(f("argument"))
end
```

This example is only translated: the library is yours to supply.

## runerr

```
runerr(i, x)                            terminate with run-time error
```

runerr(i, x) terminates program execution with error i and offending value x.

| Default | |
|---|---|
| `x` | no offending value |

```gcon
procedure main()
   &error := 1
   runerr(500, "value") | write(&errornumber, " ", image(&errorvalue), " ", &errortext)
end
```

Output:

```
500 "value" program malfunction
```

**See also:** [&error](keywords.md#error).

## stop

```
stop(x1, x2, ..., xn)                   stop execution
```

stop(x1, x2, ..., xn) terminates program execution with an error exit status after writing strings x1, x2, ..., xn. If xi is a file, subsequent output is to xi. Initial output is to standard error output.

| Default | |
|---|---|
| `xi` | "" (empty string) |

| Errors | |
|---|---|
| 109 | xi not string or file |
| 213 | xi file not open for writing |

```gcon
procedure main()
   stop(&output, "giving up: ", 42)
end
```

Output:

```
giving up: 42
```

**See also:** [exit()](#exit) and [write()](files.md#write)

## switch

```
switch(C) : n                           go to co-expression
```

switch(C) goes to the co-expression C: where it last called switch(), or to its beginning. The co-expression that calls it is parked, until somebody switches to it in turn; its switch() then produces the null value. Unlike @C, it changes nothing about who activated whom: a co-expression that C has activated still returns to C, and C to its own activator. Each has its own &subject and &pos, which for a new one are the empty string and 1.

C must be new or parked. One that is parked cannot be activated by @C. One begun by switch() has no activator, so it must not end or produce a result: it must switch() to another.

It is what tasks are made of, and [Tasks and channels](chan.md) is usually what a program wants. A Gcon addition, not in Icon 9.5.

| Errors | |
|---|---|
| 118 | C not co-expression |
| 160 | C neither new nor parked |
| 162 | a co-expression begun by switch() ended |

```gcon
procedure main()
   other := create repeat {
      write("other")
      switch(&main)
   }
   every 1 to 2 do {
      write("main")
      switch(other)
   }
end
```

Output:

```
main
other
main
other
```

**See also:** [@C](operators.md) and [Tasks and channels](chan.md)

## system

```
system(s) : i                           call system function
```

system(s) calls the C library function system to execute s and produces the resulting integer exit status.

| Error | |
|---|---|
| 103 | s not string |

```gcon
procedure main()
   write(system("exit 3"), " ", system("true"))
end
```

Output:

```
768 0
```

**See also:** [open](files.md#open) (mode `p`).

