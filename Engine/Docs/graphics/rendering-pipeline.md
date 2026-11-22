# 渲染管线与 Shader

本文说明 [`RenderPipeline`](../../Source/Runtime/Rendering/RenderPipeline.h) 的场景提取与多 pass 编排, 顶点/Uniform 内存布局, 相机参数以及 Slang Shader 编译与绑定约定. 底层 GPU 资源与同步契约见 [图形抽象层 (GAL)](graphics-abstraction-layer.md), CPU 资产导入见 [资产导入与许可](../assets/importing-and-formats.md).

## 场景提取与逐帧槽绑定

`RenderPipeline` 位于 `Runtime/Rendering/`, 仅通过公开 GAL 接口录制命令, 不直接引用 Vulkan 后端:

- **提取条件**: 在 `World::Update()` 与成功 `BeginFrame` 之后, `RenderPipeline::Render` 遍历 `Scene` 中同时拥有 `MeshRenderer` 与 `Transform` 且满足 `Scene::IsActive(handle)` (层级 active 且未待销毁) 的实体, 复制其 `GetLocalToWorld()` 矩阵至复用容量的 `m_Models` 数组, 不保留 `Entity` 或组件指针.
- **共享资源占位**: 当前 `MeshRenderer` 仅保存继承自 `Component` 的元数据, 所有参与绘制的实体共用 `RenderPipeline` 初始化时加载的 Viking room 网格, 纹理与图形管线 (未来接入材质与多资产系统后扩展资产引用).
- **逐帧槽每对象资源**: 每个在途帧槽持有独立的 `ObjectResources` (`Uniform` 缓冲 + 不可变 `GALResourceSet`), 按本帧绘制序号复用 (不以 `Entity` ID 建立长期映射). 当对象数超过该槽历史峰值时, 仅在当前已完成槽内按需扩容; 对象减少时保留容量至管线关闭, 稳定规模下不产生额外 GPU 等待或资源重建.
- **按需离屏目标**: 初始化时仅建立帧槽记录, 当前槽首次绘制非空场景或尺寸变化时才创建/重建离屏颜色与深度附件.
  - **编辑器输出路径 (`sceneOutput` 非空)**: 离屏尺寸直接取 `sceneViewport` 的宽和高; 模型 pass 结束并将颜色图转为 `ShaderRead` 后通过回调交付当前槽纹理, **不创建**直接合成资源集; 随后在 swapchain color-only pass 中清屏并执行 `drawOverlay`.
  - **直接合成路径 (`sceneOutput` 为空)**: 将 `sceneViewport` 裁剪到 swapchain 范围, 首次使用该槽时创建并复用合成资源集, 将离屏颜色合成至 swapchain 后再执行 `drawOverlay`.
  - **空场景 / 空视口**: 无对象时照常清屏并合成背景, 不残留上一帧画面; 显式空 `sceneViewport` 跳过离屏绘制与附件更新, 仍清屏并执行 `drawOverlay`.

## 顶点与 Uniform 内存布局

### 顶点布局 (`MeshVertex`)

[`MeshVertex`](../../Source/Runtime/Mesh/MeshData.h) 紧密排列为 **32 字节** (`static_assert` 与 CPU 测试强制约束):

| 字段 | 类型 | 字节偏移 | Shader `location` |
| --- | --- | --- | --- |
| `position` | `glm::vec3` | `0` | `0` |
| `color` | `glm::vec3` | `12` | `1` |
| `uv` | `glm::vec2` | `24` | `2` |

管线使用 `sizeof(MeshVertex)` 与 `offsetof(...)` 配置顶点输入; 增删顶点属性时须同步修改管线描述与对应 Shader.

### Uniform 布局 (`RenderTransforms`)

[`RenderTransforms`](../../Source/Runtime/Rendering/RenderTransforms.h) 为 `alignas(16)`, 总计 **192 字节**, 依次存放三个列主序 `glm::mat4`:

| 字段 | 字节偏移 | 说明 |
| --- | --- | --- |
| `model` | `0` | 实体世界矩阵 (`Transform::GetLocalToWorld()`) |
| `view` | `64` | 视图矩阵 |
| `projection` | `128` | 投影矩阵 |

Slang 侧声明为 `column_major float4x4`, 按 `mul(projection, mul(view, mul(model, position)))` 变换. 编译后的 SPIR-V 可能表现为转置矩阵配合向量乘法, 不可仅凭反汇编中的 `RowMajor` 装饰误判 CPU 布局错误, 应以 [GPU 渲染探针](../development/testing.md#gpu-探针工作原理) 实测结果为准.

## 相机与视口约定

坐标系基线遵循 [数学与坐标系](../core/math-and-coordinates.md) (右手系, Z 轴向上, `[0, 1]` 深度范围):

- **Runtime 默认相机** ([`RenderView::CreateDefault`](../../Source/Runtime/Rendering/RenderView.h)): 位于 `(2, 2, 2)`, 看向原点, Z 轴向上, 视野角 `45°`, 近/远裁剪面 `0.1` / `10.0`.
- **编辑器相机** ([`EditorCamera`](../../Source/Editor/UI/EditorCamera.h)): Z 轴向上, 视野角 `45°`, 近/远裁剪面 `0.01` / `10000.0`.
- **输入校验**: `RenderView` 与模型矩阵均校验有限性 (`Math::IsFinite`), 按 extent 构建投影时拒绝零宽/零高; `RenderPipeline` 每成功渲染帧生成一次共享视图/投影, 再逐对象经 `SetModel` 校验并替换模型矩阵 (非法输入保留原值).
- **Y 轴翻转**: 模型 pass 通过负高度 viewport 翻转 Y 轴 (配合 `CounterClockwise` 正面), 投影矩阵不做额外 Y 取反; 全屏合成 pass 使用正高度 viewport.

## Slang Shader 编译与绑定

[`Engine/CMake/Shaders.cmake`](../../CMake/Shaders.cmake) 从 vcpkg host 目录定位 `slangc` (不搜索系统 `PATH`), 以 `-target spirv -profile spirv_1_4 -emit-spirv-directly -fvk-use-entrypoint-name` 编译至构建目录再部署到可执行文件旁的 `Shaders/Passes/`. 构建规则同时依赖 Shader 源码与 `slangc` 可执行文件; 默认入口点为 `MainVertex` / `MainFragment`, 可通过 `ENTRY_POINTS` 参数自定义.

| Shader 源码 (`Engine/Assets/Shaders/Passes/`) | 入口点 | 描述符绑定与用途 |
| --- | --- | --- |
| [`Triangle.slang`](../../Assets/Shaders/Passes/Triangle.slang) | `MainVertex`, `MainFragment` | 模型绘制; set 0 binding 0 为 `RenderTransforms` 常量缓冲, binding 1 为 combined `Sampler2D` |
| [`Composite.slang`](../../Assets/Shaders/Passes/Composite.slang) | `MainVertex`, `MainFragment` | 全屏合成; 使用 `SV_VulkanVertexID` 无顶点缓冲生成全屏三角形, set 0 binding 1 采样离屏颜色 |
| [`ImGui.slang`](../../Assets/Shaders/Passes/ImGui.slang) | `main` (仅 fragment) | 编辑器 UI sRGB 顶点色线性化; location 0/1 为颜色/UV, set 0 binding 0 为 `Texture2D`, set 1 binding 0 为 `SamplerState` (详见 [编辑器架构](../editor/architecture.md#srgb-颜色线性化)) |

当前未接入 Shader 反射, 所有 descriptor binding, 阶段与顶点 location 一致性由调用方与 Shader 共同维护.
