// VS Code extension for Gcon (.gcn) and Icon 9.5 (.icn): starts gcon's language
// server, `gcon lsp`.
import * as fs from "fs";
import * as path from "path";
import * as vscode from "vscode";
import {
  LanguageClient,
  LanguageClientOptions,
  ServerOptions,
} from "vscode-languageclient/node";

let client: LanguageClient | undefined;
let running: string | undefined; // the settings the client was started with

// Starts and stops are serialised: a configuration change during startup
// must not stop a client that is still starting.
let queue: Promise<void> = Promise.resolve();
function serialise(f: () => Promise<void>): Promise<void> {
  queue = queue.then(f, f);
  return queue;
}

export async function activate(context: vscode.ExtensionContext): Promise<void> {
  context.subscriptions.push(
    vscode.commands.registerCommand("gcon.restartServer", () =>
      serialise(async () => {
        await stop();
        await start();
      }),
    ),
    vscode.workspace.onDidChangeConfiguration((e) => {
      if (!e.affectsConfiguration("gcon")) return;
      // Restart only if the server's settings actually changed (VS Code
      // also reports changes while loading the workspace settings).
      return serialise(async () => {
        if (settingsKey() !== running) {
          await stop();
          await start();
        }
      });
    }),
  );
  await serialise(start);
}

export function deactivate(): Promise<void> {
  return serialise(stop);
}

// onPath reports whether name is an executable in a directory of PATH.
function onPath(name: string): boolean {
  for (const dir of (process.env.PATH ?? "").split(path.delimiter)) {
    if (!dir) continue;
    try {
      fs.accessSync(path.join(dir, name), fs.constants.X_OK);
      return true;
    } catch {
      // not here
    }
  }
  return false;
}

// defaultCommand is gcon, or gicon where only it is on PATH (a root
// built by ./build.sh --gicon: Icon 9.5 alone).
function defaultCommand(): string {
  return !onPath("gcon") && onPath("gicon") ? "gicon" : "gcon";
}

function settings(): { command: string; ipath: string[]; icon95: boolean } {
  const config = vscode.workspace.getConfiguration("gcon");
  return {
    command: config.get<string>("path") || defaultCommand(),
    ipath: config.get<string[]>("ipath") ?? [],
    icon95: config.get<boolean>("icon95") ?? false,
  };
}

function settingsKey(): string {
  return JSON.stringify(settings());
}

async function start(): Promise<void> {
  const { command, ipath, icon95 } = settings();
  running = settingsKey();
  // No transport is given, so the client talks over stdio without adding
  // a --stdio argument.
  const server = { command, args: ["lsp"] };
  const serverOptions: ServerOptions = { run: server, debug: server };
  const clientOptions: LanguageClientOptions = {
    documentSelector: [
      { scheme: "file", language: "gcon" },
      { scheme: "untitled", language: "gcon" },
      // an Icon file by its .icn name (the server chooses the language
      // by suffix: an untitled document would be read as Gcon)
      { scheme: "file", language: "icon" },
    ],
    initializationOptions: { ipath, icon95 },
  };
  const c = new LanguageClient("gcon", "gcon lsp", serverOptions, clientOptions);
  try {
    await c.start();
    client = c;
  } catch (err) {
    const install = "How to install";
    vscode.window
      .showErrorMessage(
        `Could not start gcon's language server (${command} lsp). ` +
          "Build Gcon and put its bin directory on your PATH, or set gcon.path.",
        install,
      )
      .then((choice) => {
        if (choice === install) {
          vscode.env.openExternal(vscode.Uri.parse("https://github.com/phonologus/gcon#quick-start"));
        }
      });
  }
}

async function stop(): Promise<void> {
  const c = client;
  client = undefined;
  running = undefined;
  if (c) {
    try {
      await c.stop();
    } catch {
      // Already stopped (e.g. the server exited).
    }
  }
}
