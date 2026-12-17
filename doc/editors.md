# Editors

Gcon's language server, `gcon lsp`, gives diagnostics as you type
(including `gcon vet`'s warnings), hover documentation, go to definition,
references, completion, signature help, rename and formatting. The
extensions for Zed and VS Code are in the root's `editors` directory.
Each one runs the `gcon` on your `PATH`, so [build Gcon](start.md)
first.

Hovers show the reference's entries (`gcon doc ref/index`), which come
with Gcon: for Icon 9.5's built-ins, the text of *The Icon Programming
Language*'s reference manual, in the public domain.

The extensions have two languages: Gcon, for `.gcn` files, and Icon,
for Icon 9.5's `.icn` files, which `gcon lsp` reads as Icon 9.5
exactly, offering none of Gcon's names (in a root built by
`./build.sh --gicon`, the Icon language is the only one).
Gcon's built-in functions (`uchar`, `uord`, `uset`, `uvalid`, ...) are
coloured by the language server's semantic tokens, which an editor
lays over the grammar's colours (the grammars name Icon 9.5's).

## Zed

You need Rust, installed through [rustup](https://rustup.rs). Zed builds
the extension and the grammar itself.

1. In Zed, open the command palette and run `zed: install dev extension`.
2. Choose the `editors/zed` directory of your Gcon checkout.
3. Optionally, turn on formatting on save in Zed's `settings.json`:

   ```json
   "languages": {
     "Gcon": { "format_on_save": "on" }
   }
   ```

Settings such as `icon95` (warn of Gcon's additions, for code that must
also run under Arizona Icon) are in `editors/zed/README.md`.

## VS Code

You need Node.js. The extension is not on the Marketplace, so you build
a package and install it:

```sh
cd editors/vscode
npm install
npm run package                     # writes gcon-0.14.8.vsix
code --install-extension gcon-0.14.8.vsix
```

Formatting on save is on by default for Gcon files. The settings
`gcon.path`, `gcon.icon95` and `gcon.ipath` are described in
`editors/vscode/README.md`.

## Other editors

Any editor with a language-server client can run `gcon lsp`, which talks
over standard input and output; [gcon help lsp](help/lsp.md) has its
flags and options. The tree-sitter grammar is in
`editors/tree-sitter-gcon`.
