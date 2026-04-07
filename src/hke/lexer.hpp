#pragma once
#include <string>
#include <vector>
#include "hke/token.hpp"
#include "common/diag.hpp"

namespace hke {

class Lexer {
 public:
  Lexer(std::string filename, std::string source, DiagEngine& diag);

  // Tokenize the full source. Returns all tokens including EOF.
  std::vector<Token> tokenize();

  // Return the source lines (for diagnostic context)
  const std::vector<std::string>& lines() const { return lines_; }

 private:
  std::string filename_;
  std::string src_;
  size_t pos_ = 0;
  uint32_t line_ = 1;
  uint32_t col_ = 1;
  DiagEngine& diag_;
  std::vector<std::string> lines_;

  // Character access
  char peek(size_t offset = 0) const;
  char advance();
  bool at_end() const;
  bool match(char c);

  // Location
  SourceLoc loc() const;                

  // Skip whitespace and comments
  void skip_whitespace_and_comments();

  // Lexing helpers
  Token lex_number(SourceLoc start);
  Token lex_string(SourceLoc start);
  Token lex_char(SourceLoc start);
  Token lex_ident_or_keyword(SourceLoc start);
  Token lex_operator(SourceLoc start);

  // String interpolation parsing
  std::vector<StringSegment> parse_string_interpolation(const std::string& s);

  // Split source into lines for diagnostic display
  void build_line_table();
};

}  // namespace hke
