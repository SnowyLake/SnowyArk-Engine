# 图形抽象层 (GAL) 契约

本文说明 [`Runtime/GAL`](../../Source/Runtime/GAL/) 公开图形接口的状态, 同步与生命周期契约. 公开头文件 ([`GALDevice.h`](../../Source/Runtime/GAL/GALDevice.h), [`GALCommandBuffer.h`](../../Source/Runtime/GAL/GALCommandBuffer.h) 等) 仅使用引擎类型, 所有 Vulkan 原生句柄, 内存, view, descriptor pool, queue 与同步对象严格隔离在 `Runtime/GAL/Vulkan/`.

## 后端支持范围

当前唯一实现的后端要求 **Vulkan 1.4**, **dynamic rendering** 与 **synchronization2**, 物理设备需提供图形队列及支持目标 surface 的呈现队列 (可分属不同队列族).

- **SwapChain 格式**: 仅接受 `R8G8B8A8Srgb` / `SrgbNonlinear`, 不做格式回退.
- **自有图像**: 均为 2D, 单 mip, 单 layer, 单采样. 颜色图支持 `RGBA8` sRGB / UNorm; 深度图支持 `D32Sfloat` / `D16Unorm` (设备初始化时优先 `D32`, 不可用时回退 `D16`, 整个设备生命周期内保持稳定).

## 帧槽与生命周期

### 呈现模式与 `BeginFrame` / `EndFrame`

- **固定 FIFO 呈现**: SwapChain 固定采用 Vulkan 必选的 `FIFO` 模式, 以显示刷新节奏约束提交, 避免无帧率上限的 `Mailbox` 循环过度排队 (设计取舍见 [ADR-0004](../decisions/0004-gal-fifo-and-explicit-sync.md)). 当前无呈现模式或帧率上限配置.
- **命令缓冲借用期**: `GALDevice::BeginFrame` 返回借用的 `GALCommandBuffer*`, 有效期截止到本次 `EndFrame`, 下一次 `BeginFrame`, swapchain 重建或设备关闭. 返回 `nullptr` 表示跳帧, 不得继续录制或调用 `EndFrame`.
- **帧槽索引**: `GetFrameIndex()` 返回当前已完成前次 GPU 执行的在途帧槽编号, **不是** swapchain image index, 也不是跨帧有效的写入许可.

### SwapChain 异常与重建策略

- **Acquire `Suboptimal`**: 照常完成本帧录制并消费 acquire semaphore, 在呈现之后重建 swapchain.
- **`OutOfDate` 或零尺寸窗口**: 跳帧且不重置提交 fence, 重建请求保留至窗口恢复可绘制尺寸.
- **带 `oldSwapchain` 重建失败**: 旧链可能已退役, 抛异常后只能走关闭清理路径, 不可继续绘制.
- **单线程录制与无回滚**: 资源状态在 CPU 录制期间推进. 参数校验在写入命令前拒绝的调用不会改变状态 (负向测试可继续完成该帧); 成功 acquire 后若放弃录制必须关闭清理, 无命令回滚路径.

### 销毁顺序与同步约束

所有 GPU 资源必须同时满足 **CPU 存活顺序** 与 **GPU 执行完成** (RAII 不能替代同步):

1. 所有 GPU 对象须先于创建它的 `GALDevice` 销毁.
2. `GALResourceSet` 借用其绑定的 pipeline, buffer, texture 与 sampler — 销毁顺序为: 等待 GPU 完成 -> 销毁 `GALResourceSet` -> 销毁被借用资源 -> 销毁 `GALDevice`.
3. 关闭等待失败时经 [`CleanupWait::TryWait`](../../Source/Runtime/GAL/CleanupWait.h) 记录诊断并继续尽力释放剩余资源, 不再继续提交命令.

## 缓冲与不可变资源集合

### 缓冲类型与上传行为

| 用途 | 内存与初始化 | 约束 |
| --- | --- | --- |
| `Vertex` / `Index` | 经暂存缓冲同步上传至 device-local 内存, 返回时上传已完成; `initialData` 仅借用至调用结束 | 空数据返回 `nullptr`; 其他非法描述或后端故障抛异常 |
| `Uniform` | 持续映射的 host-visible / coherent 内存; 未提供初始数据的字节清零 | 大小须非零且 `<= maxUniformBufferRange`; 仅 `Uniform` 支持 `Write` (须在合法范围内) |

- 同步上传使用图形队列与局部 fence 并等待完成 (可能连带等待更早的队列工作); 上传等待失败时会先尽力排空设备再释放局部资源. 该路径适合初始化, 不适合逐帧大批量上传.
- 动态常量须按帧槽和绘制对象分离区域或缓冲; 仅在当前槽 fence 完成后写入当前槽字节, 已录制 draw 后不得在同一帧覆写同一区域复用给另一对象.
- 索引支持 `UInt16` / `UInt32`. 绑定校验设备, 用途, 偏移与对齐, `DrawIndexed` 校验索引字节范围, 但不读取索引内容校验顶点越界.

### 管线布局与 `GALResourceSet`

- `CreateGraphicsPipeline` 声明顶点输入布局及 set 0 资源布局 (创建时复制必要描述, `binding` / `location` 必须唯一). 当前无 Shader 反射, Shader 与 CPU/布局一致性由调用方保证.
- `CreateResourceSet` 必须与目标管线声明的每个 binding 编号及类型精确匹配 (不依赖传入顺序), 当前支持 `UniformBuffer` 与 `Fragment` 阶段 `SampledTexture` (组合纹理与独立 sampler).
- 资源集合创建后**不可变**, 仅可用于创建它的同一管线实例. 绑定或重新绑定管线, 开启新帧或执行外部 UI 绘制后, GAL 绑定缓存均失效.
- `Uniform` 绑定的 `size` 须非零且 `<= maxUniformBufferRange`, `offset` 须满足设备 `minUniformBufferOffsetAlignment` 且不越界 (由 [`VulkanDevice.cpp`](../../Source/Runtime/GAL/Vulkan/VulkanDevice.cpp) 校验; 当前 GAL 未公开对齐值查询, 上层为每槽每对象创建独立 `Uniform` 缓冲并使用偏移 `0`).

## 纹理, 采样器与附件

| 纹理用途 (`TextureUsage`) | 初始数据要求 | 初始状态 |
| --- | --- | --- |
| `Sampled` | 完整的 `width * height * 4` RGBA8 字节 (同步上传) | `ShaderRead` |
| `ColorAttachment` | 空 (无 GPU 等待) | `Undefined` |
| `ColorAttachment \| Sampled` | 空或完整 RGBA8 字节 | `Undefined` 或 `ShaderRead` |
| `DepthAttachment` | 空 (无 GPU 等待) | `Undefined` |

- **色彩空间**: sRGB 纹理采样时硬件解码 RGB, 写附件时编码 RGB, Alpha 始终线性; UNorm 不做 gamma 变换. Shader 不应重复转换.
- **Sampler**: 支持独立 `Nearest` / `Linear` min/mag 过滤, `Repeat` / `ClampToEdge` 寻址, 归一化坐标且仅采样 mip 0. 各向异性请求须有限且 `>= 1`, 后端自动钳制至硬件上限 (`GetDesc()` 返回生效值).
- **Dynamic Rendering (`BeginRendering`)**: `color.texture == nullptr` 选择当前 swapchain 图像, 非空选择自有附件 (尺寸可与窗口不同); `depth.texture == nullptr` 表示无深度附件. 非空附件须同设备且颜色与深度尺寸一致.
- **Load / Store 内容契约**: 默认颜色 `Clear`/`Store`, 深度 `Clear`/`DontCare` (clear depth 为 `1.0`). 经 `DontCare` store 的附件禁止后续 `Load` 或采样. 内容标记仅判断附件级保留状态, 不追踪逐像素覆盖.

## 显式状态转换与依赖

在 render pass 外通过 `TransitionTexture` 声明下一次访问 (`usage` 限定允许用途, `state` 追踪当前状态). `Undefined` 仅用于未初始化图像, `Present` 仅用于 swapchain:

| GAL 状态 | Vulkan Image Layout | 同步阶段与访问范围 |
| --- | --- | --- |
| `ColorAttachment` | `ColorAttachmentOptimal` | `ColorAttachmentOutput`, 附件读写 |
| `DepthAttachment` | `DepthStencilAttachmentOptimal` | `EarlyFragmentTests` / `LateFragmentTests`, 深度读写 |
| `ShaderRead` | `ShaderReadOnlyOptimal` | `FragmentShader`, 采样读 |

- 跨 pass 后续访问必须显式转换; 同状态重复转换也会发射屏障以覆盖写后读/写依赖. 状态转换不阻塞等待 GPU, 不延长资源寿命.
- 绘制期间采样图必须处于 `ShaderRead` 且拥有保留内容; 禁止附件反馈采样.
- SwapChain 使用 `TransitionToColorTarget` / `TransitionToPresent`: 每次 acquire 不保留上一帧内容 (同帧多 pass 可经 `Store`/`Load` 复用); 首次颜色转换源阶段与 acquire semaphore 等待阶段 (`ColorAttachmentOutput`) 对齐; `Present` 要求已完成 `Store`.

典型单帧流程:

```text
离屏 Color/Depth 转附件 -> 模型 Pass (Store Color) -> 离屏 Color 转 ShaderRead
-> SwapChain 转 ColorTarget -> 合成或 UI Overlay Pass (Store Color) -> SwapChain 转 Present
```

## 绘制状态与资源替换

### 管线状态

管线创建后不可变, 支持 `Clockwise` / `CounterClockwise` 正面判定, `None` / `Front` / `Back` 剔除, 8 种深度比较函数及 straight-alpha 混合:

- 开启深度写入要求开启深度测试; 只读深度关闭写入.
- 管线颜色与深度格式必须与实际 pass 附件存在性及格式完全一致 (深度测试关闭时同样校验).
- 混合公式固定为非预乘 straight-alpha: `RGB = src.rgb * src.a + dst.rgb * (1 - src.a)`, `A = src.a + dst.a * (1 - src.a)`, 目标格式必须支持附件混合 (当前无自定义混合因子, 写掩码或 MRT).
- 视口方向影响正面绕序: 示例模型采用负高度 viewport 翻转 Y 并配合 `CounterClockwise`; 全屏合成使用正高度 viewport.

### 资源替换时机

- **逐帧槽附件 (尺寸变化)**: 仅在当前槽 fence 完成且本帧尚未引用旧附件时重建. 按 `创建全部新附件与合成集合 -> 全部成功后销毁旧集合 -> 替换旧纹理` 顺序操作; 同尺寸复用, 零尺寸跳过, 其他槽在各自轮转到时更新.
- **少量共享资源替换**: 安排在上次 `EndFrame` 之后, 下次 `BeginFrame` 之前: `WaitIdle()` -> 创建全部新资源/集合 -> 切换发布 -> 先销毁旧集合再销毁旧资源. `WaitIdle()` 只覆盖已提交工作, 不保护正在录制的命令缓冲; `Application::Tick` 之前的编辑时机本身也不隐含 GPU 等待.

## 扩展边界

当前实现保持最小复杂度:

- 每个缓冲/图像独立分配显存, 每个 `GALResourceSet` 独占 descriptor pool.
- **尚未支持**: 异步传输上传, 延迟销毁队列, 多 descriptor set, 动态偏移, descriptor 数组, 跨管线布局共享, Mipmap, 子资源视图/状态追踪, HDR, MSAA, MRT, depth-only pass, 深度采样, compute pass 与多线程录制.

未来引入大规模资源或新特性时, 须整体设计分配器, 完成标记与延迟回收机制, 并同步扩充公开描述, 后端校验与 [GPU 回归测试](../development/testing.md).
