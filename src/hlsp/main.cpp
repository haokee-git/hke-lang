#include "hlsp/server.hpp"
#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
  // hlsp communicates via stdin/stdout using the LSP protocol.
  // --version, --help, and --lib-path are provided for convenience/override.
  std::string lib_path;

  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "--version" || a == "-v") {
      std::cout << "hlsp 0.1.0\n"
                   "HKE Lang Language Server\n";
      return 0;
    }
    if (a == "--help" || a == "-h") {
      std::cout << "Usage: hlsp [--lib-path <dir>]\n"
                   "  HKE Lang LSP server (communicates via stdin/stdout)\n"
                   "  Implements Microsoft Language Server Protocol.\n"
                   "\nOptions:\n"
                   "  --lib-path <dir>   Override the HKE standard library directory\n";
      return 0;
    }
    if ((a == "--lib-path" || a == "-L") && i + 1 < argc) {
      lib_path = argv[++i];
    }
  }

  hke::lsp::LspServer server;
  if (!lib_path.empty()) {
    server.set_lib_dir(lib_path);
  }
  server.run();
  return 0;
}
