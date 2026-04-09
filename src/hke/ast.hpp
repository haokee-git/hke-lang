#pragma once
#include <memory>
#include <string>
#include <vector>
#include "common/source.hpp"
#include "hke/token.hpp"

namespace hke {

// ── Forward declarations ───────────────────────────────────────────────────
struct Decl;
struct Stmt;
struct Expr;
struct TypeRef;

using DeclPtr = std::unique_ptr<Decl>;
using StmtPtr = std::unique_ptr<Stmt>;
using ExprPtr = std::unique_ptr<Expr>;
using TypeRefPtr = std::unique_ptr<TypeRef>;

// ── Template parameters ────────────────────────────────────────────────────

struct TemplateParam {
  std::string name;           // 参数名，如 "T", "N", "Args"
  bool is_pack = false;       // class... T  (变参包)
  bool is_nontype = false;    // Int N  (非类型参数)
  std::string nontype_kind;   // "Int", "Long" 等（仅 is_nontype 时有效）
};

// ── Type References ────────────────────────────────────────────────────────

struct TypeRef {
  SourceLoc loc;
  virtual ~TypeRef() = default;
};

struct SimpleTypeRef : TypeRef {
  std::string name;  // e.g., "Int", "String"
};

struct GenericTypeRef : TypeRef {
  std::string name;                      // e.g., "Vector"
  std::vector<TypeRefPtr> type_args;     // e.g., <Int>
};

struct RefTypeRef : TypeRef {
  TypeRefPtr inner;  // T in &T
};

struct ArrayTypeRef : TypeRef {
  TypeRefPtr element;  // element type
};

// T... — 包展开类型（用于变参函数参数或返回类型）
struct PackTypeRef : TypeRef {
  TypeRefPtr inner;  // T in T...
};

// 字面量类型参数（用于 get<0> 等非类型模板实参）
struct LitTypeRef : TypeRef {
  std::string value;  // "0", "1", etc.
};

// ── Expressions ────────────────────────────────────────────────────────────

enum class UnaryOp {
  kNeg,    // -
  kNot,    // !
  kBitNot, // ~
  kPreInc, // ++x
  kPreDec, // --x
  kPostInc,// x++
  kPostDec,// x--
};

enum class BinaryOp {
  kAdd, kSub, kMul, kDiv, kMod,
  kAnd, kOr, kXor, kLShift, kRShift,
  kLogAnd, kLogOr,
  kEq, kNe, kLt, kGt, kLe, kGe,
  kAssign,
  kAddAssign, kSubAssign, kMulAssign, kDivAssign, kModAssign,
  kAndAssign, kOrAssign, kXorAssign, kLShiftAssign, kRShiftAssign,
};

struct Expr {
  SourceLoc loc;
  virtual ~Expr() = default;
};

struct IntLitExpr : Expr {
  long long value;
};

struct FloatLitExpr : Expr {
  float value;
};

struct DoubleLitExpr : Expr {
  double value;
};

// A string literal with optional interpolated segments
struct StringLitExpr : Expr {
  std::vector<StringSegment> segments;
};

struct CharLitExpr : Expr {
  char value;
};

struct BoolLitExpr : Expr {
  bool value;
};

struct IdentExpr : Expr {
  std::string name;
};

struct ThisExpr : Expr {};

struct SuperExpr : Expr {
  // super.member or super(args)
  std::string member;          // empty = constructor call
  std::vector<ExprPtr> args;   // for super(...)
};

struct UnaryExpr : Expr {
  UnaryOp op;
  ExprPtr operand;
};

struct BinaryExpr : Expr {
  BinaryOp op;
  ExprPtr left;
  ExprPtr right;
};

struct CallExpr : Expr {
  ExprPtr callee;
  std::vector<TypeRefPtr> type_args;  // for generic calls
  std::vector<ExprPtr> args;
};

struct MemberExpr : Expr {
  ExprPtr object;
  std::string member;
  bool is_arrow = false;  // -> vs .
  bool is_scope = false;  // :: scope resolution (e.g. EnumName::Value)
};

struct IndexExpr : Expr {
  ExprPtr object;
  ExprPtr index;
};

// Lambda: { params -> body_expr } or { params -> stmts }
struct LambdaParam {
  std::string name;
  TypeRefPtr type;  // optional
};

struct LambdaExpr : Expr {
  std::vector<LambdaParam> params;
  // Body: either a single expression or a block of statements
  ExprPtr body_expr;
  std::vector<StmtPtr> body_stmts;
};

// args... — 表达式包展开（用于变参函数调用实参）
struct PackExpansionExpr : Expr {
  ExprPtr inner;  // 被展开的表达式
};

// sizeof...(T) 或 sizeof...(args) — 包大小查询
struct SizeofPackExpr : Expr {
  std::string name;  // T 或 args
};

// ── Variable mutability ────────────────────────────────────────────────────

enum class VarKind { kVal, kVar, kConst };

// ── Declarations ──────────────────────────────────────────────────────────

struct Decl {
  SourceLoc loc;
  virtual ~Decl() = default;
};

struct ImportDecl : Decl {
  std::vector<std::string> path;  // e.g., ["algo", "sort"]
  bool star = false;              // import algo *
};

// A single variable in a multi-variable declaration (val a = 1, b: Int = 2)
struct VarEntry {
  SourceLoc loc;
  VarKind kind;
  bool is_ref = false;    // & modifier: val &a = b (reference binding)
  std::string name;
  TypeRefPtr type;        // optional explicit type
  ExprPtr init;           // optional initializer
};

struct VarDecl : Decl {
  std::vector<VarEntry> vars;  // supports multi-var on one line
};

// Function parameter
struct Param {
  SourceLoc loc;
  VarKind kind = VarKind::kVal;  // default val
  bool is_ref = false;            // & modifier
  bool is_pack = false;           // T... 变参包展开参数
  std::string name;
  TypeRefPtr type;
  ExprPtr default_val;  // optional default
};

struct FunDecl : Decl {
  std::string name;
  std::vector<TemplateParam> template_params;  // from outer template<>
  std::vector<Param> params;
  TypeRefPtr return_type;  // null = void/inferred
  std::vector<StmtPtr> body;
  bool is_operator = false;  // operator overload
  std::string op_symbol;     // e.g., "[]", "+"
};

// Access level
enum class Access { kPublic, kProtected, kPrivate, kDefault };

// Member of a class
struct ClassMember {
  Access access = Access::kDefault;
  // one of: var_decl, fun_decl, constructor
  std::unique_ptr<VarDecl> var_decl;
  std::unique_ptr<FunDecl> fun_decl;
  // Constructor stored as FunDecl with name == class name
};

struct ClassDecl : Decl {
  std::string name;
  std::vector<TemplateParam> template_params;
  std::vector<std::string> bases;    // extends A, B
  std::vector<std::string> ifaces;   // impl I1, I2
  std::vector<ClassMember> members;
};

struct InterfaceDecl : Decl {
  std::string name;
  std::vector<TemplateParam> template_params;
  std::vector<ClassMember> members;
};

struct EnumValue {
  std::string name;
  ExprPtr value;  // optional explicit value
};

struct EnumDecl : Decl {
  std::string name;
  std::vector<EnumValue> values;
};

// template<class T, class U> wrapping another top-level decl
struct TemplateDecl : Decl {
  std::vector<TemplateParam> params;
  DeclPtr inner;  // FunDecl or ClassDecl
};

// ── Statements ─────────────────────────────────────────────────────────────

struct Stmt {
  SourceLoc loc;
  virtual ~Stmt() = default;
};

struct BlockStmt : Stmt {
  std::vector<StmtPtr> stmts;
};

struct ExprStmt : Stmt {
  ExprPtr expr;
};

struct VarDeclStmt : Stmt {
  std::unique_ptr<VarDecl> decl;
};

struct IfStmt : Stmt {
  ExprPtr cond;
  StmtPtr then_branch;
  StmtPtr else_branch;  // null if no else
};

struct ForStmt : Stmt {
  // Standard for(init; cond; incr)
  StmtPtr init;   // VarDeclStmt or ExprStmt
  ExprPtr cond;
  ExprPtr incr;
  StmtPtr body;
};

struct RangeForStmt : Stmt {
  VarKind iter_kind;
  std::string iter_name;
  TypeRefPtr iter_type;  // optional
  ExprPtr range;
  StmtPtr body;
};

struct WhileStmt : Stmt {
  ExprPtr cond;
  StmtPtr body;
};

struct DoWhileStmt : Stmt {
  StmtPtr body;
  ExprPtr cond;
};

struct LoopStmt : Stmt {
  StmtPtr body;
};

struct ReturnStmt : Stmt {
  ExprPtr value;  // null = return void
};

struct BreakStmt : Stmt {};
struct ContinueStmt : Stmt {};

struct ThrowStmt : Stmt {
  ExprPtr value;
};

struct CatchClause {
  std::string var_name;
  TypeRefPtr type;
  StmtPtr body;
};

struct TryCatchStmt : Stmt {
  StmtPtr try_body;
  std::vector<CatchClause> catches;
};

// ── Program (top-level) ────────────────────────────────────────────────────

struct Program {
  std::string filename;
  std::vector<DeclPtr> decls;
};

}  // namespace hke
