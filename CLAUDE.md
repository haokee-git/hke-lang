这是一个由 Haokee 设计的编程语言 HKE Language，你需要实现它。

## 简介

HKE Lang 是编译型语言。HKE Lang 的代码可以等价转换为 C++ 语言。HKE Lang 目前需要依靠 MinGW64 且只在 Windows 上工作，但是以后有跨平台（Linux 和 macOS）的需求。

HKE Lang 包含多个工具：

- HKE Lang 转换器和编译器
- HKE Lang 的 LSP 语言服务器
- HKE Lang 的 VS Code 语法解析拓展包和 LSP 静态检查、自动补全拓展包

本机 GGC 版本为 8.1.0，这也是 HKE Lang 需要支持的最低版本。你可以从环境变量中找到它。

HKE Lang 的运行必须依靠 GCC（且必须在环境变量当中），否则会报错。

HKE Lang 源代码使用 C++ 语言编写。要求能够实现自举（不需要实际操作，理论上可行即可）。

## 项目架构

- `bin/`：包含 `hke`（编译器和转换器）、`hlsp`（LSP 语言服务器）。均为 CLI 程序，拥有精美的、类似 Rust 编译器的友好输出。
- `design/`：包含语言本身语法和 CLI 工具的具体设计。实现前必须仔细阅读。
- `example/`：完成代码之后，在此文件夹当中编写严格的测试代码。
- `extension/`：HKE Lang 的语法解析、IntelliSense 和编译运行的 VS Code 拓展。
- `lib/`：使用 HKE Lang 编写的标准库，类似 C++。
- `src/`：HKE Lang 源代码，C++ 语言。

## 具体设计

见 `design/` 目录下的文件。

---

后期我会不断修改方案，你需要同步更改 `design` 当中的文件。

此项目是一个 git 存储库，每次修改之后你需要提交更改，但是不需要推送。
