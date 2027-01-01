# Keywords

The keywords, except the graphics keywords ([Graphics](graphics.md)).
Some are constants, some describe the running program, and some
(`&pos`, `&subject`, `&random`, `&trace`, `&error`, `&dump`) can be
assigned to.

## &allocated

```
&allocated : i1, i2, i3, i4             cumulative allocation
```

&allocated generates the total amount of space, in bytes, allocated since the beginning of program execution. The first value is the total for all regions, followed by the totals for the static, string, and block regions, respectively. The space allocated in the static region is always given as zero. Note: &allocated gives the cumulative allocation; &storage gives the current allocation; that is, the amount that has not been freed by garbage collection.

**Gcon:** Gcon has one heap, so the static count is 0 and the total is the sum of the string and block counts.

```gcon
procedure main()
   L := []
   every put(L, &allocated)
   write(*L, " ", L[1] = L[3] + L[4] & "total is strings and blocks", " ", L[2])
end
```

Output:

```
4 total is strings and blocks 0
```

**See also:** [&collections](#collections), [&regions](#regions), [&storage](#storage).

## &ascii

```
&ascii : c                              ASCII characters
```

The value of &ascii is a cset consisting of the 128 ASCII characters.

```gcon
procedure main()
   write(*&ascii, " ", *(&cset -- &ascii))
end
```

Output:

```
128 128
```

**See also:** [&cset](#cset).

## &bytes

```
&bytes : n                              the step by byte
```

&bytes is the step by byte, Icon 9.5's: its value is &null. `with
&bytes do expr` reads strings by byte within a step that reads them
otherwise. A Gcon addition, not in Icon 9.5.

```gcon
procedure main()
   s := "é"
   with &codepoints do {
      write(*s)
      with &bytes do write(*s)
   }
   write(image(&bytes))
end
```

Output:

```
1
2
&null
```

**See also:** [&codepoints](#codepoints), [&graphemes](#graphemes), [`with`](control.md#with-expr1-do-expr2).

## &clock

```
&clock : s                              time of day
```

The value of &clock is a string consisting of the current time of day, as in "19:21:00".

```gcon
procedure main()
   write(*&clock, " ", &clock ? (tab(3), =":", tab(6), =":", "hh:mm:ss"))
end
```

Output:

```
8 hh:mm:ss
```

**See also:** [&date](#date), [&dateline](#dateline).

## &codepoints

```
&codepoints : p                         the step by code point
```

&codepoints is the step by code point: an element is a code point of
valid UTF-8, or else a single byte, as [unext](unicode.md#unext) steps.
Its value is the function unext. A Gcon addition, not in Icon 9.5.

```gcon
procedure main()
   with &codepoints do every writes(!"日本語", " ")
   write()
   write(image(&codepoints))
end
```

Output:

```
日 本 語 
function unext
```

**See also:** [&bytes](#bytes), [&graphemes](#graphemes), [`with`](control.md#with-expr1-do-expr2).

## &collections

```
&collections : i1, i2, i3, i4           garbage collections
```

&collections generates the total number of garbage collections followed by the numbers caused by allocation in the static, string, and block regions, respectively.

**Gcon:** Gcon has one heap: the total counts every collection, made by collect() or as memory fills, and the static, string and block counts the calls collect(1), collect(2) and collect(3).

```gcon
procedure main()
   collect()
   L := []
   every put(L, &collections)
   write(*L, " ", L[1] > 0 & "collected")
end
```

Output:

```
4 collected
```

**See also:** [collect](system.md#collect), [&allocated](#allocated).

## &column

```
&column : i                             source column
```

&column fails: Icon 9.5 reserves it for the column of the source code, and so does Gcon.

```gcon
procedure main()
   write(&column | "no column")
end
```

Output:

```
no column
```

**See also:** [&line](#line).

## &cset

```
&cset : c                               all characters
```

The value of &cset is a cset consisting of all 256 characters.

```gcon
procedure main()
   write(*&cset)
end
```

Output:

```
256
```

**See also:** [&ascii](#ascii), [&uset](#uset).

## &current

```
&current : C                            current co-expression
```

The value of &current is the currently active co-expression.

```gcon
procedure main()
   C := create write(image(&current === &main) | "not main")
   @C
   write(&current === &main & "main again")
end
```

Output:

```
not main
main again
```

**See also:** [&main](#main), [&source](#source).

## &date

```
&date : s                               date
```

The value of &date is the current date, as in "1996/10/15".

```gcon
procedure main()
   write(*&date, " ", &date[5] == "/" & "yyyy/mm/dd")
end
```

Output:

```
10 yyyy/mm/dd
```

**See also:** [&clock](#clock), [&dateline](#dateline).

## &dateline

```
&dateline : s                           date and time of day
```

The value of &dateline is the current date and time of day, as in "Tuesday, October 15, 1996 7:21 p.m.".

```gcon
procedure main()
   write(find(", ", &dateline) & "day, month day, year  time")
end
```

Output:

```
day, month day, year  time
```

**See also:** [&clock](#clock), [&date](#date).

## &digits

```
&digits : c                             digits
```

The value of &digits is a cset containing the ten digits.

```gcon
procedure main()
   write(many(&digits, "2026 AD"))
end
```

Output:

```
5
```

## &dump

```
&dump : i                               termination dump
```

If the value of &dump is nonzero when program execution terminates, a dump in the style of display() is provided.

```gcon
procedure main()
   &dump := 1
   x := 3
end
```

This example is only translated: the dump goes to `&errout` at the end.

**See also:** [display](system.md#display).

## &e

```
&e : r                                  base of natural logarithms
```

The value of &e is the base of the natural logarithms, 2.71828... .

```gcon
procedure main()
   write(&e, " ", log(&e))
end
```

Output:

```
2.718281828 1.0
```

## &elapsed

```
&elapsed : i                            real time of run
```

&elapsed is the number of milliseconds since the program began, by the clock, never going back: for measuring how long something takes that waits. &time counts only what the processor has spent. A Gcon addition, not in Icon 9.5.

```gcon
procedure main()
   t := &elapsed
   delay(50)
   write(if &elapsed - t >= 50 then "fifty milliseconds and more")
end
```

Output:

```
fifty milliseconds and more
```

**See also:** [&time](#time), [delay](system.md#delay) and [after](chan.md#after).

## &error

```
&error : i                              control error conversion
```

If the value of &error is nonzero, a run-time error is converted to expression failure and &error is decremented. &error is zero initially. &error is a variable.

```gcon
procedure main()
   &error := 1
   ([] + 1) | write("converted: ", &errornumber, ", ", &error, " left")
end
```

Output:

```
converted: 102, 0 left
```

**See also:** [&errornumber](#errornumber), [errorclear](system.md#errorclear).

## &errornumber

```
&errornumber : i                        number of last error
```

The value of &errornumber is the number of the last error converted to failure. &errornumber fails if no error has occurred.

```gcon
procedure main()
   write(&errornumber | "no error yet")
   &error := -1
   integer("x") + 1
   "x" + 1
   write(&errornumber)
end
```

Output:

```
no error yet
102
```

**See also:** [&error](#error), [&errortext](#errortext), [&errorvalue](#errorvalue).

## &errortext

```
&errortext : s                          description of last error
```

The value of &errortext is the error message corresponding to the last error converted to failure. &errortext fails if no error has occurred.

```gcon
procedure main()
   &error := 1
   [] + 1
   write(&errortext)
end
```

Output:

```
numeric expected
```

**See also:** [&errornumber](#errornumber).

## &errorvalue

```
&errorvalue : x                         value causing last error
```

The value of &errorvalue is the value that caused the last error converted to failure. &errorvalue fails if no error has occurred or no specific value caused the error.

```gcon
procedure main()
   &error := 1
   "abc" + 1
   write(image(&errorvalue))
end
```

Output:

```
"abc"
```

**See also:** [&errornumber](#errornumber).

## &errout

```
&errout : f                             standard error output
```

The value of &errout is the standard error output file.

```gcon
procedure main()
   write(type(&errout), " ", image(&errout))
end
```

Output:

```
file &errout
```

**See also:** [&input](#input), [&output](#output).

## &eventcode

```
&eventcode : x                          event monitoring
```

&eventcode is &null: with &eventsource and &eventvalue, a keyword of Icon's
event monitoring, which neither Icon 9.5's iconx nor Gcon runs.

```gcon
procedure main()
   write(image(&eventcode))
end
```

Output:

```
&null
```

## &eventsource

```
&eventsource : x                        event monitoring
```

&eventsource and &eventvalue are &null, as [&eventcode](#eventcode).

```gcon
procedure main()
   write(image(&eventsource))
end
```

Output:

```
&null
```

## &eventvalue

```
&eventvalue : x                         event monitoring
```

&eventsource and &eventvalue are &null, as [&eventcode](#eventcode).

```gcon
procedure main()
   write(image(&eventvalue))
end
```

Output:

```
&null
```

## &fail

```
&fail                                   failure
```

&fail produces no result.

```gcon
procedure main()
   write(&fail | "failed")
end
```

Output:

```
failed
```

## &features

```
&features : s1, s2, ..., sn             implementation features
```

The value of &features generates strings identifying the features of the executing version of Icon.

**Gcon:** the names are iconx's: `"UNIX"`, `"ASCII"`, `"co-expressions"`, `"dynamic loading"`, `"environment variables"`, `"external values"`, `"keyboard functions"`, `"large integers"`, `"pipes"`, `"system function"`, `"graphics"` and `"Gcon graphics"` (in place of `"X Windows"`), and `"Macintosh"` on macOS. Each has a predefined preprocessor symbol (`_UNIX`, `_GRAPHICS`, `_GCON_GRAPHICS`, ...).

```gcon
procedure main()
   write(&features == "large integers")
   write(&features == "X Windows" | "no X")
end
```

Output:

```
large integers
no X
```

## &file

```
&file : s                               source file
```

The value of &file is the name of the file from which the current program line was compiled.

```gcon
procedure main()
   write(&file[-4:0])
end
```

Output:

```
.gcn
```

**See also:** [&line](#line).

## &graphemes

```
&graphemes : p                          the step by grapheme
```

&graphemes is the step by grapheme: an element is an extended grapheme
cluster (Unicode's UAX #29, of the version gcon's tables were made
from), what a reader takes for one character: a letter and its
combining marks, a CR LF, a flag, an emoji sequence. Its value is the
function [gnext](unicode.md#gnext). A grapheme is a string, not a
letter of an alphabet: under &graphemes the scanning functions and
trim test it against a [kset](unicode.md#kset), and a cset or uset
given them is run-time error 157. A Gcon addition, not in Icon 9.5.

```gcon
procedure main()
   s := $"cafe\[301] \[1f1ec]\[1f1e7]"
   write(*s, " ", with &codepoints do *s, " ", with &graphemes do *s)
   with &graphemes do write(reverse(s))
   write(image(&graphemes))
end
```

Output:

```
15 8 6
🇬🇧 éfac
function gnext
```

**See also:** [&bytes](#bytes), [&codepoints](#codepoints), [`with`](control.md#with-expr1-do-expr2).

## &host

```
&host : s                               host system
```

The value of &host is a string that identifies the host system on which Icon is running.

```gcon
procedure main()
   write(type(&host), " ", *&host > 0 & "named")
end
```

Output:

```
string named
```

## &input

```
&input : f                              standard input
```

The value of &input is the standard input file.

```gcon
procedure main()
   write(read() | "no input")
end
```

Output:

```
no input
```

**See also:** [&output](#output).

## &kset

```
&kset : K                               every string
```

&kset is the [kset](unicode.md#kset) of every string, prefix(""), the
universe of ~ on ksets: ~&kset is the empty kset, kset(\[\]). A Gcon
addition, not in Icon 9.5.

```gcon
procedure main()
   write(image(&kset), " ", image(~&kset))
   write(member(&kset, "anything"))
   write(image(&kset -- prefix("a")))
end
```

Output:

```
&kset kset([])
anything
~prefix("a")
```

**See also:** [kset](unicode.md#kset) and [prefix](unicode.md#prefix).

## &lcase

```
&lcase : c                              lowercase letters
```

The value of &lcase is a cset consisting of the 26 lowercase letters.

```gcon
procedure main()
   write(image(&lcase ** 'Hello'))
end
```

Output:

```
'elo'
```

**See also:** [&ucase](#ucase), [&letters](#letters).

## &letters

```
&letters : c                            letters
```

The value of &letters is a cset consisting of the 52 upper- and lowercase letters.

```gcon
procedure main()
   write(*&letters)
end
```

Output:

```
52
```

## &level

```
&level : i                              procedure level
```

The value of &level is the level of the current procedure call.

```gcon
procedure f()
   return &level
end
procedure main()
   write(&level, " ", f())
end
```

Output:

```
1 2
```

## &line

```
&line : i                               source line number
```

The value of &line is the number of the source-program line in which it appears.

```gcon
procedure main()
   write(&line)
end
```

Output:

```
2
```

**See also:** [&file](#file).

## &main

```
&main : C                               main co-expression
```

The value of &main is the co-expression for the main procedure.

```gcon
procedure main()
   write(image(&main))
end
```

Output:

```
co-expression_1(1)
```

**See also:** [&current](#current).

## &null

```
&null : n                               null value
```

The value of &null is the null value.

```gcon
procedure main()
   local x
   write(x === &null & "null")
end
```

Output:

```
null
```

## &output

```
&output : f                             standard output
```

The value of &output is the standard output file.

```gcon
procedure main()
   write(&output, "to standard output")
end
```

Output:

```
to standard output
```

**See also:** [&errout](#errout), [&input](#input).

## &phi

```
&phi : r                                golden ratio
```

The value of &phi is the golden ratio, 1.61803... .

```gcon
procedure main()
   write(&phi, " ", &phi ^ 2 - &phi)
end
```

Output:

```
1.618033989 1.0
```

## &pi

```
&pi : r                                 ratio of circumference to diameter of a circle
```

The value of &pi is the ratio of the circumference of a circle to its diameter, 3.14159... .

```gcon
procedure main()
   write(&pi, " ", cos(&pi))
end
```

Output:

```
3.141592654 -1.0
```

## &pid

```
&pid : i                                process id
```

&pid is the process id of the running program, an integer, the same
throughout the run: for names of temporary files, or for a child
process to find its parent. A Gcon addition, not in Icon 9.5.

```gcon
procedure main()
   write(type(&pid), " ", if &pid > 0 then "positive")
end
```

Output:

```
integer positive
```

**See also:** [system](system.md#system).

## &pos

```
&pos : i                                scanning position
```

The value of &pos is the position of scanning in &subject. The scanning position may be changed by assignment to &pos. Such an assignment fails if it would be out of range of &subject. &pos is a variable.

```gcon
procedure main()
   &subject := "hello"
   &pos := 0
   write(&pos)
   write((&pos := 9) | "outside")
end
```

Output:

```
6
outside
```

**See also:** [&subject](#subject).

## &progname

```
&progname : s                           program name
```

The value of &progname is the file name of the executing program. A string value can be assigned to &progname to replace its initial value.

**Gcon:** for `gcon run prog.gcn`, it is what the built program would be called (`./prog`).

```gcon
procedure main()
   &progname := "renamed"
   write(&progname)
end
```

Output:

```
renamed
```

## &random

```
&random : i                             random seed
```

The value of &random is the seed for the pseudorandom sequence. The seed may be changed by assignment to &random. &random is zero initially. &random is a variable.

**Gcon:** the same seed gives iconx's sequence; it is 0 at first.

```gcon
procedure main()
   &random := 0
   write(?100, " ", ?100)
   &random := 0
   write(?100)
end
```

Output:

```
22 42
22
```

## &regions

```
&regions : i1, i2, i3                   storage regions
```

&regions generates the current sizes of the static, string, and block regions, respectively. The size of the static region may not be meaningful.

**Gcon:** Gcon has one heap that grows as it needs to, so these are iconx's initial sizes: 0, 500000 and 500000.

```gcon
procedure main()
   every writes(&regions, " ")
   write()
end
```

Output:

```
0 500000 500000 
```

**See also:** [&storage](#storage).

## &source

```
&source : C                             source co-expression
```

The value of &source is the co-expression for the activator of the current coexpression.

```gcon
procedure main()
   C := create {
      write(image(&source === &main) | "no")
      "result" @ &source
   }
   write(@C)
end
```

Output:

```
co-expression_1(1)
result
```

**See also:** [&current](#current), [&main](#main).

## &storage

```
&storage : i1, i2, i3                   storage utilization
```

&storage generates the current amount of space used in the static, string, and block regions, respectively. The space used in the static region may not be meaningful.

**Gcon:** Gcon has no such regions, and gives 0, 0 and 0.

```gcon
procedure main()
   every writes(&storage, " ")
   write()
end
```

Output:

```
0 0 0 
```

**See also:** [&regions](#regions).

## &subject

```
&subject : s                            subject of scanning
```

The value of &subject is the string being scanned. The subject of scanning may be changed by assignment to &subject. &subject is a variable.

```gcon
procedure main()
   "outer" ? {
      "inner" ? write(&subject)
      write(&subject)
   }
end
```

Output:

```
inner
outer
```

**See also:** [&pos](#pos).

## &time

```
&time : i                               elapsed time
```

The value of &time is the number of milliseconds of CPU time since the beginning of program execution.

```gcon
procedure main()
   t := &time
   every 1 to 100000
   write(&time >= t & "time passes")
end
```

Output:

```
time passes
```

## &trace

```
&trace : i                              procedure tracing
```

If the value of &trace is nonzero, a trace message is produced when a co-expression is activated or a procedure is called, returns, suspends, or is resumed. &trace is decremented for each message produced. &trace is zero initially. &trace is a variable.

```gcon
procedure main()
   &trace := -1
   write("traced")
end
```

This example is only translated: its trace names the file it runs from.

## &ucase

```
&ucase : c                              uppercase letters
```

The value of &ucase is a cset consisting of the 26 uppercase letters.

```gcon
procedure main()
   write(map("Hello", &ucase, &lcase))
end
```

Output:

```
hello
```

**See also:** [&lcase](#lcase).

## &uset

```
&uset : u                               all characters
```

&uset is the uset of every character: the ASCII characters, the 128 bytes from
0x80, and every Unicode code point but the surrogates. A Gcon addition,
not in Icon 9.5. `tab(any(&uset))` is the next whole character of the
subject.

```gcon
procedure main()
   "é!" ? {
      write(tab(any(&uset)))
      write(&pos)
   }
end
```

Output:

```
é
3
```

**See also:** [uset](unicode.md#uset).

## &version

```
&version : s                            Icon version
```

The value of &version is a string identifying the version of Icon.

**Gcon:** `"Gcon vX.Y.Z (Icon Language Version 9.5)"`: the
implementation, its version (`gcon version`), and the language.

```gcon
procedure main()
   &version ? {
      write(tab(upto(' ')))  # the implementation
      tab(find("(Icon"))
      write(tab(0))          # the language
   }
end
```

Output:

```
Gcon
(Icon Language Version 9.5)
```
