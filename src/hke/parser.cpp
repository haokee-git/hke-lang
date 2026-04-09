#include "hke/parser.hpp"
#include <cassert>
#include <sstream>

namespace hke {

// ── Constructor and token helpers ──────────────────────────────────────────

Parser::Parser(std::vector<Token> tokens, DiagEngine& diag,
               const std::vector<std::string>& lines)
    : tokens_(std::move(tokens)), diag_(diag), lines_(lines) {}

const Token& Parser::peek(size_t offset) const {
  size_t idx = pos_ + offset;
  if (idx >= tokens_.size()) return tokens_.back();  // EOF token
  return tokens_[idx];
}

const Token& Parser::advance() {
  if (!at_end()) pos_++;
  return tokens_[pos_ - 1];
}

bool Parser::check(TokenKind k) const { return peek().kind == k; }

bool Parser::match(TokenKind k) {
  if (check(k)) { advance(); return true; }
  return false;
}

bool Parser::match(std::initializer_list<TokenKind> kinds) {
  for (auto k : kinds) {
    if (check(k)) { advance(); return true; }
  }
  return false;
}

const Token& Parser::expect(TokenKind k, const char* context) {
  if (check(k)) return advance();
  std::string msg = "expected ";
  msg += token_kind_name(k);
  if (context && context[0]) { msg += " "; msg += context; }
  msg += ", got ";
  msg += token_kind_name(peek().kind);
  if (!peek().text.empty()) { msg += " '"; msg += peek().text; msg += "'"; }
  diag_.error(peek().loc, msg, source_line(peek().loc));
  // Return a dummy token to allow parsing to continue
  return peek();
}

bool Parser::at_end() const {
  return pos_ >= tokens_.size() || tokens_[pos_].is_eof();
}

std::string Parser::source_line(const SourceLoc& loc) const {
  if (loc.line == 0 || loc.line > lines_.size()) return "";
  return lines_[loc.line - 1];
}

// ── Main parse entry ───────────────────────────────────────────────────────

std::unique_ptr<Program> Parser::parse(const std::string& filename) {
  auto prog = std::make_unique<Program>();
  prog->filename = filename;
  while (!at_end()) {
    auto decl = parse_decl();
    if (decl) prog->decls.push_back(std::move(decl));
  }
  return prog;
}

// ── Top-level declarations ─────────────────────────────────────────────────

DeclPtr Parser::parse_decl() {
  // Skip stray semicolons
  while (match(TokenKind::kSemicolon)) {}
  if (at_end()) return nullptr;

  if (check(TokenKind::kImport)) return parse_import();
  if (check(TokenKind::kTemplate)) return parse_template_decl();
  if (check(TokenKind::kFun)) return parse_fun_decl();
  if (check(TokenKind::kClass)) return parse_class_decl();
  if (check(TokenKind::kInterface)) return parse_interface_decl();
  if (check(TokenKind::kEnum)) return parse_enum_decl();
  if (check(TokenKind::kVal) || check(TokenKind::kVar) ||
      check(TokenKind::kConst)) {
    return parse_var_decl(current_var_kind());
  }

  diag_.error(peek().loc,
              std::string("unexpected token at top level: ") +
                  token_kind_name(peek().kind),
              source_line(peek().loc));
  advance();  // skip bad token
  return nullptr;
}

std::unique_ptr<ImportDecl> Parser::parse_import() {
  auto decl = std::make_unique<ImportDecl>();
  decl->loc = peek().loc;
  advance();  // consume 'import'

  // import path.to.thing
  // import path *
  decl->path.push_back(expect(TokenKind::kIdent, "after 'import'").text);
  while (match(TokenKind::kDot)) {
    if (check(TokenKind::kStar)) {
      advance();
      decl->star = true;
      break;
    }
    decl->path.push_back(expect(TokenKind::kIdent, "in import path").text);
  }
  // Check for 'import x *' (space-separated star)
  if (!decl->star && check(TokenKind::kStar)) {
    advance();
    decl->star = true;
  }
  return decl;
}

std::unique_ptr<TemplateDecl> Parser::parse_template_decl() {
  auto decl = std::make_unique<TemplateDecl>();
  decl->loc = peek().loc;
  advance();  // consume 'template'
  expect(TokenKind::kLt, "after 'template'");
  decl->params = parse_template_param_list();
  expect(TokenKind::kGt, "after template parameters");

  if (check(TokenKind::kFun)) {
    decl->inner = parse_fun_decl(decl->params);
  } else if (check(TokenKind::kClass)) {
    decl->inner = parse_class_decl(decl->params);
  } else {
    diag_.error(peek().loc, "expected 'fun' or 'class' after template<>",
                source_line(peek().loc));
  }
  return decl;
}

std::vector<TemplateParam> Parser::parse_template_param_list() {
  std::vector<TemplateParam> params;
  while (!check(TokenKind::kGt) && !at_end()) {
    TemplateParam p;
    if (check(TokenKind::kClass)) {
      // class T  或  class... T
      advance();
      if (check(TokenKind::kDotDotDot)) { advance(); p.is_pack = true; }
      if (check(TokenKind::kIdent)) p.name = advance().text;
    } else if (check(TokenKind::kIdent) && peek().text == "typename") {
      // typename T  或  typename... T
      advance();
      if (check(TokenKind::kDotDotDot)) { advance(); p.is_pack = true; }
      if (check(TokenKind::kIdent)) p.name = advance().text;
    } else if (check(TokenKind::kIdent)) {
      // 非类型参数：Int N  或  普通裸名（兼容旧风格）
      std::string first = advance().text;
      if (check(TokenKind::kIdent)) {
        // "Int N" 形式
        p.is_nontype = true;
        p.nontype_kind = first;
        p.name = advance().text;
      } else {
        // 裸名（旧风格，视为 class T）
        p.name = first;
      }
    }
    if (!p.name.empty()) params.push_back(std::move(p));
    if (!match(TokenKind::kComma)) break;
  }
  return params;
}

std::unique_ptr<VarDecl> Parser::parse_var_decl(VarKind kind) {
  auto decl = std::make_unique<VarDecl>();
  decl->loc = peek().loc;
  advance();  // consume val/var/const

  // Parse one or more var entries: [&] name [: Type] [= init]
  do {
    VarEntry entry;
    entry.loc = peek().loc;
    entry.kind = kind;
    if (check(TokenKind::kAmp)) {   // optional & before the name
      entry.is_ref = true;
      advance();
    }
    entry.name = expect(TokenKind::kIdent, "variable name").text;
    if (match(TokenKind::kColon)) {
      entry.type = parse_type_ref();
    }
    if (match(TokenKind::kEq)) {
      entry.init = parse_expr();
    }
    decl->vars.push_back(std::move(entry));
  } while (match(TokenKind::kComma));

  return decl;
}

std::unique_ptr<FunDecl> Parser::parse_fun_decl(
    const std::vector<TemplateParam>& tmpl_params) {
  auto decl = std::make_unique<FunDecl>();
  decl->loc = peek().loc;
  decl->template_params = tmpl_params;
  advance();  // consume 'fun'

  // operator overloads: fun operator[](...)  fun operator()(...) etc.
  if (check(TokenKind::kOperator)) {
    advance();
    decl->is_operator = true;
    // Collect operator symbol
    if (check(TokenKind::kLBracket)) {
      advance();
      expect(TokenKind::kRBracket);
      decl->op_symbol = "[]";
    } else if (check(TokenKind::kLParen)) {
      // fun operator()(...) — functor call operator
      advance();
      expect(TokenKind::kRParen);
      decl->op_symbol = "()";
    } else {
      decl->op_symbol = peek().text;
      advance();
    }
    decl->name = "operator" + decl->op_symbol;
  } else {
    decl->name = expect(TokenKind::kIdent, "function name").text;
  }

  expect(TokenKind::kLParen, "after function name");
  if (!check(TokenKind::kRParen)) {
    decl->params = parse_param_list();
  }
  expect(TokenKind::kRParen);

  if (match(TokenKind::kColon)) {
    decl->return_type = parse_type_ref();
  }

  // Function body (required unless declaration only in interface)
  if (check(TokenKind::kLBrace)) {
    auto body_stmt = parse_block();
    auto* block = dynamic_cast<BlockStmt*>(body_stmt.get());
    if (block) {
      decl->body = std::move(block->stmts);
    }
  }
  return decl;
}

std::vector<Param> Parser::parse_param_list() {
  std::vector<Param> params;
  while (!check(TokenKind::kRParen) && !at_end()) {
    Param p;
    p.loc = peek().loc;
    // Optional mutability modifier
    if (check(TokenKind::kVar)) { p.kind = VarKind::kVar; advance(); }
    else if (check(TokenKind::kVal)) { p.kind = VarKind::kVal; advance(); }
    // Optional reference modifier
    if (check(TokenKind::kAmp)) { p.is_ref = true; advance(); }
    p.name = expect(TokenKind::kIdent, "parameter name").text;
    expect(TokenKind::kColon, "after parameter name");
    p.type = parse_type_ref();
    // T... 变参包：parse_type_ref_inner 会将 T... 解析为 PackTypeRef，
    // 或者类型后直接跟 ... 也支持。两种情况均设 is_pack = true。
    if (dynamic_cast<PackTypeRef*>(p.type.get())) {
      p.is_pack = true;
    } else if (check(TokenKind::kDotDotDot)) {
      advance(); p.is_pack = true;
    }
    if (match(TokenKind::kEq)) {
      p.default_val = parse_expr();
    }
    params.push_back(std::move(p));
    if (!match(TokenKind::kComma)) break;
  }
  return params;
}

std::unique_ptr<ClassDecl> Parser::parse_class_decl(
    const std::vector<TemplateParam>& tmpl_params) {
  auto decl = std::make_unique<ClassDecl>();
  decl->loc = peek().loc;
  decl->template_params = tmpl_params;
  advance();  // consume 'class'

  decl->name = expect(TokenKind::kIdent, "class name").text;

  if (match(TokenKind::kExtends)) {
    decl->bases.push_back(
        expect(TokenKind::kIdent, "base class name").text);
    while (match(TokenKind::kComma)) {
      decl->bases.push_back(
          expect(TokenKind::kIdent, "base class name").text);
    }
  }
  if (match(TokenKind::kImpl)) {
    decl->ifaces.push_back(
        expect(TokenKind::kIdent, "interface name").text);
    while (match(TokenKind::kComma)) {
      decl->ifaces.push_back(
          expect(TokenKind::kIdent, "interface name").text);
    }
  }

  expect(TokenKind::kLBrace, "class body");
  parse_class_body(decl->members, decl->name);
  expect(TokenKind::kRBrace, "end of class body");
  return decl;
}

std::unique_ptr<InterfaceDecl> Parser::parse_interface_decl(
    const std::vector<TemplateParam>& tmpl_params) {
  auto decl = std::make_unique<InterfaceDecl>();
  decl->loc = peek().loc;
  decl->template_params = tmpl_params;
  advance();  // consume 'interface'
  decl->name = expect(TokenKind::kIdent, "interface name").text;
  expect(TokenKind::kLBrace, "interface body");
  parse_class_body(decl->members, decl->name);
  expect(TokenKind::kRBrace, "end of interface body");
  return decl;
}

void Parser::parse_class_body(std::vector<ClassMember>& members,
                               const std::string& class_name) {
  while (!check(TokenKind::kRBrace) && !at_end()) {
    while (match(TokenKind::kSemicolon)) {}
    if (check(TokenKind::kRBrace)) break;

    Access access = Access::kDefault;

    // Access specifier block: private { ... } or single modifier
    if (check(TokenKind::kPrivate) || check(TokenKind::kPublic) ||
        check(TokenKind::kProtected)) {
      auto& tok = peek();
      access = tok.kind == TokenKind::kPrivate   ? Access::kPrivate
              : tok.kind == TokenKind::kPublic    ? Access::kPublic
                                                  : Access::kProtected;
      advance();

      // Block form: private { ... }
      if (check(TokenKind::kLBrace)) {
        advance();
        while (!check(TokenKind::kRBrace) && !at_end()) {
          while (match(TokenKind::kSemicolon)) {}
          if (check(TokenKind::kRBrace)) break;
          members.push_back(parse_class_member(access, class_name));
        }
        expect(TokenKind::kRBrace, "end of access block");
        continue;
      }
      // Single member with access modifier
      members.push_back(parse_class_member(access, class_name));
      continue;
    }
    members.push_back(parse_class_member(access, class_name));
  }
}

ClassMember Parser::parse_class_member(Access access,
                                        const std::string& class_name) {
  ClassMember m;
  m.access = access;

  if (check(TokenKind::kFun)) {
    m.fun_decl = parse_fun_decl();
    return m;
  }
  if (check(TokenKind::kTemplate)) {
    // template member function - simplified handling
    auto tmpl = parse_template_decl();
    if (tmpl && tmpl->inner) {
      auto* fd = dynamic_cast<FunDecl*>(tmpl->inner.get());
      if (fd) {
        fd->template_params = tmpl->params;
        m.fun_decl.reset(static_cast<FunDecl*>(tmpl->inner.release()));
      }
    }
    return m;
  }

  // Constructor: class_name(...)
  if (check(TokenKind::kIdent) && peek().text == class_name &&
      peek(1).kind == TokenKind::kLParen) {
    auto ctor = std::make_unique<FunDecl>();
    ctor->loc = peek().loc;
    ctor->name = advance().text;  // class name
    expect(TokenKind::kLParen);
    if (!check(TokenKind::kRParen)) ctor->params = parse_param_list();
    expect(TokenKind::kRParen);
    if (check(TokenKind::kLBrace)) {
      auto body_stmt = parse_block();
      auto* block = dynamic_cast<BlockStmt*>(body_stmt.get());
      if (block) ctor->body = std::move(block->stmts);
    }
    m.fun_decl = std::move(ctor);
    return m;
  }

  // Variable member
  if (check(TokenKind::kVal) || check(TokenKind::kVar) ||
      check(TokenKind::kConst)) {
    m.var_decl = parse_var_decl(current_var_kind());
    return m;
  }

  // Bare declaration: var name: Type (no leading keyword)
  if (check(TokenKind::kIdent)) {
    // Could be a type-only var like `var a: Int`
    // Try to parse as var decl with default var kind
    m.var_decl = parse_var_decl(VarKind::kVar);
    return m;
  }

  diag_.error(peek().loc,
              std::string("unexpected token in class body: ") +
                  token_kind_name(peek().kind),
              source_line(peek().loc));
  advance();
  return m;
}

std::unique_ptr<EnumDecl> Parser::parse_enum_decl() {
  auto decl = std::make_unique<EnumDecl>();
  decl->loc = peek().loc;
  advance();  // consume 'enum'
  decl->name = expect(TokenKind::kIdent, "enum name").text;
  expect(TokenKind::kLBrace);
  while (!check(TokenKind::kRBrace) && !at_end()) {
    EnumValue ev;
    ev.name = expect(TokenKind::kIdent, "enum value name").text;
    if (match(TokenKind::kEq)) {
      ev.value = parse_expr();
    }
    decl->values.push_back(std::move(ev));
    if (!match(TokenKind::kComma)) break;
  }
  expect(TokenKind::kRBrace);
  return decl;
}

// ── Statements ─────────────────────────────────────────────────────────────

bool Parser::is_var_decl_start() const {
  return check(TokenKind::kVal) || check(TokenKind::kVar) ||
         check(TokenKind::kConst);
}

VarKind Parser::current_var_kind() const {
  if (check(TokenKind::kVal))   return VarKind::kVal;
  if (check(TokenKind::kConst)) return VarKind::kConst;
  return VarKind::kVar;
}

StmtPtr Parser::parse_stmt() {
  while (match(TokenKind::kSemicolon)) {}
  if (at_end()) return nullptr;

  if (check(TokenKind::kLBrace))    return parse_block();
  if (check(TokenKind::kIf))        return parse_if();
  if (check(TokenKind::kFor))       return parse_for();
  if (check(TokenKind::kWhile))     return parse_while();
  if (check(TokenKind::kDo))        return parse_do_while();
  if (check(TokenKind::kLoop))      return parse_loop();
  if (check(TokenKind::kReturn))    return parse_return();
  if (check(TokenKind::kBreak))     return parse_break();
  if (check(TokenKind::kContinue))  return parse_continue();
  if (check(TokenKind::kThrow))     return parse_throw();
  if (check(TokenKind::kTry))       return parse_try_catch();
  return parse_expr_or_var_stmt();
}

StmtPtr Parser::parse_block() {
  auto block = std::make_unique<BlockStmt>();
  block->loc = peek().loc;
  expect(TokenKind::kLBrace);
  while (!check(TokenKind::kRBrace) && !at_end()) {
    auto stmt = parse_stmt();
    if (stmt) block->stmts.push_back(std::move(stmt));
  }
  expect(TokenKind::kRBrace);
  return block;
}

StmtPtr Parser::parse_if() {
  auto stmt = std::make_unique<IfStmt>();
  stmt->loc = peek().loc;
  advance();  // consume 'if'
  expect(TokenKind::kLParen);
  stmt->cond = parse_expr();
  expect(TokenKind::kRParen);
  stmt->then_branch = parse_block();
  if (match(TokenKind::kElse)) {
    if (check(TokenKind::kIf)) {
      stmt->else_branch = parse_if();
    } else {
      stmt->else_branch = parse_block();
    }
  }
  return stmt;
}

StmtPtr Parser::parse_for() {
  SourceLoc loc = peek().loc;
  advance();  // consume 'for'
  expect(TokenKind::kLParen);

  // Determine if range-for: for (val/var name : expr) or for (val/var name :
  // expr)
  // Look ahead to decide: val/var ident : ...
  bool is_range = false;
  if (check(TokenKind::kVal) || check(TokenKind::kVar)) {
    // peek(1) = ident, peek(2) = colon?
    size_t save_pos = pos_;
    advance();  // skip val/var
    if (check(TokenKind::kIdent)) {
      advance();  // skip ident
      if (check(TokenKind::kColon)) {
        is_range = true;
      }
    }
    pos_ = save_pos;  // backtrack
  }

  if (is_range) {
    auto stmt = std::make_unique<RangeForStmt>();
    stmt->loc = loc;
    stmt->iter_kind = (peek().kind == TokenKind::kVal) ? VarKind::kVal : VarKind::kVar;
    advance();  // val/var
    stmt->iter_name = expect(TokenKind::kIdent, "iterator name").text;
    if (check(TokenKind::kColon) && peek(1).kind != TokenKind::kColon) {
      // Single colon = range-for separator
      advance();
      // Optional explicit type before range expression (not standard, skip)
    } else {
      expect(TokenKind::kColon);
    }
    stmt->range = parse_expr();
    expect(TokenKind::kRParen);
    stmt->body = parse_block();
    return stmt;
  }

  // Standard for(init; cond; incr)
  auto stmt = std::make_unique<ForStmt>();
  stmt->loc = loc;

  if (!check(TokenKind::kSemicolon)) {
    if (is_var_decl_start()) {
      auto vd = parse_var_decl(current_var_kind());
      auto vds = std::make_unique<VarDeclStmt>();
      vds->decl = std::move(vd);
      stmt->init = std::move(vds);
    } else {
      auto es = std::make_unique<ExprStmt>();
      es->expr = parse_expr();
      stmt->init = std::move(es);
    }
  }
  expect(TokenKind::kSemicolon, "in for loop");
  if (!check(TokenKind::kSemicolon)) stmt->cond = parse_expr();
  expect(TokenKind::kSemicolon, "in for loop");
  if (!check(TokenKind::kRParen)) stmt->incr = parse_expr();
  expect(TokenKind::kRParen);
  stmt->body = parse_block();
  return stmt;
}

StmtPtr Parser::parse_while() {
  auto stmt = std::make_unique<WhileStmt>();
  stmt->loc = peek().loc;
  advance();  // consume 'while'
  expect(TokenKind::kLParen);
  stmt->cond = parse_expr();
  expect(TokenKind::kRParen);
  stmt->body = parse_block();
  return stmt;
}

StmtPtr Parser::parse_do_while() {
  auto stmt = std::make_unique<DoWhileStmt>();
  stmt->loc = peek().loc;
  advance();  // consume 'do'
  stmt->body = parse_block();
  expect(TokenKind::kWhile, "after do body");
  expect(TokenKind::kLParen);
  stmt->cond = parse_expr();
  expect(TokenKind::kRParen);
  return stmt;
}

StmtPtr Parser::parse_loop() {
  auto stmt = std::make_unique<LoopStmt>();
  stmt->loc = peek().loc;
  advance();  // consume 'loop'
  stmt->body = parse_block();
  return stmt;
}

StmtPtr Parser::parse_return() {
  auto stmt = std::make_unique<ReturnStmt>();
  stmt->loc = peek().loc;
  advance();  // consume 'return'
  if (!check(TokenKind::kSemicolon) && !check(TokenKind::kRBrace) &&
      !at_end()) {
    stmt->value = parse_expr();
  }
  match(TokenKind::kSemicolon);
  return stmt;
}

StmtPtr Parser::parse_break() {
  auto stmt = std::make_unique<BreakStmt>();
  stmt->loc = peek().loc;
  advance();
  match(TokenKind::kSemicolon);
  return stmt;
}

StmtPtr Parser::parse_continue() {
  auto stmt = std::make_unique<ContinueStmt>();
  stmt->loc = peek().loc;
  advance();
  match(TokenKind::kSemicolon);
  return stmt;
}

StmtPtr Parser::parse_throw() {
  auto stmt = std::make_unique<ThrowStmt>();
  stmt->loc = peek().loc;
  advance();  // consume 'throw'
  stmt->value = parse_expr();
  match(TokenKind::kSemicolon);
  return stmt;
}

StmtPtr Parser::parse_try_catch() {
  auto stmt = std::make_unique<TryCatchStmt>();
  stmt->loc = peek().loc;
  advance();  // consume 'try'
  stmt->try_body = parse_block();
  while (check(TokenKind::kCatch)) {
    advance();  // consume 'catch'
    expect(TokenKind::kLParen);
    CatchClause clause;
    clause.var_name = expect(TokenKind::kIdent, "exception variable").text;
    expect(TokenKind::kColon);
    clause.type = parse_type_ref();
    expect(TokenKind::kRParen);
    clause.body = parse_block();
    stmt->catches.push_back(std::move(clause));
  }
  return stmt;
}

StmtPtr Parser::parse_expr_or_var_stmt() {
  if (is_var_decl_start()) {
    auto vd = parse_var_decl(current_var_kind());
    auto stmt = std::make_unique<VarDeclStmt>();
    stmt->loc = vd->loc;
    stmt->decl = std::move(vd);
    match(TokenKind::kSemicolon);
    return stmt;
  }
  auto expr = parse_expr();
  // Allow multiple statements on one line separated by ;
  auto stmt = std::make_unique<ExprStmt>();
  stmt->loc = expr->loc;
  stmt->expr = std::move(expr);
  match(TokenKind::kSemicolon);
  return stmt;
}

// ── Expression parsing ─────────────────────────────────────────────────────

ExprPtr Parser::parse_expr() { return parse_assign(); }

static BinaryOp assign_op_from_kind(TokenKind k) {
  switch (k) {
    case TokenKind::kEq:         return BinaryOp::kAssign;
    case TokenKind::kPlusEq:     return BinaryOp::kAddAssign;
    case TokenKind::kMinusEq:    return BinaryOp::kSubAssign;
    case TokenKind::kStarEq:     return BinaryOp::kMulAssign;
    case TokenKind::kSlashEq:    return BinaryOp::kDivAssign;
    case TokenKind::kPercentEq:  return BinaryOp::kModAssign;
    case TokenKind::kAmpEq:      return BinaryOp::kAndAssign;
    case TokenKind::kPipeEq:     return BinaryOp::kOrAssign;
    case TokenKind::kCaretEq:    return BinaryOp::kXorAssign;
    case TokenKind::kLShiftEq:   return BinaryOp::kLShiftAssign;
    case TokenKind::kRShiftEq:   return BinaryOp::kRShiftAssign;
    default: return BinaryOp::kAssign;
  }
}

ExprPtr Parser::parse_assign() {
  auto left = parse_logical_or();
  if (check(TokenKind::kEq) || check(TokenKind::kPlusEq) ||
      check(TokenKind::kMinusEq) || check(TokenKind::kStarEq) ||
      check(TokenKind::kSlashEq) || check(TokenKind::kPercentEq) ||
      check(TokenKind::kAmpEq) || check(TokenKind::kPipeEq) ||
      check(TokenKind::kCaretEq) || check(TokenKind::kLShiftEq) ||
      check(TokenKind::kRShiftEq)) {
    BinaryOp op = assign_op_from_kind(peek().kind);
    SourceLoc loc = peek().loc;
    advance();
    auto right = parse_assign();  // right-associative
    auto expr = std::make_unique<BinaryExpr>();
    expr->loc = loc;
    expr->op = op;
    expr->left = std::move(left);
    expr->right = std::move(right);
    return expr;
  }
  return left;
}

ExprPtr Parser::parse_logical_or() {
  auto left = parse_logical_and();
  while (check(TokenKind::kPipePipe)) {
    SourceLoc loc = peek().loc;
    advance();
    auto right = parse_logical_and();
    auto expr = std::make_unique<BinaryExpr>();
    expr->loc = loc; expr->op = BinaryOp::kLogOr;
    expr->left = std::move(left); expr->right = std::move(right);
    left = std::move(expr);
  }
  return left;
}

ExprPtr Parser::parse_logical_and() {
  auto left = parse_bitwise_or();
  while (check(TokenKind::kAmpAmp)) {
    SourceLoc loc = peek().loc;
    advance();
    auto right = parse_bitwise_or();
    auto expr = std::make_unique<BinaryExpr>();
    expr->loc = loc; expr->op = BinaryOp::kLogAnd;
    expr->left = std::move(left); expr->right = std::move(right);
    left = std::move(expr);
  }
  return left;
}

ExprPtr Parser::parse_bitwise_or() {
  auto left = parse_bitwise_xor();
  while (check(TokenKind::kPipe)) {
    SourceLoc loc = peek().loc; advance();
    auto right = parse_bitwise_xor();
    auto expr = std::make_unique<BinaryExpr>();
    expr->loc = loc; expr->op = BinaryOp::kOr;
    expr->left = std::move(left); expr->right = std::move(right);
    left = std::move(expr);
  }
  return left;
}

ExprPtr Parser::parse_bitwise_xor() {
  auto left = parse_bitwise_and();
  while (check(TokenKind::kCaret)) {
    SourceLoc loc = peek().loc; advance();
    auto right = parse_bitwise_and();
    auto expr = std::make_unique<BinaryExpr>();
    expr->loc = loc; expr->op = BinaryOp::kXor;
    expr->left = std::move(left); expr->right = std::move(right);
    left = std::move(expr);
  }
  return left;
}

ExprPtr Parser::parse_bitwise_and() {
  auto left = parse_equality();
  while (check(TokenKind::kAmp)) {
    SourceLoc loc = peek().loc; advance();
    auto right = parse_equality();
    auto expr = std::make_unique<BinaryExpr>();
    expr->loc = loc; expr->op = BinaryOp::kAnd;
    expr->left = std::move(left); expr->right = std::move(right);
    left = std::move(expr);
  }
  return left;
}

ExprPtr Parser::parse_equality() {
  auto left = parse_relational();
  while (check(TokenKind::kEqEq) || check(TokenKind::kBangEq)) {
    BinaryOp op = check(TokenKind::kEqEq) ? BinaryOp::kEq : BinaryOp::kNe;
    SourceLoc loc = peek().loc; advance();
    auto right = parse_relational();
    auto expr = std::make_unique<BinaryExpr>();
    expr->loc = loc; expr->op = op;
    expr->left = std::move(left); expr->right = std::move(right);
    left = std::move(expr);
  }
  return left;
}

ExprPtr Parser::parse_relational() {
  auto left = parse_shift();
  while (check(TokenKind::kLt) || check(TokenKind::kGt) ||
         check(TokenKind::kLtEq) || check(TokenKind::kGtEq)) {
    BinaryOp op;
    switch (peek().kind) {
      case TokenKind::kLt:   op = BinaryOp::kLt; break;
      case TokenKind::kGt:   op = BinaryOp::kGt; break;
      case TokenKind::kLtEq: op = BinaryOp::kLe; break;
      default:               op = BinaryOp::kGe; break;
    }
    SourceLoc loc = peek().loc; advance();
    auto right = parse_shift();
    auto expr = std::make_unique<BinaryExpr>();
    expr->loc = loc; expr->op = op;
    expr->left = std::move(left); expr->right = std::move(right);
    left = std::move(expr);
  }
  return left;
}

ExprPtr Parser::parse_shift() {
  auto left = parse_additive();
  while (check(TokenKind::kLShift) || check(TokenKind::kRShift)) {
    BinaryOp op = check(TokenKind::kLShift) ? BinaryOp::kLShift : BinaryOp::kRShift;
    SourceLoc loc = peek().loc; advance();
    auto right = parse_additive();
    auto expr = std::make_unique<BinaryExpr>();
    expr->loc = loc; expr->op = op;
    expr->left = std::move(left); expr->right = std::move(right);
    left = std::move(expr);
  }
  return left;
}

ExprPtr Parser::parse_additive() {
  auto left = parse_multiplicative();
  while (check(TokenKind::kPlus) || check(TokenKind::kMinus)) {
    BinaryOp op = check(TokenKind::kPlus) ? BinaryOp::kAdd : BinaryOp::kSub;
    SourceLoc loc = peek().loc; advance();
    auto right = parse_multiplicative();
    auto expr = std::make_unique<BinaryExpr>();
    expr->loc = loc; expr->op = op;
    expr->left = std::move(left); expr->right = std::move(right);
    left = std::move(expr);
  }
  return left;
}

ExprPtr Parser::parse_multiplicative() {
  auto left = parse_unary();
  while (check(TokenKind::kStar) || check(TokenKind::kSlash) ||
         check(TokenKind::kPercent)) {
    BinaryOp op;
    switch (peek().kind) {
      case TokenKind::kStar:    op = BinaryOp::kMul; break;
      case TokenKind::kSlash:   op = BinaryOp::kDiv; break;
      default:                  op = BinaryOp::kMod; break;
    }
    SourceLoc loc = peek().loc; advance();
    auto right = parse_unary();
    auto expr = std::make_unique<BinaryExpr>();
    expr->loc = loc; expr->op = op;
    expr->left = std::move(left); expr->right = std::move(right);
    left = std::move(expr);
  }
  return left;
}

ExprPtr Parser::parse_unary() {
  SourceLoc loc = peek().loc;
  if (check(TokenKind::kMinus)) {
    advance();
    auto expr = std::make_unique<UnaryExpr>();
    expr->loc = loc; expr->op = UnaryOp::kNeg;
    expr->operand = parse_unary();
    return expr;
  }
  if (check(TokenKind::kBang)) {
    advance();
    auto expr = std::make_unique<UnaryExpr>();
    expr->loc = loc; expr->op = UnaryOp::kNot;
    expr->operand = parse_unary();
    return expr;
  }
  if (check(TokenKind::kTilde)) {
    advance();
    auto expr = std::make_unique<UnaryExpr>();
    expr->loc = loc; expr->op = UnaryOp::kBitNot;
    expr->operand = parse_unary();
    return expr;
  }
  if (check(TokenKind::kPlusPlus)) {
    advance();
    auto expr = std::make_unique<UnaryExpr>();
    expr->loc = loc; expr->op = UnaryOp::kPreInc;
    expr->operand = parse_unary();
    return expr;
  }
  if (check(TokenKind::kMinusMinus)) {
    advance();
    auto expr = std::make_unique<UnaryExpr>();
    expr->loc = loc; expr->op = UnaryOp::kPreDec;
    expr->operand = parse_unary();
    return expr;
  }
  return parse_postfix();
}

bool Parser::looks_like_generic_call() const {
  // Current pos is at '<'. Scan forward for a balanced '>' followed by '('.
  size_t i = pos_ + 1;
  int depth = 1;
  while (i < tokens_.size() && !tokens_[i].is_eof()) {
    TokenKind k = tokens_[i].kind;
    if (k == TokenKind::kLt) {
      depth++;
    } else if (k == TokenKind::kGt) {
      depth--;
      if (depth == 0) {
        // Check if '(' follows '>'
        return (i + 1 < tokens_.size() &&
                tokens_[i + 1].kind == TokenKind::kLParen);
      }
    } else if (k == TokenKind::kEof || k == TokenKind::kSemicolon ||
               k == TokenKind::kRBrace || k == TokenKind::kLBrace) {
      return false;
    }
    ++i;
  }
  return false;
}

ExprPtr Parser::parse_postfix() {
  auto expr = parse_primary();

  // 处理泛型调用：Ident<T1,T2>(args) 或 func<0>(args)
  // 大写标识符（类型）和小写标识符（函数，如 get）均支持
  if (dynamic_cast<IdentExpr*>(expr.get()) &&
      check(TokenKind::kLt) && looks_like_generic_call()) {
    SourceLoc gloc = peek().loc;
    advance();  // consume '<'
    std::vector<TypeRefPtr> type_args;
    if (!check(TokenKind::kGt)) {
      type_args.push_back(parse_type_ref());
      while (match(TokenKind::kComma))
        type_args.push_back(parse_type_ref());
    }
    expect(TokenKind::kGt, "closing '>' in generic call");
    // Now expect '('
    if (check(TokenKind::kLParen)) {
      advance();
      auto call = std::make_unique<CallExpr>();
      call->loc = gloc;
      call->callee = std::move(expr);
      call->type_args = std::move(type_args);
      if (!check(TokenKind::kRParen)) call->args = parse_arg_list();
      expect(TokenKind::kRParen);
      expr = std::move(call);
    }
  }

  while (true) {
    SourceLoc loc = peek().loc;
    if (match(TokenKind::kDot)) {
      auto me = std::make_unique<MemberExpr>();
      me->loc = loc;
      me->object = std::move(expr);
      me->member = expect(TokenKind::kIdent, "after '.'").text;
      expr = std::move(me);
    } else if (match(TokenKind::kArrow)) {
      auto me = std::make_unique<MemberExpr>();
      me->loc = loc; me->is_arrow = true;
      me->object = std::move(expr);
      me->member = expect(TokenKind::kIdent, "after '->'").text;
      expr = std::move(me);
    } else if (match(TokenKind::kColonColon)) {
      // Scope resolution: EnumName::Value or Namespace::Name
      auto me = std::make_unique<MemberExpr>();
      me->loc = loc; me->is_scope = true;
      me->object = std::move(expr);
      me->member = expect(TokenKind::kIdent, "after '::'").text;
      expr = std::move(me);
    } else if (check(TokenKind::kLParen)) {
      // Function call
      advance();
      auto call = std::make_unique<CallExpr>();
      call->loc = loc;
      call->callee = std::move(expr);
      if (!check(TokenKind::kRParen)) {
        call->args = parse_arg_list();
      }
      expect(TokenKind::kRParen);
      expr = std::move(call);
    } else if (check(TokenKind::kLBracket)) {
      advance();
      auto ie = std::make_unique<IndexExpr>();
      ie->loc = loc;
      ie->object = std::move(expr);
      ie->index = parse_expr();
      expect(TokenKind::kRBracket);
      expr = std::move(ie);
    } else if (check(TokenKind::kPlusPlus)) {
      advance();
      auto ue = std::make_unique<UnaryExpr>();
      ue->loc = loc; ue->op = UnaryOp::kPostInc;
      ue->operand = std::move(expr);
      expr = std::move(ue);
    } else if (check(TokenKind::kMinusMinus)) {
      advance();
      auto ue = std::make_unique<UnaryExpr>();
      ue->loc = loc; ue->op = UnaryOp::kPostDec;
      ue->operand = std::move(expr);
      expr = std::move(ue);
    } else if (check(TokenKind::kDotDotDot)) {
      // args... — 包展开表达式
      advance();
      auto pe = std::make_unique<PackExpansionExpr>();
      pe->loc = loc;
      pe->inner = std::move(expr);
      expr = std::move(pe);
    } else {
      break;
    }
  }
  return expr;
}

std::vector<ExprPtr> Parser::parse_arg_list() {
  std::vector<ExprPtr> args;
  while (!check(TokenKind::kRParen) && !at_end()) {
    // Lambda as argument
    if (check(TokenKind::kLBrace)) {
      args.push_back(parse_lambda());
    } else {
      args.push_back(parse_expr());
    }
    if (!match(TokenKind::kComma)) break;
  }
  return args;
}

ExprPtr Parser::parse_lambda() {
  auto lambda = std::make_unique<LambdaExpr>();
  lambda->loc = peek().loc;
  advance();  // consume '{'

  // Parse params: a, b -> body or just -> body or just body
  // Check if there's a '->' to determine if params exist
  bool has_params = false;
  // Scan ahead for '->'
  {
    int depth = 0;
    size_t i = pos_;
    while (i < tokens_.size() && !tokens_[i].is_eof()) {
      if (tokens_[i].kind == TokenKind::kLBrace) depth++;
      else if (tokens_[i].kind == TokenKind::kRBrace) {
        if (depth == 0) break;
        depth--;
      } else if (tokens_[i].kind == TokenKind::kArrow && depth == 0) {
        has_params = true;
        break;
      }
      i++;
    }
  }

  if (has_params) {
    // Parse comma-separated param names (with optional types)
    while (!check(TokenKind::kArrow) && !check(TokenKind::kRBrace) &&
           !at_end()) {
      LambdaParam p;
      p.name = expect(TokenKind::kIdent, "lambda parameter").text;
      if (match(TokenKind::kColon)) p.type = parse_type_ref();
      lambda->params.push_back(std::move(p));
      if (!match(TokenKind::kComma)) break;
    }
    expect(TokenKind::kArrow, "in lambda");
  }

  // Body: either a single expression or multiple statements
  // For simplicity, parse as a block of statements
  while (!check(TokenKind::kRBrace) && !at_end()) {
    auto stmt = parse_stmt();
    if (stmt) lambda->body_stmts.push_back(std::move(stmt));
  }
  expect(TokenKind::kRBrace);
  return lambda;
}

ExprPtr Parser::parse_primary() {
  SourceLoc loc = peek().loc;

  if (check(TokenKind::kIntLit)) {
    auto e = std::make_unique<IntLitExpr>();
    e->loc = loc; e->value = peek().int_val;
    advance(); return e;
  }
  if (check(TokenKind::kFloatLit)) {
    auto e = std::make_unique<FloatLitExpr>();
    e->loc = loc; e->value = peek().float_val;
    advance(); return e;
  }
  if (check(TokenKind::kDoubleLit)) {
    auto e = std::make_unique<DoubleLitExpr>();
    e->loc = loc; e->value = peek().double_val;
    advance(); return e;
  }
  if (check(TokenKind::kStringLit)) {
    auto e = std::make_unique<StringLitExpr>();
    e->loc = loc; e->segments = peek().segments;
    advance(); return e;
  }
  if (check(TokenKind::kCharLit)) {
    auto e = std::make_unique<CharLitExpr>();
    e->loc = loc;
    e->value = peek().text.empty() ? '\0' : peek().text[0];
    advance(); return e;
  }
  if (check(TokenKind::kTrue)) {
    auto e = std::make_unique<BoolLitExpr>();
    e->loc = loc; e->value = true; advance(); return e;
  }
  if (check(TokenKind::kFalse)) {
    auto e = std::make_unique<BoolLitExpr>();
    e->loc = loc; e->value = false; advance(); return e;
  }
  if (check(TokenKind::kThis)) {
    auto e = std::make_unique<ThisExpr>(); e->loc = loc; advance(); return e;
  }
  if (check(TokenKind::kSuper)) {
    auto e = std::make_unique<SuperExpr>();
    e->loc = loc; advance();
    // super.member or super(args)
    if (match(TokenKind::kDot)) {
      e->member = expect(TokenKind::kIdent, "after 'super.'").text;
    } else if (match(TokenKind::kLParen)) {
      if (!check(TokenKind::kRParen)) e->args = parse_arg_list();
      expect(TokenKind::kRParen);
    }
    return e;
  }
  if (check(TokenKind::kLParen)) {
    advance();
    auto expr = parse_expr();
    expect(TokenKind::kRParen);
    return expr;
  }
  if (check(TokenKind::kLBrace)) {
    return parse_lambda();
  }
  if (check(TokenKind::kIdent)) {
    // sizeof...(T) — 包大小查询
    if (peek().text == "sizeof" && peek(1).kind == TokenKind::kDotDotDot) {
      advance();  // consume 'sizeof'
      advance();  // consume '...'
      expect(TokenKind::kLParen, "after 'sizeof...'");
      auto e = std::make_unique<SizeofPackExpr>();
      e->loc = loc;
      e->name = expect(TokenKind::kIdent, "pack name in sizeof...").text;
      expect(TokenKind::kRParen, "after sizeof...(name)");
      return e;
    }
    auto e = std::make_unique<IdentExpr>();
    e->loc = loc; e->name = advance().text;
    // Handle generic call: Ident<Type>(args) — detect by checking for <
    // We handle this in postfix (CallExpr with type_args)
    return e;
  }

  diag_.error(loc,
              std::string("expected expression, got ") +
                  token_kind_name(peek().kind),
              source_line(loc));
  // Return a dummy to keep parsing
  auto dummy = std::make_unique<IntLitExpr>();
  dummy->loc = loc; dummy->value = 0;
  advance();
  return dummy;
}

// ── Type references ────────────────────────────────────────────────────────

TypeRefPtr Parser::parse_type_ref() {
  // Optional reference: &Type
  if (check(TokenKind::kAmp)) {
    SourceLoc loc = peek().loc;
    advance();
    auto ref = std::make_unique<RefTypeRef>();
    ref->loc = loc;
    ref->inner = parse_type_ref_inner();
    return ref;
  }
  return parse_type_ref_inner();
}

TypeRefPtr Parser::parse_type_ref_inner() {
  SourceLoc loc = peek().loc;

  // 允许整数字面量作为非类型模板实参（如 get<0>(t) 中的 0）
  if (check(TokenKind::kIntLit)) {
    auto lit = std::make_unique<LitTypeRef>();
    lit->loc = loc;
    lit->value = std::to_string(peek().int_val);
    advance();
    return lit;
  }

  if (!check(TokenKind::kIdent)) {
    diag_.error(loc, "expected type name", source_line(loc));
    auto t = std::make_unique<SimpleTypeRef>();
    t->loc = loc; t->name = "Int";
    return t;
  }
  std::string name = advance().text;

  // Generic: Name<T, U>
  if (check(TokenKind::kLt)) {
    auto gen = std::make_unique<GenericTypeRef>();
    gen->loc = loc; gen->name = name;
    advance();  // consume '<'
    // Handle empty type args: Greater<>
    if (!check(TokenKind::kGt)) {
      gen->type_args.push_back(parse_type_ref());
      while (match(TokenKind::kComma)) {
        gen->type_args.push_back(parse_type_ref());
      }
    }
    expect(TokenKind::kGt, "closing '>' in type");
    // Name<T...> — 泛型类型后跟 ... 表示包展开
    if (check(TokenKind::kDotDotDot)) {
      advance();
      auto pack = std::make_unique<PackTypeRef>();
      pack->loc = loc; pack->inner = std::move(gen);
      return pack;
    }
    return gen;
  }

  auto simple = std::make_unique<SimpleTypeRef>();
  simple->loc = loc; simple->name = name;
  // T... — 简单类型名后跟 ... 表示包展开
  if (check(TokenKind::kDotDotDot)) {
    advance();
    auto pack = std::make_unique<PackTypeRef>();
    pack->loc = loc; pack->inner = std::move(simple);
    return pack;
  }
  return simple;
}

}  // namespace hke
