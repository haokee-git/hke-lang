这是一个由 Haokee 设计的编程语言 HKE Language，你需要实现它。

## 简介

HKE Lang 是编译型语言。HKE Lang 的代码可以等价转换为 C++ 语言。HKE Lang 目前需要依靠 MinGW64 且只在 Windows 上工作，但是以后有跨平台（Linux 和 macOS）的需求。

HKE Lang 包含多个工具：

- HKE Lang 转换器和编译器
- HKE Lang 的 LSP 语言服务器
- HKE Lang 的 VS Code 语法解析拓展包和 LSP 静态检查、自动补全拓展包

本机 GCC 版本为 8.1.0，这也是 HKE Lang 需要支持的最低版本。你可以从环境变量中找到它。

HKE Lang 的运行必须依靠 GCC（且必须在环境变量当中），否则会报错。

HKE Lang 源代码使用 C++ 语言编写。要求能够实现自举（不需要实际操作，理论上可行即可）。

## 项目架构

- `bin/`：包含 `hke.exe`（编译器和转换器）、`hlsp.exe`（LSP 语言服务器）。均为 CLI 程序，拥有精美的、类似 Rust 编译器的友好输出。
- `design/`：包含语言本身语法和 CLI 工具的具体设计。实现前必须仔细阅读。
- `example/`：完成代码之后，在此文件夹当中编写严格的测试代码。
- `extension/`：HKE Lang 的语法解析、IntelliSense 和编译运行的 VS Code 拓展。
- `hke-lang/`：**最终可发布程序文件夹**（由 `scripts/dist.sh` 生成，已加入 .gitignore）。包含 `hke.exe`、`hlsp.exe`、`lib/`、`.vsix`。
- `lib/`：使用 HKE Lang 编写的标准库，类似 C++。
- `scripts/`：构建和发布脚本。
- `src/`：HKE Lang 源代码，C++ 语言。

## 构建与发布

### 编译

```bash
cmake --build build/          # 编译 hke 和 hlsp（build/ 目录由 cmake 生成）
```

### 组装发布包

```bash
bash scripts/dist.sh          # 完整构建 + 打包 vsix + 生成 hke-lang/ 发布目录
bash scripts/dist.sh --no-ext # 跳过 VS Code 扩展打包
scripts\dist.bat              # Windows cmd 等效脚本
```

发布目录结构：
```
hke-lang/
├── bin/
│   ├── hke.exe
│   └── hlsp.exe
├── extension/
│   └── hke-lang-*.vsix
├── lib/            （标准库 .hke 文件）
└── LICENSE
```

`hke.exe` 和 `hlsp.exe` 自动探测 lib 路径（同级 `lib/` → `HKE_LIB_DIR` 环境变量 → `--lib-path` 参数）。

## 具体设计

见 `design/` 目录下的文件。

---

## 当前实现状态（2026-04-09）

### 编译器核心（`src/hke/`）

- **Lexer**：完整词法分析，支持字符串插值 `${expr}`、二/八/十六进制字面量、浮点 `f`/`d` 后缀、`...` 省略号词法
- **Parser**：完整语法分析，支持所有语言特性（模板、类、接口、继承、运算符重载、lambda、range-for、try/catch 等）；**新增变参模板**：`class... T`、非类型模板参数 `Int N`、`T...` 包展开类型、`args...` 包展开表达式、整数字面量模板实参（`get<0>`）、小写标识符泛型调用
- **Sema**：语义分析，含 `val`/`const` 不可变性检查、运算符类型检查、未定义标识符警告；变参函数跳过实参数量检查
- **CodeGen**：代码生成，HKE → C++17，支持 `__hke_Array<T>` 原语、字符串插值（`__hke::tostr`）、前向声明；**新增变参模板代码生成**：`typename... T`、`int N`（非类型参数）、`T... name`（包展开参数）、`expr...`（包展开表达式）；preamble 注入 `Tuple<Types...>`（alias `std::tuple`）、`makeTuple`（完美转发到 `std::make_tuple`）、`get`（`using std::get`）、`__hke_Array::emplaceBack`（变参完美转发）
- **Compiler**：完整编译流水线；实现了 `import` 导入解析（自动在 `lib/` 下查找 `.hke` 文件并内联编译结果）；支持 `--lib-path` 参数和 `HKE_LIB_DIR` 环境变量；目录枚举使用 Win32/POSIX API（规避 GCC 8.1.0 `<filesystem>` bug）

### 类型系统

- 基础类型：`Bool`, `Byte`, `Short`, `Int`, `UInt`, `Long`, `ULong`, `Float`, `Double`, `Char`, `String`, `Void`
- 唯一数组原语：`Array<T>` → 编译器映射为 `__hke_Array<T>`（封装 `std::vector<T>`，使用 HKE 风格方法名，含变参 `emplaceBack`）
- 编译器内建类型：`Tuple<T...>` → preamble alias `std::tuple<T...>`；`makeTuple` → 完美转发工厂；`get<N>(t)` → `std::get<N>(t)`
- 所有其他容器和算法均由 `lib/` 中的 HKE 代码实现

### 标准库（`lib/`）—— 全部使用 HKE 语言实现

**容器**（基于 `Array<T>` 实现真实逻辑）：
- `vector.hke` — Vector\<T\>（动态数组）
- `deque.hke` — Deque\<T\>（循环缓冲区双端队列）
- `list.hke` — List\<T\>（数组节点池双向链表）
- `forwardList.hke` — ForwardList\<T\>（单向链表）
- `set.hke` — Set\<T\>、MultiSet\<T\>（有序数组+二分查找）
- `map.hke` — Map\<K,V\>、MultiMap\<K,V\>（并行有序数组）
- `unorderedSet.hke` — UnorderedSet\<T\>、UnorderedMultiset\<T\>（分离链接哈希表）
- `unorderedMap.hke` — UnorderedMap\<K,V\>、UnorderedMultimap\<K,V\>
- `stack.hke` — Stack\<T\>
- `queue.hke` — Queue\<T\>
- `priorityQueue.hke` — PriorityQueue\<T\>（二叉最大堆）

**算法**（`lib/algo/`，全部含真实循环实现）：
- `sort.hke` — sort（快速排序+插入排序）、stableSort（归并排序）、isSorted
- `find.hke` — allOf、anyOf、noneOf、forEach、count、countIf、find、findIf、findIfNot、binarySearch、lowerBound、upperBound、adjacentFind
- `transform.hke` — transform、fill、generate、replace、reverse、remove、copy、rotate、unique、min、max、minElement、maxElement
- `partition.hke` — partition、stablePartition、isPartitioned、partitionPoint
- `heap.hke` — makeHeap、pushHeap、popHeap、sortHeap、isHeap
- `set.hke` — includes、setUnion、setIntersection、setDifference、setSymmetricDifference、merge
- `greater.hke` — Greater\<T\>、Less\<T\>、EqualTo\<T\> 仿函数类

**工具库**：
- `numeric.hke` — accumulate、iota、innerProduct、adjacentDifference、partialSum
- `pair.hke` — Pair\<A,B\>、makePair
- `tuple.hke` — Tuple2/3/4
- `optional.hke` — Optional\<T\>
- `function.hke` — Function0/1/2/3
- `iterator.hke` — advance、distance、next、prev、begin、end
- `string.hke` — 字符串工具函数
- `hash.hke` — Hash\<T\>
- `exception.hke` — Exception 层次结构
- `io.hke` — print/println/readLine
- `types.hke` — 内置类型文档

### LSP 服务器（`src/hlsp/`）

- go-to-definition（F12 / Ctrl+单击）：先搜索当前文件，再递归搜索所有已导入的库文件（含传递依赖），返回对应 `.hke` 文件中的位置
- references、rename、completion、hover、documentSymbol、formatting 全部实现
- 自动探测 lib 目录（`HKE_LIB_DIR` → `./lib/` → exe 相对路径），支持 `--lib-path` 参数覆盖
- 使用 Win32/POSIX API 替代 `std::filesystem`（规避 GCC 8.1.0 bug）

### VS Code 扩展（`extension/`）

- 语法高亮、snippets、keybindings、上下文菜单按钮
- LSP 客户端：自动启动 `hlsp`，支持 `hke.libPath` 配置项（传递给 hlsp 的 `--lib-path`）
- 配置项：`hke.executablePath`、`hke.lspPath`、`hke.libPath`
- `.vsix` 打包：`extension/hke-lang-0.1.0.vsix`

### 已解决问题

- ✅ `fun operator()(...)` 语法（仿函数调用运算符）解析器已支持
- ✅ 构造函数代码生成：`void ClassName()` → `ClassName()`
- ✅ `this.member` → `this->member`
- ✅ `super(...)` 构造函数调用 → 成员初始化列表
- ✅ 嵌套模板参数与外层模板参数冲突问题（在 `gen_class_decl` 中清除 `pending_tmpl_params_`）
- ✅ 接口多重继承钻石问题（使用 `virtual public` 继承接口）
- ✅ `::` 作用域解析运算符（枚举值访问，如 `ErrorCode::kNotFound`）
- ✅ `val` 参数不再生成 `const`（与局部变量一致，不可变性由 HKE sema 保证）
- ✅ 函数默认参数只在前向声明中出现，定义中不重复
- ✅ `catch` 子句使用非 const 引用，允许调用非 const 方法（如 `what()`）
- ✅ `__hke_Array` 添加 `empty()` 别名（兼容 `Vector::empty()` 调用链）
- ✅ `import algo.*` 通配符导入（自动枚举并导入目录下所有 .hke 文件）
- ✅ lib 模式代码生成不再生成函数前向声明（避免返回类型未定义错误）
- ✅ VS Code 扩展在 PowerShell 中正确调用 hke（使用 `&` 调用运算符）
- ✅ LSP go-to-definition 支持跳转到库文件中的定义（F12 / Ctrl+单击）
- ✅ GCC 8.1.0 `<filesystem>` 兼容性修复（改用 Win32/POSIX API）
- ✅ `scripts/dist.sh` / `scripts/dist.bat` 自动化构建和发布
- ✅ LSP 补全上下文感知：`.` 触发成员补全（从 lib 文件提取类成员）、`::` 触发枚举成员补全、普通补全含已导入库顶层类名
- ✅ Sema 静态检查扩展：函数调用实参数量检查（warning）、基础类型不兼容赋值检查（warning）、函数体内未使用局部变量提示（note）
- ✅ 变参模板（Variadic Templates）：`class... T`、非类型模板参数 `Int N`、`T...` 包展开、`args...` 表达式展开、`sizeof...(T)`、整数字面量模板实参 `get<0>`
- ✅ Tuple 变参实现：`Tuple<T...>` → `std::tuple<T...>`；`makeTuple(...)` 完美转发；`get<N>(t)` → `std::get<N>(t)`
- ✅ `Vector::emplaceBack` 变参模板：原地构造转发到 `__hke_Array::emplaceBack`

### 待完成 / 已知问题

- ✅ LSP 自动补全：实现上下文感知（`.` 成员访问补全、`::` 枚举成员补全、普通补全含导入库类名）
- ✅ LSP 静态检查：函数调用实参数量检查（warning）、基础类型不兼容赋值检查（warning）、未使用变量提示（note）
- ✅ 变参模板（Variadic Templates）完整支持
- 变参 `println`：`println(args...)` 展开到 `cout` 需要 C++ fold 表达式，当前暂不支持（使用多次 `println` 代替）

---

## 协作规范

- 每次**小改动**（bugfix、功能完善、文件新增）完成后立即 `git commit`
- 每次**大改动**（新功能完整落地、重要 bug 修复、版本发布）完成后 `git push`
- 项目状态发生变化时同步更新本文件（`CLAUDE.md`）
- 语言：始终使用**中文**回复和注释
- 后期方案修改需同步更改 `design/` 目录下的对应文件

### 版本号管理

每次发布新版本时，需要同步更新以下位置的版本号：

1. `extension/package.json` — `"version"` 字段（VS Code 扩展版本）
2. `src/hke/main.cpp` — `print_version()` 中的版本字符串（编译器版本）
3. `src/hlsp/main.cpp` — `--version` 输出中的版本字符串（LSP 服务器版本）

三者版本号保持一致。打包 vsix 时**禁止**使用 `--no-dependencies`（会导致运行时依赖缺失，扩展无法激活）。
