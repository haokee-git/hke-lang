#pragma once
#include <functional>
#include <string>
#include <unordered_map>
#include "hlsp/json.hpp"

namespace hke::lsp {

using json::ValuePtr;
using json::Object;

// LSP request/notification handler type
using Handler = std::function<ValuePtr(const ValuePtr& params)>;
using Notifier = std::function<void(const ValuePtr& params)>;

struct DocumentState {
  std::string uri;
  std::string text;
  int version = 0;
};

class LspServer {
 public:
  LspServer();

  // Main loop: read from stdin, write to stdout
  void run();

 private:
  bool initialized_ = false;
  bool shutdown_    = false;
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
};

}  // namespace hke::lsp
