#pragma once
#include <string>
#include <vector>
#include "source.hpp"

namespace hke {

// ANSI color/style codes
namespace ansi {
constexpr const char* kReset   = "\033[0m";
constexpr const char* kBold    = "\033[1m";
constexpr const char* kDim     = "\033[2m";
constexpr const char* kUnder   = "\033[4m";
constexpr const char* kRed     = "\033[31m";
constexpr const char* kGreen   = "\033[32m";
constexpr const char* kYellow  = "\033[33m";
constexpr const char* kBlue    = "\033[34m";
constexpr const char* kMagenta = "\033[35m";
constexpr const char* kCyan    = "\033[36m";
constexpr const char* kWhite   = "\033[37m";
constexpr const char* kBoldRed     = "\033[1;31m";
constexpr const char* kBoldYellow  = "\033[1;33m";
constexpr const char* kBoldCyan    = "\033[1;36m";
constexpr const char* kBoldWhite   = "\033[1;37m";
}  // namespace ansi

enum class DiagLevel {
  kNote,
  kWarning,
  kError,
};

struct Diag {
  DiagLevel level;
  SourceLoc loc;
  std::string message;
  std::string source_line;  // The line of source code (if available)
};

class DiagEngine {
 public:
  explicit DiagEngine(bool use_color = true);

  void emit(DiagLevel level, const SourceLoc& loc, const std::string& msg,
            const std::string& source_line = "");

  void error(const SourceLoc& loc, const std::string& msg,
             const std::string& source_line = "");
  void warning(const SourceLoc& loc, const std::string& msg,
               const std::string& source_line = "");
  void note(const SourceLoc& loc, const std::string& msg,
            const std::string& source_line = "");

  // Simple error with no location
  void error(const std::string& msg);
  void warning(const std::string& msg);

  int error_count() const { return error_count_; }
  bool has_errors() const { return error_count_ > 0; }

  const std::vector<Diag>& diags() const { return diags_; }

 private:
  bool use_color_;
  int error_count_ = 0;
  int warning_count_ = 0;
  std::vector<Diag> diags_;

  const char* level_color(DiagLevel level) const;
  const char* level_label(DiagLevel level) const;
};

// Global diagnostic engine (used by compiler tools)
DiagEngine& global_diag();

}  // namespace hke
