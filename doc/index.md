# Gcon documentation

Gcon is a dialect of the [Icon](https://www.cs.arizona.edu/icon/)
programming language, version 9.5. If you know Icon 9.5 you will feel
right at home, but Gcon adds a few things of its own to the language.
It is written in C: a translator, a virtual machine and a graphics
display server, with modern tools in one `gcon` command. Icon 9.5
programs run unchanged, about twice as fast as under iconx, and
graphics draw natively (Cocoa on macOS, Wayland or X11 elsewhere), not
only through X11.

This is the documentation of the Gcon you have installed. `gcon doc`
opens it in your browser; `gcon doc NAME` opens one page, and `gcon doc
-text NAME` prints it. Served by `gcon doc`, every example program can
be edited and run where it stands.

## Start here

- [Introduction to Gcon](intro.md): Icon 9.5 at heart; what Gcon adds,
  and stepping through strings by code point, grapheme or a step
  of your own
- [A tutorial: steps and ksets](tutorial.md): building a tokenizer from
  a step of your own and a few ksets, and where to put `with`

## Using Gcon

- [Getting started](start.md): building Gcon, the root, running and
  building programs
- [Editors](editors.md): the language server, and the Zed and VS Code
  extensions
- [Doc comments](comments.md): documenting your own procedures, for
  `gcon doc` and your editor
- [The commands](help/index.md): `gcon help` and a page for each command

## The language

- [Differences from Icon 9.5](icon95.md): what Gcon adds, and what it
  changes
- [Tasks and channels](chan.md): several things in progress at once, by
  Go's channels
- [Strings and Unicode](unicode.md): bytes, csets and usets
- [UTF-8 in Icon](utf8.md): UTF-8 with Icon's own means, the scanning
  functions defined from the step, and the idioms
- [Graphics](graphics.md): the display server, fonts, images and keys
- [Environment variables](help/environment.md)
- [Where linked files are found](help/library.md)
- [The reference](ref/index.md): the built-in functions and keywords

## The library

- [The Icon Program Library, ported](ipl/index.md): the IPL's files in
  Gcon's library: each file's documentation and source
- [Gcon's standard library](stdlib.md): to come

## About Gcon

- [Performance](performance.md): measurements against iconx
- [How Gcon is checked](checking.md), its history and licence

## Internals

- [How Gcon is built](internals/index.md): the parts and how they meet
- [The built program](internals/program.md): the file `gcon build`
  writes
- [The instructions](internals/instructions.md): gcon-vm's instruction
  set
- [The virtual machine](internals/vm.md): values, frames, generators,
  co-expressions and the collector
- [C functions](internals/loadfunc.md): `loadfunc` and the C interface
- [The graphics protocol](internals/protocol.md): between gcon-vm and the
  display server
