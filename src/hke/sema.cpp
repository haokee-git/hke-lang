#include "hke/sema.hpp"
#include "hke/lexer.hpp"
#include "hke/parser.hpp"
#include <cassert>
#include <algorithm>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

namespace hke {

Sema::Sema(DiagEngine& diag, const std::vector<std::string>& lines,
           const std::string& lib_dir)
    : diag_(diag), lines_(lines), lib_dir_(lib_dir) {
  global_scope_ = std::make_unique<Scope>();
  current_scope_ = global_scope_.get();
  init_builtins();
}

std::string Sema::src_line(const SourceLoc& loc) const {
  if (loc.line == 0 || loc.line > lines_.size()) return "";
  return lines_[loc.line - 1];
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
  def_fn("sort",      void_t);

  // 变参/内置函数（param_count=-1 跳过实参数量检查）
  auto def_variadic = [&](const std::string& name, TypePtr ret) {
    Symbol sym; sym.name = name; sym.is_function = true;
    sym.type = ret; sym.param_count = -1;
    global_scope_->define(name, sym);
  };

  // IO 函数（来自 lib/io.hke prelude，sema 层面注册以避免 undefined 警告）
  def_variadic("print",    void_t);
  def_variadic("println",  void_t);
  def_variadic("eprint",   void_t);
  def_variadic("eprintln", void_t);
  def_variadic("readLine", str_t);

  // toString：编译器内置，codegen 拦截为 __hke::tostr
  def_variadic("toString", str_t);

  // IO 底层原语：codegen 拦截为 __hke:: 命名空间函数
  def_variadic("__hke_stdout_fp", builtin("Long"));
  def_variadic("__hke_stderr_fp", builtin("Long"));
  def_variadic("__hke_fopen",     builtin("Long"));
  def_variadic("__hke_fwrite",       void_t);
  def_variadic("__hke_fflush",       void_t);
  def_variadic("__hke_fclose",       void_t);
  def_variadic("__hke_set_buf_size", void_t);

  // preamble 注入的变参模板函数
  def_variadic("get",       void_t);
  def_variadic("makeTuple", void_t);

  // io.hke prelude 类型和全局变量（直接注册，确保不依赖 register_lib_symbols 的成功）
  auto def_class = [&](const std::string& name) {
    auto t = std::make_shared<TypeInfo>();
    t->kind = TypeKind::kClass; t->name = name;
    builtin_types_[name] = t;
    Symbol sym; sym.name = name; sym.type = t; sym.is_type = true;
    global_scope_->define(name, sym);
  };
  def_class("OStream");
  def_class("OMode");

  auto def_global = [&](const std::string& name, const std::string& type_name) {
    Symbol sym; sym.name = name; sym.type = builtin(type_name);
    global_scope_->define(name, sym);
  };
  def_global("stdout", "OStream");
  def_global("stderr", "OStream");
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

// ── Import resolution ──────────────────────────────────────────────────────

static bool sema_is_dir(const std::string& path) {
#ifdef _WIN32
  DWORD attr = GetFileAttributesA(path.c_str());
  return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
#else
  struct stat st;
  return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

static std::vector<std::string> sema_list_stems(const std::string& dir) {
  std::vector<std::string> stems;
#ifdef _WIN32
  WIN32_FIND_DATAA fd;
  std::string pat = dir + "\\*.hke";
  HANDLE h = FindFirstFileA(pat.c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return stems;
  do {
    std::string name = fd.cFileName;
    if (name.size() > 4)
      stems.push_back(name.substr(0, name.size() - 4));
  } while (FindNextFileA(h, &fd));
  FindClose(h);
#else
  DIR* d = opendir(dir.c_str());
  if (!d) return stems;
  while (auto* e = readdir(d)) {
    std::string name = e->d_name;
    if (name.size() > 4 && name.substr(name.size() - 4) == ".hke")
      stems.push_back(name.substr(0, name.size() - 4));
  }
  closedir(d);
#endif
  std::sort(stems.begin(), stems.end());
  return stems;
}

static std::string sema_read_file(const std::string& path) {
  std::ifstream f(path);
  if (!f.is_open()) return "";
  std::ostringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

void Sema::resolve_imports(Program& prog) {
  if (lib_dir_.empty()) return;
  for (auto& decl : prog.decls) {
    if (auto* imp = dynamic_cast<ImportDecl*>(decl.get())) {
      resolve_import(imp->path, imp->star);
    }
  }
}

void Sema::resolve_import(const std::vector<std::string>& path, bool star) {
  std::string base = lib_dir_;
  if (!base.empty() && base.back() != '/' && base.back() != '\\')
    base += '/';
  for (size_t i = 0; i < path.size(); ++i) {
    if (i > 0) base += '/';
    base += path[i];
  }

  if (star) {
    if (!sema_is_dir(base)) return;
    auto stems = sema_list_stems(base);
    for (auto& stem : stems) {
      auto sub = path;
      sub.push_back(stem);
      resolve_import(sub, false);
    }
    return;
  }

  // 构造 key 防止重复
  std::string key;
  for (size_t i = 0; i < path.size(); ++i) {
    if (i > 0) key += ".";
    key += path[i];
  }
  if (resolved_imports_.count(key)) return;
  resolved_imports_.insert(key);

  register_lib_symbols(base + ".hke");
}

void Sema::register_lib_symbols(const std::string& fpath) {
  std::string source = sema_read_file(fpath);
  if (source.empty()) return;

  DiagEngine lib_diag(false);
  Lexer lexer(fpath, source, lib_diag);
  auto tokens = lexer.tokenize();
  if (lib_diag.has_errors()) return;

  Parser parser(std::move(tokens), lib_diag, lexer.lines());
  auto prog = parser.parse(fpath);
  if (!prog || lib_diag.has_errors()) return;

  // 递归解析该 lib 文件中的 import
  for (auto& decl : prog->decls) {
    if (auto* imp = dynamic_cast<ImportDecl*>(decl.get())) {
      resolve_import(imp->path, imp->star);
    }
  }

  // 注册顶层符号到全局作用域
  for (auto& decl : prog->decls) {
    if (auto* fd = dynamic_cast<FunDecl*>(decl.get())) {
      if (!global_scope_->lookup_local(fd->name)) {
        Symbol sym;
        sym.name = fd->name; sym.is_function = true;
        sym.type = builtin("Void"); sym.decl_loc = fd->loc;
        { bool vp = false; for (auto& p : fd->params) if (p.is_pack) { vp=true; break; } sym.param_count = vp ? -1 : (int)fd->params.size(); }
        global_scope_->define(fd->name, sym);
      }
    } else if (auto* cd = dynamic_cast<ClassDecl*>(decl.get())) {
      if (!global_scope_->lookup_local(cd->name)) {
        auto t = std::make_shared<TypeInfo>();
        t->kind = TypeKind::kClass; t->name = cd->name;
        builtin_types_[cd->name] = t;
        Symbol sym;
        sym.name = cd->name; sym.type = t; sym.is_type = true;
        global_scope_->define(cd->name, sym);
      }
    } else if (auto* id = dynamic_cast<InterfaceDecl*>(decl.get())) {
      if (!global_scope_->lookup_local(id->name)) {
        auto t = std::make_shared<TypeInfo>();
        t->kind = TypeKind::kInterface; t->name = id->name;
        builtin_types_[id->name] = t;
        Symbol sym;
        sym.name = id->name; sym.type = t; sym.is_type = true;
        global_scope_->define(id->name, sym);
      }
    } else if (auto* ed = dynamic_cast<EnumDecl*>(decl.get())) {
      if (!global_scope_->lookup_local(ed->name)) {
        auto t = std::make_shared<TypeInfo>();
        t->kind = TypeKind::kEnum; t->name = ed->name;
        builtin_types_[ed->name] = t;
        Symbol sym;
        sym.name = ed->name; sym.type = t; sym.is_type = true;
        global_scope_->define(ed->name, sym);
      }
    } else if (auto* td = dynamic_cast<TemplateDecl*>(decl.get())) {
      if (td->inner) {
        if (auto* tcd = dynamic_cast<ClassDecl*>(td->inner.get())) {
          if (!global_scope_->lookup_local(tcd->name)) {
            auto t = std::make_shared<TypeInfo>();
            t->kind = TypeKind::kClass; t->name = tcd->name;
            builtin_types_[tcd->name] = t;
            Symbol sym;
            sym.name = tcd->name; sym.type = t; sym.is_type = true;
            global_scope_->define(tcd->name, sym);
          }
        } else if (auto* tfd = dynamic_cast<FunDecl*>(td->inner.get())) {
          if (!global_scope_->lookup_local(tfd->name)) {
            Symbol sym;
            sym.name = tfd->name; sym.is_function = true;
            sym.type = builtin("Void"); sym.decl_loc = tfd->loc;
            { bool vp = false; for (auto& p : tfd->params) if (p.is_pack) { vp=true; break; } sym.param_count = vp ? -1 : (int)tfd->params.size(); }
            global_scope_->define(tfd->name, sym);
          }
        }
      }
    } else if (auto* vd = dynamic_cast<VarDecl*>(decl.get())) {
      // 全局变量（如 val stdout: OStream = ...）
      for (auto& entry : vd->vars) {
        if (!global_scope_->lookup_local(entry.name)) {
          Symbol sym;
          sym.name = entry.name;
          // 尝试从类型注解中解析类型名
          if (entry.type) {
            if (auto* sr = dynamic_cast<const SimpleTypeRef*>(entry.type.get())) {
              sym.type = builtin(sr->name);
            } else {
              sym.type = builtin("auto");
            }
          } else {
            sym.type = builtin("auto");
          }
          global_scope_->define(entry.name, sym);
        }
      }
    }
  }
}

void Sema::analyze(Program& prog) {
  // Pass 0: 先加载隐式 io.hke prelude，再处理用户显式 import
  if (!lib_dir_.empty()) {
    resolve_import({"io"}, false);
  }
  resolve_imports(prog);

  // First pass: register all top-level declarations
  for (auto& decl : prog.decls) {
    if (auto* fd = dynamic_cast<FunDecl*>(decl.get())) {
      Symbol sym;
      sym.name = fd->name; sym.is_function = true;
      sym.type = builtin("Void"); sym.decl_loc = fd->loc;
      sym.param_count = (int)fd->params.size();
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

      // const must be initialized with a compile-time constant expression
      if (entry.kind == VarKind::kConst &&
          !is_compile_time_constant(*entry.init)) {
        diag_.error(entry.loc,
                    "const variable '" + entry.name +
                        "' must be initialized with a compile-time constant",
                    src_line(entry.loc));
      }

      // 基础类型赋值兼容性检查（只对内置基础类型生效，避免误报用户自定义类型）
      if (type && init_type &&
          type->kind != TypeKind::kUnknown &&
          init_type->kind != TypeKind::kUnknown &&
          type->kind != TypeKind::kClass &&
          type->kind != TypeKind::kInterface &&
          type->kind != TypeKind::kTemplate &&
          !is_convertible(init_type, type)) {
        diag_.warning(entry.loc,
                      "type mismatch: cannot assign '" + init_type->to_string() +
                          "' to '" + entry.name + "' declared as '" +
                          type->to_string() + "'",
                      src_line(entry.loc));
      }
    } else if (entry.kind == VarKind::kConst) {
      diag_.error(entry.loc,
                  "const variable '" + entry.name +
                      "' must have an initializer",
                  src_line(entry.loc));
    }
    if (!type) {
      type = builtin("Int");  // fallback
    }
    Symbol sym;
    sym.name = entry.name; sym.type = type; sym.kind = entry.kind;
    sym.decl_loc = entry.loc;
    // References (val &a = b) allow assignment through the alias;
    // store as kVar so the immutability check doesn't fire.
    if (entry.is_ref) sym.kind = VarKind::kVar;
    current_scope_->define(entry.name, sym);
  }
}

void Sema::analyze_fun_decl(FunDecl& decl) {
  TypePtr ret_type = decl.return_type ? resolve_type_ref(*decl.return_type)
                                      : builtin("Void");

  auto saved_ret = current_return_type_;
  current_return_type_ = ret_type;

  // 保存并重置局部变量跟踪状态
  bool saved_tracking = tracking_locals_;
  auto saved_decls = local_decls_;
  auto saved_used  = local_used_;
  tracking_locals_ = true;
  local_decls_.clear();
  local_used_.clear();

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

  // 报告声明但从未被读取的局部变量
  for (auto& [vname, vloc] : local_decls_) {
    if (local_used_.count(vname) == 0) {
      diag_.note(vloc, "variable '" + vname + "' is declared but never used");
    }
  }

  pop_scope();
  current_return_type_ = saved_ret;

  // 恢复外层函数的跟踪状态
  tracking_locals_ = saved_tracking;
  local_decls_ = saved_decls;
  local_used_  = saved_used;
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
    if (s->decl) {
      analyze_var_decl(*s->decl);
      // 分析完初始化表达式后再登记声明，避免计入自身的读取
      if (tracking_locals_) {
        for (auto& entry : s->decl->vars)
          local_decls_[entry.name] = entry.loc;
      }
    }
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
  if (dynamic_cast<IntLitExpr*>(&expr))    return builtin("Int");
  if (dynamic_cast<FloatLitExpr*>(&expr))  return builtin("Float");
  if (dynamic_cast<DoubleLitExpr*>(&expr)) return builtin("Double");
  if (dynamic_cast<CharLitExpr*>(&expr))   return builtin("Char");
  if (dynamic_cast<BoolLitExpr*>(&expr))   return builtin("Bool");
  if (auto* e = dynamic_cast<StringLitExpr*>(&expr)) {
    return analyze_string_lit(*e);
  }
  if (auto* e = dynamic_cast<BinaryExpr*>(&expr))  return analyze_binary(*e);
  if (auto* e = dynamic_cast<UnaryExpr*>(&expr))   return analyze_unary(*e);
  if (auto* e = dynamic_cast<CallExpr*>(&expr))    return analyze_call(*e);
  if (auto* e = dynamic_cast<MemberExpr*>(&expr))  return analyze_member(*e);
  if (auto* e = dynamic_cast<IndexExpr*>(&expr))   return analyze_index(*e);
  if (auto* e = dynamic_cast<LambdaExpr*>(&expr))  return analyze_lambda(*e);
  if (dynamic_cast<ThisExpr*>(&expr)) {
    auto* sym = current_scope_->lookup("this");
    return sym ? sym->type : builtin("Void");
  }
  if (dynamic_cast<SuperExpr*>(&expr)) {
    return builtin("Void");  // simplified
  }
  if (auto* e = dynamic_cast<IdentExpr*>(&expr)) {
    if (tracking_locals_) local_used_.insert(e->name);
    auto* sym = current_scope_->lookup(e->name);
    if (!sym) {
      diag_.error(e->loc, "undefined identifier '" + e->name + "'",
                  src_line(e->loc));
      return builtin("Int");
    }
    return sym->type ? sym->type : builtin("Int");
  }
  return builtin("Int");
}

TypePtr Sema::analyze_string_lit(StringLitExpr& expr) {
  for (auto& seg : expr.segments) {
    if (seg.is_expr) {
      // seg.offset 是源码中相对于 " 后第一个字符的列偏移
      SourceLoc seg_loc = expr.loc;
      seg_loc.col = expr.loc.col + seg.offset;

      if (seg.text.empty()) {
        // 空插值 ${} 的箭头指向 $（offset 指向 { 后，回退 2 到 $）
        SourceLoc dollar_loc = seg_loc;
        dollar_loc.col -= 2;
        diag_.error(dollar_loc, "empty interpolation '${}' has no effect",
                    src_line(expr.loc));
      } else {
        // 简单标识符检查：如果插值内容是单个标识符，检查是否已声明
        bool is_simple_ident = std::isalpha(seg.text[0]) || seg.text[0] == '_';
        if (is_simple_ident) {
          for (size_t i = 1; i < seg.text.size(); ++i) {
            if (!std::isalnum(seg.text[i]) && seg.text[i] != '_') {
              is_simple_ident = false;
              break;
            }
          }
        }
        if (is_simple_ident) {
          auto* sym = current_scope_->lookup(seg.text);
          if (!sym) {
            diag_.error(seg_loc, "undefined identifier '" + seg.text +
                        "' in string interpolation", src_line(expr.loc));
          } else if (tracking_locals_) {
            local_used_.insert(seg.text);
          }
        }
      }
    }
  }
  return builtin("String");
}

TypePtr Sema::analyze_binary(BinaryExpr& expr) {
  TypePtr lt = expr.left  ? analyze_expr(*expr.left)  : builtin("Int");
  TypePtr rt = expr.right ? analyze_expr(*expr.right) : builtin("Int");

  // ── Assignment: check that LHS is not val/const ────────────────────────
  bool is_assign = (expr.op == BinaryOp::kAssign     ||
                    expr.op == BinaryOp::kAddAssign   ||
                    expr.op == BinaryOp::kSubAssign   ||
                    expr.op == BinaryOp::kMulAssign   ||
                    expr.op == BinaryOp::kDivAssign   ||
                    expr.op == BinaryOp::kModAssign   ||
                    expr.op == BinaryOp::kAndAssign   ||
                    expr.op == BinaryOp::kOrAssign    ||
                    expr.op == BinaryOp::kXorAssign   ||
                    expr.op == BinaryOp::kLShiftAssign||
                    expr.op == BinaryOp::kRShiftAssign);
  if (is_assign && expr.left) {
    if (auto* id = dynamic_cast<const IdentExpr*>(expr.left.get())) {
      auto* sym = current_scope_->lookup(id->name);
      if (sym) {
        if (sym->kind == VarKind::kConst) {
          diag_.error(expr.loc,
                      "cannot assign to const variable '" + id->name + "'",
                      src_line(expr.loc));
        } else if (sym->kind == VarKind::kVal) {
          diag_.error(expr.loc,
                      "cannot assign to val variable '" + id->name +
                          "' (val bindings are immutable)",
                      src_line(expr.loc));
        }
      }
    }
  }

  // ── Operator type compatibility ────────────────────────────────────────
  std::string op_err;
  if (!op_valid_for_types(expr.op, lt, rt, op_err)) {
    diag_.error(expr.loc, op_err, src_line(expr.loc));
  }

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

  // ++ / -- on val/const variables
  bool is_mutating = (expr.op == UnaryOp::kPreInc  ||
                      expr.op == UnaryOp::kPreDec  ||
                      expr.op == UnaryOp::kPostInc ||
                      expr.op == UnaryOp::kPostDec);
  if (is_mutating && expr.operand) {
    if (auto* id = dynamic_cast<const IdentExpr*>(expr.operand.get())) {
      auto* sym = current_scope_->lookup(id->name);
      if (sym) {
        if (sym->kind == VarKind::kConst) {
          diag_.error(expr.loc,
                      "cannot apply increment/decrement to const variable '" +
                          id->name + "'",
                      src_line(expr.loc));
        } else if (sym->kind == VarKind::kVal) {
          diag_.error(expr.loc,
                      "cannot apply increment/decrement to val variable '" +
                          id->name + "'",
                      src_line(expr.loc));
        }
      }
    }
  }

  // Operator type compatibility for unary ops
  std::string op_err;
  if (!unary_valid_for_type(expr.op, t, op_err)) {
    diag_.error(expr.loc, op_err, src_line(expr.loc));
  }

  if (expr.op == UnaryOp::kNot) return builtin("Bool");
  return t;
}

TypePtr Sema::analyze_call(CallExpr& expr) {
  TypePtr callee_type = expr.callee ? analyze_expr(*expr.callee) : builtin("Void");
  for (auto& arg : expr.args) {
    if (arg) analyze_expr(*arg);
  }

  // 函数调用实参数量检查（仅对直接调用 IdentExpr 生效，best-effort）
  // 泛型调用（带 type_args）跳过检查，避免对 get<N>、makeTuple 等误报
  if (expr.type_args.empty()) {
    if (auto* id = dynamic_cast<const IdentExpr*>(expr.callee.get())) {
      auto* sym = current_scope_->lookup(id->name);
      if (sym && sym->is_function && sym->param_count >= 0) {
        int expected = sym->param_count;
        int actual   = (int)expr.args.size();
        if (actual != expected) {
          diag_.warning(expr.loc,
                        "function '" + id->name + "' expects " +
                            std::to_string(expected) + " argument(s) but " +
                            std::to_string(actual) + " provided");
        }
      }
    }
  }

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

// ── Compile-time constant check ────────────────────────────────────────────

bool Sema::is_compile_time_constant(const Expr& expr) const {
  if (dynamic_cast<const IntLitExpr*>(&expr))    return true;
  if (dynamic_cast<const FloatLitExpr*>(&expr))  return true;
  if (dynamic_cast<const DoubleLitExpr*>(&expr)) return true;
  if (dynamic_cast<const BoolLitExpr*>(&expr))   return true;
  if (dynamic_cast<const CharLitExpr*>(&expr))   return true;
  if (auto* e = dynamic_cast<const StringLitExpr*>(&expr)) {
    // String without interpolation is compile-time
    for (auto& seg : e->segments) {
      if (seg.is_expr) return false;
    }
    return true;
  }
  // Named const variable
  if (auto* e = dynamic_cast<const IdentExpr*>(&expr)) {
    auto* sym = current_scope_->lookup(e->name);
    return sym && sym->kind == VarKind::kConst;
  }
  // Parenthesized expression isn't its own node, but unary/binary on constants
  if (auto* e = dynamic_cast<const UnaryExpr*>(&expr)) {
    return e->operand && is_compile_time_constant(*e->operand);
  }
  if (auto* e = dynamic_cast<const BinaryExpr*>(&expr)) {
    // Only arithmetic, no assignment
    bool is_arith = (e->op == BinaryOp::kAdd || e->op == BinaryOp::kSub ||
                     e->op == BinaryOp::kMul || e->op == BinaryOp::kDiv ||
                     e->op == BinaryOp::kMod || e->op == BinaryOp::kAnd ||
                     e->op == BinaryOp::kOr  || e->op == BinaryOp::kXor ||
                     e->op == BinaryOp::kLShift || e->op == BinaryOp::kRShift);
    return is_arith && e->left && e->right &&
           is_compile_time_constant(*e->left) &&
           is_compile_time_constant(*e->right);
  }
  return false;
}

// ── Operator type compatibility ─────────────────────────────────────────────

bool Sema::op_valid_for_types(BinaryOp op, TypePtr lhs, TypePtr rhs,
                               std::string& err) const {
  if (!lhs || !rhs) return true;  // unknown types — don't report
  if (lhs->kind == TypeKind::kUnknown || rhs->kind == TypeKind::kUnknown)
    return true;

  // Helper lambdas
  auto lname = lhs->to_string();
  auto rname = rhs->to_string();
  auto op_name = [&]() -> std::string {
    switch (op) {
      case BinaryOp::kAdd: return "+";  case BinaryOp::kSub: return "-";
      case BinaryOp::kMul: return "*";  case BinaryOp::kDiv: return "/";
      case BinaryOp::kMod: return "%";
      case BinaryOp::kAnd: return "&";  case BinaryOp::kOr:  return "|";
      case BinaryOp::kXor: return "^";
      case BinaryOp::kLShift: return "<<"; case BinaryOp::kRShift: return ">>";
      case BinaryOp::kLogAnd: return "&&"; case BinaryOp::kLogOr: return "||";
      case BinaryOp::kEq: return "==";  case BinaryOp::kNe: return "!=";
      case BinaryOp::kLt: return "<";   case BinaryOp::kGt: return ">";
      case BinaryOp::kLe: return "<=";  case BinaryOp::kGe: return ">=";
      default: return "=";
    }
  };

  bool lnum = lhs->is_numeric(), rnum = rhs->is_numeric();
  bool lint = lhs->is_integer(), rint = rhs->is_integer();
  bool lstr = (lhs->kind == TypeKind::kString);
  bool rstr = (rhs->kind == TypeKind::kString);

  switch (op) {
    // Arithmetic: numeric or String + String (concatenation)
    case BinaryOp::kAdd:
      if (lnum && rnum) return true;
      if (lstr && rstr) return true;
      err = "operator '" + op_name() + "' cannot be applied to '" +
            lname + "' and '" + rname + "'";
      return false;

    case BinaryOp::kSub:
    case BinaryOp::kMul:
    case BinaryOp::kDiv:
    case BinaryOp::kMod:
      if (lnum && rnum) return true;
      err = "operator '" + op_name() + "' cannot be applied to '" +
            lname + "' and '" + rname + "'";
      return false;

    // Bitwise: integers only (not float/double)
    case BinaryOp::kAnd:
    case BinaryOp::kOr:
    case BinaryOp::kXor:
    case BinaryOp::kLShift:
    case BinaryOp::kRShift:
      if (lint && rint) return true;
      err = "bitwise operator '" + op_name() +
            "' requires integer operands, got '" +
            lname + "' and '" + rname + "'";
      return false;

    // Compound assign: += with strings OK, others need numeric
    case BinaryOp::kAddAssign:
      if (lnum && rnum) return true;
      if (lstr && rstr) return true;
      err = "operator '+=' cannot be applied to '" + lname + "' and '" +
            rname + "'";
      return false;
    case BinaryOp::kSubAssign:
    case BinaryOp::kMulAssign:
    case BinaryOp::kDivAssign:
    case BinaryOp::kModAssign:
      if (lnum && rnum) return true;
      err = "operator '" + op_name() + "' cannot be applied to '" +
            lname + "' and '" + rname + "'";
      return false;
    case BinaryOp::kAndAssign:
    case BinaryOp::kOrAssign:
    case BinaryOp::kXorAssign:
    case BinaryOp::kLShiftAssign:
    case BinaryOp::kRShiftAssign:
      if (lint && rint) return true;
      err = "bitwise compound operator '" + op_name() +
            "' requires integer operands";
      return false;

    default:
      return true;
  }
}

bool Sema::unary_valid_for_type(UnaryOp op, TypePtr t,
                                 std::string& err) const {
  if (!t || t->kind == TypeKind::kUnknown) return true;
  auto tname = t->to_string();

  switch (op) {
    case UnaryOp::kNeg:
      if (t->is_numeric()) return true;
      err = "unary '-' cannot be applied to '" + tname + "'";
      return false;
    case UnaryOp::kBitNot:
      if (t->is_integer()) return true;
      err = "bitwise '~' requires an integer operand, got '" + tname + "'";
      return false;
    case UnaryOp::kPreInc:
    case UnaryOp::kPreDec:
    case UnaryOp::kPostInc:
    case UnaryOp::kPostDec:
      if (t->is_numeric()) return true;
      err = "increment/decrement operator cannot be applied to '" +
            tname + "'";
      return false;
    case UnaryOp::kNot:
      // ! is always valid — HKE auto-converts to Bool
      return true;
    default:
      return true;
  }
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
