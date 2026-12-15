# Editors

gicon's language server, `gicon lsp`, gives diagnostics as you type
(including `gicon vet`'s warnings), hover documentation, go to definition,
references, completion, signature help, rename and formatting. The
extensions for Zed and VS Code are in the root's `editors` directory:
Gcon's, which serve two languages, Gcon (`.gcn`) and Icon (`.icn`).
In a gicon root the Icon language is the one that works: each extension
runs the `gcon` on your `PATH`, else the `gicon`, so [build
gicon](start.md) first. A `.gcn` file is reported as not a source file.

Hovers show the reference's entries (`gicon doc ref/index`), which come
with gicon: for Icon 9.5's built-ins, the text of *The Icon Programming
Language*'s reference manual, in the public domain.

The editor support is Icon 9.5's: the diagnostics, completion and
highlighting are exactly what Icon 9.5 allows, so it serves Arizona
Icon's programs as well as gicon's. The extensions replace icontools',
which are retired; both claim `.icn` files, so uninstall icontools'
first.

## Zed

You need Rust, installed through [rustup](https://rustup.rs). Zed builds
the extension and the grammar itself.

1. In Zed, open the command palette and run `zed: install dev extension`.
2. Choose the `editors/zed` directory of your checkout.
3. Optionally, turn on formatting on save in Zed's `settings.json`:

   ```json
   "languages": {
     "Icon": { "format_on_save": "on" }
   }
   ```

Settings such as `ipath` (more directories for linked files) are in
`editors/zed/README.md`.

## VS Code

You need Node.js. The extension is not on the Marketplace, so you build
a package and install it:

```sh
cd editors/vscode
npm install
npm run package                     # writes gcon-0.14.5.vsix
code --install-extension gcon-0.14.5.vsix
```

Formatting on save is on by default for Icon files. The settings
`gcon.path` and `gcon.ipath` are described in
`editors/vscode/README.md`.

## Other editors

Any editor with a language-server client can run `gicon lsp`, which talks
over standard input and output; [gicon help lsp](help/lsp.md) has its
flags and options. The tree-sitter grammar is in
`editors/tree-sitter-gcon`.
