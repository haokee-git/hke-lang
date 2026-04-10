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
#include <algorithm>

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#define F_OK 0
#define access _access
#else
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#endif

// Platform helpers to replace std::filesystem (incompatible with GCC 8.1.0)

static bool hke_is_dir(const std::string& path) {
#ifdef _WIN32
  DWORD attr = GetFileAttributesA(path.c_str());
  return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
#else
  struct stat st;
  return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

// Returns sorted list of .hke filenames (without extension) in a directory.
static std::vector<std::string> hke_list_stems(const std::string& dir) {
  std::vector<std::string> stems;
#ifdef _WIN32
  std::string pattern = dir + "\\*.hke";
  WIN32_FIND_DATAA fd;
  HANDLE h = FindFirstFileA(pattern.c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return stems;
  do {
    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
      std::string name = fd.cFileName;
      if (name.size() >= 4 && name.substr(name.size() - 4) == ".hke") {
        stems.push_back(name.substr(0, name.size() - 4));
      }
    }
  } while (FindNextFileA(h, &fd));
  FindClose(h);
#else
  DIR* d = opendir(dir.c_str());
  if (!d) return stems;
  struct dirent* ent;
  while ((ent = readdir(d)) != nullptr) {
    std::string name = ent->d_name;
    if (name.size() >= 4 && name.substr(name.size() - 4) == ".hke") {
      stems.push_back(name.substr(0, name.size() - 4));
    }
  }
  closedir(d);
#endif
  std::sort(stems.begin(), stems.end());
  return stems;
}

namespace hke {

Compiler::Compiler(DiagEngine& diag) : diag_(diag) {}

void Compiler::set_lib_dir(const std::string& dir) {
  lib_dir_ = dir;
}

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

std::string Compiler::try_compile_lib_import(
    const std::vector<std::string>& path, bool star) {
  if (lib_dir_.empty()) return "";

  // Build the directory/file path from the import path segments
  std::string base = lib_dir_;
  if (!base.empty() && base.back() != '/' && base.back() != '\\')
    base += '/';
  for (size_t i = 0; i < path.size(); ++i) {
    if (i > 0) base += '/';
    base += path[i];
  }

  // Wildcard import: import pkg.*  — compile all .hke files in the directory
  if (star) {
    std::string result;
    if (!hke_is_dir(base)) return "";
    // Sort entries for deterministic order
    auto stems = hke_list_stems(base);
    for (auto& stem : stems) {
      auto sub_path = path;
      sub_path.push_back(stem);
      result += try_compile_lib_import(sub_path, false);
    }
    return result;
  }

  std::string fpath = base + ".hke";
  // Build a key from the path segments
  std::string key;
  for (size_t i = 0; i < path.size(); ++i) {
    if (i > 0) key += ".";
    key += path[i];
  }

  if (!file_exists(fpath)) return "";
  if (compiled_lib_imports_.count(key)) return "";  // already done
  compiled_lib_imports_.insert(key);

  std::string source = read_file(fpath);
  if (source.empty()) return "";

  DiagEngine lib_diag(false);  // suppress errors for lib files
  Lexer lexer(fpath, source, lib_diag);
  auto tokens = lexer.tokenize();
  if (lib_diag.has_errors()) return "";

  Parser parser(std::move(tokens), lib_diag, lexer.lines());
  auto prog = parser.parse(fpath);
  if (!prog || lib_diag.has_errors()) return "";

  // Recursively process imports inside the lib file
  std::string nested;
  for (auto& decl : prog->decls) {
    if (auto* imp = dynamic_cast<ImportDecl*>(decl.get())) {
      nested += try_compile_lib_import(imp->path, imp->star);
    }
  }

  // Generate C++ (lib_mode = true: no preamble/includes)
  std::ostringstream oss;
  CodeGen cg(oss, lib_diag);
  cg.set_lib_mode(true);
  cg.generate(*prog);

  return nested + oss.str();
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
  Sema sema(diag_, lexer.lines(), lib_dir_);
  sema.analyze(*program);
  if (diag_.has_errors()) return "";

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

  // Collect inlined C++ from lib/ imports
  // io.hke 作为隐式 prelude 优先插入（stdout/stderr 全局对象需先定义）
  std::string lib_inline;
  if (!lib_dir_.empty()) {
    lib_inline = try_compile_lib_import({"io"}, false);
    for (auto& decl : program->decls) {
      if (auto* imp = dynamic_cast<const ImportDecl*>(decl.get())) {
        lib_inline += try_compile_lib_import(imp->path, imp->star);
      }
    }
  }

  // Codegen
  std::ofstream out(cpp_path);
  if (!out.is_open()) {
    diag_.error("cannot write output file: " + cpp_path);
    return "";
  }
  CodeGen cg(out, diag_);
  cg.set_extra_preamble(lib_inline);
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
