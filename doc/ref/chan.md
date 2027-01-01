# Tasks and channels

Several things in progress at once, each waiting its turn: Go's
goroutines, channels and `select`, for a `.gcn` file: `link chan`. The
module is Gcon's own (`lib/gcon/chan.gcn`), in Gcon. Begin with the
[introduction](../chan.md); this page is the reference.

A *task* is a co-expression that runs beside the others. A *channel* is
where one task hands a value to another. Here one task makes numbers and
another, the main one, writes them:

```gcon
link chan

procedure main()
   c := chan()
   go(create count(c, 3))
   while write(recv(c))
   write("the end")
end

procedure count(c, n)
   every send(c, 1 to n)
   finish(c)
end
```

Output:

```
1
2
3
the end
```

## How tasks run

**One at a time.** They order waiting; they do not make computing faster,
and use one processor.

**Never interrupted.** A task runs until it waits, in one of the procedures
of this page, or ends. In return nothing changes under it between two
waits, and no locks are needed. One that computes for a second holds up the
others for a second; yield() lets them in.

**Only these procedures let others run.** read(), Event(), system() and
delay() hold up everyone, as they always did. For a file or process there
is [reader()](#reader), for a window [waitfor()](#waitfor), and for the
time [after()](#after).

The program ends when its main procedure does, whatever the other tasks are
doing. If every task is waiting for another, and none for a file or the
time, nothing can ever happen again, and the program stops with `chan: all
tasks are asleep`. A task nobody can wake is garbage, and is collected.

Each task keeps its own &subject and &pos while it waits.

## after

```
after(i) : c                            channel for a time
```

after(i) produces a channel that gets one value, &elapsed at the time, when i milliseconds have passed. With select() it is a time limit; recv(after(i)) is a delay that holds up only the task that calls it.

| Error | |
|---|---|
| 101 | i not integer |

```gcon
link chan

procedure main()
   answers := chan()
   late := after(20)
   case select(answers, late) of {
      answers: write(recv(answers))
      late:    write("no answer")
   }
end
```

Output:

```
no answer
```

**See also:** [select()](#select), [waitfor()](#waitfor) and [&elapsed](keywords.md#elapsed)

## bytes

```
bytes(r, i) : s                         read bytes, for one task
```

bytes(r, i) produces the next i bytes of the file of r, a [reader()](#reader), as reads() does, but while it waits for them other tasks run. At the end of the file it produces what there is, and fails if that is nothing. i is 1 if omitted.

| Errors | |
|---|---|
| 101 | i not integer |
| 205 | i < 1 |

**See also:** [line()](#line), [reader()](#reader) and [reads()](files.md#reads)

## chan

```
chan(i) : c                             create channel
```

chan(i) creates a channel that holds i values. A send() to it waits only if it is full. If i is 0 or omitted it holds none: each send() waits until somebody receives, so the two tasks meet.

| Errors | |
|---|---|
| 101 | i not integer |
| 205 | i < 0 |

```gcon
link chan

procedure main()
   c := chan(2)
   every send(c, "a" | "b")      # there is room: no waiting
   every 1 to 2 do
      write(recv(c))
end
```

Output:

```
a
b
```

**See also:** [finish()](#finish), [recv()](#recv) and [send()](#send)

## ended

```
ended(t1, t2, ..., tn)                  wait for tasks to end
```

ended(t1, t2, ..., tn) waits until all those tasks, which go() produced, have ended. For a list of tasks, ended ! L.

| Error | |
|---|---|
| 205 | ti not a task |

```gcon
link chan

procedure main()
   tasks := []
   every i := 30 | 10 | 20 do
      put(tasks, go(create { recv(after(i)); write(i) }))
   ended ! tasks
   write("all done")
end
```

Output:

```
10
20
30
all done
```

**See also:** [go()](#go)

## finish

```
finish(c) : c                           end channel
```

finish(c) says that no more will be sent on c. What it holds can still be received; after that recv(c) fails, for every task, at once. So it also serves to tell any number of tasks to stop, if each has c in its select(). A task that is waiting to send on c gets error 205.

| Error | |
|---|---|
| 205 | c not a channel |

```gcon
link chan

procedure main()
   done := chan()
   tasks := []
   every i := 1 to 3 do
      put(tasks, go(create worker(i, done)))
   yield()
   finish(done)
   ended ! tasks
end

procedure worker(i, done)
   recv(done)                    # fails when done is finished
   write(i, " stops")
end
```

Output:

```
1 stops
2 stops
3 stops
```

**See also:** [recv()](#recv) and [select()](#select)

## go

```
go(C) : t                               begin task
```

go(C) begins a task that evaluates the co-expression C, and produces the task, for [ended()](#ended). The task starts when the one that called go() next waits. C may be made there, as in go(create e), or anywhere, but must not have been activated; go(^C) begins another from the same expression.

A task ends with its first result, which is dropped, as is its failure. So to send every element of a list, write go(create every send(c, !L)): without `every` it would send only the first.

| Errors | |
|---|---|
| 118 | C not co-expression |
| 160 | C already activated |

```gcon
link chan

procedure main()
   hello := create write("hello from a task")
   ended(go(hello), go(^hello))
end
```

Output:

```
hello from a task
hello from a task
```

**See also:** [ended()](#ended) and [yield()](#yield)

## line

```
line(r) : s                             read line, for one task
```

line(r) produces the next line of the file of r, a [reader()](#reader), without its newline, as read() does, but while it waits for it other tasks run. It fails at the end of the file.

**See also:** [bytes()](#bytes), [reader()](#reader) and [read()](files.md#read)

## offer

```
offer(c, x) : o                         create offer
```

offer(c, x) produces an offer of x to c, for [select()](#select) or [poll()](#poll), which sends it, or does not. An offer can be made again.

| Error | |
|---|---|
| 205 | c not a channel |

**See also:** [poll()](#poll), [select()](#select) and [send()](#send)

## poll

```
poll(x1) : x2                           receive or send without waiting
```

If x1 is a channel, poll(x1) is recv(x1), but fails if it would have to wait. If x1 is an offer, poll(x1) sends it if somebody is waiting for it or there is room, and produces the offer; otherwise it fails. It fails if x1 is null.

| Error | |
|---|---|
| 205 | x1 not a channel, offer or null, or an offer to a finished channel |

```gcon
link chan

procedure main()
   c := chan(1)
   write(poll(c) | "nothing yet")
   every i := 1 to 2 do
      write(i, if poll(offer(c, i)) then " sent" else " dropped")
   write(poll(c))
end
```

Output:

```
nothing yet
1 sent
2 dropped
1
```

**See also:** [offer()](#offer) and [select()](#select)

## reader

```
reader(f) : r                           create reader
```

reader(f) produces a reader of the file f, a process, pipe or terminal, from which line() and bytes() read, holding up only the task that calls them. The reader takes what has come from f and keeps what has not been asked for, so nothing else should read f as well.

| Error | |
|---|---|
| 105 | f not file |

```gcon
link chan

procedure main()
   p := open("sleep 0.1; echo one; echo two", "pb")
   t := go(create show(reader(p)))
   write("meanwhile")
   ended(t)
   close(p)
end

procedure show(r)
   while write(line(r))
end
```

Output:

```
meanwhile
one
two
```

**See also:** [bytes()](#bytes), [line()](#line) and [open()](files.md#open)

## recv

```
recv(c) : x                             receive value
```

recv(c) produces the next value sent on c, waiting for it if need be. It fails if c has been finished and holds nothing more. So to take all that is sent, while x := recv(c) do expr.

**See also:** [finish()](#finish), [poll()](#poll) and [send()](#send)

## select

```
select(x1, x2, ..., xn) : x             wait for one of several
```

select(x1, x2, ..., xn) waits until one of its arguments can go on, and produces that one. Each is a channel, an offer, or null, which is passed over.

A channel can go on when recv() of it would not wait: there is a value, or it has been finished. select() does not receive the value; recv() does, next. An offer can go on when its value can be sent; if select() produces the offer, it has been sent, and no other has.

If several can go on, the first of them is chosen, so the order is one of importance. select() fails if all its arguments are null. So a channel that has ended is dropped by making its variable null, or it would be chosen for ever.

| Error | |
|---|---|
| 205 | xi not a channel, offer or null, or an offer to a finished channel |

```gcon
link chan

procedure main()
   in := chan()
   out := chan()
   go(create pass(in, out))
   every send(in, 1 to 5)
   finish(in)
   while writes(recv(out), " ")
   write()
end

# hand on what comes, taking more while nobody wants what is held
procedure pass(in, out)
   held := []
   while \in | *held > 0 do {
      o := if *held > 0 then offer(out, held[1]) else &null
      case select(in, o) of {
         in: put(held, recv(in)) | (in := &null)
         o:  get(held)
      }
   }
   finish(out)
end
```

Output:

```
1 2 3 4 5 
```

**See also:** [after()](#after), [offer()](#offer), [poll()](#poll) and [recv()](#recv)

## send

```
send(c, x) : c                          send value
```

send(c, x) sends x on c, waiting until somebody receives it or, if c holds values, until there is room.

| Error | |
|---|---|
| 205 | c finished, before or while it waited |

**See also:** [chan()](#chan), [offer()](#offer) and [recv()](#recv)

## sent

```
sent(f, i) : f                          wait for process to read
```

sent(f, i) waits until the process f, opened with "b", has taken all that was written to it, or has ended, and produces f. Writing to a process never waits; this is how a task with much to send goes no faster than the process reads. It fails if i milliseconds pass first; if i is omitted there is no limit.

| Errors | |
|---|---|
| 101 | i not integer |
| 159 | f not a process |
| 213 | f closed |

```gcon
link chan

procedure main()
   p := open("sleep 0.1; wc -c | tr -d ' '", "pb")
   every 1 to 3 do {
      writes(p, repl("x", 100000))
      sent(p)
   }
   close(p, "w")
   write(line(reader(p)))
   close(p)
end
```

Output:

```
300000
```

**See also:** [waitfor()](#waitfor) and [wait()](files.md#wait)

## waitfor

```
waitfor(f, i) : f                       wait for file or window
```

waitfor(f, i) waits until the file, process or window f has something to be read, and produces f. Other tasks run meanwhile. It fails if i milliseconds pass first; if i is omitted there is no limit. So a task for the events of a window W is

```
while send(events, Event(waitfor(W)))
```

What has come may be less than a line, and read(f) would then hold up everyone: use [reader()](#reader).

| Errors | |
|---|---|
| 101 | i not integer |
| 105 | f not file |
| 212 | f not open for reading |

**See also:** [reader()](#reader), [sent()](#sent) and [wait()](files.md#wait)

## yield

```
yield()                                 let others run
```

yield() lets every other task that can go on do so, and then returns. A task that computes for long calls it now and then.

```gcon
link chan

procedure main()
   go(create every 1 to 3 do { write("task"); yield() })
   every 1 to 3 do { write("main"); yield() }
end
```

Output:

```
main
task
main
task
main
task
```

**See also:** [go()](#go)
