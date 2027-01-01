# Tasks and channels: an introduction

Some programs have several things to wait for. An editor waits for the
next key, and also for an answer from a language server. A build runs four
compilers and wants to hear from each. A window should go on answering the
mouse while a long job runs.

Written by hand, such a program turns inside out: a loop that waits for
anything at all, and a note kept of how far each thing had got. With
tasks, each thing is written as if it were the only one, and reads from
top to bottom. The idea and the names are mostly Go's, which had them from
Tony Hoare's *communicating sequential processes*. In Gcon they are a
library: `link chan`.

This page is an introduction. Each procedure has its entry in the
[reference](ref/chan.md).

## Tasks

go(create e) begins a task: e is evaluated beside the rest of the program.

```gcon
link chan

procedure main()
   a := go(create counts("a"))
   b := go(create counts("b"))
   write("main waits")
   ended(a, b)
   write("both have ended")
end

procedure counts(name)
   every i := 1 to 3 do {
      write(name, " ", i)
      yield()
   }
end
```

Output:

```
main waits
a 1
b 1
a 2
b 2
a 3
b 3
both have ended
```

Two things to see. Nothing in a or b happened until main waited, in ended().
And they took turns only because each said yield(), "let the others in".
**A task runs until it waits.** Nobody interrupts it, so between two waits
it has the whole program to itself: no other task can change a variable or
a list under it.

Tasks are not for speed: one runs at a time. They are for *waiting* for
many things. And they are cheap. A hundred thousand of them is an ordinary
number.

## Channels

A task seldom works alone: it has something to tell another. A channel
carries values from one to the other.

```gcon
link chan

procedure main()
   words := chan()
   go(create split("to be or not", words))
   while w := recv(words) do
      write(*w, " ", w)
   write("no more")
end

procedure split(s, out)
   s ? while tab(upto(&letters)) do
      send(out, tab(many(&letters)))
   finish(out)
end
```

Output:

```
2 to
2 be
2 or
3 not
no more
```

- send() waits until somebody receives, and recv() until somebody sends. So
  the two keep step: split() never runs ahead of who uses its words.
- finish() says that there are no more. Then recv() *fails*, which is how
  everything ends in Icon, and the `while` stops.
- split() scans its string while main does other things in between. Each
  task keeps its own place.

chan(10) makes a channel that holds ten values; the sender waits only when
it is full.

## Stages

Since a stage receives from one channel and sends to the next, stages can
be joined in a row, as a shell joins commands with pipes. This is the
sieve of Eratosthenes, a filter for each prime found:

```gcon
link chan

procedure main()
   c := chan()
   go(create every send(c, seq(2)))
   every 1 to 10 do {
      p := recv(c)
      writes(p, " ")
      d := chan()
      go(create filter(p, c, d))
      c := d
   }
   write()
end

# hand on what p does not divide
procedure filter(p, in, out)
   while i := recv(in) do
      if i % p ~= 0 then
         send(out, i)
end
```

Output:

```
2 3 5 7 11 13 17 19 23 29 
```

## Waiting for whichever is first

select() waits for several channels at once and says which is ready. Then
one receives from it:

```gcon
link chan

procedure main()
   news := chan()
   sport := chan()
   go(create reports(news, "news", 120))
   go(create reports(sport, "sport", 200))
   late := after(440)
   repeat
      case select(news, sport, late) of {
         news:  write(recv(news))
         sport: write(recv(sport))
         late:  break
      }
   write("time to stop")
end

procedure reports(c, name, ms)
   every i := seq() do {
      recv(after(ms))
      send(c, name || " " || i)
   }
end
```

Output:

```
news 1
sport 1
news 2
news 3
sport 2
time to stop
```

after(ms) is a channel that gets a value when the time has passed. So a
time limit needs nothing special: it is one more channel to select from.

If several are ready, the first in the list is taken, so put the most
important first.

## Workers

Four tasks take jobs from one channel, each the next as it is free, and
answer on another. Here a job is a command, so the four really do run at
once: they are processes, and the tasks only wait for them.

```gcon
link chan

procedure main()
   jobs := chan()
   answers := chan()
   workers := []
   every 1 to 4 do
      put(workers, go(create worker(jobs, answers)))
   go(create {
      every send(jobs, 1 to 8)
      finish(jobs)
      ended ! workers
      finish(answers)
   })
   sum := 0
   while sum +:= recv(answers)
   write("the squares add up to ", sum)
end

procedure worker(jobs, answers)
   while n := recv(jobs) do {
      p := open("sleep 0.05; expr " || n || " '*' " || n, "pb")
      send(answers, line(reader(p)))
      close(p)
   }
end
```

Output:

```
the squares add up to 204
```

line(reader(p)) is read(p) for one task: the others run while it waits.
An ordinary read() would hold up everyone.

## Stopping

Finishing a channel is heard by everyone who listens to it, however many
they are. So a channel on which nothing is ever sent makes a good signal:

```gcon
link chan

procedure main()
   work := chan()
   quit := chan()
   helpers := []
   every i := 1 to 3 do
      put(helpers, go(create helper(i, work, quit)))
   every send(work, "one" | "two" | "three" | "four")
   finish(quit)
   ended ! helpers
   write("all have stopped")
end

procedure helper(i, work, quit)
   repeat
      case select(quit, work) of {
         quit: return write("helper ", i, " stops")
         work:  write("helper ", i, " has ", recv(work))
      }
end
```

Output:

```
helper 1 has one
helper 1 has two
helper 1 stops
helper 2 has three
helper 2 stops
helper 3 has four
helper 3 stops
all have stopped
```

The signal comes first in the select(), so that it is not put off by more
work.

## Sending, or receiving, whichever comes first

A task that hands things on must not be stuck sending to somebody slow
while more arrives. offer(c, x) makes sending one of the things to select
from. If select() produces the offer, it has been sent:

```gcon
link chan

procedure main()
   in := chan()
   out := chan()
   go(create store(in, out))
   every send(in, "a" | "b" | "c")
   write("all handed over, and none received yet")
   finish(in)
   while write(recv(out))
end

procedure store(in, out)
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
all handed over, and none received yet
a
b
c
```

select() passes over a null. So with nothing held there is no offer, and
when in has ended, making it null takes it out of the choice.

## A window that stays awake

One task for the events, one for a slow command, and the main one drawing.
It is the shape of most interactive programs:

```
link chan

procedure main()
   W := open("busy", "g", "size=400,100")
   events := chan()
   lines := chan()
   go(create while send(events, Event(waitfor(W))))
   p := open("make 2>&1", "pb")
   go(create {
      r := reader(p)
      while send(lines, line(r))
      finish(lines)
   })
   repeat
      case select(events, lines) of {
         events: if recv(events) === "q" then break
         lines:  (EraseArea(W), DrawString(W, 10, 50, recv(lines))) |
                    (lines := &null)
      }
   kill(p)
end
```

## Things that catch one out

- **read(), Event(), system() and delay() stop every task.** Use
  line(reader(f)), Event(waitfor(W)), a process, and recv(after(ms)).
- **A task stops at its first result.** go(create send(c, !L)) sends one
  element; go(create every send(c, !L)) sends them all.
- **create copies the local variables**, as it always has: a task does not
  see what the procedure assigns to them afterwards, nor the other way
  about. Send the value on a channel, or share a list or a global variable.
- **One reader to a file.** Keep the reader: a second reader(f) does not
  know what the first has already taken.
- **The program ends when main does**, whatever the tasks are doing: ended()
  those that matter.
- **`chan: all tasks are asleep`** means that each task waits for another.
  Most often somebody forgot finish().

## For those who know Go

| Go | Gcon |
|---|---|
| `go f(x)` | `go(create f(x))` |
| `c := make(chan T, n)` | `c := chan(n)` |
| `c <- x` | `send(c, x)` |
| `x, ok := <-c` | `x := recv(c)`, which fails for not ok |
| `for x := range c` | `while x := recv(c) do` |
| `close(c)` | `finish(c)` |
| `select` | `case select(a, b) of`, then `recv` |
| `case c <- x:` | `o := offer(c, x)`, among those to select from |
| `default:` | `poll(a) ...`, which fails if it would wait |
| `time.After(d)` | `after(ms)` |
| `sync.WaitGroup` | `ended(t1, t2, ...)` |
| a `nil` channel | `&null` |

One task runs at a time, as with one processor in Go, and is not
interrupted. select() takes the first ready in order, not one at random.

## Underneath

The library is written in Gcon, over a few functions that serve without it
too:

- open(s, "pb"), a process both read and written ([open](ref/files.md#open)),
  with [arrived](ref/files.md#arrived), what has come so far, and
  [kill](ref/files.md#kill);
- [wait](ref/files.md#wait), which waits for several files, processes and
  windows at once. A program with one simple loop may need no more than
  this;
- [switch](ref/system.md#switch), which goes from one co-expression to
  another;
- [&elapsed](ref/keywords.md#elapsed), the time in milliseconds.
