import * as assert from "assert";
import * as path from "path";
import * as vscode from "vscode";

const root = vscode.workspace.workspaceFolders![0].uri;
const main = vscode.Uri.joinPath(root, "main.gcn");

async function until<T>(f: () => T | undefined | Promise<T | undefined>, what: string): Promise<T> {
  for (let i = 0; i < 100; i++) {
    const v = await f();
    if (v) return v;
    await new Promise((r) => setTimeout(r, 200));
  }
  throw new Error("timed out waiting for " + what);
}

function positionOf(doc: vscode.TextDocument, text: string): vscode.Position {
  const off = doc.getText().indexOf(text);
  assert.ok(off >= 0, `${text} not found`);
  return doc.positionAt(off);
}

suite("Gcon extension", () => {
  let doc: vscode.TextDocument;

  suiteSetup(async () => {
    doc = await vscode.workspace.openTextDocument(main);
    await vscode.window.showTextDocument(doc);
  });

  test("files are the gcon language", () => {
    assert.strictEqual(doc.languageId, "gcon");
  });

  test("diagnostics and vet warnings from gcon lsp", async () => {
    const diags = await until(() => {
      const d = vscode.languages.getDiagnostics(main);
      return d.length >= 3 ? d : undefined;
    }, "diagnostics");
    const messages = diags.map((d) => d.message).sort();
    assert.strictEqual(diags.length, 3, messages.join("\n"));
    assert.ok(diags.every((d) => d.severity === vscode.DiagnosticSeverity.Warning), "all warnings");
    assert.match(messages.join("\n"), /undeclared identifier/);
    // gcon vet: an error at run time, and (gcon.icon95) a Gcon addition
    assert.match(messages.join("\n"), /numeric comparison with "abc", which is not a number: run-time error 102/);
    assert.match(messages.join("\n"), /uchar: a Gcon built-in function, not in Icon 9\.5/);
  });

  test("hover shows the declaration and its comment", async () => {
    const hovers = await vscode.commands.executeCommand<vscode.Hover[]>(
      "vscode.executeHoverProvider", main, positionOf(doc, "area"));
    const text = hovers.flatMap((h) => h.contents.map((c) => (c as vscode.MarkdownString).value)).join("\n");
    assert.match(text, /procedure area\(s\)/);
    assert.match(text, /area returns the area of a square/);
  });

  test("go to definition crosses files", async () => {
    const locs = await vscode.commands.executeCommand<(vscode.Location | vscode.LocationLink)[]>(
      "vscode.executeDefinitionProvider", main, positionOf(doc, "area"));
    assert.strictEqual(locs.length, 1);
    const uri = "uri" in locs[0] ? locs[0].uri : locs[0].targetUri;
    assert.strictEqual(path.basename(uri.fsPath), "lib.gcn");
  });

  test("keyword completion after &", async () => {
    const list = await vscode.commands.executeCommand<vscode.CompletionList>(
      "vscode.executeCompletionItemProvider", main, positionOf(doc, "&subject").translate(0, 1));
    const labels = list.items.map((i) => (typeof i.label === "string" ? i.label : i.label.label));
    assert.ok(labels.includes("subject") && labels.includes("pos"), "keywords offered");
  });

  test("formatting reindents with gcon fmt", async () => {
    const edits = await vscode.commands.executeCommand<vscode.TextEdit[]>(
      "vscode.executeFormatDocumentProvider", main, { tabSize: 3, insertSpaces: true });
    assert.ok(edits && edits.length > 0, "edits returned");
    const we = new vscode.WorkspaceEdit();
    we.set(main, edits);
    await vscode.workspace.applyEdit(we);
    assert.match(doc.getText(), /^   local p$/m);
  });

  test("format on save and tab size are on for Gcon by default", () => {
    const cfg = vscode.workspace.getConfiguration("editor", { languageId: "gcon" });
    assert.strictEqual(cfg.get("formatOnSave"), true);
    assert.strictEqual(cfg.get("tabSize"), 3);
  });
});

suite("Icon files", () => {
  const plain = vscode.Uri.joinPath(root, "plain.icn");
  let doc: vscode.TextDocument;

  suiteSetup(async () => {
    doc = await vscode.workspace.openTextDocument(plain);
    await vscode.window.showTextDocument(doc);
  });

  test(".icn files are the icon language", () => {
    assert.strictEqual(doc.languageId, "icon");
  });

  test("gcon lsp reads them as Icon 9.5: with and uchar are names", async () => {
    const diags = await until(() => {
      const d = vscode.languages.getDiagnostics(plain);
      return d.length >= 2 ? d : undefined;
    }, "diagnostics");
    const messages = diags.map((d) => d.message).sort().join("\n");
    assert.strictEqual(diags.length, 2, messages);
    assert.match(messages, /"uchar": undeclared identifier/);
    assert.match(messages, /numeric comparison with "abc", which is not a number: run-time error 102/);
  });

  test("format on save and tab size are on for Icon by default", () => {
    const cfg = vscode.workspace.getConfiguration("editor", { languageId: "icon" });
    assert.strictEqual(cfg.get("formatOnSave"), true);
    assert.strictEqual(cfg.get("tabSize"), 3);
  });
});
