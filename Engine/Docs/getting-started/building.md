# 构建与运行

本文面向希望在本地编译, 运行测试并启动 SnowyArk 编辑器的使用者. 如需维护 CMake 目标, 升级 vcpkg 依赖或排查 MSVC 增量依赖机制, 请参阅 [构建系统与依赖维护](../development/build-system.md).

## 环境准备

当前仅支持 Windows x64 构建, 需准备:

- **编译器**: 支持 C++20 的 MSVC x64 工具链, 且 Visual Studio 必须安装 **English 语言包** (Visual Studio Installer -> Language packs -> English, 确认 `cl.exe` 同级目录下存在 `1033/clui.dll`).
- **构建工具**: CMake 3.24+ 与 Ninja.
- **包管理**: 支持清单模式的 vcpkg, 环境变量 `VCPKG_ROOT` 指向有效的 vcpkg 根目录.
- **运行硬件**: 运行编辑器与 GPU 测试需要支持 Vulkan 1.4 的 GPU 与驱动. **无需安装 LunarG Vulkan SDK**, 也无需配置 `VULKAN_SDK` 或将其加入 `PATH` — Vulkan headers, loader, validation layers 与 Slang 编译器均由 vcpkg 自动管理.

> 推荐保持仓库路径为纯 ASCII 字符, 避免 MSVC + Ninja 在不同控制台代码页下出现头文件依赖编码问题.

## 编译与测试

在已初始化 MSVC x64 编译环境的 **Developer PowerShell** 中, 从仓库根目录进入 `Engine/` 后按顺序执行:

1. **配置构建树**:

   ```powershell
   cd Engine
   cmake --preset Develop
   cmake --preset Release
   ```

   构建树分别生成至 `Engine/Build/Develop/` 与 `Engine/Build/Release/`. 首次配置会自动下载 Slang 工具包; `Develop` 还会构建项目本地的 Vulkan validation layers (后续复用 vcpkg 二进制缓存).

2. **编译并部署运行资产**:

   ```powershell
   cmake --build --preset Develop
   cmake --build --preset Release
   ```

   成功后生成 `Build/<Preset>/Source/Editor/SnowyArkEditor.exe` 与 `Build/<Preset>/Tests/SnowyArkTests.exe`, 并自动在可执行文件旁部署模型, 纹理, 编译好的 SPIR-V Shader, 第三方许可文件及 `Develop` 专属的 `VulkanLayers/`.

3. **运行默认测试 (CPU 与日志)**:

   ```powershell
   ctest --preset Develop
   ctest --preset Release
   ```

   默认运行 `SnowyArkTests` 与 `SnowyArkLogTests`. 开启窗口化 GPU 回归测试的方式见 [测试与验证](../development/testing.md#运行入口).

4. **启动编辑器**:

   ```powershell
   ./Build/Develop/Source/Editor/SnowyArkEditor.exe
   ```

   `Release` 版本位于 `./Build/Release/Source/Editor/SnowyArkEditor.exe`. 程序按可执行文件自身位置查找资产, 与启动工作目录无关; 移动可执行文件时须一并保留同级的 `Models/`, `Textures/`, `Shaders/`, `Licenses/` (以及 `Develop` 的 `VulkanLayers/`).

## 构建预设说明

| Preset | `CMAKE_BUILD_TYPE` | 用途 | 构建目录 |
| --- | --- | --- | --- |
| `Develop` | `Debug` | 日常开发与断点调试, 不优化, 启用项目本地 Vulkan validation layers | `Engine/Build/Develop/` |
| `Release` | `Release` | 优化构建, 定义 `NDEBUG`, 不启用 validation layers | `Engine/Build/Release/` |

## 重建缓存与清理

更换 `VCPKG_ROOT` 或迁移历史构建树时, 使用 `--fresh` 重新配置 (自定义缓存开关如 `-DSNOWYARK_GPU_TESTS=ON` 需重新传入):

```powershell
cmake --fresh --preset Develop
cmake --fresh --preset Release
```

需要全量清编对象文件时执行 `cmake --build Build/Develop --clean-first` (`Release` 同理).

## 下一步

- 熟悉面板布局, 相机操作与 Gizmo 快捷键: [编辑器使用指南](editor-guide.md)
- 深入了解 CMake, vcpkg 依赖锁定与增量构建原理: [构建系统与依赖维护](../development/build-system.md)
