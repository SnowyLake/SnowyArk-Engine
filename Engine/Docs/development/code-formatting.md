# C++ 格式化

本文说明自有 C++ 代码的格式化范围, 检查命令以及仓库根目录 [`.clang-format`](../../../.clang-format) 的关键排版规则与已知限制.

## 适用范围与基准版本

- **覆盖范围**: `Engine/Source/` 与 `Engine/Tests/` 下所有自有 `.h` / `.cpp` 文件. 禁止格式化第三方代码, vcpkg 安装目录, 构建生成文件或本次改动无关的文件.
- **工具基准**: **clang-format 22.1.3** (Visual Studio LLVM x64), 要求该版本的 `clang-format` 可在 `PATH` 中直接调用.
- **风格基础**: 基于 Microsoft 预设, `Standard: c++20`, 4 空格缩进, `ColumnLimit: 200`, Allman 大括号 (`BreakBeforeBraces: Allman`).

## 检查与格式化命令

从仓库根目录执行, 将 `$files` 替换为本次新增或修改的自有 C++ 文件列表:

```powershell
$files = @(
    'Engine\Source\Runtime\World\Entity.h'
    'Engine\Source\Runtime\World\Entity.cpp'
)
clang-format --version
clang-format --dry-run --Werror $files
```

版本输出应为 `22.1.3`, 格式检查通过时退出码为 `0`. 需要原地格式化并复查时, 在同一终端执行:

```powershell
clang-format -i $files
clang-format --dry-run --Werror $files
```

工具会从源文件目录向上自动定位仓库根目录的 `.clang-format`. 格式化后应核对 diff, 确认未改到无关区域.

## 关键规则与已知限制

- **Include 分组顺序**:
  - `.cpp` 按四组排列: `自身头文件 -> C / C++ 标准库 -> 第三方与平台 SDK -> 项目 <Runtime|Editor|Tools/...>`.
  - 头文件在 `#pragma once` 后按后三组排列. 组间空一行, 组内按完整路径字母序; 自身头文件通过 `MainIncludeChar: AngleBracket` 识别置顶.
  - 标准库类别通过显式 C++20 与 C 兼容头名单识别, 其余 `<>` 归为第三方/平台. `#if` / `#define` 仍是分组边界 (如 `GLFW_EXPOSE_NATIVE_WIN32`); `VulkanInclude.h` 中 `windows.h` 必须先于 `vulkan_raii.hpp`, 已用局部 `clang-format off` / `on` 固定.
- **模板与函数体**: `BreakTemplateDeclarations: Yes` 将模板头与声明/定义分行 (中间无空行); `AllowShortFunctionsOnASingleLine` 沿用 Microsoft 预设的 `None`, 函数体统一展开; 构造函数初始化列表使用 `PackConstructorInitializers: NextLineOnly`.
- **花括号与多行聚合初始化**:
  - `Cpp11BracedListStyle: Block`, 声明行 `{` 前留空格, 非空花括号内侧留空格, 空 `{}` 保持紧凑.
  - 短初始化列表 (如颜色分量, `{ .x = 0, .y = 0 }` 及不足 200 列的单行 designated init) 不加尾逗号, 保持一行.
  - **重要限制**: 需要按字段换行的多行聚合初始化**必须在最后一项手写尾逗号** — clang-format 22 的 `InsertTrailingCommas` 仅支持 JavaScript, 不会为 C++ 自动补尾逗号; 缺少尾逗号且总长不超过 200 列时会被折叠回单行.
