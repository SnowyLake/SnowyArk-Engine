# SnowyArk 构建与运行

## 目录

- [环境准备](#环境准备)
- [编译与测试](#编译与测试)
- [C++ 格式化](#c-格式化)
- [Rider 配置](#rider-配置)
- [构建配置与输出](#构建配置与输出)
- [CMake 维护](#cmake-维护)

## 环境准备

本文说明 Windows 下的命令行构建, 测试和 Rider 配置, 后半部分供维护 CMake 与依赖时查阅. 构建需要 CMake 3.24 或更高版本, Ninja 和支持 C++20 的 MSVC x64 工具链. 两套 preset 都指定 `cl` 编译器, target 和 host triplet 均为 `x64-windows`.

MSVC 需要英文编译器资源. 在 Visual Studio Installer 的 Language packs 中添加 English, 确认当前 `cl.exe` 所在目录下存在 `1033/clui.dll`; 缺少资源时配置会明确报错. 命令行操作使用已初始化编译器环境的 MSVC x64 开发者 PowerShell.

编辑器和 GPU 测试需要支持 Vulkan 1.4 的 GPU 和对应驱动. 构建不需要安装 LunarG Vulkan SDK, 也不需要设置 `VULKAN_SDK` 或将 SDK 加入 `PATH`. Vulkan headers 和 loader 由 vcpkg 提供; GPU 驱动由操作系统和硬件厂商安装.

安装 vcpkg 并将环境变量 `VCPKG_ROOT` 指向其根目录, 该目录下应存在 `scripts/buildsystems/vcpkg.cmake`. MSVC 开发者终端可能会把此变量改成 Visual Studio 自带的 vcpkg; 使用其他克隆时, 在初始化开发者环境之后重新设置. 共享 preset 通过 `$env{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake` 接入清单模式.

构建入口为 [Engine/CMakeLists.txt](../CMakeLists.txt), 共享配置为 [CMakePresets.json](../CMakePresets.json), 依赖清单为 [vcpkg.json](../vcpkg.json). `shader-slang` 作为 host 依赖提供 Shader 编译工具. Debug 配置在 `project()` 前自动启用清单的 `validation` feature, 获取 `vulkan-validationlayers`; Release 不启用此 feature. ImGui 启用 `docking-experimental`, `glfw-binding` 和 `vulkan-binding`, 编辑器另使用 ImGuizmo.

### 依赖版本与部署

清单保留 `builtin-baseline`, 并用 `overrides` 精确固定直接依赖, 开发用 validation layer, 以及间接依赖 `vulkan-headers`, `vulkan-loader` 的版本和 `port-version`. 后者是 vcpkg 打包修订号, 不属于上游库版本. 具体版本以清单为准; 其余间接依赖仍由基线和依赖约束解析.

依赖按库单独升级: 修改目标库的 override, 保留其余 override 和 baseline, 检查 vcpkg 安装计划中的直接及间接依赖变化, 完成两套配置的构建和相关测试. Override 会覆盖其他依赖的版本要求, 升级时须核对依赖间的兼容性. 更新 baseline 单独评估, 不作为日常单库升级的附带操作. 版本字段与解析规则见 [vcpkg 版本管理](https://learn.microsoft.com/zh-cn/vcpkg/users/versioning).

Develop 构建会为 Editor 和 Tests 在可执行文件旁部署 `VulkanLayers/`, 包含 layer 的 JSON, DLL 及其 vcpkg DLL 依赖. 应用使用 Debug 构建, layer 使用包内的优化构建, 以减少诊断开销; validation 和同步检查照常启用. 部署目标每次构建检查更新, 不要求程序重新链接. 程序在 GLFW 初始化前将当前进程的 `VK_LAYER_PATH` 指向此目录, 因此从 Rider 或直接启动都使用项目版本, 不依赖 SDK 的系统注册. 缺少项目 manifest 时明确报错, 重新构建对应目标即可恢复. Release 不获取, 部署或主动启用 validation layer.

首次配置需要下载 Slang 工具包; Develop 还需要编译 validation layer 及其依赖, 后续可复用 vcpkg 二进制缓存. Slang 仅在构建时使用, 不随编辑器部署. 从依赖本机 SDK 的旧构建树迁移时, 按 [缓存与增量构建](#缓存与增量构建) 重新配置, 避免旧 Vulkan headers / library 路径继续生效.

## 编译与测试

完成环境准备后, 在 MSVC x64 开发者 PowerShell 中按顺序操作. 以下路径均以 `Engine/` 为工作目录.

1. 从仓库根目录进入 `Engine/`, 配置两套构建树:

   ```powershell
   cd Engine
   cmake --preset Develop
   cmake --preset Release
   ```

   每条命令成功后应报告生成完成, 构建文件分别写入 `Build/Develop/` 和 `Build/Release/`. 若配置失败, 先处理错误再执行下一步.

2. 编译并部署程序所需资产:

   ```powershell
   cmake --build Build/Develop
   cmake --build Build/Release
   ```

   成功后生成 `Build/<Preset>/Source/Editor/SnowyArkEditor.exe` 和 `Build/<Preset>/Tests/SnowyArkTests.exe`, 模型, 纹理, Shader 和许可文件同时部署到程序旁. 此处 `<Preset>` 表示 `Develop` 或 `Release`.

3. 运行默认 CPU 与日志测试:

   ```powershell
   ctest --preset Develop
   ctest --preset Release
   ```

   成功结果为全部已注册测试通过. 默认包含 `SnowyArkTests` 和 `SnowyArkLogTests`; 曾在缓存中启用 GPU 测试时还会运行 GPU 用例. test preset 会显示失败输出, 没有发现测试时也会报错. GPU 测试的环境要求与开关见 [运行入口](Testing.md#运行入口).

4. 运行编辑器:

   ```powershell
   ./Build/Develop/Source/Editor/SnowyArkEditor.exe
   ```

   默认布局在左侧显示 Hierarchy, 右侧显示 Inspector, 中央显示 Scene 和 Console. 在 Hierarchy 选择三个示例对象之一, 即可在 Inspector 修改名称, Active 和局部 Transform, 或在 Scene 使用 Gizmo. 数值可拖动或 Ctrl+单击键入, XYZ 按钮可复位对应分量. Hierarchy 空白处右键可新建根实体, 对象行右键可创建子实体或删除子树, 拖放可调整父子关系. Inspector 的 Add Component 添加 MeshRenderer, 其 `...` 菜单可移除组件; Transform 固定存在. 面板可以停靠或关闭, `Window` 菜单可恢复或重置布局. 场景修改只保留在内存中; 导航, Gizmo 和布局保存的操作见 [编辑器 UI](Architecture.md#编辑器-ui). Release 使用对应目录. 程序按可执行文件位置查找资产, 不依赖启动工作目录; 移动程序时须保留旁边的资产目录和许可, 见 [源资产与许可](Assets.md#源资产与许可).

### 缓存与增量构建

从旧 SDK 路径, JSON launcher 或中文前缀缓存迁移时需要重新配置. `--fresh` 会删除目标构建树的 `CMakeCache.txt` 和关联的 `CMakeFiles/`, 自定义缓存选项须重新传入, 例如 `-DSNOWYARK_GPU_TESTS=ON`. 确认需要保留的选项后, 在 `Engine/` 执行:

```powershell
cmake --fresh --preset Develop
cmake --fresh --preset Release
```

MSVC + Ninja 使用 CMake 原生 `/showIncludes` 依赖记录. 构建入口在 `project()` 前设置 `VSLANG=1033`, 让 CMake 探测英文前缀; `CMake/MsvcDependencies.cmake` 检查英文资源及探测结果, 并通过内建的 `cmake -E env VSLANG=1033` launcher 固定编译语言. 直接调用 Ninja 时也采用英文诊断, 不需要调用者设置语言变量. 依赖路径保留编译器报告的大小写, 不生成或解析 `/sourceDependencies` JSON.

重新配置后构建两套配置, 编译命令变化会自动重编对象并更新 `.ninja_deps`. 若手工搬运或恢复了旧对象与依赖记录, 可清理旧构建产物后完整重建: `cmake --build Build/Develop --clean-first`, Release 同理. 用 `ninja -C Build/Develop -t deps` 查看保存的头文件依赖; 包含项目头文件的对象不应显示 `#deps 0`.

当前项目使用 ASCII 源码路径, 已验证在 CP936 与 CP65001 之间切换配置和构建时的增量行为. 英文前缀不改变非 ASCII 路径的输出编码: 本机 Ninja 1.13.2 使用 UTF-8, MSVC 在 CP936 下报告中文路径会导致错误依赖记录和重复编译. 使用中文文件名或目录时, 配置和构建都必须在 CP65001 下运行, 可在开发者终端先执行 `chcp 65001`; 这不修改系统代码页. 源码的 `/utf-8` 选项不能替代这一步. Rider 中的非 ASCII 路径构建也需要相应的 UTF-8 进程环境, 当前推荐保持工程路径为 ASCII.

依赖回归脚本的入口, 输出和覆盖范围见 [增量构建](Testing.md#增量构建).

## C++ 格式化

`Engine/Source` 和 `Engine/Tests` 里的 `.cpp` / `.h` 按仓库根目录 `.clang-format` 处理. 配置基于 Microsoft 预设, 语言标准是 `c++20`, 缩进 4 个空格, 列宽 200, Allman 大括号. 第三方代码, vcpkg 安装目录和构建生成文件不在范围内.

当前格式检查基准为 clang-format 22.1.3. 以下命令使用 Visual Studio 的 LLVM 工具, 要求已安装该组件并初始化开发者 PowerShell, 使 `VSINSTALLDIR` 指向所用的 Visual Studio. 其他安装方式需将 `$clangFormat` 改为实际工具路径.

从仓库根目录执行. 先将 `$files` 改为本次新增或修改的自有 C++ 文件列表; 下列两个路径仅作示例, 不递归处理其他源文件. 先核对版本并检查格式:

```powershell
$clangFormat = Join-Path $env:VSINSTALLDIR 'VC\Tools\Llvm\x64\bin\clang-format.exe'
$files = @(
    'Engine\Source\Runtime\World\Entity.h'
    'Engine\Source\Runtime\World\Entity.cpp'
)
& $clangFormat --version
& $clangFormat --dry-run --Werror $files
```

版本输出应为 22.1.3, 格式检查通过时退出码为 0. Rider 的捆绑工具可能使用不同版本; 要保持一致, 将其 ClangFormat 指向 `$clangFormat` 对应的同一可执行文件.

下面的 `-i` 会原地改写 `$files` 中的文件. 确认列表后, 在同一 PowerShell 会话执行格式化并复查:

```powershell
& $clangFormat -i $files
& $clangFormat --dry-run --Werror $files
```

工具会从源文件目录向上查找仓库根目录 `.clang-format`. 完成后检查这些文件的差异, 确认没有改到无关内容.

`.cpp` 的 include 顺序是: 自身头文件, C / C++ 标准库, 第三方和平台 SDK, 项目的 `Runtime` / `Editor` / `Tools`. 头文件在 `#pragma once` 之后按后三组排列. 组与组之间空一行, 组内按完整路径字母序. `IncludeBlocks: Regroup` 按类别拆组; 自身头文件由 `MainIncludeChar: AngleBracket` 识别并放在最前. 标准库类别写成 C++20 头文件和 C 兼容头的显式名单, 其余 `<>` 归第三方或平台. `#if` / `#define` 仍是边界, GLFW native 头必须紧跟 `GLFW_EXPOSE_NATIVE_WIN32`. `VulkanInclude.h` 里 `windows.h` 必须先于 `vulkan_raii.hpp`, 这两行用局部 `clang-format off` / `on` 固定顺序.

`Cpp11BracedListStyle` 是 `Block`. 声明行 `{` 前面有空格, 非空花括号内侧留空, 空 `{}` 保持紧凑.

`BreakTemplateDeclarations: Yes` 将模板头与声明或定义主体分行, 中间不留空行. `AllowShortFunctionsOnASingleLine` 沿用 Microsoft 预设的 `None`, 函数体统一展开.

短列表不加尾逗号, 保持一行. 这类列表包括颜色分量, `.offset` 的 `{ .x = 0, .y = 0 }`, 以及本来就写成一行, 能放进 200 列的 designated init.

需要按字段换行的聚合, 必须在最后一项手写尾逗号. clang-format 22 的 `InsertTrailingCommas` 只支持 JavaScript, 不会给 C++ 自动插入. 没有尾逗号时, 能放进 200 列的列表会被收成一行.

多行列表字段缩进 4, 右 `}` 单独一行. 函数参数超出列宽时仍按 `(` 后对齐. 构造函数初始化列表使用 `PackConstructorInitializers: NextLineOnly`.

## Rider 配置

Rider 支持直接打开, 构建和调试 CMake 工程, 参见 [JetBrains 官方说明](https://blog.jetbrains.com/dotnet/2026/03/20/rider-2026-1-release-candidate/).

1. 打开 `Engine/CMakeLists.txt` 并作为项目加载, 或打开 `Engine/` 文件夹. 仓库根目录没有 CMake 入口.
2. 在 `Settings > Build, Execution, Deployment > Toolchains` 中配置名为 `Visual Studio` 的 MSVC 工具链, 使用 x64/amd64 架构, 并确认 CMake 与 Ninja 可用. Preset 的 JetBrains vendor 字段按此名称选择工具链.
3. 在 `Settings > Build, Execution, Deployment > CMake` 中启用导入的 `Develop` 和 `Release` 配置. 若未自动导入, 通过 `Find Action` 执行 `Load CMake Presets`, 然后重新加载 CMake 项目.
4. 选择 `SnowyArkEditor` 运行目标. 使用 `Develop` 调试, 使用 `Release` 检查优化构建.

各目标会自动收集自身目录内的 `.cpp` 和 `.h`. 如果新增文件后 Rider 尚未显示其所属目标, 执行 `Reload CMake Project`.

## 构建配置与输出

| Preset | CMake build type | 用途 | 构建目录 |
| --- | --- | --- | --- |
| `Develop` | `Debug` | 日常开发和断点调试, 不优化, 保留调试信息 | `Engine/Build/Develop/` |
| `Release` | `Release` | 优化构建, 定义 `NDEBUG` | `Engine/Build/Release/` |

两套配置都使用 Ninja, 并生成 `compile_commands.json`. `Develop` 是项目配置名, 对应 CMake 的标准 `Debug` 类型.

Preset 只提供两项 configure preset 和对应的 test preset. 命令行构建直接指定构建目录, 不使用 build preset, 以免 Rider 同时导入 configure/build 后产生重复配置. 格式见 [CMake Presets](https://cmake.org/cmake/help/latest/manual/cmake-presets.7.html).

共享配置写入 `Engine/CMakePresets.json`, 不硬编码本机编译器, SDK 或 IDE 安装路径. `VCPKG_ROOT` 从环境变量读取. 编译器路径由 Rider 的本机工具链管理. 机器相关的 CMake 设置可以放在 `Engine/CMakeUserPresets.json`, 此文件和 `.idea/` 都由 Git 忽略.

项目的构建边界和依赖清单归属见 [模块与构建边界](Architecture.md#模块与构建边界), 其他生成内容的位置见 [目录与扩展](Architecture.md#目录与扩展).

## CMake 维护

### 源文件与目标

- Runtime, Editor, EditorUI 和 Tests 用 `GLOB_RECURSE CONFIGURE_DEPENDS` 收集各自范围内的 `.cpp` 和 `.h`. Runtime 排除 `GAL/Vulkan/UI/` 和 `Platform/Windows/UI/`, Editor 可执行目标排除 `Editor/UI/`; `SnowyArkEditorUI` 单独收集这三个目录. 新增普通源文件不需要逐项登记. 收集不扫描整个 `Source/`, ThirdParty, 资产或构建目录. Slang 源文件在 `Engine/Assets/Shaders/`, 由 `Engine/CMake/Shaders.cmake` 显式登记并调用 `slangc`.
- Editor 与 Tests 的共同模型, 纹理和 Shader 由 `CMake/Assets.cmake` 部署, 同时将 Hazel 许可证与来源说明以及 ImGui, ImGuizmo 许可证复制到程序旁的 `Licenses/`; 测试专用资产留在 Tests 目标. 每次构建执行 `copy_if_different`, 保证资产和许可修改或删除副本后无需重新链接即可部署.
- 生成的源码写入构建目录, 再通过 `target_sources()` 显式加入目标. 临时验证代码不要长期留在目标源码目录中.
- `Runtime/Platform/Windows/` 仅在 Windows 目标平台下参与构建. 新增平台或可选图形后端时补充选择条件. 新增独立程序时创建独立 target, 不把第二个 `main()` 放入已有目标.

自动收集是本项目为减少清单维护作出的取舍. [CMake 官方仍推荐显式列出源文件](https://cmake.org/cmake/help/latest/command/file.html#glob), 因为目录扫描有构建开销, 且 `CONFIGURE_DEPENDS` 不保证兼容所有生成器. 更换生成器时需要重新验证源码自动发现; 若扫描成本影响构建速度, 再改用显式清单.

### 依赖可见性

Runtime 的依赖声明位于 [Source/Runtime/CMakeLists.txt](../Source/Runtime/CMakeLists.txt), 遵循 [CMake target 规则](https://cmake.org/cmake/help/latest/guide/tutorial/In-Depth%20CMake%20Target%20Commands.html). 下表便于核对头文件与链接需求的传播范围:

| 依赖 | Runtime 可见性 | 原因 |
| --- | --- | --- |
| `SnowyArkProjectOptions` | `PUBLIC` | 将 C++20 要求传给 Editor 和 Tests |
| `SnowyArkWarnings` | `PRIVATE` | 警告选项仅用于项目目标, 不施加给第三方 |
| `glfw`, `Vulkan::Vulkan` | `PRIVATE` | 平台和 GPU 实现细节留在后端 |
| stb include 目录 | `SYSTEM PRIVATE` | 图像解码实现使用, 不传播到公开头文件 |
| `tinyobjloader::tinyobjloader` | `PRIVATE` | OBJ 类型只出现在 Mesh 实现中 |
| `glm::glm-header-only` | `PUBLIC` | 公开矩阵与组件类型使用 GLM |
| `EnTT::EnTT` | `PUBLIC` | `Entity` / `Scene` 公开头包含 EnTT 类型和模板 |
| `spdlog::spdlog` | `PRIVATE` | 下游通过 `SnowyArk::Log` 使用日志 |

`SnowyArk` 是静态库, 其私有 GLFW/Vulkan 链接依赖仍会传到最终的 Editor 和 Tests 链接步骤. Tests 另行私有链接 `Vulkan::Vulkan`, 用于隔离的后端深度与颜色探针, 不将 Vulkan 类型引入上层引擎接口. EnTT 只有头文件, 不部署额外 DLL. 矩阵与对象使用约定分别见 [顶点与矩阵](Assets.md#顶点与矩阵) 和 [场景与对象模型](ObjectModel.md).

清单关闭 spdlog 的默认 features, 仅保留 `tz-offset`; 当前 port 在未启用 `fmt` feature 时自动设置 `SPDLOG_USE_STD_FORMAT`, 因而使用 C++20 `std::format`, 不依赖 fmt. 引擎不单独定义该宏, 以免与编译好的 spdlog 配置不一致. 下游不需要包含 spdlog 头文件; Windows DLL 部署由 CMake / vcpkg 处理.

`SnowyArkEditorUI` 公开链接 `SnowyArk`, 私有链接 `imgui::imgui`, `imguizmo::imguizmo`, GLFW 和 Vulkan. 可执行编辑器通过它使用 UI, Runtime 核心库不链接 ImGui 或 ImGuizmo. Tests 链接 EditorUI, 并因测试检查 ImGui context 和绘制数据而私有链接 ImGui.

ImGui 和 ImGuizmo 查找位于 Editor 构建入口, 使用清单固定的官方 port, 不维护本地补丁或 overlay port. 整个 Engine 的构建入口仍配置 Editor 并安装这两项依赖; 当前没有仅配置 Runtime 的开关. 变更依赖配置后应重新配置并构建两套配置.

### 工具与版本一致性

Runtime, EditorUI 后端适配和 Vulkan 探针优先使用 `find_package(Vulkan)` 选定的 include 目录, 避免其他依赖目录中的 Vulkan 副本导致 Vulkan-Hpp 对象混用不同版本. EditorUI 后端适配使用与 Runtime 相同的 Vulkan-Hpp 和平台宏.

两套构建使用 vcpkg 提供的 Vulkan headers 和 loader 链接库, 两者都要求至少为 1.4. 实际来源由 CMake 查找结果及缓存决定; override 固定 vcpkg 包版本, 不会强制覆盖旧缓存中的 SDK 路径. 旧缓存处理见 [缓存与增量构建](#缓存与增量构建).

`slangc` 仅从 vcpkg host triplet 的 `tools/shader-slang` 查找, 不搜索系统 `PATH` 或 SDK; 重新配置会清除旧 `SNOWYARK_SLANGC` 缓存. Shader 编译规则同时依赖源文件和编译器文件.

项目保留 `Develop` 和 `Release` 两套配置. 优化参数, 调试信息和 `NDEBUG` 由 CMake 的标准 build type 管理, 不手工覆盖全局编译器 flags.

其他主题见 [文档目录](README.md).
