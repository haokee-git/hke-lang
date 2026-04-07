#include "common/diag.hpp"
#include <iostream>
#include <sstream>

namespace hke {

DiagEngine::DiagEngine(bool use_color) : use_color_(use_color) {}

const char* DiagEngine::level_color(DiagLevel level) const {
  if (!use_color_) return "";
  switch (level) {
    case DiagLevel::kError:   return ansi::kBoldRed;
    case DiagLevel::kWarning: return ansi::kBoldYellow;
    case DiagLevel::kNote:    return ansi::kBoldCyan;
  }
  return "";
}

const char* DiagEngine::level_label(DiagLevel level) const {
  switch (level) {
    case DiagLevel::kError:   return "error";
    case DiagLevel::kWarning: return "warning";
    case DiagLevel::kNote:    return "note";
  }
  return "unknown";
}

void DiagEngine::emit(DiagLevel level, const SourceLoc& loc,
                      const std::string& msg,
                      const std::string& source_line) {
  diags_.push_back({level, loc, msg, source_line});
  if (level == DiagLevel::kError) error_count_++;
  if (level == DiagLevel::kWarning) warning_count_++;

  const char* reset = use_color_ ? ansi::kReset : "";
  const char* bold  = use_color_ ? ansi::kBold  : "";
  const char* lc    = level_color(level);
  const char* dim   = use_color_ ? ansi::kDim : ""; (void)dim;
  const char* blue  = use_color_ ? ansi::kBoldCyan : "";

  // Location prefix: "file:line:col: "
  if (loc.is_valid()) {
    std::cerr << bold << loc.file << ":" << loc.line << ":" << loc.col
              << reset << ": ";
  }

  // Level label
  std::cerr << lc << bold << level_label(level) << reset
            << bold << ": " << msg << reset << "\n";

  // Source line with caret
  if (!source_line.empty() && loc.is_valid()) {
    // Line number gutter
    std::string line_str = std::to_string(loc.line);
    std::string gutter(line_str.size() + 1, ' ');

    std::cerr << blue << " " << line_str << " | " << reset
              << source_line << "\n";

    // Caret indicator
    uint32_t col = loc.col > 0 ? loc.col - 1 : 0;
    std::string caret_line(gutter.size() + 3 + col, ' ');
    std::cerr << blue << gutter << " | " << reset
              << lc << std::string(col, ' ') << "^" << reset << "\n";
  }
}

void DiagEngine::error(const SourceLoc& loc, const std::string& msg,
                       const std::string& source_line) {
  emit(DiagLevel::kError, loc, msg, source_line);
}

void DiagEngine::warning(const SourceLoc& loc, const std::string& msg,
                         const std::string& source_line) {
  emit(DiagLevel::kWarning, loc, msg, source_line);
}

void DiagEngine::note(const SourceLoc& loc, const std::string& msg,
                      const std::string& source_line) {
  emit(DiagLevel::kNote, loc, msg, source_line);
}

void DiagEngine::error(const std::string& msg) {
  diags_.push_back({DiagLevel::kError, {}, msg, ""});
  error_count_++;

  const char* reset = use_color_ ? ansi::kReset : "";
  const char* bold  = use_color_ ? ansi::kBold  : "";
  const char* lc    = level_color(DiagLevel::kError);

  std::cerr << lc << bold << "error" << reset << bold << ": " << msg
            << reset << "\n";
}

void DiagEngine::warning(const std::string& msg) {
  diags_.push_back({DiagLevel::kWarning, {}, msg, ""});
  warning_count_++;

  const char* reset = use_color_ ? ansi::kReset : "";
  const char* bold  = use_color_ ? ansi::kBold  : "";
  const char* lc    = level_color(DiagLevel::kWarning);

  std::cerr << lc << bold << "warning" << reset << bold << ": " << msg
            << reset << "\n";
}

static DiagEngine g_diag{};

DiagEngine& global_diag() { return g_diag; }

}  // namespace hke
