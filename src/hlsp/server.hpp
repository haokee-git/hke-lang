#pragma once
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "hlsp/json.hpp"

namespace hke::lsp {

using json::ValuePtr;
using json::Object;
using json::Array;

// LSP request/notification handler type
using Handler = std::function<ValuePtr(const ValuePtr& params)>;
using Notifier = std::function<void(const ValuePtr& params)>;

struct DocumentState {
  std::string uri;
  std::string text;
  int version = 0;
};

// A symbol collected from an AST walk
struct SymbolInfo {
  std::string name;
  std::string kind;      // "function", "class", "interface", "enum", "variable", "method"
  int line = 0;          // 1-indexed
  int col  = 0;          // 1-indexed
  std::string type_name; // 变量/字段的声明类型（基础类名，不含泛型参数），空=未知
};

// An import declaration extracted from a document
struct ImportInfo {
  std::vector<std::string> path;
  bool star = false;
};

class LspServer {
 public:
  LspServer();

  // Main loop: read from stdin, write to stdout
  void run();

  // Explicitly set the library directory (overrides auto-detection)
  void set_lib_dir(const std::string& dir);

 private:
  bool initialized_ = false;
  bool shutdown_    = false;
  std::string lib_dir_;
  std::unordered_map<std::string, DocumentState> docs_;

  // Read one JSON-RPC message from stdin
  // Returns empty string on EOF
  std::string read_message();

  // Write a JSON-RPC response to stdout
  void write_message(const std::string& body);

  // Dispatch a message
  void dispatch(const ValuePtr& msg);

  // Handle requests (return a result)
  ValuePtr handle_initialize(const ValuePtr& params);
  ValuePtr handle_shutdown(const ValuePtr& params);
  ValuePtr handle_completion(const ValuePtr& params);
  ValuePtr handle_hover(const ValuePtr& params);
  ValuePtr handle_definition(const ValuePtr& params);
  ValuePtr handle_references(const ValuePtr& params);
  ValuePtr handle_rename(const ValuePtr& params);
  ValuePtr handle_document_symbols(const ValuePtr& params);
  ValuePtr handle_formatting(const ValuePtr& params);

  // Handle notifications (no return)
  void handle_initialized(const ValuePtr& params);
  void handle_did_open(const ValuePtr& params);
  void handle_did_change(const ValuePtr& params);
  void handle_did_close(const ValuePtr& params);

  // Send a notification to the client
  void send_notification(const std::string& method, const ValuePtr& params);

  // Publish diagnostics for a document
  void publish_diagnostics(const std::string& uri, const std::string& text);

  // Build a JSON-RPC response
  ValuePtr make_response(const ValuePtr& id, const ValuePtr& result);
  ValuePtr make_error_response(const ValuePtr& id, int code,
                               const std::string& msg);

  // Helper: get document text
  std::string get_text(const std::string& uri) const;

  // Helper: split text into lines
  static std::vector<std::string> split_lines(const std::string& text);

  // Helper: extract word at (line0, col0) (0-indexed)
  static std::string word_at(const std::vector<std::string>& lines,
                             int line0, int col0);

  // Helper: find all word-boundary occurrences of 'word' in 'text'
  // Returns (line0, col0) pairs (0-indexed)
  static std::vector<std::pair<int,int>> find_occurrences(
      const std::vector<std::string>& lines, const std::string& word);

  // Helper: build symbol table by parsing a document text
  static std::vector<SymbolInfo> build_symbol_table(const std::string& text);

  // Helper: build symbol table by reading and parsing a file on disk
  static std::vector<SymbolInfo> build_symbol_table_from_file(
      const std::string& file_path);

  // Helper: extract import declarations from a document text
  static std::vector<ImportInfo> get_import_paths(const std::string& text);

  // Helper: resolve an import path + star flag to concrete .hke file paths
  std::vector<std::string> resolve_import_files(
      const std::vector<std::string>& path, bool star) const;

  // Helper: recursively collect all reachable lib .hke files for a set of imports
  void collect_lib_files_recursive(
      const std::vector<std::string>& path, bool star,
      std::unordered_set<std::string>& visited,
      std::vector<std::string>& result) const;

  // Helper: auto-detect the HKE standard library directory
  void init_lib_dir();

  // Helper: convert a filesystem path to a file:// URI
  static std::string file_path_to_uri(const std::string& path);

  // Helper: make a Location JSON object
  static ValuePtr make_location(const std::string& uri, int line0, int col0,
                                int end_col0);

  // Helper: make a Range JSON object
  static ValuePtr make_range(int line0, int col0, int end_line0, int end_col0);
};

}  // namespace hke::lsp
