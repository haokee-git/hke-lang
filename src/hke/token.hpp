#pragma once
#include <string>
#include "common/source.hpp"

namespace hke {

enum class TokenKind {
  // End of file
  kEof,

  // Literals
  kIntLit,     // 42, 0b101, 0xff, 0777
  kFloatLit,   // 1.5f
  kDoubleLit,  // 1.5, 1.5d
  kStringLit,  // "hello" (may contain interpolation segments)
  kCharLit,    // 'a'

  // Identifiers
  kIdent,

  // ── Keywords ──────────────────────────────────────
  kImport,
  kFun,
  kVal,
  kVar,
  kConst,
  kClass,
  kInterface,
  kExtends,
  kImpl,
  kTemplate,
  kEnum,
  kIf,
  kElse,
  kFor,
  kWhile,
  kDo,
  kLoop,
  kBreak,
  kContinue,
  kReturn,
  kTry,
  kCatch,
  kThrow,
  kThis,
  kSuper,
  kPrivate,
  kPublic,
  kProtected,
  kOperator,
  kTrue,
  kFalse,
  kNew,

  // ── Operators ─────────────────────────────────────
  kPlus,         // +
  kMinus,        // -
  kStar,         // *
  kSlash,        // /
  kPercent,      // %
  kAmp,          // &
  kPipe,         // |
  kCaret,        // ^
  kTilde,        // ~
  kBang,         // !
  kEq,           // =
  kEqEq,         // ==
  kBangEq,       // !=
  kLt,           // <
  kGt,           // >
  kLtEq,         // <=
  kGtEq,         // >=
  kAmpAmp,       // &&
  kPipePipe,     // ||
  kPlusPlus,     // ++
  kMinusMinus,   // --
  kPlusEq,       // +=
  kMinusEq,      // -=
  kStarEq,       // *=
  kSlashEq,      // /=
  kPercentEq,    // %=
  kAmpEq,        // &=
  kPipeEq,       // |=
  kCaretEq,      // ^=
  kLShift,       // <<
  kRShift,       // >>
  kLShiftEq,     // <<=
  kRShiftEq,     // >>=
  kArrow,        // ->
  kDot,          // .
  kDotDotDot,    // ...
  kColon,        // :
  kColonColon,   // ::
  kSemicolon,    // ;
  kComma,        // ,
  kQuestion,     // ?

  // ── Delimiters ────────────────────────────────────
  kLParen,    // (
  kRParen,    // )
  kLBrace,    // {
  kRBrace,    // }
  kLBracket,  // [
  kRBracket,  // ]
};

// A segment of a string literal (for interpolation support)
struct StringSegment {
  bool is_expr;        // false = raw text, true = ${...} expression
  std::string text;    // raw text OR the expression source inside ${}
  size_t offset = 0;   // 在原始字符串中的字符偏移（从开头 " 之后算起）
};

struct Token {
  TokenKind kind;
  SourceLoc loc;
  std::string text;  // raw token text

  // For kIntLit: parsed integer value
  long long int_val = 0;
  // For kFloatLit: parsed float value
  float float_val = 0.0f;
  // For kDoubleLit: parsed double value
  double double_val = 0.0;
  // For kStringLit: interpolation segments
  std::vector<StringSegment> segments;

  Token() : kind(TokenKind::kEof) {}
  Token(TokenKind k, SourceLoc loc, std::string text = "")
      : kind(k), loc(std::move(loc)), text(std::move(text)) {}

  bool is(TokenKind k) const { return kind == k; }
  bool is_eof() const { return kind == TokenKind::kEof; }
};

// Human-readable token kind name (for error messages)
const char* token_kind_name(TokenKind k);

}  // namespace hke
