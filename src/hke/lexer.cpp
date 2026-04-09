#include "hke/lexer.hpp"
#include <cctype>
#include <stdexcept>
#include <unordered_map>

namespace hke {

// ── Keyword table ──────────────────────────────────────────────────────────

static const std::unordered_map<std::string, TokenKind> kKeywords = {
  {"import",    TokenKind::kImport},
  {"fun",       TokenKind::kFun},
  {"val",       TokenKind::kVal},
  {"var",       TokenKind::kVar},
  {"const",     TokenKind::kConst},
  {"class",     TokenKind::kClass},
  {"interface", TokenKind::kInterface},
  {"extends",   TokenKind::kExtends},
  {"impl",      TokenKind::kImpl},
  {"template",  TokenKind::kTemplate},
  {"enum",      TokenKind::kEnum},
  {"if",        TokenKind::kIf},
  {"else",      TokenKind::kElse},
  {"for",       TokenKind::kFor},
  {"while",     TokenKind::kWhile},
  {"do",        TokenKind::kDo},
  {"loop",      TokenKind::kLoop},
  {"break",     TokenKind::kBreak},
  {"continue",  TokenKind::kContinue},
  {"return",    TokenKind::kReturn},
  {"try",       TokenKind::kTry},
  {"catch",     TokenKind::kCatch},
  {"throw",     TokenKind::kThrow},
  {"this",      TokenKind::kThis},
  {"super",     TokenKind::kSuper},
  {"private",   TokenKind::kPrivate},
  {"public",    TokenKind::kPublic},
  {"protected", TokenKind::kProtected},
  {"operator",  TokenKind::kOperator},
  {"true",      TokenKind::kTrue},
  {"false",     TokenKind::kFalse},
  {"new",       TokenKind::kNew},
};

// ── Token kind names ──────────────────────────────────────────────────────

const char* token_kind_name(TokenKind k) {
  switch (k) {
    case TokenKind::kEof:         return "<eof>";
    case TokenKind::kIntLit:      return "integer literal";
    case TokenKind::kFloatLit:    return "float literal";
    case TokenKind::kDoubleLit:   return "double literal";
    case TokenKind::kStringLit:   return "string literal";
    case TokenKind::kCharLit:     return "char literal";
    case TokenKind::kIdent:       return "identifier";
    case TokenKind::kImport:      return "'import'";
    case TokenKind::kFun:         return "'fun'";
    case TokenKind::kVal:         return "'val'";
    case TokenKind::kVar:         return "'var'";
    case TokenKind::kConst:       return "'const'";
    case TokenKind::kClass:       return "'class'";
    case TokenKind::kInterface:   return "'interface'";
    case TokenKind::kExtends:     return "'extends'";
    case TokenKind::kImpl:        return "'impl'";
    case TokenKind::kTemplate:    return "'template'";
    case TokenKind::kEnum:        return "'enum'";
    case TokenKind::kIf:          return "'if'";
    case TokenKind::kElse:        return "'else'";
    case TokenKind::kFor:         return "'for'";
    case TokenKind::kWhile:       return "'while'";
    case TokenKind::kDo:          return "'do'";
    case TokenKind::kLoop:        return "'loop'";
    case TokenKind::kBreak:       return "'break'";
    case TokenKind::kContinue:    return "'continue'";
    case TokenKind::kReturn:      return "'return'";
    case TokenKind::kTry:         return "'try'";
    case TokenKind::kCatch:       return "'catch'";
    case TokenKind::kThrow:       return "'throw'";
    case TokenKind::kThis:        return "'this'";
    case TokenKind::kSuper:       return "'super'";
    case TokenKind::kPrivate:     return "'private'";
    case TokenKind::kPublic:      return "'public'";
    case TokenKind::kProtected:   return "'protected'";
    case TokenKind::kOperator:    return "'operator'";
    case TokenKind::kTrue:        return "'true'";
    case TokenKind::kFalse:       return "'false'";
    case TokenKind::kNew:         return "'new'";
    case TokenKind::kPlus:        return "'+'";
    case TokenKind::kMinus:       return "'-'";
    case TokenKind::kStar:        return "'*'";
    case TokenKind::kSlash:       return "'/'";
    case TokenKind::kPercent:     return "'%'";
    case TokenKind::kAmp:         return "'&'";
    case TokenKind::kPipe:        return "'|'";
    case TokenKind::kCaret:       return "'^'";
    case TokenKind::kTilde:       return "'~'";
    case TokenKind::kBang:        return "'!'";
    case TokenKind::kEq:          return "'='";
    case TokenKind::kEqEq:        return "'=='";
    case TokenKind::kBangEq:      return "'!='";
    case TokenKind::kLt:          return "'<'";
    case TokenKind::kGt:          return "'>'";
    case TokenKind::kLtEq:        return "'<='";
    case TokenKind::kGtEq:        return "'>='";
    case TokenKind::kAmpAmp:      return "'&&'";
    case TokenKind::kPipePipe:    return "'||'";
    case TokenKind::kPlusPlus:    return "'++'";
    case TokenKind::kMinusMinus:  return "'--'";
    case TokenKind::kPlusEq:      return "'+='";
    case TokenKind::kMinusEq:     return "'-='";
    case TokenKind::kStarEq:      return "'*='";
    case TokenKind::kSlashEq:     return "'/='";
    case TokenKind::kPercentEq:   return "'%='";
    case TokenKind::kAmpEq:       return "'&='";
    case TokenKind::kPipeEq:      return "'|='";
    case TokenKind::kCaretEq:     return "'^='";
    case TokenKind::kLShift:      return "'<<'";
    case TokenKind::kRShift:      return "'>>'";
    case TokenKind::kLShiftEq:    return "'<<='";
    case TokenKind::kRShiftEq:    return "'>>='";
    case TokenKind::kArrow:       return "'->'";
    case TokenKind::kDot:         return "'.'";
    case TokenKind::kDotDotDot:   return "'...'";
    case TokenKind::kColon:       return "':'";
    case TokenKind::kColonColon:  return "'::'";
    case TokenKind::kSemicolon:   return "';'";
    case TokenKind::kComma:       return "','";
    case TokenKind::kQuestion:    return "'?'";
    case TokenKind::kLParen:      return "'('";
    case TokenKind::kRParen:      return "')'";
    case TokenKind::kLBrace:      return "'{'";
    case TokenKind::kRBrace:      return "'}'";
    case TokenKind::kLBracket:    return "'['";
    case TokenKind::kRBracket:    return "']'";
  }
  return "<unknown>";
}

// ── Lexer implementation ──────────────────────────────────────────────────

Lexer::Lexer(std::string filename, std::string source, DiagEngine& diag)
    : filename_(std::move(filename)), src_(std::move(source)), diag_(diag) {
  build_line_table();
}

void Lexer::build_line_table() {
  std::string cur;
  for (char c : src_) {
    if (c == '\n') {
      lines_.push_back(cur);
      cur.clear();
    } else {
      cur += c;
    }
  }
  lines_.push_back(cur);
}

char Lexer::peek(size_t offset) const {
  size_t idx = pos_ + offset;
  return idx < src_.size() ? src_[idx] : '\0';
}

char Lexer::advance() {
  char c = src_[pos_++];
  if (c == '\n') {
    line_++;
    col_ = 1;
  } else {
    col_++;
  }
  return c;
}

bool Lexer::at_end() const { return pos_ >= src_.size(); }

bool Lexer::match(char c) {
  if (!at_end() && src_[pos_] == c) {
    advance();
    return true;
  }
  return false;
}

SourceLoc Lexer::loc() const { return SourceLoc(filename_, line_, col_); }

void Lexer::skip_whitespace_and_comments() {
  while (!at_end()) {
    char c = peek();
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      advance();
    } else if (c == '/' && peek(1) == '/') {
      // Line comment
      while (!at_end() && peek() != '\n') advance();
    } else if (c == '/' && peek(1) == '*') {
      // Block comment
      advance(); advance();  // consume /*
      while (!at_end()) {
        if (peek() == '*' && peek(1) == '/') {
          advance(); advance();
          break;
        }
        advance();
      }
    } else {
      break;
    }
  }
}

Token Lexer::lex_number(SourceLoc start) {
  std::string raw;
  // Check for 0b, 0x, 0o prefixes
  if (peek() == '0' && !at_end()) {
    char next = peek(1);
    if (next == 'b' || next == 'B') {
      // Binary
      raw += advance(); raw += advance();  // 0b
      while (!at_end() && (peek() == '0' || peek() == '1'))
        raw += advance();
      Token t(TokenKind::kIntLit, start, raw);
      t.int_val = std::stoll(raw.substr(2), nullptr, 2);
      return t;
    } else if (next == 'x' || next == 'X') {
      // Hexadecimal
      raw += advance(); raw += advance();  // 0x
      while (!at_end() && std::isxdigit(peek()))
        raw += advance();
      Token t(TokenKind::kIntLit, start, raw);
      t.int_val = std::stoll(raw.substr(2), nullptr, 16);
      return t;
    }
  }

  // Decimal / float / double
  while (!at_end() && std::isdigit(peek()))
    raw += advance();

  bool is_float = false;
  if (!at_end() && peek() == '.' && std::isdigit(peek(1))) {
    is_float = true;
    raw += advance();  // '.'
    while (!at_end() && std::isdigit(peek()))
      raw += advance();
  }

  // Exponent
  if (!at_end() && (peek() == 'e' || peek() == 'E')) {
    is_float = true;
    raw += advance();
    if (!at_end() && (peek() == '+' || peek() == '-'))
      raw += advance();
    while (!at_end() && std::isdigit(peek()))
      raw += advance();
  }

  // Suffix: f = float, d = double
  if (!at_end() && peek() == 'f') {
    raw += advance();
    Token t(TokenKind::kFloatLit, start, raw);
    t.float_val = std::stof(raw.substr(0, raw.size() - 1));
    return t;
  }
  if (!at_end() && peek() == 'd') {
    raw += advance();
    Token t(TokenKind::kDoubleLit, start, raw);
    t.double_val = std::stod(raw.substr(0, raw.size() - 1));
    return t;
  }

  if (is_float) {
    Token t(TokenKind::kDoubleLit, start, raw);
    t.double_val = std::stod(raw);
    return t;
  }

  Token t(TokenKind::kIntLit, start, raw);
  // Handle scientific notation for int (e.g., 1e5)
  if (raw.find('e') != std::string::npos ||
      raw.find('E') != std::string::npos) {
    t.int_val = static_cast<long long>(std::stod(raw));
  } else {
    t.int_val = std::stoll(raw);
  }
  return t;
}

// Parse string escape sequences
static char parse_escape(char c) {
  switch (c) {
    case 'n':  return '\n';
    case 't':  return '\t';
    case 'r':  return '\r';
    case '\\': return '\\';
    case '"':  return '"';
    case '\'': return '\'';
    case '0':  return '\0';
    default:   return c;
  }
}

std::vector<StringSegment> Lexer::parse_string_interpolation(
    const std::string& s) {
  std::vector<StringSegment> segs;
  std::string cur;
  size_t i = 0;
  size_t cur_start = 0;
  while (i < s.size()) {
    if (s[i] == '$' && i + 1 < s.size() && s[i + 1] == '{') {
      if (!cur.empty()) {
        segs.push_back({false, cur, cur_start});
        cur.clear();
      }
      size_t expr_start = i + 2;  // ${expr} 中 expr 的起始位置
      i += 2;  // skip ${
      std::string expr;
      int depth = 1;
      while (i < s.size() && depth > 0) {
        if (s[i] == '{') depth++;
        else if (s[i] == '}') { depth--; if (depth == 0) { i++; break; } }
        expr += s[i++];
      }
      segs.push_back({true, expr, expr_start});
      cur_start = i;
    } else {
      if (cur.empty()) cur_start = i;
      cur += s[i++];
    }
  }
  if (!cur.empty()) segs.push_back({false, cur, cur_start});
  return segs;
}

Token Lexer::lex_string(SourceLoc start) {
  uint32_t str_start_col = col_;  // 开头 " 所在的列
  advance();  // consume opening "
  std::string raw;
  std::vector<StringSegment> segments;
  std::string cur_text;
  // 当前文本段起始位置（相对于 " 后第一个字符，即源码列偏移）
  size_t cur_text_src_offset = col_ - str_start_col;

  while (!at_end() && peek() != '"') {
    if (peek() == '\\') {
      advance();
      if (!at_end()) {
        char escaped = parse_escape(advance());
        raw += escaped;
        cur_text += escaped;
      }
    } else if (peek() == '$' && peek(1) == '{') {
      // 先保存之前的文本段
      if (!cur_text.empty()) {
        segments.push_back({false, cur_text, cur_text_src_offset});
        cur_text.clear();
      }
      // 记录 ${ 中表达式开始的源码偏移（跳过 $ 和 {）
      raw += advance();  // '$'
      raw += advance();  // '{'
      size_t expr_src_offset = col_ - str_start_col;

      std::string expr;
      int depth = 1;
      while (!at_end() && depth > 0) {
        char c = peek();
        if (c == '{') {
          depth++;
          raw += advance();
          expr += c;
        } else if (c == '}') {
          depth--;
          raw += advance();
          if (depth > 0) expr += c;
        } else if (c == '"') {
          // Nested string literal inside ${}
          expr += advance(); raw += '"';  // opening "
          while (!at_end() && peek() != '"') {
            if (peek() == '\\') {
              char bs = advance(); raw += bs; expr += bs;
              if (!at_end()) { char ec = advance(); raw += ec; expr += ec; }
            } else {
              char nc = advance(); raw += nc; expr += nc;
            }
          }
          if (!at_end()) { char cq = advance(); raw += cq; expr += cq; }  // closing "
        } else {
          expr += advance();
          raw += c;
        }
      }
      segments.push_back({true, expr, expr_src_offset});
      cur_text_src_offset = col_ - str_start_col;
    } else {
      char c = advance();
      raw += c;
      cur_text += c;
    }
  }
  if (!cur_text.empty()) {
    segments.push_back({false, cur_text, cur_text_src_offset});
  }
  if (at_end()) {
    std::string src_line = (start.line <= lines_.size())
                               ? lines_[start.line - 1]
                               : "";
    diag_.error(start, "unterminated string literal", src_line);
  } else {
    advance();  // consume closing "
  }
  Token t(TokenKind::kStringLit, start, raw);
  t.segments = std::move(segments);
  return t;
}

Token Lexer::lex_char(SourceLoc start) {
  advance();  // consume opening '
  std::string raw;
  if (!at_end() && peek() == '\\') {
    advance();
    if (!at_end()) raw += parse_escape(advance());
  } else if (!at_end()) {
    raw += advance();
  }
  if (!at_end() && peek() == '\'') {
    advance();
  } else {
    std::string src_line = (start.line <= lines_.size())
                               ? lines_[start.line - 1]
                               : "";
    diag_.error(start, "unterminated char literal", src_line);
  }
  Token t(TokenKind::kCharLit, start, raw);
  return t;
}

Token Lexer::lex_ident_or_keyword(SourceLoc start) {
  std::string raw;
  while (!at_end() && (std::isalnum(peek()) || peek() == '_'))
    raw += advance();
  auto it = kKeywords.find(raw);
  if (it != kKeywords.end()) return Token(it->second, start, raw);
  return Token(TokenKind::kIdent, start, raw);
}

Token Lexer::lex_operator(SourceLoc start) {
  char c = advance();
  switch (c) {
    case '+':
      if (match('+')) return Token(TokenKind::kPlusPlus,  start, "++");
      if (match('=')) return Token(TokenKind::kPlusEq,    start, "+=");
      return Token(TokenKind::kPlus, start, "+");
    case '-':
      if (match('-')) return Token(TokenKind::kMinusMinus, start, "--");
      if (match('=')) return Token(TokenKind::kMinusEq,   start, "-=");
      if (match('>')) return Token(TokenKind::kArrow,     start, "->");
      return Token(TokenKind::kMinus, start, "-");
    case '*':
      if (match('=')) return Token(TokenKind::kStarEq,    start, "*=");
      return Token(TokenKind::kStar, start, "*");
    case '/':
      if (match('=')) return Token(TokenKind::kSlashEq,   start, "/=");
      return Token(TokenKind::kSlash, start, "/");
    case '%':
      if (match('=')) return Token(TokenKind::kPercentEq, start, "%=");
      return Token(TokenKind::kPercent, start, "%");
    case '&':
      if (match('&')) return Token(TokenKind::kAmpAmp,    start, "&&");
      if (match('=')) return Token(TokenKind::kAmpEq,     start, "&=");
      return Token(TokenKind::kAmp, start, "&");
    case '|':
      if (match('|')) return Token(TokenKind::kPipePipe,  start, "||");
      if (match('=')) return Token(TokenKind::kPipeEq,    start, "|=");
      return Token(TokenKind::kPipe, start, "|");
    case '^':
      if (match('=')) return Token(TokenKind::kCaretEq,   start, "^=");
      return Token(TokenKind::kCaret, start, "^");
    case '~': return Token(TokenKind::kTilde,   start, "~");
    case '!':
      if (match('=')) return Token(TokenKind::kBangEq,    start, "!=");
      return Token(TokenKind::kBang, start, "!");
    case '=':
      if (match('=')) return Token(TokenKind::kEqEq,      start, "==");
      return Token(TokenKind::kEq, start, "=");
    case '<':
      if (match('<')) {
        if (match('=')) return Token(TokenKind::kLShiftEq, start, "<<=");
        return Token(TokenKind::kLShift, start, "<<");
      }
      if (match('=')) return Token(TokenKind::kLtEq, start, "<=");
      return Token(TokenKind::kLt, start, "<");
    case '>':
      if (match('>')) {
        if (match('=')) return Token(TokenKind::kRShiftEq, start, ">>=");
        return Token(TokenKind::kRShift, start, ">>");
      }
      if (match('=')) return Token(TokenKind::kGtEq, start, ">=");
      return Token(TokenKind::kGt, start, ">");
    case '.':
      if (peek(0) == '.' && peek(1) == '.') {
        advance(); advance();
        return Token(TokenKind::kDotDotDot, start, "...");
      }
      return Token(TokenKind::kDot, start, ".");
    case ':':
      if (match(':')) return Token(TokenKind::kColonColon, start, "::");
      return Token(TokenKind::kColon, start, ":");
    case ';': return Token(TokenKind::kSemicolon,  start, ";");
    case ',': return Token(TokenKind::kComma,      start, ",");
    case '?': return Token(TokenKind::kQuestion,   start, "?");
    case '(': return Token(TokenKind::kLParen,     start, "(");
    case ')': return Token(TokenKind::kRParen,     start, ")");
    case '{': return Token(TokenKind::kLBrace,     start, "{");
    case '}': return Token(TokenKind::kRBrace,     start, "}");
    case '[': return Token(TokenKind::kLBracket,   start, "[");
    case ']': return Token(TokenKind::kRBracket,   start, "]");
    default:
      std::string src_line = (start.line <= lines_.size())
                                 ? lines_[start.line - 1]
                                 : "";
      diag_.error(start, std::string("unexpected character '") + c + "'",
                  src_line);
      return Token(TokenKind::kEof, start);
  }
}

std::vector<Token> Lexer::tokenize() {
  std::vector<Token> tokens;
  while (true) {
    skip_whitespace_and_comments();
    if (at_end()) {
      tokens.push_back(Token(TokenKind::kEof, loc()));
      break;
    }
    SourceLoc start = loc();
    char c = peek();
    if (std::isdigit(c)) {
      tokens.push_back(lex_number(start));
    } else if (c == '"') {
      tokens.push_back(lex_string(start));
    } else if (c == '\'') {
      tokens.push_back(lex_char(start));
    } else if (std::isalpha(c) || c == '_') {
      tokens.push_back(lex_ident_or_keyword(start));
    } else {
      tokens.push_back(lex_operator(start));
    }
  }
  return tokens;
}

}  // namespace hke
