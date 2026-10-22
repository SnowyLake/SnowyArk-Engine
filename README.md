# SnowyArk Engine

C++20 实时渲染引擎, 当前使用 Windows / Vulkan 1.4, 提供 GAL, 离屏渲染和 Dear ImGui 编辑器入口. 引擎架构, 对象模型和渲染管线仍在持续建设.

## 目录

- [开始使用](#开始使用)
- [开发文档](#开发文档)
- [第三方依赖](#第三方依赖)
- [许可证](#许可证)

## 开始使用

准备 MSVC x64 (含英文编译器资源), CMake 3.24+, Ninja 和 vcpkg. 运行需要 Vulkan 1.4 GPU; Slang 和 validation layer 由项目获取, 无需本机 Vulkan SDK.

在 MSVC 开发者终端设置 `VCPKG_ROOT`, 然后执行:

```sh
cd Engine
cmake --preset Develop
cmake --build Build/Develop
ctest --preset Develop
```

在同一终端运行 `Build/Develop/Source/Editor/SnowyArkEditor.exe`. Rider 打开 `Engine/` 并选择 `Develop` 配置和 `SnowyArkEditor` 目标.

## 开发文档

[文档目录](Engine/Docs/README.md) · [架构与当前范围](Engine/Docs/Architecture.md) · [构建与运行](Engine/Docs/Building.md) · [GAL 契约](Engine/Docs/GAL.md) · [测试](Engine/Docs/Testing.md)

## 第三方依赖

引擎直接使用的库与开发工具如下. C++ 依赖由 vcpkg 管理, 固定版本见 [依赖清单](Engine/vcpkg.json); 构建环境见 [构建与运行](Engine/Docs/Building.md).

| 项目 | 用途 | 许可摘要 |
| --- | --- | --- |
| [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers) / Vulkan-Hpp | Vulkan API 与 C++ 绑定 | Apache-2.0 / MIT, 按文件声明 |
| [Vulkan-Loader](https://github.com/KhronosGroup/Vulkan-Loader) | Vulkan 加载与分发 | 主要为 Apache-2.0, 部分文件另有声明 |
| [Vulkan-ValidationLayers](https://github.com/KhronosGroup/Vulkan-ValidationLayers) | Develop 图形与同步验证 | 主要为 Apache-2.0, 部分文件另有声明 |
| [GLFW](https://github.com/glfw/glfw) | 窗口与输入 | Zlib |
| [GLM](https://github.com/g-truc/glm) | 向量与矩阵 | MIT 或 Happy Bunny |
| [Dear ImGui](https://github.com/ocornut/imgui) | 编辑器 UI | MIT |
| [spdlog](https://github.com/gabime/spdlog) | 日志 | MIT |
| [stb](https://github.com/nothings/stb) | 图像解码 | MIT 或 Public Domain |
| [tinyobjloader](https://github.com/tinyobjloader/tinyobjloader) | OBJ 网格导入 | MIT |
| [Slang](https://github.com/shader-slang/slang) | 构建时编译 Shader | Apache-2.0 WITH LLVM-exception; 随附组件另有声明 |
| [humanizer-zh-next](https://github.com/Hyacehila/humanizer-zh-next) | 中文文档编辑技能, 仓库内固定为 2.1.0 | [MIT](.agents/skills/humanizer-zh-next/LICENSE), [第三方声明](.agents/skills/humanizer-zh-next/THIRD_PARTY_NOTICES.md) |

humanizer-zh-next 的完整副本位于 [.agents/skills/humanizer-zh-next](.agents/skills/humanizer-zh-next/README.md). 各库的完整许可及随附组件声明以安装包的 `vcpkg_installed/<triplet>/share/<port>/copyright` 为准, 间接依赖以实际安装结果为准.

## 许可证

引擎代码使用 [MIT License](LICENSE). 示例模型和纹理的独立许可见 [VikingRoom.LICENSE.txt](Engine/Assets/Models/VikingRoom.LICENSE.txt).
