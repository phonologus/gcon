# gicon documentation

gicon is an implementation of the [Icon](https://www.cs.arizona.edu/icon/)
programming language, version 9.5, written in C: a translator, a virtual
machine and a graphics display server, with modern tools in one `gicon`
command. Icon 9.5 programs run unchanged, about twice as fast as under
iconx, and graphics draw natively (Cocoa on macOS, Wayland or X11
elsewhere), not only through X11.

This is the documentation of the gicon you have installed. `gicon doc`
opens it in your browser; `gicon doc NAME` opens one page, and `gicon doc
-text NAME` prints it. Served by `gicon doc`, every example program can
be edited and run where it stands.

## Using gicon

- [Getting started](start.md): building gicon, the root, running and
  building programs
- [Editors](editors.md): the language server, and the Zed and VS Code
  extensions
- [Doc comments](comments.md): documenting your own procedures, for
  `gicon doc` and your editor
- [The commands](help/index.md): `gicon help` and a page for each command

## The language

- [Differences from Icon 9.5](differences.md): what gicon changes
- [Graphics](graphics.md): the display server, fonts, images and keys
- [Environment variables](help/environment.md)
- [Where linked files are found](help/library.md)
- [The reference](ref/index.md): the built-in functions and keywords

## The library

- [The Icon Program Library](ipl/index.md): Arizona's library, shipped
  so that Icon programs run unchanged: each file's documentation and
  source

## About gicon

- [Performance](performance.md): measurements against iconx
- [How gicon is checked](checking.md), its history and licence

## Internals

- [How gicon is built](internals/index.md): the parts and how they meet
- [The built program](internals/program.md): the file `gicon build`
  writes
- [The instructions](internals/instructions.md): gcon-vm's instruction
  set
- [The virtual machine](internals/vm.md): values, frames, generators,
  co-expressions and the collector
- [C functions](internals/loadfunc.md): `loadfunc` and the C interface
- [The graphics protocol](internals/protocol.md): between gcon-vm and the
  display server
