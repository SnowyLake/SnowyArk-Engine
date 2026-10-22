# 深度缓冲

## 目录

- [当前范围](#当前范围)
- [GAL 接口](#gal-接口)
- [帧槽与尺寸变化](#帧槽与尺寸变化)
- [Vulkan 实现](#vulkan-实现)
- [示例与验证](#示例与验证)

## 当前范围

本阶段对应 Vulkan 教程的 [Depth buffering](https://docs.vulkan.org/tutorial/latest/07_Depth_buffering.html). GAL 提供深度附件纹理, 管线深度状态和带可选深度附件的绘制入口; `RenderPipeline` 负责分配各帧槽的深度图并随窗口尺寸更新. 当前示例绘制旋转的纹理模型, 用深度测试决定遮挡关系, 网格来源见 [模型加载](ModelLoading.md).

当前支持二维, 单 mip, 单 layer, 单采样的纯深度附件, 默认清除后使用并在 pass 结束时丢弃内容, 也可显式 Store 后在后续 pass Load. 深度范围为 0 到 1, 比较方式默认 Less, 可通过 `DepthState::compareOp` 选择其他操作, 见 [绘制状态](DrawingStates.md#管线状态). 模板测试, reversed-Z 和深度采样尚未实现. 附件内容保留与显式状态依赖见 [离屏附件与资源状态](OffscreenRendering.md).

## GAL 接口

`TextureDesc::usage` 使用用途标志, 默认仍为采样纹理; 纯深度图使用 `DepthAttachment`. 深度附件接受 `D32Sfloat` 或 `D16Unorm`, 要求非零尺寸且 `initialData` 为空. `CreateTexture` 为它分配设备内图像及默认 view, 不创建暂存缓冲, 不提交上传或等待 GPU. 图像初始状态为 Undefined, 首次转换到 DepthAttachment 后通过 Clear 或实际绘制初始化内容. `GALTexture` 保存 extent, format 和 usage; 深度附件不能传给 `CreateResourceSet` 的采样纹理 binding. 颜色纹理上传契约见 [纹理图像](TextureImages.md).

`GALDevice::GetDepthFormat` 查询 optimal tiling 的深度附件能力, 优先返回 D32, 否则返回 D16. 结果在设备生命周期内稳定, 用于同时创建管线和附件. 选择 D16 作为回退是因为规范保证其深度附件支持, 而不单独保证 D32; 见 [Mandatory Format Support: Depth/Stencil](https://docs.vulkan.org/spec/latest/chapters/formats.html#formats-mandatory-features-depth-stencil). 当前不引入含 stencil 的格式.

`GraphicsPipelineDesc::depth` 使用 `DepthState` 描述附件格式, 测试开关, 写入开关和比较操作. 默认格式 `Unknown`, 测试与写入均关闭, 保留原有 color-only 用法. 开启测试必须声明深度格式, 开启写入必须同时开启测试. 只读深度通过开启测试并关闭写入表达. 声明的格式必须与实际附件一致, 即使测试已关闭也不能省略格式.

`BeginRendering(RenderingDesc)` 通过 `depth.texture` 选择可选深度附件. 非空时必须来自同一设备, 用途和当前状态为 `DepthAttachment`, 尺寸与所选颜色目标一致. 默认清除深度为 1; 需要保留结果时显式选择 Store, 后续 pass 选择 Load. 深度图由调用方拥有, 借用期延续到本次 GPU 使用完成; 跨 pass 复用通过显式转换建立依赖, CPU 替换或销毁前须等待 GPU 使用结束. 嵌套 pass, 无活动 pass 时结束, 或在 pass 外绘制均抛出异常. `Draw` / `DrawIndexed` 在录制绘制命令前检查管线格式与附件匹配, 包括附件缺失和多余的情形.

## 帧槽与尺寸变化

`RenderPipeline::FrameResources` 为每个 in-flight slot 持有独立深度图和离屏颜色图, 与该槽的 Uniform 和资源集合一起管理. 模型 pass 的附件由 `GetFrameIndex` 选择, 合成 pass 的颜色目标来自 acquire 的 swapchain image; 两种索引不能混用.

成功 `BeginFrame` 已等待当前槽的 fence. `Render` 按 swapchain 实际 extent 同步更新该槽颜色图, 深度图与合成集合, 其他槽在各自通过 fence 后更新. 同尺寸重建复用附件, 零尺寸跳帧保留资源, 常规帧不增加附件分配或 GPU 等待. 替换顺序, 失败处理和关闭约定见 [帧流程与资源寿命](OffscreenRendering.md#帧流程与资源寿命).

## Vulkan 实现

深度图使用 device-local 内存, optimal tiling 和 `DepthStencilAttachment` usage, view 仅覆盖 depth aspect. 后端检查格式能力和用途对应的最大尺寸. 管线通过 `PipelineRenderingCreateInfo::depthAttachmentFormat` 声明格式, 并绑定 `PipelineDepthStencilStateCreateInfo`, 按描述选择比较操作, 禁用 depth bounds 和 stencil.

每次开始带深度的 pass 前, 调用方显式调用 `TransitionTexture(..., DepthAttachment)`. 首次从 Undefined 转换, 后续保留已记录的布局, 即使状态相同也发出依赖屏障. 深度访问阶段为 Early / Late Fragment Tests, 访问包含读和写. load / store 由附件描述决定, 状态转换不能代替帧槽同步. 当前仅支持纯深度格式, 不涉及 combined depth/stencil 的双 aspect 转换要求.

所有 Vulkan 图像, view, 布局和管线状态都留在后端. `RenderPipeline` 通过 GAL 声明格式和附件, 不处理原生句柄或 Vulkan 屏障细节.

## 示例与验证

深度阶段最初使用两层四边形演示遮挡, 模型加载阶段已替换为 OBJ 网格. 独立 GPU 查询仍保留近远几何与相同深度的判别用例. 位置属性为 float3; 完整顶点布局见 [顶点缓冲](VertexBuffers.md#顶点布局写在管线描述里), 相机和投影见 [Uniform 缓冲](UniformBuffers.md#矩阵与画面).

GPU 回归在多帧槽间交替执行示例深度 pass 和 color-only pass, 覆盖实际窗口尺寸变化, 零尺寸跳帧后的恢复以及关闭后重新初始化. 负向用例检查用途与格式不符, 非空初始数据, 采样绑定误用, 跨设备附件, 错误尺寸, 缺失附件, 格式不符和 pass 状态.

`Engine/Tests/GAL/Vulkan/DepthChecks.cpp` 通过 GAL 创建和绘制资源, 仅用测试内的原生 occlusion query 测量片元可见性: 近处通过, 远处与相同深度被 Less 拒绝; 关闭测试后远处通过; 关闭写入不影响后续绘制, 但仍执行遮挡测试; 重用图像时重新清除深度, 以及 Store 后 Load 保留先前的遮挡. D16 总是测试, 设备选择 D32 时也测试 D32. 查询设施未加入产品 GAL. 测试为了跨槽复用单张探针图而显式等待设备, 示例仍使用每槽独立深度图.

`DrawingStateChecks.cpp` 另行验证全部 8 种比较对小于, 等于, 大于片元的结果, 见 [绘制状态验证](DrawingStates.md#验证与边界). 这些深度断言不比对最终颜色图像. 完整画面, UV 和过滤质量仍需目视验收; 在不支持 D32 的硬件上自动选择 D16 的路径尚未实机覆盖. 构建命令和 validation 配置见 [编译与测试](../Building.md#编译与测试).
