# 深度缓冲

## 目录

- [当前范围](#当前范围)
- [GAL 接口](#gal-接口)
- [帧槽与尺寸变化](#帧槽与尺寸变化)
- [Vulkan 实现](#vulkan-实现)
- [示例与验证](#示例与验证)

## 当前范围

本阶段对应 Vulkan 教程的 [Depth buffering](https://docs.vulkan.org/tutorial/latest/07_Depth_buffering.html). GAL 提供深度附件纹理, 管线深度状态和带可选深度附件的绘制入口; `RenderPipeline` 负责分配各帧槽的深度图并随窗口尺寸更新. 当前示例绘制旋转的纹理模型, 用深度测试决定遮挡关系, 网格来源见 [模型加载](ModelLoading.md).

当前支持二维, 单 mip, 单 layer, 单采样的纯深度附件, 清除后使用, pass 结束时丢弃内容. 比较方式固定为 Less, 深度范围为 0 到 1. 模板测试, reversed-Z, 深度采样, 内容保留与跨 pass 复用尚未实现. 这些需求出现时再扩展状态和附件描述, 当前没有引入通用 render graph 或屏障 API.

## GAL 接口

`TextureDesc::usage` 区分 `Sampled` 与 `DepthAttachment`, 默认仍为采样纹理. 深度附件接受 `D32Sfloat` 或 `D16Unorm`, 要求非零尺寸且 `initialData` 为空. `CreateTexture` 为它分配设备内图像及默认 view, 不创建暂存缓冲, 不提交上传或等待 GPU. 图像内容由首次 `BeginRendering` 初始化. `GALTexture` 保存 extent, format 和 usage; 深度附件不能传给 `CreateResourceSet` 的采样纹理 binding. 颜色纹理上传契约见 [纹理图像](TextureImages.md).

`GALDevice::GetDepthFormat` 查询 optimal tiling 的深度附件能力, 优先返回 D32, 否则返回 D16. 结果在设备生命周期内稳定, 用于同时创建管线和附件. 选择 D16 作为回退是因为规范保证其深度附件支持, 而不单独保证 D32; 见 [Mandatory Format Support: Depth/Stencil](https://docs.vulkan.org/spec/latest/chapters/formats.html#formats-mandatory-features-depth-stencil). 当前不引入含 stencil 的格式.

`GraphicsPipelineDesc::depth` 使用 `DepthState` 描述附件格式, 测试开关和写入开关. 默认格式 `Unknown`, 测试与写入均关闭, 保留原有 color-only 用法. 开启测试必须声明深度格式, 开启写入必须同时开启测试. 只读深度通过开启测试并关闭写入表达. 声明的格式必须与实际附件一致, 即使测试已关闭也不能省略格式.

`BeginRendering(clearColor, depth)` 在当前 swapchain 颜色附件上开始 pass, `depth` 可为空. 非空时必须来自同一设备, 用途为 `DepthAttachment`, 尺寸与颜色目标一致. 接口清除深度为 1, 不保留此前内容. 深度图由调用方拥有, 借用期延续到本次 GPU 使用完成; 重用前也必须保证其先前 GPU 使用结束. 嵌套 pass, 无活动 pass 时结束, 或在 pass 外绘制均抛出异常. `Draw` / `DrawIndexed` 在录制绘制命令前检查管线格式与附件匹配, 包括附件缺失和多余的情形.

## 帧槽与尺寸变化

`RenderPipeline::FrameResources` 为每个 in-flight slot 持有独立深度图, 与该槽的 Uniform 和资源集合一起管理. 颜色目标来自本次 acquire 的 swapchain image; 深度目标来自 `GetFrameIndex`, 两种索引不能混用.

成功 `BeginFrame` 已等待当前槽的 fence. `Render` 比较该槽深度图与 swapchain 实际 extent, 不一致时先创建新图, 再替换旧图. 其他槽在各自完成等待后更新. 因此窗口调整, acquire / present 触发的重建都走同一条尺寸检查路径; 相同尺寸重建无需重新分配深度图. 零尺寸或取图失败时不调用 `Render`, 保留已有资源.

常规帧不分配深度资源, 也不新增 GPU 等待. 尺寸变化帧只为当前槽创建图像, 内存与 view. 既有 swapchain 重建仍使用设备等待, 深度路径不额外增加全设备等待. 创建失败时原图保持有效, 异常传播到应用边界进入清理. 关闭时 `Application` 先等待 GPU, 再销毁 pass 资源和设备; 等待失败沿用既有的尽力清理策略.

## Vulkan 实现

深度图使用 device-local 内存, optimal tiling 和 `DepthStencilAttachment` usage, view 仅覆盖 depth aspect. 后端检查格式能力和用途对应的最大尺寸. 管线通过 `PipelineRenderingCreateInfo::depthAttachmentFormat` 声明格式, 并绑定 `PipelineDepthStencilStateCreateInfo`, 使用 Less 比较, 禁用 depth bounds 和 stencil.

每次开始带深度的 pass 前, synchronization2 屏障把图像从 `Undefined` 转为 `DepthStencilAttachmentOptimal`. 源阶段为 Early / Late Fragment Tests, 源访问为 DepthStencilAttachmentWrite; 目标阶段相同, 目标访问包含读和写. `Undefined` 允许丢弃旧内容, 不能代替帧槽同步. 附件使用 `loadOp = Clear`, clear depth 为 1, `storeOp = DontCare`. 当前仅支持纯深度格式, 不涉及 combined depth/stencil 的双 aspect 转换要求.

所有 Vulkan 图像, view, 布局和管线状态都留在后端. `RenderPipeline` 通过 GAL 声明格式和附件, 不处理原生句柄或屏障.

## 示例与验证

深度阶段最初使用两层四边形演示遮挡, 模型加载阶段已替换为 OBJ 网格. 独立 GPU 查询仍保留近远几何与相同深度的判别用例. 位置属性为 float3; 完整顶点布局见 [顶点缓冲](VertexBuffers.md#顶点布局写在管线描述里), 相机和投影见 [Uniform 缓冲](UniformBuffers.md#矩阵与画面).

GPU 回归在多帧槽间交替执行示例深度 pass 和 color-only pass, 覆盖实际窗口尺寸变化, 零尺寸跳帧后的恢复以及关闭后重新初始化. 负向用例检查用途与格式不符, 非空初始数据, 采样绑定误用, 跨设备附件, 错误尺寸, 缺失附件, 格式不符和 pass 状态.

`Engine/Tests/GAL/Vulkan/DepthChecks.cpp` 通过 GAL 创建和绘制资源, 仅用测试内的原生 occlusion query 测量片元可见性: 近处通过, 远处与相同深度被 Less 拒绝; 关闭测试后远处通过; 关闭写入不影响后续绘制, 但仍执行遮挡测试; 重用图像时重新清除深度. D16 总是测试, 设备选择 D32 时也测试 D32. 查询设施未加入产品 GAL. 测试为了跨槽复用单张探针图而显式等待设备, 示例仍使用每槽独立深度图.

这些断言验证 GPU 深度行为, 不比对最终颜色图像. 完整画面, UV 和过滤质量仍需目视验收; 在不支持 D32 的硬件上自动选择 D16 的路径尚未实机覆盖. 构建命令和 validation 配置见 [编译与测试](../Building.md#编译与测试).
