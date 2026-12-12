# Editor support

Editor support for Gcon, a dialect of Icon 9.5 (`.gcn` files), and for
Icon 9.5 itself (`.icn` files), around
Gcon's language server,
`gcon lsp`:

| Path | Contents |
|---|---|
| `tree-sitter-gcon/` | the tree-sitter grammar: Icon 9.5 with Gcon's uset literals (with `\u` escapes and ranges) ([README](tree-sitter-gcon/README.md)) |
| `zed/` | the Zed extension: the grammar's highlighting and outline, and `gcon lsp` ([README](zed/README.md)) |
| `vscode/` | the VS Code extension: a TextMate grammar, and `gcon lsp` ([README](vscode/README.md)) |
| `gen.sh` | writes Gcon's built-in function names, from `../src/builtin.inc`, into the highlight queries |
| `test.sh` | tests all three |

All three are forks: of [tree-sitter-icon](https://github.com/phonologus/tree-sitter-icon)
and of [icontools](https://github.com/phonologus/icontools)' extensions,
which served Arizona Icon with icontools' `iconls`. Each extension
has two languages, Gcon for `.gcn` files and Icon for `.icn` files,
on the one grammar (it reads both: in Icon `with` is a name) and the
one server, which reads a `.icn` file as Icon 9.5 exactly.

None of this is needed to build or use Gcon, and `../build.sh` does not
build it: the extensions are written in their editors' languages (Rust
for Zed, TypeScript for VS Code), and building them needs those
toolchains. The grammar's generated parser is committed, so building it
needs only a C compiler (editors do that themselves).

Any other editor with a language-server client can run `gcon lsp`
(over standard input and output); its initialization options are
`icon95` (a boolean, as `gcon vet -icon95`) and `ipath` (a list of more
directories for `link`).
