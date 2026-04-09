#pragma once
#include <ostream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include "hke/ast.hpp"
#include "common/diag.hpp"

namespace hke {

// Maps HKE stdlib import paths to C++ includes and namespaces
struct StdlibMapping {
  std::vector<std::string> includes;   // e.g., {"<vector>"}
  std::string using_ns;                // e.g., "std::sort"
};

class CodeGen {
 public:
  CodeGen(std::ostream& out, DiagEngine& diag);

  void generate(const Program& prog);

  void set_lib_mode(bool v) { lib_mode_ = v; }
  void set_extra_preamble(const std::string& s) { extra_preamble_ = s; }

 private:
  std::ostream& out_;
  DiagEngine& diag_;
  int indent_ = 0;
  bool lib_mode_ = false;
  std::string extra_preamble_;
  std::unordered_set<std::string> emitted_includes_;
  std::vector<TemplateParam> pending_tmpl_params_;  // set by gen_template_decl
  std::vector<std::string> current_class_bases_;  // set by gen_class_decl

  // ── Helpers ────────────────────────────────────────────────────────────
  void emit(const std::string& s);
  void emit_line(const std::string& s = "");
  void indent();
  void dedent();
  std::string ind() const;

  // ── Include management ─────────────────────────────────────────────────
  void emit_include(const std::string& header);
  void emit_stdlib_includes(const Program& prog);
  void emit_preamble_helpers();
  StdlibMapping get_stdlib_mapping(const std::vector<std::string>& path) const;

  // ── Type conversion ────────────────────────────────────────────────────
  std::string type_to_cpp(const TypeRef& ref) const;
  std::string type_to_cpp_name(const std::string& name) const;

  // ── Declarations ───────────────────────────────────────────────────────
  void gen_decl(const Decl& decl);
  void gen_var_decl(const VarDecl& decl, bool in_class = false);
  void gen_fun_decl(const FunDecl& decl, const std::string& class_name = "",
                    bool is_interface_member = false);
  void gen_class_decl(const ClassDecl& decl);
  void gen_interface_decl(const InterfaceDecl& decl);
  void gen_enum_decl(const EnumDecl& decl);
  void gen_template_decl(const TemplateDecl& decl);

  // Class members
  void gen_class_body(const std::vector<ClassMember>& members,
                      const std::string& class_name,
                      bool is_interface = false);

  // ── Statements ─────────────────────────────────────────────────────────
  void gen_stmt(const Stmt& stmt);
  void gen_block(const std::vector<StmtPtr>& stmts, bool add_braces = true);
  void gen_if(const IfStmt& stmt);
  void gen_for(const ForStmt& stmt);
  void gen_range_for(const RangeForStmt& stmt);
  void gen_while(const WhileStmt& stmt);
  void gen_do_while(const DoWhileStmt& stmt);
  void gen_loop(const LoopStmt& stmt);
  void gen_return(const ReturnStmt& stmt);
  void gen_try_catch(const TryCatchStmt& stmt);

  // ── Expressions ────────────────────────────────────────────────────────
  std::string gen_expr(const Expr& expr);
  std::string gen_binary(const BinaryExpr& expr);
  std::string gen_unary(const UnaryExpr& expr);
  std::string gen_call(const CallExpr& expr);
  std::string gen_member(const MemberExpr& expr);
  std::string gen_index(const IndexExpr& expr);
  std::string gen_lambda(const LambdaExpr& expr);
  std::string gen_string_lit(const StringLitExpr& expr);
  std::string gen_string_segment_expr(const StringLitExpr& expr);

  // ── Param helpers ──────────────────────────────────────────────────────
  std::string gen_params(const std::vector<Param>& params);
  std::string gen_params_no_defaults(const std::vector<Param>& params);
  std::string gen_template_params(const std::vector<TemplateParam>& params);

  // Forward declaration helpers
  void emit_fun_forward_decl(const FunDecl& decl);

  // Special built-in function handling
  bool is_print_call(const CallExpr& expr, bool* newline) const;
  std::string gen_print_call(const CallExpr& expr, bool newline);

  // Type name → is a HKE primitive scalar
  bool is_primitive_type_name(const std::string& name) const;
};

}  // namespace hke
