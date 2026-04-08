"use strict";
var __createBinding = (this && this.__createBinding) || (Object.create ? (function(o, m, k, k2) {
    if (k2 === undefined) k2 = k;
    var desc = Object.getOwnPropertyDescriptor(m, k);
    if (!desc || ("get" in desc ? !m.__esModule : desc.writable || desc.configurable)) {
      desc = { enumerable: true, get: function() { return m[k]; } };
    }
    Object.defineProperty(o, k2, desc);
}) : (function(o, m, k, k2) {
    if (k2 === undefined) k2 = k;
    o[k2] = m[k];
}));
var __setModuleDefault = (this && this.__setModuleDefault) || (Object.create ? (function(o, v) {
    Object.defineProperty(o, "default", { enumerable: true, value: v });
}) : function(o, v) {
    o["default"] = v;
});
var __importStar = (this && this.__importStar) || (function () {
    var ownKeys = function(o) {
        ownKeys = Object.getOwnPropertyNames || function (o) {
            var ar = [];
            for (var k in o) if (Object.prototype.hasOwnProperty.call(o, k)) ar[ar.length] = k;
            return ar;
        };
        return ownKeys(o);
    };
    return function (mod) {
        if (mod && mod.__esModule) return mod;
        var result = {};
        if (mod != null) for (var k = ownKeys(mod), i = 0; i < k.length; i++) if (k[i] !== "default") __createBinding(result, mod, k[i]);
        __setModuleDefault(result, mod);
        return result;
    };
})();
Object.defineProperty(exports, "__esModule", { value: true });
exports.activate = activate;
exports.deactivate = deactivate;
const vscode = __importStar(require("vscode"));
const node_1 = require("vscode-languageclient/node");
let client;
function activate(context) {
    // 先注册命令，确保即使 LSP 启动失败命令也可用
    registerCommands(context);
    try {
        startLspClient(context);
    }
    catch (e) {
        vscode.window.showWarningMessage(`HKE LSP failed to start: ${e}`);
    }
}
function startLspClient(context) {
    const config = vscode.workspace.getConfiguration('hke');
    const hlspPath = config.get('lspPath', 'hlsp');
    const libPath = config.get('libPath', '');
    const serverArgs = libPath ? ['--lib-path', libPath] : [];
    const serverOptions = {
        run: { command: hlspPath, args: serverArgs, transport: node_1.TransportKind.stdio },
        debug: { command: hlspPath, args: serverArgs, transport: node_1.TransportKind.stdio },
    };
    const clientOptions = {
        documentSelector: [{ scheme: 'file', language: 'hke' }],
        synchronize: {
            fileEvents: vscode.workspace.createFileSystemWatcher('**/*.hke'),
        },
        outputChannelName: 'HKE Language Server',
    };
    client = new node_1.LanguageClient('hke-lsp', 'HKE Language Server', serverOptions, clientOptions);
    client.start();
    context.subscriptions.push({ dispose: () => client?.stop() });
}
function registerCommands(context) {
    const config = vscode.workspace.getConfiguration('hke');
    const hkePath = config.get('executablePath', 'hke');
    // Run current file
    context.subscriptions.push(vscode.commands.registerCommand('hke.run', async () => {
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
    }));
    // Build only
    context.subscriptions.push(vscode.commands.registerCommand('hke.build', async () => {
        const editor = vscode.window.activeTextEditor;
        if (!editor)
            return;
        const file = editor.document.uri.fsPath;
        await editor.document.save();
        runHkeCommand(hkePath, ['--build', file], 'Build');
    }));
    // Transpile to C++
    context.subscriptions.push(vscode.commands.registerCommand('hke.transpile', async () => {
        const editor = vscode.window.activeTextEditor;
        if (!editor)
            return;
        const file = editor.document.uri.fsPath;
        const outFile = file.replace(/\.hke$/, '.cpp');
        await editor.document.save();
        runHkeCommand(hkePath, ['--trans', file, '--output', outFile], 'Transpile');
    }));
}
function runHkeCommand(hkePath, args, label) {
    const terminal = vscode.window.createTerminal(`HKE: ${label}`);
    terminal.show();
    const quotedArgs = args.map((a) => `"${a.replace(/"/g, '\\"')}"`).join(' ');
    const defaultShell = vscode.env.shell.toLowerCase();
    if (defaultShell.includes('powershell') || defaultShell.includes('pwsh')) {
        terminal.sendText(`& "${hkePath}" ${quotedArgs}`);
    }
    else {
        terminal.sendText(`"${hkePath}" ${quotedArgs}`);
    }
}
function deactivate() {
    return client?.stop();
}
//# sourceMappingURL=extension.js.map