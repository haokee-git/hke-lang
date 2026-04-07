#include "hlsp/server.hpp"
#include "hke/lexer.hpp"
#include "hke/parser.hpp"
#include "hke/sema.hpp"
#include "hke/ast.hpp"
#include "common/diag.hpp"
#include <iostream>
#include <sstream>
#include <string>
#include <algorithm>
#include <cctype>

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
  Array triggers;
  triggers.push_back(str_val("."));
  triggers.push_back(str_val(":"));
  completion_provider["triggerCharacters"] = arr_val(triggers);
  completion_provider["resolveProvider"] = bool_val(false);

  Object rename_opts;
  rename_opts["prepareProvider"] = bool_val(false);

  Object capabilities;
  capabilities["textDocumentSync"] = obj_val(text_doc_sync);
  capabilities["completionProvider"] = obj_val(completion_provider);
  capabilities["hoverProvider"] = bool_val(true);
  capabilities["definitionProvider"] = bool_val(true);
  capabilities["referencesProvider"] = bool_val(true);
  capabilities["renameProvider"] = obj_val(rename_opts);
  capabilities["documentSymbolProvider"] = bool_val(true);
  capabilities["documentFormattingProvider"] = bool_val(true);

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

// ── Symbol helpers ──────────────────────────────────────────────────────────

std::vector<std::string> LspServer::split_lines(const std::string& text) {
  std::vector<std::string> lines;
  std::istringstream ss(text);
  std::string line;
  while (std::getline(ss, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    lines.push_back(line);
  }
  return lines;
}

static bool is_ident_char(char c) {
  return std::isalnum((unsigned char)c) || c == '_';
}

std::string LspServer::word_at(const std::vector<std::string>& lines,
                                int line0, int col0) {
  if (line0 < 0 || line0 >= (int)lines.size()) return "";
  const std::string& src = lines[line0];
  if (col0 < 0 || col0 >= (int)src.size()) return "";
  if (!is_ident_char(src[col0])) return "";
  int start = col0, end = col0;
  while (start > 0 && is_ident_char(src[start - 1])) --start;
  while (end < (int)src.size() && is_ident_char(src[end])) ++end;
  return src.substr(start, end - start);
}

std::vector<std::pair<int,int>> LspServer::find_occurrences(
    const std::vector<std::string>& lines, const std::string& word) {
  std::vector<std::pair<int,int>> result;
  if (word.empty()) return result;
  for (int li = 0; li < (int)lines.size(); ++li) {
    const std::string& src = lines[li];
    size_t pos = 0;
    while ((pos = src.find(word, pos)) != std::string::npos) {
      // Word boundary check
      bool lbound = (pos == 0 || !is_ident_char(src[pos - 1]));
      bool rbound = (pos + word.size() >= src.size() ||
                     !is_ident_char(src[pos + word.size()]));
      if (lbound && rbound) {
        result.push_back({li, (int)pos});
      }
      pos += word.size();
    }
  }
  return result;
}

std::vector<SymbolInfo> LspServer::build_symbol_table(const std::string& text) {
  std::vector<SymbolInfo> symbols;
  DiagEngine diag(false);
  Lexer lexer("", text, diag);
  auto tokens = lexer.tokenize();
  Parser parser(std::move(tokens), diag, lexer.lines());
  auto program = parser.parse("");
  if (!program) return symbols;

  for (auto& decl : program->decls) {
    if (auto* fd = dynamic_cast<const FunDecl*>(decl.get())) {
      symbols.push_back({fd->name, "function",
                         (int)fd->loc.line, (int)fd->loc.col});
    } else if (auto* cd = dynamic_cast<const ClassDecl*>(decl.get())) {
      symbols.push_back({cd->name, "class",
                         (int)cd->loc.line, (int)cd->loc.col});
      for (auto& m : cd->members) {
        if (m.fun_decl) {
          symbols.push_back({m.fun_decl->name, "method",
                             (int)m.fun_decl->loc.line,
                             (int)m.fun_decl->loc.col});
        }
        if (m.var_decl) {
          for (auto& v : m.var_decl->vars) {
            symbols.push_back({v.name, "field",
                               (int)v.loc.line, (int)v.loc.col});
          }
        }
      }
    } else if (auto* id = dynamic_cast<const InterfaceDecl*>(decl.get())) {
      symbols.push_back({id->name, "interface",
                         (int)id->loc.line, (int)id->loc.col});
      for (auto& m : id->members) {
        if (m.fun_decl) {
          symbols.push_back({m.fun_decl->name, "method",
                             (int)m.fun_decl->loc.line,
                             (int)m.fun_decl->loc.col});
        }
      }
    } else if (auto* ed = dynamic_cast<const EnumDecl*>(decl.get())) {
      symbols.push_back({ed->name, "enum",
                         (int)ed->loc.line, (int)ed->loc.col});
      for (auto& v : ed->values) {
        symbols.push_back({v.name, "enumMember",
                           (int)ed->loc.line, (int)ed->loc.col});
      }
    } else if (auto* vd = dynamic_cast<const VarDecl*>(decl.get())) {
      for (auto& v : vd->vars) {
        symbols.push_back({v.name, "variable",
                           (int)v.loc.line, (int)v.loc.col});
      }
    } else if (auto* td = dynamic_cast<const TemplateDecl*>(decl.get())) {
      if (td->inner) {
        if (auto* fd2 = dynamic_cast<const FunDecl*>(td->inner.get())) {
          symbols.push_back({fd2->name, "function",
                             (int)fd2->loc.line, (int)fd2->loc.col});
        } else if (auto* cd2 = dynamic_cast<const ClassDecl*>(td->inner.get())) {
          symbols.push_back({cd2->name, "class",
                             (int)cd2->loc.line, (int)cd2->loc.col});
        }
      }
    }
  }
  return symbols;
}

ValuePtr LspServer::make_location(const std::string& uri,
                                   int line0, int col0, int end_col0) {
  Object loc;
  loc["uri"] = str_val(uri);
  loc["range"] = make_range(line0, col0, line0, end_col0);
  return obj_val(loc);
}

ValuePtr LspServer::make_range(int line0, int col0,
                                int end_line0, int end_col0) {
  Object start, end;
  start["line"] = int_val(line0);
  start["character"] = int_val(col0);
  end["line"] = int_val(end_line0);
  end["character"] = int_val(end_col0);
  Object range;
  range["start"] = obj_val(start);
  range["end"]   = obj_val(end);
  return obj_val(range);
}

// ── Completion ──────────────────────────────────────────────────────────────

ValuePtr LspServer::handle_completion(const ValuePtr& params) {
  auto text_doc = params->get("textDocument");
  auto position = params->get("position");
  std::string uri = text_doc->get("uri")->as_string();
  int line0 = static_cast<int>(position->get("line")->as_number());
  int col0  = static_cast<int>(position->get("character")->as_number());

  std::string text = get_text(uri);
  auto lines = split_lines(text);

  // Determine prefix: word being typed
  std::string prefix;
  if (line0 < (int)lines.size()) {
    const std::string& src = lines[line0];
    int start = (col0 > 0) ? col0 - 1 : 0;
    while (start > 0 && is_ident_char(src[start - 1])) --start;
    if (col0 > start) prefix = src.substr(start, col0 - start);
  }

  Array items;
  auto add_item = [&](const std::string& label, int kind,
                      const std::string& detail = "") {
    Object item;
    item["label"] = str_val(label);
    item["kind"]  = int_val(kind);
    if (!detail.empty()) item["detail"] = str_val(detail);
    items.push_back(obj_val(item));
  };

  // 14 = keyword, 7 = class, 3 = function, 6 = variable, 13 = enum
  static const std::vector<std::string> kKeywords = {
    "import", "fun", "val", "var", "const", "class", "interface",
    "extends", "impl", "template", "enum", "if", "else", "for",
    "while", "do", "loop", "break", "continue", "return", "try",
    "catch", "throw", "this", "super", "private", "public", "protected",
    "true", "false",
  };
  static const std::vector<std::string> kTypes = {
    "Int", "UInt", "Long", "ULong", "Bool", "Float", "Double",
    "Char", "String", "Byte", "Short", "Void", "Array",
  };
  static const std::vector<std::string> kBuiltins = {
    "print", "println",
  };

  for (auto& kw : kKeywords) add_item(kw, 14);
  for (auto& t  : kTypes)    add_item(t, 7, "built-in type");
  for (auto& b  : kBuiltins) add_item(b, 3, "built-in function");

  // Add symbols from the current document
  if (!text.empty()) {
    auto syms = build_symbol_table(text);
    for (auto& s : syms) {
      int kind = 3;  // function
      if (s.kind == "class" || s.kind == "interface") kind = 7;
      else if (s.kind == "enum")        kind = 13;
      else if (s.kind == "enumMember")  kind = 20;
      else if (s.kind == "variable" ||
               s.kind == "field")       kind = 6;
      else if (s.kind == "method")      kind = 2;
      add_item(s.name, kind, s.kind);
    }
  }

  Object result;
  result["isIncomplete"] = bool_val(false);
  result["items"] = arr_val(items);
  return obj_val(result);
}

// ── Hover ───────────────────────────────────────────────────────────────────

ValuePtr LspServer::handle_hover(const ValuePtr& params) {
  auto text_doc = params->get("textDocument");
  auto position = params->get("position");
  std::string uri = text_doc->get("uri")->as_string();
  int line0 = static_cast<int>(position->get("line")->as_number());
  int col0  = static_cast<int>(position->get("character")->as_number());

  std::string text = get_text(uri);
  auto lines = split_lines(text);
  std::string word = word_at(lines, line0, col0);
  if (word.empty()) return null_val();

  // Built-in type/function docs
  static const std::unordered_map<std::string, std::string> kBuiltinDocs = {
    {"Int",     "```hke\ntype Int\n```\n32-bit signed integer"},
    {"UInt",    "```hke\ntype UInt\n```\n32-bit unsigned integer"},
    {"Long",    "```hke\ntype Long\n```\n64-bit signed integer"},
    {"ULong",   "```hke\ntype ULong\n```\n64-bit unsigned integer"},
    {"Bool",    "```hke\ntype Bool\n```\nBoolean (`true` / `false`)"},
    {"Float",   "```hke\ntype Float\n```\n32-bit floating-point"},
    {"Double",  "```hke\ntype Double\n```\n64-bit floating-point"},
    {"Char",    "```hke\ntype Char\n```\nSingle character"},
    {"String",  "```hke\ntype String\n```\nUTF-8 string"},
    {"Byte",    "```hke\ntype Byte\n```\n8-bit unsigned integer"},
    {"Short",   "```hke\ntype Short\n```\n16-bit signed integer"},
    {"Void",    "```hke\ntype Void\n```\nNo value / unit type"},
    {"Array",   "```hke\ntype Array<T>\n```\nPrimitive dynamic array"},
    {"print",   "```hke\nfun print(...)\n```\nPrint to stdout (no newline)"},
    {"println", "```hke\nfun println(...)\n```\nPrint to stdout with newline"},
  };

  auto it = kBuiltinDocs.find(word);
  if (it != kBuiltinDocs.end()) {
    Object contents;
    contents["kind"]  = str_val("markdown");
    contents["value"] = str_val(it->second);
    Object result;
    result["contents"] = obj_val(contents);
    return obj_val(result);
  }

  // Look up in symbol table
  if (!text.empty()) {
    auto syms = build_symbol_table(text);
    for (auto& s : syms) {
      if (s.name == word) {
        // Reconstruct the declaration line from source for context
        std::string decl_line;
        int src_line = s.line - 1;  // 0-indexed
        if (src_line >= 0 && src_line < (int)lines.size()) {
          decl_line = lines[src_line];
          // Trim leading whitespace
          size_t first = decl_line.find_first_not_of(" \t");
          if (first != std::string::npos) decl_line = decl_line.substr(first);
        }
        std::string doc = "```hke\n" + decl_line + "\n```\n";
        doc += "*(defined at line " + std::to_string(s.line) + ")*";

        Object contents;
        contents["kind"]  = str_val("markdown");
        contents["value"] = str_val(doc);
        Object result;
        result["contents"] = obj_val(contents);
        return obj_val(result);
      }
    }
  }

  return null_val();
}

// ── Definition ──────────────────────────────────────────────────────────────

ValuePtr LspServer::handle_definition(const ValuePtr& params) {
  auto text_doc = params->get("textDocument");
  auto position = params->get("position");
  std::string uri = text_doc->get("uri")->as_string();
  int line0 = static_cast<int>(position->get("line")->as_number());
  int col0  = static_cast<int>(position->get("character")->as_number());

  std::string text = get_text(uri);
  auto lines = split_lines(text);
  std::string word = word_at(lines, line0, col0);
  if (word.empty()) return null_val();

  auto syms = build_symbol_table(text);
  for (auto& s : syms) {
    if (s.name == word) {
      int def_line0 = s.line - 1;
      int def_col0  = s.col  - 1;
      return make_location(uri, def_line0, def_col0,
                           def_col0 + (int)word.size());
    }
  }
  return null_val();
}

// ── References ──────────────────────────────────────────────────────────────

ValuePtr LspServer::handle_references(const ValuePtr& params) {
  auto text_doc = params->get("textDocument");
  auto position = params->get("position");
  std::string uri = text_doc->get("uri")->as_string();
  int line0 = static_cast<int>(position->get("line")->as_number());
  int col0  = static_cast<int>(position->get("character")->as_number());

  std::string text = get_text(uri);
  auto lines = split_lines(text);
  std::string word = word_at(lines, line0, col0);
  if (word.empty()) return arr_val();

  auto occs = find_occurrences(lines, word);
  Array locs;
  for (auto& [li, ci] : occs) {
    locs.push_back(make_location(uri, li, ci, ci + (int)word.size()));
  }
  return arr_val(locs);
}

// ── Rename ──────────────────────────────────────────────────────────────────

ValuePtr LspServer::handle_rename(const ValuePtr& params) {
  auto text_doc = params->get("textDocument");
  auto position = params->get("position");
  std::string uri = text_doc->get("uri")->as_string();
  int line0    = static_cast<int>(position->get("line")->as_number());
  int col0     = static_cast<int>(position->get("character")->as_number());
  std::string new_name = params->get("newName")->as_string();

  std::string text = get_text(uri);
  auto lines = split_lines(text);
  std::string word = word_at(lines, line0, col0);
  if (word.empty() || new_name.empty()) return null_val();

  auto occs = find_occurrences(lines, word);
  if (occs.empty()) return null_val();

  // Build TextEdit array
  Array edits;
  for (auto& [li, ci] : occs) {
    Object edit;
    edit["range"]   = make_range(li, ci, li, ci + (int)word.size());
    edit["newText"] = str_val(new_name);
    edits.push_back(obj_val(edit));
  }

  // WorkspaceEdit: { changes: { uri: [TextEdit] } }
  Object changes_map;
  changes_map[uri] = arr_val(edits);
  Object workspace_edit;
  workspace_edit["changes"] = obj_val(changes_map);
  return obj_val(workspace_edit);
}

// ── Document Symbols ────────────────────────────────────────────────────────

ValuePtr LspServer::handle_document_symbols(const ValuePtr& params) {
  auto text_doc = params->get("textDocument");
  std::string uri = text_doc->get("uri")->as_string();
  std::string text = get_text(uri);

  auto syms = build_symbol_table(text);
  // SymbolKind: 5=class, 6=method, 12=function, 13=variable, 10=enum, 22=enumMember, 11=interface
  static const std::unordered_map<std::string, int> kKindMap = {
    {"function", 12}, {"class", 5}, {"interface", 11}, {"enum", 10},
    {"enumMember", 22}, {"variable", 13}, {"field", 8}, {"method", 6},
  };

  Array symbols;
  for (auto& s : syms) {
    int kind = 13;
    auto it = kKindMap.find(s.kind);
    if (it != kKindMap.end()) kind = it->second;

    int def_line0 = s.line > 0 ? s.line - 1 : 0;
    int def_col0  = s.col  > 0 ? s.col  - 1 : 0;

    Object sym;
    sym["name"]     = str_val(s.name);
    sym["kind"]     = int_val(kind);
    sym["location"] = make_location(uri, def_line0, def_col0,
                                    def_col0 + (int)s.name.size());
    symbols.push_back(obj_val(sym));
  }
  return arr_val(symbols);
}

// ── Formatting ──────────────────────────────────────────────────────────────

ValuePtr LspServer::handle_formatting(const ValuePtr& params) {
  auto text_doc = params->get("textDocument");
  std::string uri = text_doc->get("uri")->as_string();
  std::string text = get_text(uri);
  if (text.empty()) return arr_val();

  auto lines = split_lines(text);
  int indent = 0;
  std::string formatted;
  Array edits;

  // Simple formatter: re-indent each line based on brace depth
  for (int i = 0; i < (int)lines.size(); ++i) {
    const std::string& line = lines[i];
    // Trim leading whitespace from the original
    size_t first = line.find_first_not_of(" \t");
    std::string stripped = (first == std::string::npos) ? "" : line.substr(first);

    // Dedent before closing braces
    if (!stripped.empty() && stripped[0] == '}') {
      indent = std::max(0, indent - 2);
    }

    // Build the new line
    std::string new_line = std::string(indent, ' ') + stripped;

    // Emit TextEdit if the line needs changing
    if (new_line != line) {
      Object edit;
      edit["range"]   = make_range(i, 0, i, (int)line.size());
      edit["newText"] = str_val(new_line);
      edits.push_back(obj_val(edit));
    }

    // Count braces to update indent for next line
    for (char c : stripped) {
      if (c == '{') indent += 2;
      else if (c == '}') indent = std::max(0, indent - 2);
      else if (c == '/' && &c != &stripped.back() && (&c)[1] == '/') break;
    }
  }

  return arr_val(edits);
}

}  // namespace hke::lsp
