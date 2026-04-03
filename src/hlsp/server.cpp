#include "hlsp/server.hpp"
#include "hke/lexer.hpp"
#include "hke/parser.hpp"
#include "hke/sema.hpp"
#include "common/diag.hpp"
#include <iostream>
#include <sstream>
#include <string>

namespace hke::lsp {

using namespace json;

LspServer::LspServer() {}

// ── I/O ────────────────────────────────────────────────────────────────────

std::string LspServer::read_message() {
  // LSP framing: "Content-Length: N\r\n\r\n<body>"
  std::string header;
  int content_length = -1;

  while (true) {
    std::string line;
    if (!std::getline(std::cin, line)) return "";
    // Trim \r
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) break;
    if (line.rfind("Content-Length: ", 0) == 0) {
      content_length = std::stoi(line.substr(16));
    }
  }

  if (content_length < 0) return "";
  std::string body(content_length, '\0');
  std::cin.read(&body[0], content_length);
  return body;
}

void LspServer::write_message(const std::string& body) {
  std::string header = "Content-Length: " + std::to_string(body.size()) +
                       "\r\n\r\n";
  std::cout << header << body;
  std::cout.flush();
}

void LspServer::run() {
  while (!shutdown_) {
    std::string msg = read_message();
    if (msg.empty()) break;
    try {
      auto parsed = json::parse(msg);
      dispatch(parsed);
    } catch (const std::exception& e) {
      // Log parse errors to stderr (won't interfere with LSP)
      std::cerr << "[hlsp] parse error: " << e.what() << "\n";
    }
  }
}

void LspServer::dispatch(const ValuePtr& msg) {
  if (!msg || !msg->is_object()) return;

  auto id_val = msg->get("id");
  auto method_val = msg->get("method");
  auto params_val = msg->get("params");

  if (method_val->is_null()) return;
  std::string method = method_val->as_string();

  // Notifications (no id)
  if (id_val->is_null()) {
    if (method == "initialized")              handle_initialized(params_val);
    else if (method == "textDocument/didOpen")   handle_did_open(params_val);
    else if (method == "textDocument/didChange") handle_did_change(params_val);
    else if (method == "textDocument/didClose")  handle_did_close(params_val);
    else if (method == "$/cancelRequest") { /* ignore */ }
    return;
  }

  // Requests
  ValuePtr result;
  bool error = false;
  std::string error_msg;
  int error_code = 0;

  try {
    if (method == "initialize") {
      result = handle_initialize(params_val);
    } else if (method == "shutdown") {
      result = handle_shutdown(params_val);
    } else if (method == "textDocument/completion") {
      result = handle_completion(params_val);
    } else if (method == "textDocument/hover") {
      result = handle_hover(params_val);
    } else if (method == "textDocument/definition") {
      result = handle_definition(params_val);
    } else if (method == "textDocument/references") {
      result = handle_references(params_val);
    } else if (method == "textDocument/rename") {
      result = handle_rename(params_val);
    } else if (method == "textDocument/documentSymbol") {
      result = handle_document_symbols(params_val);
    } else if (method == "textDocument/formatting") {
      result = handle_formatting(params_val);
    } else {
      // Unknown request — return null
      result = null_val();
    }
  } catch (const std::exception& e) {
    error = true;
    error_msg = e.what();
    error_code = -32603;  // Internal error
  }

  ValuePtr response;
  if (error) {
    response = make_error_response(id_val, error_code, error_msg);
  } else {
    response = make_response(id_val, result);
  }

  write_message(serialize(response));
}

// ── Message builders ────────────────────────────────────────────────────────

ValuePtr LspServer::make_response(const ValuePtr& id, const ValuePtr& result) {
  Object r;
  r["jsonrpc"] = str_val("2.0");
  r["id"] = id ? id : null_val();
  r["result"] = result ? result : null_val();
  return obj_val(r);
}

ValuePtr LspServer::make_error_response(const ValuePtr& id, int code,
                                         const std::string& msg) {
  Object r;
  r["jsonrpc"] = str_val("2.0");
  r["id"] = id ? id : null_val();
  Object err;
  err["code"] = int_val(code);
  err["message"] = str_val(msg);
  r["error"] = obj_val(err);
  return obj_val(r);
}

void LspServer::send_notification(const std::string& method,
                                   const ValuePtr& params) {
  Object msg;
  msg["jsonrpc"] = str_val("2.0");
  msg["method"] = str_val(method);
  msg["params"] = params;
  write_message(serialize(obj_val(msg)));
}

// ── Handlers ───────────────────────────────────────────────────────────────

ValuePtr LspServer::handle_initialize(const ValuePtr& params) {
  initialized_ = true;

  Object text_doc_sync;
  text_doc_sync["openClose"] = bool_val(true);
  text_doc_sync["change"] = int_val(1);  // Full sync

  Object completion_provider;
  Object trigger_chars;
  Array triggers;
  triggers.push_back(str_val("."));
  triggers.push_back(str_val(":"));
  completion_provider["triggerCharacters"] = arr_val(triggers);
  completion_provider["resolveProvider"] = bool_val(false);

  Object capabilities;
  capabilities["textDocumentSync"] = obj_val(text_doc_sync);
  capabilities["completionProvider"] = obj_val(completion_provider);
  capabilities["hoverProvider"] = bool_val(true);
  capabilities["definitionProvider"] = bool_val(true);
  capabilities["referencesProvider"] = bool_val(true);
  capabilities["renameProvider"] = bool_val(true);
  capabilities["documentSymbolProvider"] = bool_val(true);
  capabilities["documentFormattingProvider"] = bool_val(false);

  Object server_info;
  server_info["name"] = str_val("hlsp");
  server_info["version"] = str_val("0.1.0");

  Object result;
  result["capabilities"] = obj_val(capabilities);
  result["serverInfo"] = obj_val(server_info);
  return obj_val(result);
}

void LspServer::handle_initialized(const ValuePtr& params) {
  // Nothing to do
}

ValuePtr LspServer::handle_shutdown(const ValuePtr& params) {
  shutdown_ = true;
  return null_val();
}

void LspServer::handle_did_open(const ValuePtr& params) {
  auto text_doc = params->get("textDocument");
  std::string uri  = text_doc->get("uri")->as_string();
  std::string text = text_doc->get("text")->as_string();
  int version = static_cast<int>(text_doc->get("version")->as_number());

  docs_[uri] = {uri, text, version};
  publish_diagnostics(uri, text);
}

void LspServer::handle_did_change(const ValuePtr& params) {
  auto text_doc = params->get("textDocument");
  std::string uri = text_doc->get("uri")->as_string();
  int version = static_cast<int>(text_doc->get("version")->as_number());

  auto& changes = params->get("contentChanges")->as_array();
  if (!changes.empty() && changes.back()) {
    std::string text = changes.back()->get("text")->as_string();
    docs_[uri] = {uri, text, version};
    publish_diagnostics(uri, text);
  }
}

void LspServer::handle_did_close(const ValuePtr& params) {
  auto text_doc = params->get("textDocument");
  std::string uri = text_doc->get("uri")->as_string();
  docs_.erase(uri);
  // Clear diagnostics
  Array empty_diags;
  Object p;
  p["uri"] = str_val(uri);
  p["diagnostics"] = arr_val(empty_diags);
  send_notification("textDocument/publishDiagnostics", obj_val(p));
}

std::string LspServer::get_text(const std::string& uri) const {
  auto it = docs_.find(uri);
  if (it != docs_.end()) return it->second.text;
  return "";
}

void LspServer::publish_diagnostics(const std::string& uri,
                                     const std::string& text) {
  DiagEngine diag(false);
  Lexer lexer(uri, text, diag);
  auto tokens = lexer.tokenize();

  Array diagnostics;

  if (!diag.has_errors()) {
    Parser parser(std::move(tokens), diag, lexer.lines());
    auto program = parser.parse(uri);

    if (!diag.has_errors()) {
      Sema sema(diag);
      sema.analyze(*program);
    }
  }

  // Convert diagnostics to LSP format
  for (auto& d : diag.diags()) {
    Object diag_obj;
    // Range
    int line = d.loc.is_valid() ? static_cast<int>(d.loc.line) - 1 : 0;
    int col  = d.loc.is_valid() ? static_cast<int>(d.loc.col)  - 1 : 0;
    Object start_pos, end_pos;
    start_pos["line"] = int_val(line);
    start_pos["character"] = int_val(col);
    end_pos["line"] = int_val(line);
    end_pos["character"] = int_val(col + 1);
    Object range;
    range["start"] = obj_val(start_pos);
    range["end"]   = obj_val(end_pos);
    diag_obj["range"] = obj_val(range);

    // Severity: 1=error, 2=warning, 3=info, 4=hint
    int severity = (d.level == DiagLevel::kError)   ? 1
                 : (d.level == DiagLevel::kWarning)  ? 2 : 3;
    diag_obj["severity"] = int_val(severity);
    diag_obj["message"] = str_val(d.message);
    diag_obj["source"] = str_val("hlsp");
    diagnostics.push_back(obj_val(diag_obj));
  }

  Object p;
  p["uri"] = str_val(uri);
  p["diagnostics"] = arr_val(diagnostics);
  send_notification("textDocument/publishDiagnostics", obj_val(p));
}

// ── Completion ──────────────────────────────────────────────────────────────

ValuePtr LspServer::handle_completion(const ValuePtr& params) {
  // Return keyword completions and built-in types
  static const std::vector<std::string> kKeywords = {
    "import", "fun", "val", "var", "const", "class", "interface",
    "extends", "impl", "template", "enum", "if", "else", "for",
    "while", "do", "loop", "break", "continue", "return", "try",
    "catch", "throw", "this", "super", "private", "public", "protected",
    "true", "false", "new",
  };
  static const std::vector<std::string> kTypes = {
    "Int", "UInt", "Long", "ULong", "Bool", "Float", "Double",
    "Char", "String", "Byte", "Short", "Void",
    "Vector", "Array", "Map", "Set", "Pair",
  };
  static const std::vector<std::string> kBuiltins = {
    "print", "println", "sort",
  };

  Array items;
  auto add_item = [&](const std::string& label, int kind) {
    // kind: 1=text, 14=keyword, 7=class, 3=function
    Object item;
    item["label"] = str_val(label);
    item["kind"] = int_val(kind);
    items.push_back(obj_val(item));
  };

  for (auto& kw : kKeywords) add_item(kw, 14);
  for (auto& t  : kTypes)    add_item(t, 7);
  for (auto& b  : kBuiltins) add_item(b, 3);

  Object result;
  result["isIncomplete"] = bool_val(false);
  result["items"] = arr_val(items);
  return obj_val(result);
}

// ── Hover ───────────────────────────────────────────────────────────────────

ValuePtr LspServer::handle_hover(const ValuePtr& params) {
  // Simplified: return type info for known identifiers
  auto text_doc = params->get("textDocument");
  auto position = params->get("position");
  std::string uri = text_doc->get("uri")->as_string();
  int line = static_cast<int>(position->get("line")->as_number());
  int col  = static_cast<int>(position->get("character")->as_number());

  std::string text = get_text(uri);
  // Find the word at position
  std::string word;
  std::vector<std::string> lines;
  {
    std::istringstream ss(text);
    std::string l;
    while (std::getline(ss, l)) lines.push_back(l);
  }
  if (line < static_cast<int>(lines.size())) {
    const std::string& src = lines[line];
    int start = col, end = col;
    while (start > 0 && (std::isalnum(src[start - 1]) || src[start - 1] == '_'))
      --start;
    while (end < static_cast<int>(src.size()) &&
           (std::isalnum(src[end]) || src[end] == '_'))
      ++end;
    word = src.substr(start, end - start);
  }

  static const std::unordered_map<std::string, std::string> kTypeHovers = {
    {"Int",    "```hke\ntype Int = int (32-bit signed integer)\n```"},
    {"Long",   "```hke\ntype Long = long long (64-bit signed integer)\n```"},
    {"Bool",   "```hke\ntype Bool = bool\n```"},
    {"Float",  "```hke\ntype Float = float (32-bit floating point)\n```"},
    {"Double", "```hke\ntype Double = double (64-bit floating point)\n```"},
    {"String", "```hke\ntype String = std::string\n```"},
    {"Char",   "```hke\ntype Char = char\n```"},
    {"print",  "```hke\nfun print(s: String)\n```\nPrint without newline"},
    {"println","```hke\nfun println(s: String = \"\")\n```\nPrint with newline"},
    {"sort",   "```hke\nfun sort(v: Vector<T>, cmp: ...)\n```\nSort a container"},
  };

  auto it = kTypeHovers.find(word);
  if (it != kTypeHovers.end()) {
    Object contents;
    contents["kind"] = str_val("markdown");
    contents["value"] = str_val(it->second);
    Object result;
    result["contents"] = obj_val(contents);
    return obj_val(result);
  }
  return null_val();
}

// ── Definition ──────────────────────────────────────────────────────────────

ValuePtr LspServer::handle_definition(const ValuePtr& params) {
  // Simplified: return empty (no cross-file support yet)
  return null_val();
}

// ── References ──────────────────────────────────────────────────────────────

ValuePtr LspServer::handle_references(const ValuePtr& params) {
  return arr_val();
}

// ── Rename ──────────────────────────────────────────────────────────────────

ValuePtr LspServer::handle_rename(const ValuePtr& params) {
  return null_val();
}

// ── Document Symbols ────────────────────────────────────────────────────────

ValuePtr LspServer::handle_document_symbols(const ValuePtr& params) {
  auto text_doc = params->get("textDocument");
  std::string uri = text_doc->get("uri")->as_string();
  std::string text = get_text(uri);

  DiagEngine diag(false);
  Lexer lexer(uri, text, diag);
  auto tokens = lexer.tokenize();
  Parser parser(std::move(tokens), diag, lexer.lines());
  auto program = parser.parse(uri);

  Array symbols;
  auto add_symbol = [&](const std::string& name, int kind, int line) {
    // SymbolKind: 5=class, 12=function, 13=variable
    Object pos;
    pos["line"] = int_val(line > 0 ? line - 1 : 0);
    pos["character"] = int_val(0);
    Object range;
    range["start"] = obj_val(pos);
    range["end"]   = obj_val(pos);
    Object sym;
    sym["name"] = str_val(name);
    sym["kind"] = int_val(kind);
    sym["location"] = obj_val(Object{{"uri", str_val(uri)}, {"range", obj_val(range)}});
    symbols.push_back(obj_val(sym));
  };

  if (program) {
    for (auto& decl : program->decls) {
      if (auto* fd = dynamic_cast<const FunDecl*>(decl.get())) {
        add_symbol(fd->name, 12, fd->loc.line);
      } else if (auto* cd = dynamic_cast<const ClassDecl*>(decl.get())) {
        add_symbol(cd->name, 5, cd->loc.line);
      } else if (auto* id = dynamic_cast<const InterfaceDecl*>(decl.get())) {
        add_symbol(id->name, 5, id->loc.line);
      } else if (auto* ed = dynamic_cast<const EnumDecl*>(decl.get())) {
        add_symbol(ed->name, 10, ed->loc.line);
      }
    }
  }
  return arr_val(symbols);
}

// ── Formatting ──────────────────────────────────────────────────────────────

ValuePtr LspServer::handle_formatting(const ValuePtr& params) {
  return null_val();  // Not implemented yet
}

}  // namespace hke::lsp
