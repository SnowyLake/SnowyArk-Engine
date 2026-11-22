# SnowyArk 文档目录

本文档库按引擎功能支柱与读者角色组织, 涵盖上手指南, 架构设计, 子系统契约, 工程基础设施与架构决策记录 (ADR). 具体函数签名与参数参考保留在源码头文件注释中, 后续按需接入自动生成.

## 按读者快速导航

- **首次构建与体验编辑器**: [构建与运行](getting-started/building.md) -> [编辑器使用指南](getting-started/editor-guide.md)
- **编写场景, 组件与脚本**: [场景与对象模型](world/object-model.md) -> [变换与父子层级](world/transform.md) -> [数学与坐标系](core/math-and-coordinates.md)
- **扩展渲染或图形后端**: [架构总览](architecture/overview.md) -> [图形抽象层 (GAL)](graphics/graphics-abstraction-layer.md) -> [渲染管线与 Shader](graphics/rendering-pipeline.md)
- **维护构建, 依赖与测试**: [构建系统与依赖](development/build-system.md) -> [C++ 格式化](development/code-formatting.md) -> [测试与验证](development/testing.md)

## 完整目录

### 入门与使用 (`getting-started/`)

| 文档 | 说明 |
| --- | --- |
| [构建与运行](getting-started/building.md) | Windows 环境要求, 编译, 运行测试与启动编辑器 |
| [编辑器使用指南](getting-started/editor-guide.md) | 停靠布局, Hierarchy / Scene / Inspector / Console 面板操作, 相机导航与 Gizmo 快捷键 |

### 顶层架构 (`architecture/`)

| 文档 | 说明 |
| --- | --- |
| [架构总览](architecture/overview.md) | 当前实现范围与未实现边界, 构建目标, Runtime 模块划分, 依赖规则与仓库目录 |
| [应用与帧生命周期](architecture/application-lifecycle.md) | 全局 `Time` 管理, 主循环与 `Application::Tick` 帧流程, 日志输出, 故障处理与关闭顺序 |

### 核心子系统 (`core/`, `world/`, `graphics/`, `assets/`, `editor/`)

| 领域 | 文档 | 说明 |
| --- | --- | --- |
| Core | [数学与坐标系](core/math-and-coordinates.md) | GLM 值类型约定, `Math::IsFinite`, 右手 Z-up 坐标系, ZXY 欧拉角与精度边界 |
| World | [场景与对象模型](world/object-model.md) | `World` / `Scene` / `Entity` / `Component` / `ScriptComponent` / `System` 契约, 生命周期与修改时机 |
| World | [变换与父子层级](world/transform.md) | 局部/世界变换, 欧拉角连续编辑提示, 即时求值与 `TransformSystem` 刷新, `KeepWorld` 重挂 |
| Graphics | [图形抽象层 (GAL)](graphics/graphics-abstraction-layer.md) | Vulkan 1.4 能力范围, 帧槽与 SwapChain 生命周期, 资源与状态转换, 资源替换与扩展边界 |
| Graphics | [渲染管线与 Shader](graphics/rendering-pipeline.md) | `RenderPipeline` 场景提取与多 pass 流程, 顶点与 MVP 内存布局, 相机参数与 Slang Shader 编译 |
| Assets | [资产导入与许可](assets/importing-and-formats.md) | `ImageData` / `MeshData` / `ShaderLibrary` CPU 加载契约与源资产许可证归属 |
| Editor | [编辑器架构](editor/architecture.md) | `SnowyArkEditorUI` 依赖隔离, 离屏视口绑定, ImGui Vulkan 适配与 sRGB 颜色线性化 |

### 工程与决策 (`development/`, `decisions/`)

| 文档 | 说明 |
| --- | --- |
| [构建系统与依赖](development/build-system.md) | `CMakePresets`, 第三方依赖清单与 vcpkg 升级策略, 本地验证层, MSVC 增量依赖与 CMake 维护 |
| [C++ 格式化](development/code-formatting.md) | `clang-format` 基准版本, 检查/格式化命令与排版规则限制 |
| [测试与验证](development/testing.md) | CPU/日志/GPU 测试入口, 回归套件职责, GPU 探针原理, 增量脚本与未覆盖范围 |
| [架构决策记录 (ADR)](decisions/README.md) | 记录长期有效的关键架构取舍与背景依据 |

## 相关入口

- 项目简介与快速开始: [README.md](../../README.md)
- Agent 开发规范与工作流: [AGENTS.md](../../AGENTS.md)
