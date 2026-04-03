#pragma once
#include <memory>
#include <string>
#include "hke/ast.hpp"
#include "common/diag.hpp"

namespace hke {

struct CompileOptions {
  std::string input_file;
  std::string output_file;   // binary output
  std::string trans_file;    // transpile-only output (.cpp)
  int opt_level = 0;         // 0, 1, 2, 3
  bool build_only = false;   // don't run after build
  bool trans_only = false;   // only emit C++
  bool run_after  = true;    // run after successful build
};

class Compiler {
 public:
  explicit Compiler(DiagEngine& diag);

  // Full pipeline: source → parse → sema → codegen → C++ file
  // Returns the path to the generated .cpp file, or empty on error.
  std::string transpile(const CompileOptions& opts);

  // Invoke GCC to compile the .cpp file to binary.
  // Returns true on success.
  bool compile_cpp(const std::string& cpp_file,
                   const std::string& out_file,
                   int opt_level);

  // Run a binary. Returns exit code.
  int run_binary(const std::string& binary_path);

  // Determine a default output filename (a.out, b.out, ...).
  static std::string default_output_name();

 private:
  DiagEngine& diag_;

  std::string read_file(const std::string& path);
};

}  // namespace hke
