#pragma once
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "hke/ast.hpp"
#include "common/diag.hpp"

namespace hke {

// ── Type representation ────────────────────────────────────────────────────

enum class TypeKind {
  kUnknown,
  kVoid,
  kBool,
  kByte,
  kShort,
  kInt,
  kUInt,
  kLong,
  kULong,
  kFloat,
  kDouble,
  kChar,
  kString,
  kArray,
  kClass,
  kInterface,
  kEnum,
  kTemplate,
  kFunction,
  kRef,
};

struct TypeInfo {
  TypeKind kind = TypeKind::kUnknown;
  std::string name;  // For class/interface/enum types
  std::vector<std::shared_ptr<TypeInfo>> type_args;  // For generic types
  std::shared_ptr<TypeInfo> element_type;  // For Array/Ref

  bool is_numeric() const {
    return kind == TypeKind::kBool || kind == TypeKind::kByte ||
           kind == TypeKind::kShort || kind == TypeKind::kInt ||
           kind == TypeKind::kUInt || kind == TypeKind::kLong ||
           kind == TypeKind::kULong || kind == TypeKind::kFloat ||
           kind == TypeKind::kDouble;
  }

  bool is_integer() const {
    return kind == TypeKind::kBool || kind == TypeKind::kByte ||
           kind == TypeKind::kShort || kind == TypeKind::kInt ||
           kind == TypeKind::kUInt || kind == TypeKind::kLong ||
           kind == TypeKind::kULong;
  }

  int numeric_rank() const {
    switch (kind) {
      case TypeKind::kBool:   return 0;
      case TypeKind::kByte:   return 1;
      case TypeKind::kShort:  return 2;
      case TypeKind::kInt:    return 3;
      case TypeKind::kUInt:   return 4;
      case TypeKind::kLong:   return 5;
      case TypeKind::kULong:  return 6;
      case TypeKind::kFloat:  return 7;
      case TypeKind::kDouble: return 8;
      default: return -1;
    }
  }

  std::string to_string() const { return name.empty() ? "unknown" : name; }
};

using TypePtr = std::shared_ptr<TypeInfo>;

// ── Symbol table ───────────────────────────────────────────────────────────

struct Symbol {
  std::string name;
  TypePtr type;
  VarKind kind = VarKind::kVar;
  SourceLoc decl_loc;
  bool is_function = false;
  bool is_type = false;
  int param_count = -1;  // 函数形参数量，-1 = 未知（内置/导入函数）
};

class Scope {
 public:
  explicit Scope(Scope* parent = nullptr) : parent_(parent) {}

  void define(const std::string& name, Symbol sym) {
    syms_[name] = std::move(sym);
  }

  Symbol* lookup(const std::string& name) {
    auto it = syms_.find(name);
    if (it != syms_.end()) return &it->second;
    if (parent_) return parent_->lookup(name);
    return nullptr;
  }

  Symbol* lookup_local(const std::string& name) {
    auto it = syms_.find(name);
    if (it != syms_.end()) return &it->second;
    return nullptr;
  }

 private:
  Scope* parent_;
  std::unordered_map<std::string, Symbol> syms_;
};

// ── Semantic analyzer ──────────────────────────────────────────────────────

class Sema {
 public:
  explicit Sema(DiagEngine& diag,
                const std::vector<std::string>& lines = {},
                const std::string& lib_dir = "");

  void analyze(Program& prog);

 private:
  DiagEngine& diag_;
  const std::vector<std::string>& lines_;
  std::string lib_dir_;
  std::unordered_set<std::string> resolved_imports_;  // 防止重复解析
  std::unique_ptr<Scope> global_scope_;
  Scope* current_scope_;
  TypePtr current_return_type_;  // return type of enclosing function

  // Built-in types
  std::unordered_map<std::string, TypePtr> builtin_types_;

  // 未使用变量跟踪（每次进入函数体时启用）
  bool tracking_locals_ = false;
  std::unordered_map<std::string, SourceLoc> local_decls_;  // 函数内声明的局部变量
  std::unordered_set<std::string> local_used_;              // 函数内被读取过的标识符

  void init_builtins();
  TypePtr builtin(const std::string& name) const;

  // Scope management
  void push_scope();
  void pop_scope();

  // Analysis methods
  void resolve_imports(Program& prog);
  void resolve_import(const std::vector<std::string>& path, bool star);
  void register_lib_symbols(const std::string& fpath);
  void analyze_decl(Decl& decl);
  void analyze_var_decl(VarDecl& decl);
  void analyze_fun_decl(FunDecl& decl);
  void analyze_class_decl(ClassDecl& decl);
  void analyze_interface_decl(InterfaceDecl& decl);
  void analyze_enum_decl(EnumDecl& decl);

  void analyze_stmt(Stmt& stmt);
  void analyze_block(BlockStmt& block);
  void analyze_if(IfStmt& stmt);
  void analyze_for(ForStmt& stmt);
  void analyze_range_for(RangeForStmt& stmt);
  void analyze_while(WhileStmt& stmt);
  void analyze_do_while(DoWhileStmt& stmt);
  void analyze_loop(LoopStmt& stmt);
  void analyze_return(ReturnStmt& stmt);
  void analyze_try_catch(TryCatchStmt& stmt);

  TypePtr analyze_expr(Expr& expr);
  TypePtr analyze_binary(BinaryExpr& expr);
  TypePtr analyze_unary(UnaryExpr& expr);
  TypePtr analyze_call(CallExpr& expr);
  TypePtr analyze_member(MemberExpr& expr);
  TypePtr analyze_index(IndexExpr& expr);
  TypePtr analyze_lambda(LambdaExpr& expr);
  TypePtr analyze_string_lit(StringLitExpr& expr);

  TypePtr resolve_type_ref(const TypeRef& ref);

  // Source line helper for diagnostics
  std::string src_line(const SourceLoc& loc) const;

  // Compile-time constant check (for const declarations)
  bool is_compile_time_constant(const Expr& expr) const;

  // Operator type compatibility checks
  bool op_valid_for_types(BinaryOp op, TypePtr lhs, TypePtr rhs,
                          std::string& err_msg) const;
  bool unary_valid_for_type(UnaryOp op, TypePtr t,
                             std::string& err_msg) const;

  // Implicit conversion check
  bool is_convertible(TypePtr from, TypePtr to) const;
  TypePtr common_type(TypePtr a, TypePtr b) const;
};

}  // namespace hke
