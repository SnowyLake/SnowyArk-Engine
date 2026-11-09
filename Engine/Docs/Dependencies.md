# 第三方依赖

本文列出项目直接使用的第三方项目及其用途. C++ 库由 vcpkg 管理, 固定版本见 [依赖清单](../vcpkg.json); 构建环境见 [构建与运行](Building.md). 表外的间接依赖以实际安装结果为准.

| 项目 | 用途 |
| --- | --- |
| [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers) / Vulkan-Hpp | Vulkan API 与 C++ 绑定 |
| [Vulkan-Loader](https://github.com/KhronosGroup/Vulkan-Loader) | Vulkan 加载与分发 |
| [Vulkan-ValidationLayers](https://github.com/KhronosGroup/Vulkan-ValidationLayers) | Develop 图形与同步验证 |
| [GLFW](https://github.com/glfw/glfw) | 窗口与输入 |
| [GLM](https://github.com/g-truc/glm) | 向量与矩阵 |
| [EnTT](https://github.com/skypjack/entt) | Scene 实体与数据组件存储 |
| [Dear ImGui](https://github.com/ocornut/imgui) | 编辑器 UI |
| [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo) | Transform Gizmo |
| [spdlog](https://github.com/gabime/spdlog) | 日志 |
| [stb](https://github.com/nothings/stb) | 图像解码 |
| [tinyobjloader](https://github.com/tinyobjloader/tinyobjloader) | OBJ 网格导入 |
| [Slang](https://github.com/shader-slang/slang) | 构建时编译 Shader |
| [humanizer-zh-next](https://github.com/Hyacehila/humanizer-zh-next) | 中文文档编辑 |
