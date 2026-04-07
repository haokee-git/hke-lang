#include "hke/compiler.hpp"
#include "hke/lexer.hpp"
#include "hke/parser.hpp"
#include "hke/sema.hpp"
#include "hke/codegen.hpp"
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <cstdio>
#include <iostream>

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#define F_OK 0
#define access _access
#else
#include <unistd.h>
#endif

namespace hke {

Compiler::Compiler(DiagEngine& diag) : diag_(diag) {}

std::string Compiler::read_file(const std::string& path) {
  std::ifstream f(path);
  if (!f.is_open()) {
    diag_.error("cannot open file: " + path);
    return "";
  }
  std::ostringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

// Get the stem (filename without extension) from a path string
static std::string path_stem(const std::string& path) {
  size_t slash = path.find_last_of("/\\");
  std::string name = (slash == std::string::npos) ? path : path.substr(slash + 1);
  size_t dot = name.rfind('.');
  if (dot == std::string::npos) return name;
  return name.substr(0, dot);
}

// Get the system temp directory
static std::string temp_dir() {
#ifdef _WIN32
  char buf[MAX_PATH];
  DWORD len = GetTempPathA(MAX_PATH, buf);
  if (len > 0) return std::string(buf);
  return "C:\\Windows\\Temp\\";
#else
  const char* tmp = getenv("TMPDIR");
  if (tmp) return std::string(tmp);
  return "/tmp/";
#endif
}

// Check if a file exists
static bool file_exists(const std::string& path) {
  return access(path.c_str(), F_OK) == 0;
}

std::string Compiler::transpile(const CompileOptions& opts) {
  std::string source = read_file(opts.input_file);
  if (source.empty() && diag_.has_errors()) return "";

  // Lex
  Lexer lexer(opts.input_file, source, diag_);
  auto tokens = lexer.tokenize();
  if (diag_.has_errors()) return "";

  // Parse
  Parser parser(std::move(tokens), diag_, lexer.lines());
  auto program = parser.parse(opts.input_file);
  if (diag_.has_errors()) return "";

  // Semantic analysis
  Sema sema(diag_, lexer.lines());
  sema.analyze(*program);
  // Don't bail on warnings from sema — continue to codegen

  // Determine output .cpp path
  std::string cpp_path;
  if (opts.trans_only && !opts.trans_file.empty()) {
    cpp_path = opts.trans_file;
  } else {
    std::string stem = path_stem(opts.input_file);
    std::string dir  = temp_dir();
    // Ensure trailing separator
    if (!dir.empty() && dir.back() != '/' && dir.back() != '\\')
      dir += '/';
    cpp_path = dir + stem + "_hke_gen.cpp";
  }

  // Codegen
  std::ofstream out(cpp_path);
  if (!out.is_open()) {
    diag_.error("cannot write output file: " + cpp_path);
    return "";
  }
  CodeGen cg(out, diag_);
  cg.generate(*program);
  out.close();

  return cpp_path;
}

bool Compiler::compile_cpp(const std::string& cpp_file,
                            const std::string& out_file,
                            int opt_level) {
  // Force English diagnostics from g++ regardless of system locale.
#ifdef _WIN32
  SetEnvironmentVariableA("LC_ALL", "C");
  SetEnvironmentVariableA("LANG",   "en_US.UTF-8");
#endif
  std::string opt_flag = "-O" + std::to_string(opt_level);
  std::string cmd = "g++ -std=c++17 " + opt_flag +
                    " \"" + cpp_file + "\" -o \"" + out_file + "\"";
#ifndef _WIN32
  cmd = "LC_ALL=C " + cmd;
#endif
  int ret = std::system(cmd.c_str());
  return ret == 0;
}

int Compiler::run_binary(const std::string& binary_path) {
  // On Windows, cmd.exe does not search the current directory unless it
  // has a path prefix. Prepend .\ to relative paths.
  std::string path = binary_path;
#ifdef _WIN32
  bool is_abs = (!path.empty() && (path[0] == '/' || path[0] == '\\' ||
                 (path.size() >= 2 && path[1] == ':')));
  if (!is_abs) path = ".\\" + path;
#endif
  return std::system(("\"" + path + "\"").c_str());
}

std::string Compiler::default_output_name() {
  // Try a.out through z.out, then aa.out, etc.
  for (char c = 'a'; c <= 'z'; ++c) {
    std::string name = std::string(1, c) + ".out";
    if (!file_exists(name)) return name;
  }
  for (char c1 = 'a'; c1 <= 'z'; ++c1) {
    for (char c2 = 'a'; c2 <= 'z'; ++c2) {
      std::string name = std::string(1, c1) + std::string(1, c2) + ".out";
      if (!file_exists(name)) return name;
    }
  }
  return "out.exe";
}

}  // namespace hke
