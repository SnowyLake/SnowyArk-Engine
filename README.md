# SnowyArk Engine

C++20 实时渲染引擎, 当前使用 Windows / Vulkan 1.4, 提供 GAL, 基于 EnTT 的场景对象模型, 多对象离屏渲染和 Dear ImGui 编辑器入口.

## 开始使用

先按 [环境准备](Engine/Docs/Building.md#环境准备) 配置 MSVC x64, CMake, Ninja 和 vcpkg. 运行需要 Vulkan 1.4 GPU; Slang 和 validation layer 由项目获取, 无需本机 Vulkan SDK.

在已设置 `VCPKG_ROOT` 的 MSVC x64 开发者 PowerShell 中, 从仓库根目录执行:

```powershell
cd Engine
cmake --preset Develop
cmake --build Build/Develop
ctest --preset Develop
```

构建成功并通过测试后, 在同一终端运行 `./Build/Develop/Source/Editor/SnowyArkEditor.exe`, 可在编辑器中选择并编辑三个示例模型. 面板布局, 相机导航和 Gizmo 操作见 [编辑器 UI](Engine/Docs/Architecture.md#编辑器-ui); Release 构建, GPU 测试和 Rider 设置见 [构建与运行](Engine/Docs/Building.md).

## 开发文档

[文档目录](Engine/Docs/README.md) · [架构与当前范围](Engine/Docs/Architecture.md) · [构建与运行](Engine/Docs/Building.md) · [GAL 契约](Engine/Docs/GAL.md) · [测试](Engine/Docs/Testing.md)

## 第三方依赖

引擎直接使用的库, 代码来源与开发工具如下. C++ 库依赖由 vcpkg 管理, 固定版本见 [依赖清单](Engine/vcpkg.json); 构建环境见 [构建与运行](Engine/Docs/Building.md).

| 项目 | 用途 | 许可摘要 |
| --- | --- | --- |
| [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers) / Vulkan-Hpp | Vulkan API 与 C++ 绑定 | Apache-2.0 / MIT, 按文件声明 |
| [Vulkan-Loader](https://github.com/KhronosGroup/Vulkan-Loader) | Vulkan 加载与分发 | 主要为 Apache-2.0, 部分文件另有声明 |
| [Vulkan-ValidationLayers](https://github.com/KhronosGroup/Vulkan-ValidationLayers) | Develop 图形与同步验证 | 主要为 Apache-2.0, 部分文件另有声明 |
| [GLFW](https://github.com/glfw/glfw) | 窗口与输入 | Zlib |
| [GLM](https://github.com/g-truc/glm) | 向量与矩阵 | MIT 或 Happy Bunny |
| [EnTT](https://github.com/skypjack/entt) | Scene 实体与数据组件存储 | MIT |
| [Dear ImGui](https://github.com/ocornut/imgui) | 编辑器 UI | MIT |
| [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo) | Transform Gizmo | MIT |
| [Hazel](https://github.com/TheCherno/Hazel) | 对象和组件菜单适配 | [Apache-2.0](Engine/ThirdParty/Hazel/LICENSE.txt), [来源与修改说明](Engine/ThirdParty/Hazel/NOTICE.txt) |
| [spdlog](https://github.com/gabime/spdlog) | 日志 | MIT |
| [stb](https://github.com/nothings/stb) | 图像解码 | MIT 或 Public Domain |
| [tinyobjloader](https://github.com/tinyobjloader/tinyobjloader) | OBJ 网格导入 | MIT |
| [Slang](https://github.com/shader-slang/slang) | 构建时编译 Shader | Apache-2.0 WITH LLVM-exception; 随附组件另有声明 |
| [humanizer-zh-next](https://github.com/Hyacehila/humanizer-zh-next) | 中文文档编辑技能, 仓库内固定为 2.1.0 | [MIT](.agents/skills/humanizer-zh-next/LICENSE), [第三方声明](.agents/skills/humanizer-zh-next/THIRD_PARTY_NOTICES.md) |

humanizer-zh-next 的完整副本位于 [.agents/skills/humanizer-zh-next](.agents/skills/humanizer-zh-next/README.md). 各库的完整许可及随附组件声明以安装包的 `vcpkg_installed/<triplet>/share/<port>/copyright` 为准, 间接依赖以实际安装结果为准.

## 许可证

引擎自有代码使用 [MIT License](LICENSE); 适配自 Hazel 的菜单代码保留上表中的 Apache-2.0 声明. 示例模型和纹理的独立许可见 [VikingRoom.LICENSE.txt](Engine/Assets/Models/VikingRoom.LICENSE.txt).
