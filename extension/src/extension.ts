import * as vscode from 'vscode';
import * as path from 'path';
import * as fs from 'fs';
import {
  LanguageClient,
  LanguageClientOptions,
  ServerOptions,
  TransportKind,
} from 'vscode-languageclient/node';

let client: LanguageClient | undefined;

export function activate(context: vscode.ExtensionContext): void {
  // 先注册命令，确保即使 LSP 启动失败命令也可用
  registerCommands(context);
  try {
    startLspClient(context);
  } catch (e) {
    vscode.window.showWarningMessage(`HKE LSP failed to start: ${e}`);
  }
}

function startLspClient(context: vscode.ExtensionContext): void {
  const config = vscode.workspace.getConfiguration('hke');
  const hlspPath: string = config.get('lspPath', 'hlsp');
  const libPath: string  = config.get('libPath', '');

  const serverArgs: string[] = libPath ? ['--lib-path', libPath] : [];

  const serverOptions: ServerOptions = {
    run:   { command: hlspPath, args: serverArgs, transport: TransportKind.stdio },
    debug: { command: hlspPath, args: serverArgs, transport: TransportKind.stdio },
  };

  const clientOptions: LanguageClientOptions = {
    documentSelector: [{ scheme: 'file', language: 'hke' }],
    synchronize: {
      fileEvents: vscode.workspace.createFileSystemWatcher('**/*.hke'),
    },
    outputChannelName: 'HKE Language Server',
  };

  client = new LanguageClient(
    'hke-lsp',
    'HKE Language Server',
    serverOptions,
    clientOptions,
  );

  client.start();
  context.subscriptions.push({ dispose: () => client?.stop() });
}

function registerCommands(context: vscode.ExtensionContext): void {
  const config = vscode.workspace.getConfiguration('hke');
  const hkePath: string = config.get('executablePath', 'hke');

  // Run current file
  context.subscriptions.push(
    vscode.commands.registerCommand('hke.run', async () => {
      const editor = vscode.window.activeTextEditor;
      if (!editor) {
        vscode.window.showErrorMessage('No active HKE file');
        return;
      }
      const file = editor.document.uri.fsPath;
      if (!file.endsWith('.hke')) {
        vscode.window.showErrorMessage('Active file is not a .hke file');
        return;
      }
      await editor.document.save();
      runHkeCommand(hkePath, [file], 'Run');
    }),
  );

  // Build only
  context.subscriptions.push(
    vscode.commands.registerCommand('hke.build', async () => {
      const editor = vscode.window.activeTextEditor;
      if (!editor) return;
      const file = editor.document.uri.fsPath;
      await editor.document.save();
      runHkeCommand(hkePath, ['--build', file], 'Build');
    }),
  );

  // Transpile to C++
  context.subscriptions.push(
    vscode.commands.registerCommand('hke.transpile', async () => {
      const editor = vscode.window.activeTextEditor;
      if (!editor) return;
      const file = editor.document.uri.fsPath;
      const outFile = file.replace(/\.hke$/, '.cpp');
      await editor.document.save();
      runHkeCommand(hkePath, ['--trans', file, '--output', outFile], 'Transpile');
    }),
  );
}

function runHkeCommand(
  hkePath: string,
  args: string[],
  label: string,
): void {
  const terminal = vscode.window.createTerminal(`HKE: ${label}`);
  terminal.show();
  const quotedArgs = args.map((a) => `"${a.replace(/"/g, '\\"')}"`).join(' ');
  const defaultShell = vscode.env.shell.toLowerCase();
  if (defaultShell.includes('powershell') || defaultShell.includes('pwsh')) {
    terminal.sendText(`& "${hkePath}" ${quotedArgs}`);
  } else {
    terminal.sendText(`"${hkePath}" ${quotedArgs}`);
  }
}

export function deactivate(): Thenable<void> | undefined {
  return client?.stop();
}
