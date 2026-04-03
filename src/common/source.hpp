#pragma once
#include <cstdint>
#include <string>

namespace hke {

struct SourceLoc {
  std::string file;
  uint32_t line;   // 1-based
  uint32_t col;    // 1-based

  SourceLoc() : line(0), col(0) {}
  SourceLoc(std::string file, uint32_t line, uint32_t col)
      : file(std::move(file)), line(line), col(col) {}

  bool is_valid() const { return line != 0; }
};

struct SourceRange {
  SourceLoc begin;
  SourceLoc end;

  SourceRange() = default;
  SourceRange(SourceLoc begin, SourceLoc end)
      : begin(std::move(begin)), end(std::move(end)) {}
  explicit SourceRange(SourceLoc loc) : begin(loc), end(loc) {}
};

}  // namespace hke
