# SnowyArk Engine

SnowyArk 是一个基于 C++20 与 Vulkan 1.4 的实时渲染引擎及轻量编辑器, 目标面向跨平台图形开发, 同时支持 ECS 数据组件与对象脚本两种编程模式.

## 当前功能

- **实时渲染**: 基于 Vulkan 1.4 图形后端, 支持静态几何绘制, 纹理采样, 离屏渲染与合成, 深度测试, 面剔除与 Alpha 混合.
- **场景与对象系统**: 基于 EnTT 的场景运行时, 支持实体父子层级变换, ECS 批处理系统与脚本组件生命周期.
- **可视化编辑器**: 提供可停靠的 Hierarchy, Scene, Inspector 与 Console 面板, 支持实体创建与删除, 层级拖拽重挂, 属性实时编辑, 视口相机导航 (环绕/平移/缩放) 以及平移/旋转/缩放 Gizmo.
- **资产与 Shader**: 支持 OBJ 网格导入, 常见图像解码与 Slang Shader 构建时编译.

> 当前处于早期开发阶段, 仅支持 Windows 平台与单窗口场景编辑; 多场景, 场景保存/加载, Undo/Redo 与材质系统尚未实现.

## 快速开始

### 环境要求

- Windows x64 与支持 C++20 的 MSVC 工具链 (Visual Studio 需安装 English 语言包)
- CMake 3.24+, Ninja, 以及配置好 `VCPKG_ROOT` 环境变量的 vcpkg
- 支持 Vulkan 1.4 的显卡与驱动 (Vulkan 依赖与 Slang 编译器由项目通过 vcpkg 自动获取, 无需安装 Vulkan SDK)

### 构建与运行

在已初始化 MSVC x64 编译环境的开发者 PowerShell 中, 从仓库根目录执行:

```powershell
cd Engine
cmake --preset Develop
cmake --build --preset Develop
ctest --preset Develop
./Build/Develop/Source/Editor/SnowyArkEditor.exe
```

Release 构建, GPU 回归测试与完整环境说明见 [构建与运行指南](Engine/Docs/getting-started/building.md); 编辑器快捷键与操作见 [编辑器使用指南](Engine/Docs/getting-started/editor-guide.md).

## 文档

详细架构设计, 子系统契约与工程文档位于 [`Engine/Docs/`](Engine/Docs/README.md):

- **入门与使用**: [构建与运行](Engine/Docs/getting-started/building.md) · [编辑器使用指南](Engine/Docs/getting-started/editor-guide.md)
- **顶层架构**: [架构总览](Engine/Docs/architecture/overview.md) · [应用与帧生命周期](Engine/Docs/architecture/application-lifecycle.md)
- **核心子系统**: [数学与坐标系](Engine/Docs/core/math-and-coordinates.md) · [场景与对象模型](Engine/Docs/world/object-model.md) · [变换与父子层级](Engine/Docs/world/transform.md) · [图形抽象层 (GAL)](Engine/Docs/graphics/graphics-abstraction-layer.md) · [渲染管线](Engine/Docs/graphics/rendering-pipeline.md) · [资产导入](Engine/Docs/assets/importing-and-formats.md) · [编辑器架构](Engine/Docs/editor/architecture.md)
- **工程与决策**: [构建系统与依赖](Engine/Docs/development/build-system.md) · [C++ 格式化](Engine/Docs/development/code-formatting.md) · [测试与验证](Engine/Docs/development/testing.md) · [架构决策记录](Engine/Docs/decisions/README.md)

## 许可证

- 引擎自有代码采用 [MIT License](LICENSE).
- 内置示例模型与纹理遵循独立许可, 详见 [VikingRoom.LICENSE.txt](Engine/Assets/Models/VikingRoom.LICENSE.txt).
