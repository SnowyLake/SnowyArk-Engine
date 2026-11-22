# 构建系统与依赖维护

本文面向维护 CMake 构建脚本, vcpkg 依赖清单与增量构建基础设施的开发者. 常规编译与启动步骤见 [构建与运行](../getting-started/building.md), 零 Vulkan SDK 决策背景见 [ADR-0001](../decisions/0001-vcpkg-only-vulkan-toolchain.md).

## 构建配置与 Presets

构建入口为 [`Engine/CMakeLists.txt`](../../CMakeLists.txt), 共享预设定义在 [`Engine/CMakePresets.json`](../../CMakePresets.json):

- 提供 `Develop` (`CMAKE_BUILD_TYPE=Debug`) 与 `Release` (`CMAKE_BUILD_TYPE=Release`) 两套 configure / build / test preset, 均指定 Ninja 生成器, `cl` 编译器, `x64-windows` host/target triplet, 并导出 `compile_commands.json`.
- 工具链通过 `$env{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake` 加载; `testPresets` 开启 `outputOnFailure` 与 `noTestsAction: error`.
- 优化选项, 调试信息与 `NDEBUG` 交由 CMake 标准 build type 管理, 不手工覆写全局编译器 flags.

## 第三方依赖与版本锁定

所有 C++ 依赖与构建期 Shader 工具统一在 [`Engine/vcpkg.json`](../../vcpkg.json) 声明, 并通过 `overrides` 锁定版本与 `port-version` (vcpkg 打包修订号, 非上游版本号); 其余间接依赖按 `builtin-baseline` 与约束解析:

| 依赖 | 用途 | 关键配置 |
| --- | --- | --- |
| [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers) / Vulkan-Hpp | Vulkan 1.4 API 与 C++ 绑定 | `overrides` 锁定 |
| [Vulkan-Loader](https://github.com/KhronosGroup/Vulkan-Loader) | Vulkan 加载与分发 | `overrides` 锁定 |
| [Vulkan-ValidationLayers](https://github.com/KhronosGroup/Vulkan-ValidationLayers) | Develop 图形与同步验证 | 仅清单 `validation` feature 启用 |
| [GLFW](https://github.com/glfw/glfw) | 窗口与输入 | 平台层与 EditorUI 私有链接 |
| [GLM](https://github.com/g-truc/glm) | 向量, 矩阵与四元数 | Runtime `PUBLIC` |
| [EnTT](https://github.com/skypjack/entt) | Scene 实体与数据组件存储 | Runtime `PUBLIC`, header-only |
| [Dear ImGui](https://github.com/ocornut/imgui) | 编辑器 UI | 启用 `docking-experimental`, `glfw-binding`, `vulkan-binding`, EditorUI 私有链接 |
| [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo) | 场景 Transform Gizmo | EditorUI 私有链接 |
| [spdlog](https://github.com/gabime/spdlog) | 同步日志输出 | 关闭默认 features 仅保留 `tz-offset`, 使用 C++20 `std::format`, Runtime `PRIVATE` |
| [stb](https://github.com/nothings/stb) | 图像解码 | Runtime `SYSTEM PRIVATE` |
| [tinyobjloader](https://github.com/tinyobjloader/tinyobjloader) | OBJ 网格解析 | Runtime `PRIVATE` |
| [Slang](https://github.com/shader-slang/slang) | 构建期 SPIR-V 编译 | `host: true`, 不随运行产物部署 |

### 升级与兼容约束

- **按库单独升级**: 修改目标库的 `overrides` (`version` / `port-version`), 保留其余 `overrides` 与 `builtin-baseline`; 核对 vcpkg 安装计划中的传递依赖变化, 并完成 `Develop` 与 `Release` 两套构建和测试. `builtin-baseline` 须单独评估更新, 不作日常升级的附带操作.
- **spdlog 宏一致性**: 未启用 `fmt` feature 时 vcpkg port 自动配置 `SPDLOG_USE_STD_FORMAT`; 引擎侧不手动重复定义该宏, 防止与预编译库 ABI 不一致.
- **ImGui / ImGuizmo 查找边界**: 位于 [`Engine/Source/Editor/CMakeLists.txt`](../../Source/Editor/CMakeLists.txt), 使用官方 port (不维护本地补丁或 overlay port). 当前 `Engine/CMakeLists.txt` 始终配置 Editor, 暂未提供仅构建 Runtime 的开关.

## 项目本地 Validation Layers

- `Engine/CMakeLists.txt` 在 `project()` 之前检测到 `CMAKE_BUILD_TYPE STREQUAL "Debug"` 时自动追加 `VCPKG_MANIFEST_FEATURES validation`.
- [`Engine/CMake/VulkanValidation.cmake`](../../CMake/VulkanValidation.cmake) 调用 `DeployVulkanValidation.cmake` 与 `dumpbin`, 将 vcpkg 中优化构建的 layer DLL, manifest JSON 及其依赖 DLL 部署到 `SnowyArkEditor` 与 `SnowyArkTests` 可执行文件旁的 `VulkanLayers/` (以降低调试期诊断开销, 同时照常启用 validation 与同步检查).
- 程序在 GLFW 初始化前将当前进程 `VK_LAYER_PATH` 指向该目录, 避免混用系统 Vulkan SDK 注册的层. `Release` 构建不获取, 不部署也不启用 validation layers.

## MSVC + Ninja 增量依赖机制

MSVC + Ninja 依靠原生 `/showIncludes` 输出追踪头文件变更:

1. [`Engine/CMakeLists.txt`](../../CMakeLists.txt) 在 `project()` 前设置 `ENV{VSLANG}=1033`, 确保 CMake 探测阶段识别英文前缀 `Note: including file:`.
2. [`Engine/CMake/MsvcDependencies.cmake`](../../CMake/MsvcDependencies.cmake) 校验 `cl.exe` 同级目录存在 `1033/clui.dll` 且探测前缀正确, 并设置 `CMAKE_CXX_COMPILER_LAUNCHER` 为 `cmake -E env VSLANG=1033`, 使直接调用 Ninja 也固定采用英文诊断.
3. 依赖记录保留编译器报告的路径大小写, 不使用 `/sourceDependencies` JSON. 可用 `ninja -C Build/Develop -t deps` 检查对象依赖 (包含项目头文件的对象不应出现 `#deps 0`).
4. **编码限制**: Ninja 1.13.2 使用 UTF-8, MSVC 在 CP936 下输出中文路径会导致错误依赖记录和重复编译. 推荐工程路径保持 **ASCII** (已验证 CP936/CP65001 交叉构建正常); 若使用中文路径, 配置与构建都必须在 CP65001 下执行 (`chcp 65001`, 源码 `/utf-8` 无法替代). 专项验证脚本见 [测试与验证](testing.md#增量构建).

## CMake 目标与依赖可见性维护

### 源文件收集与资产部署

- **目标局部 `GLOB_RECURSE CONFIGURE_DEPENDS`**: `SnowyArk`, `SnowyArkEditorUI`, `SnowyArkEditor` 与 `SnowyArkTests` 在各自目录内自动收集 `.cpp` / `.h` (`SnowyArk` 排除 `UI/` 适配目录及非 Windows 平台下的 `Platform/Windows/`). 这样做是为降低清单维护成本的取舍; 调整收集规则或更换生成器时必须实测新增, 重命名和删除源文件后的直接构建, 确认自动重配置生效.
- **生成文件与 Shader**: 构建期生成的源码须写入构建目录并通过 `target_sources()` 显式加入目标; Slang Shader 由 [`Engine/CMake/Shaders.cmake`](../../CMake/Shaders.cmake) 显式登记, `slangc` 仅在 vcpkg host 目录查找 (`NO_DEFAULT_PATH`, 每次配置先 `unset(SNOWYARK_SLANGC CACHE)` 清除旧缓存).
- **无重链部署**: [`Engine/CMake/Assets.cmake`](../../CMake/Assets.cmake) 与 `VulkanValidation.cmake` 均使用 `copy_if_different`, 资产或验证层变化不会触发程序重新链接.

### Runtime 依赖传播矩阵

[`Engine/Source/Runtime/CMakeLists.txt`](../../Source/Runtime/CMakeLists.txt) 声明如下:

| 依赖 | 可见性 | 原因 |
| --- | --- | --- |
| `SnowyArkProjectOptions` | `PUBLIC` | 向 Editor 与 Tests 传播 `cxx_std_20` |
| `glm::glm-header-only`, `EnTT::EnTT` | `PUBLIC` | 公开头文件暴露 GLM 与 EnTT 类型/模板 |
| `SnowyArkWarnings` | `PRIVATE` | `/W4 /permissive-` 仅作用于自有代码 |
| `glfw`, `Vulkan::Vulkan`, `spdlog::spdlog`, `tinyobjloader` | `PRIVATE` | 平台, 图形, 日志与导入实现细节留在 Runtime 内部 |
| `Stb_INCLUDE_DIR` | `SYSTEM PRIVATE` | 仅图像解码使用, 屏蔽第三方警告 |

- `SnowyArk`, `SnowyArkEditorUI` 与 `SnowyArkTests` 均使用 `target_include_directories(... SYSTEM BEFORE PRIVATE "${Vulkan_INCLUDE_DIRS}")`, 确保所有 Vulkan-Hpp 对象统一使用 `find_package(Vulkan 1.4 REQUIRED)` 选定的头文件, 避免其他依赖副本造成版本混用.
- `SnowyArkEditorUI` 公开链接 `SnowyArk`, 私有链接 `imgui::imgui`, `imguizmo::imguizmo`, `glfw` 与 `Vulkan::Vulkan`; `SnowyArkTests` 额外私有链接 `imgui::imgui` 与 `Vulkan::Vulkan` 用于隔离的 UI 和后端探针测试.
