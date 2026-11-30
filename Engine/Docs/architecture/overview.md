# 架构总览

本文说明 SnowyArk 当前已实现的系统能力, 尚未实现的边界, 构建目标与 Runtime 模块职责, 依赖方向以及仓库目录结构. 应用启动与逐帧执行流程见 [应用与帧生命周期](application-lifecycle.md).

## 当前范围

### 已实现能力

- **窗口与图形后端**: Windows 单窗口 (GLFW) 与 Vulkan 1.4 渲染后端, 支持静态几何上传, `Uniform` 缓冲, 纹理采样, 离屏颜色/深度渲染, 显式资源状态转换, 面剔除, straight-alpha 混合与深度比较.
- **纯 CPU 对象运行时**: `Application` 持有唯一的 `World` 与 `Scene` (基于 EnTT), 统一调度用户 `System`, `ScriptSystem` 与 `TransformSystem`. 支持实体父子层级, Z → X → Y 角度制欧拉角与连续编辑提示, 局部/世界变换, 以及 `Time` 全局游戏时间管理.
- **多对象场景渲染**: `RenderPipeline` 从 `Scene` 提取活跃且带 `MeshRenderer` 的实体世界矩阵, 绘制到逐帧槽离屏颜色/深度附件, 再交付给编辑器视口或直接合成至 swapchain.
- **轻量编辑器**: 提供可停靠的 Hierarchy, Scene, Inspector 与 Console 面板, 支持视口相机导航, Transform Gizmo, 实体增删与层级拖拽重挂, `MeshRenderer` 组件增删及布局持久化 (`Saved/EditorLayout.ini`).

### 尚未实现

多场景管理, 场景序列化与持久化, Undo/Redo, 通用反射框架, 多资产/材质系统, 场景拾取, 运行时相机组件, 固定时间步/物理阶段, RenderGraph 与多线程命令录制均尚未实现. `Entity::Info` 中预留的 `tag` 与 `layerMask` 字段暂未接入公开接口或筛选行为.

## 构建目标与依赖图

CMake 构建入口为 [`Engine/CMakeLists.txt`](../../CMakeLists.txt), 仓库根目录不设统一工程.

```mermaid
flowchart TD
    Editor["SnowyArkEditor (可执行程序)"] --> EditorUI["SnowyArkEditorUI (静态库 · 私有 ImGui / ImGuizmo)"]
    EditorUI --> Runtime["SnowyArk (Runtime 静态库)"]
    Tests["SnowyArkTests (测试程序)"] --> EditorUI
    Tests --> Runtime
    Tests -.->|"隔离的后端探针"| Vulkan["Vulkan::Vulkan"]
```

| Target | 源码范围 (`Engine/`) | 职责 |
| --- | --- | --- |
| `SnowyArk` | `Source/Runtime/` (不含 `UI/` 适配) | 引擎运行时静态库, 不链接任何 UI 库 |
| `SnowyArkEditorUI` | `Source/Editor/UI/`, `Source/Runtime/GAL/Vulkan/UI/`, `Source/Runtime/Platform/Windows/UI/` | 编辑器面板与平台/图形 UI 适配, 独占 ImGui / ImGuizmo 依赖 |
| `SnowyArkEditor` | `Source/Editor/` (不含 `UI/`) | 编辑器应用入口 (`EditorApplication`), 组织窗口, 主循环与示例场景 |
| `SnowyArkTests` | `Tests/` | CPU, 日志, UI 与可选 GPU 回归测试 (由 `BUILD_TESTING` 控制) |

## Runtime 模块划分

| 模块 | 目录 (`Engine/Source/Runtime/`) | 核心职责 | 详细文档 |
| --- | --- | --- | --- |
| `Core` | `Core/` | 日志 (`Log`), 全局时间 (`Time`), 可执行路径 (`Path`), 数学工具 (`Math`) | [数学与坐标系](../core/math-and-coordinates.md) |
| `Platform` | `Platform/` | 窗口抽象与事件处理; Windows 后端基于 GLFW | [应用与帧生命周期](application-lifecycle.md) |
| `Application` | `Application/` | 持有唯一 `World`, `GALDevice`, `GALSwapChain`, `ShaderLibrary` 与 `RenderPipeline`, 组织帧推进与关闭 | [应用与帧生命周期](application-lifecycle.md) |
| `World` | `World/` | `World` 调度, `Scene` 实体存储与结构提交, `Entity` 门面, `Component` 与内嵌元数据 | [场景与对象模型](../world/object-model.md) |
| `Scripting` | `Scripting/` | `ScriptComponent` 生命周期契约, `ScriptContainer` 与 `ScriptSystem` | [场景与对象模型](../world/object-model.md) |
| `Transform` | `Transform/` | `Transform` 局部/世界变换与父子门面, `TransformSystem` 失效传播与批量刷新 | [变换与父子层级](../world/transform.md) |
| `GAL` | `GAL/` 与 `GAL/Vulkan/` | 后端无关 GPU 资源与命令契约, Vulkan 1.4 实现与 `CleanupWait` | [图形抽象层 (GAL)](../graphics/graphics-abstraction-layer.md) |
| `Rendering` | `Rendering/` | `MeshRenderer` 组件, `RenderPipeline` 场景提取与渲染 pass, `RenderTransforms` / `RenderView` | [渲染管线与 Shader](../graphics/rendering-pipeline.md) |
| `Shader`, `Texture`, `Mesh` | 对应目录 | SPIR-V 读取, 图像 RGBA8 解码与 OBJ 网格导入 | [资产导入与许可](../assets/importing-and-formats.md) |

## 依赖规则

- `Core` 无任何引擎内部依赖; `ImageData` 与 `MeshData` 保持纯 CPU 数据, 不依赖 GAL.
- `World`, `Scripting`, `Transform` 共同构成纯 CPU 对象运行时, 仅依赖 `Core`, EnTT 和 GLM, 不依赖 `Application`, GAL 或 Editor, 可脱离窗口与 GPU 独立运行和测试.
- `Rendering` 仅通过公开 GAL 抽象与 `Scene` 协作, 禁止 include 任何 Vulkan 后端头文件.
- Vulkan 原生类型与句柄严格隔离在 `Runtime/GAL/Vulkan/`, [`GALDevice.cpp`](../../Source/Runtime/GAL/GALDevice.cpp) 是唯一的后端工厂选择边界; 后端测试探针隔离在 `Engine/Tests/GAL/Vulkan/`, 不得为测试便利向公开 GAL 添加回读或查询接口.
- 平台原生类型隔离在平台实现目录 (`Runtime/Platform/Windows/`), 窗口测试隔离在 `Engine/Tests/Platform/Windows/`.
- `Editor` 依赖 `Runtime`, 反向禁止; ImGui 与 ImGuizmo 由 `SnowyArkEditorUI` 私有持有.
- 所有引擎头文件以 `Engine/Source/` 为 include 根 (`<Runtime/...>`, `<Editor/...>`), 统一位于唯一命名空间 `SnowyArk`.

## 目录布局与演进

```text
SnowyArk-Engine/
├── README.md                  # 用户简介与快速入口
├── AGENTS.md                  # Agent 开发规范与仓库级约束
├── Engine/
│   ├── CMakeLists.txt         # 构建总入口
│   ├── CMakePresets.json      # Develop / Release 共享预设
│   ├── vcpkg.json             # 依赖与版本锁定清单
│   ├── CMake/                 # 构建辅助模块 (依赖, Shader, 资产, 验证层)
│   ├── Docs/                  # 架构设计与维护文档 (按引擎支柱分目录)
│   ├── Assets/                # 源资产 (Models, Textures, Shaders) 及独立许可
│   ├── Source/                # Runtime 与 Editor 源码
│   └── Tests/                 # CPU, 日志, UI 与 Vulkan 探针测试
└── Samples/                   # 预留独立示例目录 (当前为空)
```

构建产物写入 `Engine/Build/` (及未来 `Samples/<Name>/Build/`), 编辑器运行期布局写入可执行文件旁 `Saved/`. `.gitignore` 仅屏蔽明确的输出目录, 不全局忽略 `.obj` 等也可能属于源资产的扩展名.

后续扩展多资产, 材质系统, 渲染图或异步资源流式上传时, 须结合 [GAL 扩展边界](../graphics/graphics-abstraction-layer.md#扩展边界) 整体设计内存分配, 异步上传与延迟回收机制.
