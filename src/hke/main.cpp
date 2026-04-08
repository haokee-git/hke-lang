#include <iostream>
#include <string>
#include <vector>
#include <cstdlib>
#include "hke/compiler.hpp"
#include "common/diag.hpp"

#ifdef _WIN32
#include <io.h>
#include <windows.h>
#define F_OK 0
#define access _access
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
#else
#include <unistd.h>
#endif

static bool file_exists(const std::string& path) {
  return access(path.c_str(), F_OK) == 0;
}

static void print_version() {
  const char* bold  = "\033[1m";
  const char* cyan  = "\033[1;36m";
  const char* reset = "\033[0m";
  std::cout << bold << "hke" << reset << " " << cyan << "0.1.0" << reset
            << "\n"
            << "HKE Lang Compiler\n";
}

static void print_help(const char* prog) {
  const char* bold  = "\033[1m";
  const char* green = "\033[1;32m";
  const char* reset = "\033[0m";

  std::cout << bold << "Usage:" << reset << "\n"
            << "  " << bold << prog << reset
            << " [options] <file.hke>\n\n"
            << bold << "Options:\n" << reset
            << "  " << green << "-b, --build" << reset
            << "           Compile only, do not run\n"
            << "  " << green << "-t, --trans" << reset
            << "           Transpile to C++ only\n"
            << "  " << green << "-o, --output <file>" << reset
            << "    Set output file name\n"
            << "  " << green << "-O1, -O2, -O3" << reset
            << "         Optimization level (default: -O0)\n"
            << "  " << green << "--lib-path <dir>" << reset
            << "      Override lib/ directory for stdlib imports\n"
            << "  " << green << "-h, --help" << reset
            << "            Show this help message\n"
            << "  " << green << "-v, --version" << reset
            << "         Show version information\n\n"
            << bold << "Examples:\n" << reset
            << "  hke main.hke              Compile and run\n"
            << "  hke -b main.hke           Compile only\n"
            << "  hke -t main.hke -o out.cpp  Transpile to C++\n"
            << "  hke -b -O2 main.hke -o app  Compile with optimization\n";
}

static bool check_gcc() {
#ifdef _WIN32
  return std::system("where g++ >nul 2>&1") == 0;
#else
  return std::system("which g++ >/dev/null 2>&1") == 0;
#endif
}

static void print_status(const std::string& label, const std::string& msg) {
  const char* bold  = "\033[1m";
  const char* green = "\033[1;32m";
  const char* reset = "\033[0m";
  std::cerr << "  " << green << bold << label << reset
            << " " << msg << "\n";
}

static void enable_ansi() {
#ifdef _WIN32
  HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
  HANDLE hErr = GetStdHandle(STD_ERROR_HANDLE);
  DWORD mode = 0;
  if (GetConsoleMode(hOut, &mode))
    SetConsoleMode(hOut, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
  mode = 0;
  if (GetConsoleMode(hErr, &mode))
    SetConsoleMode(hErr, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#endif
}

int main(int argc, char* argv[]) {
  enable_ansi();

  if (argc < 2) {
    print_help(argv[0]);
    return 1;
  }

  hke::CompileOptions opts;
  bool show_help    = false;
  bool show_version = false;
  std::vector<std::string> args(argv + 1, argv + argc);

  for (size_t i = 0; i < args.size(); ++i) {
    const std::string& a = args[i];
    if (a == "-h" || a == "--help") {
      show_help = true;
    } else if (a == "-v" || a == "--version") {
      show_version = true;
    } else if (a == "-b" || a == "--build") {
      opts.build_only = true;
      opts.run_after  = false;
    } else if (a == "-t" || a == "--trans") {
      opts.trans_only = true;
      opts.run_after  = false;
    } else if (a == "-o" || a == "--output") {
      if (i + 1 < args.size()) {
        ++i;
        if (opts.trans_only) opts.trans_file  = args[i];
        else                 opts.output_file = args[i];
      } else {
        std::cerr << "error: -o requires a filename\n";
        return 1;
      }
    } else if (a == "-O1") { opts.opt_level = 1;
    } else if (a == "-O2") { opts.opt_level = 2;
    } else if (a == "-O3") { opts.opt_level = 3;
    } else if (a == "--lib-path") {
      if (i + 1 < args.size()) {
        ++i;
        opts.lib_path = args[i];
      } else {
        std::cerr << "error: --lib-path requires a directory\n";
        return 1;
      }
    } else if (a[0] != '-') {
      opts.input_file = a;
    } else {
      std::cerr << "error: unknown option '" << a << "'\n";
      return 1;
    }
  }

  if (show_help) {
    print_help(argv[0]);
    return 0;
  }
  if (show_version) {
    print_version();
    return 0;
  }
  if (opts.input_file.empty()) {
    std::cerr << "\033[1;31merror\033[0m: no input file specified\n";
    std::cerr << "Run '" << argv[0] << " --help' for usage information.\n";
    return 1;
  }

  if (!file_exists(opts.input_file)) {
    std::cerr << "\033[1;31merror\033[0m: file not found: "
              << opts.input_file << "\n";
    return 1;
  }

  if (!opts.trans_only && !check_gcc()) {
    std::cerr << "\033[1;31merror\033[0m: g++ not found in PATH. "
                 "Please install GCC (MinGW64 on Windows) and ensure it "
                 "is in your PATH.\n";
    return 1;
  }

  hke::DiagEngine diag(true);
  hke::Compiler compiler(diag);

  // Auto-detect lib/ directory
  {
    auto try_lib_dir = [&](const std::string& candidate) -> bool {
      std::string test = candidate;
      if (!test.empty() && test.back() != '/' && test.back() != '\\') test += '/';
      return file_exists(test + "io.hke") || file_exists(test + "vector.hke");
    };

    std::string lib_dir;
    const char* env_lib = std::getenv("HKE_LIB_DIR");
    if (env_lib && try_lib_dir(env_lib)) {
      lib_dir = env_lib;
    } else if (try_lib_dir("lib")) {
      lib_dir = "lib";
    } else {
#ifdef _WIN32
      char exe_buf[MAX_PATH];
      DWORD len = GetModuleFileNameA(NULL, exe_buf, MAX_PATH);
      if (len > 0) {
        std::string exe_path(exe_buf, len);
        size_t slash = exe_path.find_last_of("/\\");
        if (slash != std::string::npos) {
          std::string exe_dir = exe_path.substr(0, slash);
          std::string candidate = exe_dir + "/../lib";
          if (try_lib_dir(candidate)) lib_dir = candidate;
          if (lib_dir.empty()) {
            candidate = exe_dir + "/lib";
            if (try_lib_dir(candidate)) lib_dir = candidate;
          }
        }
      }
#endif
    }
    if (!lib_dir.empty()) {
      compiler.set_lib_dir(lib_dir);
    }
  }

  // --lib-path flag overrides auto-detected lib directory
  if (!opts.lib_path.empty()) {
    compiler.set_lib_dir(opts.lib_path);
  }

  std::cerr << "\n";
  print_status("Compiling", opts.input_file);
  std::string cpp_file = compiler.transpile(opts);

  if (diag.has_errors()) {
    int n = diag.error_count();
    std::cerr << "\n\033[1;31merror\033[0m: aborting due to "
              << n << " error" << (n == 1 ? "" : "s") << "\n";
    return 1;
  }

  if (opts.trans_only) {
    print_status("Generated", cpp_file);
    return 0;
  }

  if (opts.output_file.empty()) {
    opts.output_file = hke::Compiler::default_output_name();
  }

  print_status("Linking  ", opts.output_file);
  bool ok = compiler.compile_cpp(cpp_file, opts.output_file, opts.opt_level);

  std::remove(cpp_file.c_str());

  if (!ok) {
    std::cerr << "\n\033[1;31merror\033[0m: compilation failed\n";
    return 1;
  }

  print_status("Finished ", opts.output_file);

  if (opts.run_after && !opts.build_only) {
    std::cerr << "\n";
    int exit_code = compiler.run_binary(opts.output_file);
    std::cerr << "\n\033[2mProcess exited with code " << exit_code
              << "\033[0m\n";
    return exit_code;
  }

  return 0;
}
