#include "hke/sema.hpp"
#include <cassert>

namespace hke {

Sema::Sema(DiagEngine& diag) : diag_(diag) {
  global_scope_ = std::make_unique<Scope>();
  current_scope_ = global_scope_.get();
  init_builtins();
}

void Sema::init_builtins() {
  auto make = [&](const std::string& name, TypeKind kind) {
    auto t = std::make_shared<TypeInfo>();
    t->kind = kind; t->name = name;
    builtin_types_[name] = t;
    Symbol sym;
    sym.name = name; sym.type = t; sym.is_type = true;
    global_scope_->define(name, sym);
  };

  make("Bool",   TypeKind::kBool);
  make("Byte",   TypeKind::kByte);
  make("Short",  TypeKind::kShort);
  make("Int",    TypeKind::kInt);
  make("UInt",   TypeKind::kUInt);
  make("Long",   TypeKind::kLong);
  make("ULong",  TypeKind::kULong);
  make("Float",  TypeKind::kFloat);
  make("Double", TypeKind::kDouble);
  make("Char",   TypeKind::kChar);
  make("String", TypeKind::kString);
  make("Void",   TypeKind::kVoid);

  // Built-in functions
  auto void_t = builtin("Void");
  auto str_t  = builtin("String");

  auto def_fn = [&](const std::string& name, TypePtr ret) {
    Symbol sym; sym.name = name; sym.type = ret; sym.is_function = true;
    global_scope_->define(name, sym);
  };
  def_fn("print",   void_t);
  def_fn("println", void_t);
  def_fn("sort",    void_t);
}

TypePtr Sema::builtin(const std::string& name) const {
  auto it = builtin_types_.find(name);
  if (it != builtin_types_.end()) return it->second;
  auto t = std::make_shared<TypeInfo>();
  t->kind = TypeKind::kUnknown; t->name = name;
  return t;
}

void Sema::push_scope() {
  auto child = std::make_unique<Scope>(current_scope_);
  current_scope_ = child.release();
}

void Sema::pop_scope() {
  Scope* parent = current_scope_;
  // Note: In a production implementation, we'd track scope ownership.
  // For now we don't delete scopes (small memory leak acceptable for a
  // simple compiler).
  (void)parent;
}

void Sema::analyze(Program& prog) {
  // First pass: register all top-level declarations
  for (auto& decl : prog.decls) {
    if (auto* fd = dynamic_cast<FunDecl*>(decl.get())) {
      Symbol sym;
      sym.name = fd->name; sym.is_function = true;
      sym.type = builtin("Void"); sym.decl_loc = fd->loc;
      global_scope_->define(fd->name, sym);
    } else if (auto* cd = dynamic_cast<ClassDecl*>(decl.get())) {
      auto t = std::make_shared<TypeInfo>();
      t->kind = TypeKind::kClass; t->name = cd->name;
      builtin_types_[cd->name] = t;
      Symbol sym;
      sym.name = cd->name; sym.type = t; sym.is_type = true;
      global_scope_->define(cd->name, sym);
    } else if (auto* id = dynamic_cast<InterfaceDecl*>(decl.get())) {
      auto t = std::make_shared<TypeInfo>();
      t->kind = TypeKind::kInterface; t->name = id->name;
      builtin_types_[id->name] = t;
      Symbol sym;
      sym.name = id->name; sym.type = t; sym.is_type = true;
      global_scope_->define(id->name, sym);
    } else if (auto* ed = dynamic_cast<EnumDecl*>(decl.get())) {
      auto t = std::make_shared<TypeInfo>();
      t->kind = TypeKind::kEnum; t->name = ed->name;
      builtin_types_[ed->name] = t;
      Symbol sym;
      sym.name = ed->name; sym.type = t; sym.is_type = true;
      global_scope_->define(ed->name, sym);
    } else if (auto* td = dynamic_cast<TemplateDecl*>(decl.get())) {
      if (td->inner) {
        if (auto* tfd = dynamic_cast<FunDecl*>(td->inner.get())) {
          Symbol sym;
          sym.name = tfd->name; sym.is_function = true;
          sym.type = builtin("Void"); sym.decl_loc = tfd->loc;
          global_scope_->define(tfd->name, sym);
        }
      }
    }
  }

  // Second pass: analyze bodies
  for (auto& decl : prog.decls) {
    analyze_decl(*decl);
  }
}

void Sema::analyze_decl(Decl& decl) {
  if (auto* d = dynamic_cast<FunDecl*>(&decl)) {
    analyze_fun_decl(*d);
  } else if (auto* d = dynamic_cast<VarDecl*>(&decl)) {
    analyze_var_decl(*d);
  } else if (auto* d = dynamic_cast<ClassDecl*>(&decl)) {
    analyze_class_decl(*d);
  } else if (auto* d = dynamic_cast<InterfaceDecl*>(&decl)) {
    analyze_interface_decl(*d);
  } else if (auto* d = dynamic_cast<EnumDecl*>(&decl)) {
    analyze_enum_decl(*d);
  } else if (auto* d = dynamic_cast<TemplateDecl*>(&decl)) {
    if (d->inner) analyze_decl(*d->inner);
  }
  // ImportDecl requires no semantic analysis
}

void Sema::analyze_var_decl(VarDecl& decl) {
  for (auto& entry : decl.vars) {
    TypePtr type;
    if (entry.type) {
      type = resolve_type_ref(*entry.type);
    }
    if (entry.init) {
      TypePtr init_type = analyze_expr(*entry.init);
      if (!type) type = init_type;
    }
    if (!type) {
      type = builtin("Int");  // fallback
    }
    Symbol sym;
    sym.name = entry.name; sym.type = type; sym.kind = entry.kind;
    sym.decl_loc = entry.loc;
    current_scope_->define(entry.name, sym);
  }
}

void Sema::analyze_fun_decl(FunDecl& decl) {
  TypePtr ret_type = decl.return_type ? resolve_type_ref(*decl.return_type)
                                      : builtin("Void");

  auto saved_ret = current_return_type_;
  current_return_type_ = ret_type;

  push_scope();
  for (auto& p : decl.params) {
    TypePtr ptype = p.type ? resolve_type_ref(*p.type) : builtin("Int");
    Symbol sym;
    sym.name = p.name; sym.type = ptype; sym.kind = p.kind;
    sym.decl_loc = p.loc;
    current_scope_->define(p.name, sym);
  }

  for (auto& stmt : decl.body) {
    if (stmt) analyze_stmt(*stmt);
  }

  pop_scope();
  current_return_type_ = saved_ret;
}

void Sema::analyze_class_decl(ClassDecl& decl) {
  push_scope();
  // Define 'this'
  auto self_type = std::make_shared<TypeInfo>();
  self_type->kind = TypeKind::kClass;
  self_type->name = decl.name;
  Symbol this_sym;
  this_sym.name = "this"; this_sym.type = self_type;
  current_scope_->define("this", this_sym);

  for (auto& m : decl.members) {
    if (m.fun_decl) analyze_fun_decl(*m.fun_decl);
    if (m.var_decl)  analyze_var_decl(*m.var_decl);
  }
  pop_scope();
}

void Sema::analyze_interface_decl(InterfaceDecl& decl) {
  push_scope();
  for (auto& m : decl.members) {
    if (m.fun_decl) analyze_fun_decl(*m.fun_decl);
  }
  pop_scope();
}

void Sema::analyze_enum_decl(EnumDecl& decl) {
  TypePtr enum_type = builtin(decl.name);
  for (auto& v : decl.values) {
    Symbol sym;
    sym.name = v.name; sym.type = enum_type;
    current_scope_->define(v.name, sym);
    if (v.value) analyze_expr(*v.value);
  }
}

void Sema::analyze_stmt(Stmt& stmt) {
  if (auto* s = dynamic_cast<BlockStmt*>(&stmt)) {
    analyze_block(*s);
  } else if (auto* s = dynamic_cast<VarDeclStmt*>(&stmt)) {
    if (s->decl) analyze_var_decl(*s->decl);
  } else if (auto* s = dynamic_cast<ExprStmt*>(&stmt)) {
    if (s->expr) analyze_expr(*s->expr);
  } else if (auto* s = dynamic_cast<IfStmt*>(&stmt)) {
    analyze_if(*s);
  } else if (auto* s = dynamic_cast<ForStmt*>(&stmt)) {
    analyze_for(*s);
  } else if (auto* s = dynamic_cast<RangeForStmt*>(&stmt)) {
    analyze_range_for(*s);
  } else if (auto* s = dynamic_cast<WhileStmt*>(&stmt)) {
    analyze_while(*s);
  } else if (auto* s = dynamic_cast<DoWhileStmt*>(&stmt)) {
    analyze_do_while(*s);
  } else if (auto* s = dynamic_cast<LoopStmt*>(&stmt)) {
    analyze_loop(*s);
  } else if (auto* s = dynamic_cast<ReturnStmt*>(&stmt)) {
    analyze_return(*s);
  } else if (auto* s = dynamic_cast<TryCatchStmt*>(&stmt)) {
    analyze_try_catch(*s);
  } else if (dynamic_cast<BreakStmt*>(&stmt) ||
             dynamic_cast<ContinueStmt*>(&stmt)) {
    // nothing to analyze
  } else if (auto* s = dynamic_cast<ThrowStmt*>(&stmt)) {
    if (s->value) analyze_expr(*s->value);
  }
}

void Sema::analyze_block(BlockStmt& block) {
  push_scope();
  for (auto& stmt : block.stmts) {
    if (stmt) analyze_stmt(*stmt);
  }
  pop_scope();
}

void Sema::analyze_if(IfStmt& stmt) {
  if (stmt.cond) analyze_expr(*stmt.cond);
  if (stmt.then_branch) analyze_stmt(*stmt.then_branch);
  if (stmt.else_branch) analyze_stmt(*stmt.else_branch);
}

void Sema::analyze_for(ForStmt& stmt) {
  push_scope();
  if (stmt.init) analyze_stmt(*stmt.init);
  if (stmt.cond) analyze_expr(*stmt.cond);
  if (stmt.incr) analyze_expr(*stmt.incr);
  if (stmt.body) analyze_stmt(*stmt.body);
  pop_scope();
}

void Sema::analyze_range_for(RangeForStmt& stmt) {
  push_scope();
  TypePtr range_type = stmt.range ? analyze_expr(*stmt.range) : builtin("Int");
  // Create iterator symbol
  Symbol sym;
  sym.name = stmt.iter_name; sym.kind = stmt.iter_kind;
  sym.type = builtin("Int");  // simplified: use element type
  current_scope_->define(stmt.iter_name, sym);
  if (stmt.body) analyze_stmt(*stmt.body);
  pop_scope();
}

void Sema::analyze_while(WhileStmt& stmt) {
  if (stmt.cond) analyze_expr(*stmt.cond);
  if (stmt.body) analyze_stmt(*stmt.body);
}

void Sema::analyze_do_while(DoWhileStmt& stmt) {
  if (stmt.body) analyze_stmt(*stmt.body);
  if (stmt.cond) analyze_expr(*stmt.cond);
}

void Sema::analyze_loop(LoopStmt& stmt) {
  if (stmt.body) analyze_stmt(*stmt.body);
}

void Sema::analyze_return(ReturnStmt& stmt) {
  if (stmt.value) {
    TypePtr vt = analyze_expr(*stmt.value);
    if (current_return_type_ &&
        current_return_type_->kind != TypeKind::kVoid &&
        current_return_type_->kind != TypeKind::kUnknown) {
      if (!is_convertible(vt, current_return_type_)) {
        diag_.warning(stmt.loc,
                      "return type mismatch: returning '" + vt->to_string() +
                          "' from function expecting '" +
                          current_return_type_->to_string() + "'");
      }
    }
  }
}

void Sema::analyze_try_catch(TryCatchStmt& stmt) {
  if (stmt.try_body) analyze_stmt(*stmt.try_body);
  for (auto& c : stmt.catches) {
    push_scope();
    TypePtr ct = c.type ? resolve_type_ref(*c.type) : builtin("Int");
    Symbol sym;
    sym.name = c.var_name; sym.type = ct;
    current_scope_->define(c.var_name, sym);
    if (c.body) analyze_stmt(*c.body);
    pop_scope();
  }
}

TypePtr Sema::analyze_expr(Expr& expr) {
  if (auto* e = dynamic_cast<IntLitExpr*>(&expr))    return builtin("Int");
  if (auto* e = dynamic_cast<FloatLitExpr*>(&expr))  return builtin("Float");
  if (auto* e = dynamic_cast<DoubleLitExpr*>(&expr)) return builtin("Double");
  if (auto* e = dynamic_cast<CharLitExpr*>(&expr))   return builtin("Char");
  if (auto* e = dynamic_cast<BoolLitExpr*>(&expr))   return builtin("Bool");
  if (auto* e = dynamic_cast<StringLitExpr*>(&expr)) {
    return analyze_string_lit(*e);
  }
  if (auto* e = dynamic_cast<BinaryExpr*>(&expr))  return analyze_binary(*e);
  if (auto* e = dynamic_cast<UnaryExpr*>(&expr))   return analyze_unary(*e);
  if (auto* e = dynamic_cast<CallExpr*>(&expr))    return analyze_call(*e);
  if (auto* e = dynamic_cast<MemberExpr*>(&expr))  return analyze_member(*e);
  if (auto* e = dynamic_cast<IndexExpr*>(&expr))   return analyze_index(*e);
  if (auto* e = dynamic_cast<LambdaExpr*>(&expr))  return analyze_lambda(*e);
  if (auto* e = dynamic_cast<ThisExpr*>(&expr)) {
    auto* sym = current_scope_->lookup("this");
    return sym ? sym->type : builtin("Void");
  }
  if (auto* e = dynamic_cast<SuperExpr*>(&expr)) {
    return builtin("Void");  // simplified
  }
  if (auto* e = dynamic_cast<IdentExpr*>(&expr)) {
    auto* sym = current_scope_->lookup(e->name);
    if (!sym) {
      diag_.warning(e->loc, "undefined identifier '" + e->name + "'");
      return builtin("Int");
    }
    return sym->type ? sym->type : builtin("Int");
  }
  return builtin("Int");
}

TypePtr Sema::analyze_string_lit(StringLitExpr& expr) {
  for (auto& seg : expr.segments) {
    if (seg.is_expr) {
      // The expression text needs to be re-parsed; for sema purposes
      // we just note it exists.
    }
  }
  return builtin("String");
}

TypePtr Sema::analyze_binary(BinaryExpr& expr) {
  TypePtr lt = expr.left  ? analyze_expr(*expr.left)  : builtin("Int");
  TypePtr rt = expr.right ? analyze_expr(*expr.right) : builtin("Int");

  switch (expr.op) {
    case BinaryOp::kEq:
    case BinaryOp::kNe:
    case BinaryOp::kLt:
    case BinaryOp::kGt:
    case BinaryOp::kLe:
    case BinaryOp::kGe:
    case BinaryOp::kLogAnd:
    case BinaryOp::kLogOr:
      return builtin("Bool");
    case BinaryOp::kAssign:
    case BinaryOp::kAddAssign:
    case BinaryOp::kSubAssign:
    case BinaryOp::kMulAssign:
    case BinaryOp::kDivAssign:
    case BinaryOp::kModAssign:
    case BinaryOp::kAndAssign:
    case BinaryOp::kOrAssign:
    case BinaryOp::kXorAssign:
    case BinaryOp::kLShiftAssign:
    case BinaryOp::kRShiftAssign:
      return lt;
    default:
      return common_type(lt, rt);
  }
}

TypePtr Sema::analyze_unary(UnaryExpr& expr) {
  TypePtr t = expr.operand ? analyze_expr(*expr.operand) : builtin("Int");
  if (expr.op == UnaryOp::kNot) return builtin("Bool");
  return t;
}

TypePtr Sema::analyze_call(CallExpr& expr) {
  TypePtr callee_type = expr.callee ? analyze_expr(*expr.callee) : builtin("Void");
  for (auto& arg : expr.args) {
    if (arg) analyze_expr(*arg);
  }
  // For now, return unknown — real type inference would need function signatures
  return builtin("Int");
}

TypePtr Sema::analyze_member(MemberExpr& expr) {
  if (expr.object) analyze_expr(*expr.object);
  return builtin("Int");  // simplified
}

TypePtr Sema::analyze_index(IndexExpr& expr) {
  if (expr.object) analyze_expr(*expr.object);
  if (expr.index)  analyze_expr(*expr.index);
  return builtin("Int");  // simplified
}

TypePtr Sema::analyze_lambda(LambdaExpr& expr) {
  push_scope();
  for (auto& p : expr.params) {
    TypePtr ptype = p.type ? resolve_type_ref(*p.type) : builtin("Int");
    Symbol sym;
    sym.name = p.name; sym.type = ptype;
    current_scope_->define(p.name, sym);
  }
  if (expr.body_expr) analyze_expr(*expr.body_expr);
  for (auto& s : expr.body_stmts) {
    if (s) analyze_stmt(*s);
  }
  pop_scope();
  auto ft = std::make_shared<TypeInfo>();
  ft->kind = TypeKind::kFunction; ft->name = "lambda";
  return ft;
}

TypePtr Sema::resolve_type_ref(const TypeRef& ref) {
  if (auto* r = dynamic_cast<const SimpleTypeRef*>(&ref)) {
    auto it = builtin_types_.find(r->name);
    if (it != builtin_types_.end()) return it->second;
    // Unknown type — create a placeholder
    auto t = std::make_shared<TypeInfo>();
    t->kind = TypeKind::kClass; t->name = r->name;
    return t;
  }
  if (auto* r = dynamic_cast<const GenericTypeRef*>(&ref)) {
    auto t = std::make_shared<TypeInfo>();
    t->kind = TypeKind::kClass; t->name = r->name;
    for (auto& ta : r->type_args) {
      if (ta) t->type_args.push_back(resolve_type_ref(*ta));
    }
    return t;
  }
  if (auto* r = dynamic_cast<const RefTypeRef*>(&ref)) {
    auto t = std::make_shared<TypeInfo>();
    t->kind = TypeKind::kRef; t->name = "ref";
    if (r->inner) t->element_type = resolve_type_ref(*r->inner);
    return t;
  }
  return builtin("Int");
}

bool Sema::is_convertible(TypePtr from, TypePtr to) const {
  if (!from || !to) return true;
  if (from->name == to->name) return true;
  if (from->is_numeric() && to->is_numeric()) return true;
  return false;
}

TypePtr Sema::common_type(TypePtr a, TypePtr b) const {
  if (!a) return b;
  if (!b) return a;
  if (a->name == b->name) return a;
  if (a->is_numeric() && b->is_numeric()) {
    return a->numeric_rank() >= b->numeric_rank() ? a : b;
  }
  return a;
}

}  // namespace hke
