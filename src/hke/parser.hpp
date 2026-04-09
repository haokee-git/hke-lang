#pragma once
#include <memory>
#include <vector>
#include "hke/ast.hpp"
#include "hke/token.hpp"
#include "common/diag.hpp"

namespace hke {

class Parser {
 public:
  Parser(std::vector<Token> tokens, DiagEngine& diag,
         const std::vector<std::string>& lines);

  std::unique_ptr<Program> parse(const std::string& filename);

 private:
  std::vector<Token> tokens_;
  size_t pos_ = 0;
  DiagEngine& diag_;
  const std::vector<std::string>& lines_;

  // ── Token helpers ──────────────────────────────────────────────────────
  const Token& peek(size_t offset = 0) const;
  const Token& advance();
  bool check(TokenKind k) const;
  bool match(TokenKind k);
  bool match(std::initializer_list<TokenKind> kinds);
  const Token& expect(TokenKind k, const char* context = "");
  bool at_end() const;

  std::string source_line(const SourceLoc& loc) const;

  // ── Top-level parsing ──────────────────────────────────────────────────
  DeclPtr parse_decl();
  std::unique_ptr<ImportDecl> parse_import();
  std::unique_ptr<VarDecl> parse_var_decl(VarKind kind);
  std::unique_ptr<FunDecl> parse_fun_decl(
      const std::vector<TemplateParam>& tmpl_params = {});
  std::unique_ptr<ClassDecl> parse_class_decl(
      const std::vector<TemplateParam>& tmpl_params = {});
  std::unique_ptr<InterfaceDecl> parse_interface_decl(
      const std::vector<TemplateParam>& tmpl_params = {});
  std::unique_ptr<EnumDecl> parse_enum_decl();
  std::unique_ptr<TemplateDecl> parse_template_decl();

  // Class body members
  void parse_class_body(std::vector<ClassMember>& members,
                        const std::string& class_name);
  ClassMember parse_class_member(Access access,
                                 const std::string& class_name);

  // ── Statement parsing ──────────────────────────────────────────────────
  StmtPtr parse_stmt();
  StmtPtr parse_block();
  StmtPtr parse_if();
  StmtPtr parse_for();
  StmtPtr parse_while();
  StmtPtr parse_do_while();
  StmtPtr parse_loop();
  StmtPtr parse_return();
  StmtPtr parse_break();
  StmtPtr parse_continue();
  StmtPtr parse_throw();
  StmtPtr parse_try_catch();
  StmtPtr parse_expr_or_var_stmt();

  // ── Expression parsing (Pratt-style) ──────────────────────────────────
  ExprPtr parse_expr();
  ExprPtr parse_assign();
  ExprPtr parse_logical_or();
  ExprPtr parse_logical_and();
  ExprPtr parse_bitwise_or();
  ExprPtr parse_bitwise_xor();
  ExprPtr parse_bitwise_and();
  ExprPtr parse_equality();
  ExprPtr parse_relational();
  ExprPtr parse_shift();
  ExprPtr parse_additive();
  ExprPtr parse_multiplicative();
  ExprPtr parse_unary();
  ExprPtr parse_postfix();
  ExprPtr parse_primary();
  ExprPtr parse_lambda();

  // ── Type reference parsing ─────────────────────────────────────────────
  TypeRefPtr parse_type_ref();
  TypeRefPtr parse_type_ref_inner();

  // ── Helpers ───────────────────────────────────────────────────────────
  std::vector<Param> parse_param_list();
  std::vector<ExprPtr> parse_arg_list();
  std::vector<TemplateParam> parse_template_param_list();

  bool is_var_decl_start() const;
  VarKind current_var_kind() const;
  // Returns true if current pos is '<' and it looks like generic type args
  // followed by '(' — used to disambiguate 'Type<T>()' from comparisons.
  bool looks_like_generic_call() const;
};

}  // namespace hke
