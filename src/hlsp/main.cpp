#include "hlsp/server.hpp"
#include <iostream>

int main(int argc, char* argv[]) {
  // hlsp communicates via stdin/stdout using the LSP protocol.
  // No command-line arguments are expected in normal operation.
  // --version and --help are provided for convenience.
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "--version" || a == "-v") {
      std::cout << "hlsp 0.1.0\n"
                   "HKE Lang Language Server\n";
      return 0;
    }
    if (a == "--help" || a == "-h") {
      std::cout << "Usage: hlsp\n"
                   "  HKE Lang LSP server (communicates via stdin/stdout)\n"
                   "  Implements Microsoft Language Server Protocol.\n";
      return 0;
    }
  }

  hke::lsp::LspServer server;
  server.run();
  return 0;
}
