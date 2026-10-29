# GAL 契约与生命周期

## 目录

- [支持范围](#支持范围)
- [帧与生命周期](#帧与生命周期)
- [缓冲与资源集合](#缓冲与资源集合)
- [纹理与附件](#纹理与附件)
- [状态与依赖](#状态与依赖)
- [绘制状态](#绘制状态)
- [资源替换](#资源替换)
- [扩展边界](#扩展边界)

## 支持范围

本文面向 GPU 资源与绘制接口的调用者, 说明跨接口的状态和生命周期约定. 公开接口位于 [Runtime/GAL](../Source/Runtime/GAL/), 使用引擎类型; Vulkan 句柄, 内存, view, descriptor pool, queue 和同步对象留在后端. 创建入口见 [GALDevice](../Source/Runtime/GAL/GALDevice.h), 录制入口见 [GALCommandBuffer](../Source/Runtime/GAL/GALCommandBuffer.h); 参数与默认值以对应公开头文件为准.

当前后端要求 Vulkan 1.4, dynamic rendering 和 synchronization2, 并具有图形队列和支持目标 surface 的呈现队列; 两者可属于不同队列族. swapchain 只接受 `R8G8B8A8Srgb` / `SrgbNonlinear`, 无格式回退. 自有颜色图支持 RGBA8 sRGB/UNorm, 深度图支持 D32/D16; 图像均为二维, 单 mip, 单 layer, 单采样. 深度格式由设备查询, 优先 D32, 回退 D16.

## 帧与生命周期

swapchain 固定使用 FIFO 呈现, 按显示刷新节奏消费呈现队列, 避免无帧率限制的 Mailbox 循环持续替换待显示帧. FIFO 是 Vulkan 要求支持的呈现模式, 具体队列行为见 [Vulkan 呈现模式](https://docs.vulkan.org/refpages/latest/refpages/source/VkPresentModeKHR.html). 当前没有公开的呈现模式或帧率上限选项; FIFO 同步呈现可能增加排队延迟, CPU 循环频率也不等于实际显示帧率.

`BeginFrame` 返回借用的命令缓冲, 有效期截止到本次 `EndFrame`, 下一次 `BeginFrame`, swapchain 重建或设备关闭. 返回空指针表示跳帧, 不得继续录制或 `EndFrame`. `GetFrameIndex` 是已经等待前次 GPU 使用完成的帧槽, 不是 swapchain image index, 也不是跨帧保存的写入许可.

Acquire Suboptimal 仍完成本帧并消费 semaphore, 在呈现后重建. OutOfDate 或零尺寸跳帧不重置提交 fence, 重建请求保留到窗口恢复. 传入 oldSwapchain 的创建失败可能使旧链退役, 异常后只能清理, 不能继续绘制.

所有 GPU 对象必须先于创建它的设备销毁, 且销毁, 重用, CPU 写入前相关 GPU 使用已结束. 资源集合借用管线, 缓冲, 纹理和采样器, 它们须存活到集合销毁且 GPU 使用结束. 关闭先等待 GPU, 再释放集合及被借用资源, 最后设备. 等待失败按设备故障路径尽力清理, 不继续提交.

当前单线程录制, 状态在 CPU 录制期间推进. 放弃成功 acquire 的帧后必须关闭, 没有命令回滚. 输入验证在写入命令前拒绝的调用不改变状态, 测试负例可以继续完成该帧.

## 缓冲与资源集合

`Vertex` / `Index` 缓冲通过暂存资源上传到设备内存, `CreateBuffer` 成功返回时上传已完成; 初始数据仅借用到调用结束. 空几何数据返回空指针, 其他非法描述或后端故障抛异常.

`Uniform` 缓冲使用持续映射的 host-visible/coherent 内存, 大小必须非零且不超过设备的 `maxUniformBufferRange`, 初始数据不能超过缓冲大小, 未提供的初始字节清零. `Write` 只允许 `Uniform` 且必须在合法范围内.

上传使用图形队列和局部 fence, 返回前等待完成, 可能同时等待更早的队列工作. 上传等待失败时先尽力排空设备再释放局部资源. 此路径适合初始化, 不适合逐帧大量上传.

动态常量按帧槽和对象分配独立区域或缓冲. 只在当前槽完成后更新它的字节; 已录制 draw 后不能重写同一区域表示另一个对象. 当前槽 fence 不能保护其他槽共享的可变资源.

管线描述声明顶点布局及 set 0 的资源布局, 创建时复制必要数据. binding/location 必须唯一, 属性偏移和 stride 满足设备限制. Shader 与 CPU 布局的一致性由调用方保证, 当前无反射.

`CreateResourceSet` 完整匹配管线的 binding 编号和资源类型, 不依赖传入顺序. 当前支持 `UniformBuffer` 和 `Fragment` 阶段的 `SampledTexture`, 后者组合纹理与独立 sampler. 集合创建后不可改绑, 仅能用于创建它的同一管线实例. 绑定或重复绑定管线会清空资源集合绑定; 新帧和 UI 外部绘制也会使相关缓存失效.

`Uniform` 绑定的 `size` 必须非零且不超过 `maxUniformBufferRange`, `offset` 必须满足设备的 `minUniformBufferOffsetAlignment`, 整个区间须位于缓冲内. 这些限制由 [VulkanDevice](../Source/Runtime/GAL/Vulkan/VulkanDevice.cpp) 校验; 当前 GAL 没有公开对齐值查询, 示例为每槽每对象创建独立缓冲并使用零偏移.

索引支持 `UInt16`/`UInt32`. 绑定检查设备, 用途, 偏移和索引对齐, `DrawIndexed` 检查可用索引字节范围; 不读取索引内容, 调用方仍须保证索引值与实例访问不越过顶点数据.

## 纹理与附件

| 创建用途 | 初始数据 | 初始状态 |
| --- | --- | --- |
| `Sampled` | 完整的 `width * height * 4` RGBA8 字节 | `ShaderRead` |
| `ColorAttachment` | 空 | `Undefined` |
| `ColorAttachment \| Sampled` | 空或完整 RGBA8 字节 | `Undefined` 或 `ShaderRead` |
| `DepthAttachment` | 空 | `Undefined` |

采样图同步上传, 空附件创建不提交命令或等待 GPU. 每个资源拥有完整默认 view. sRGB 在采样时解码 RGB, 写附件时编码, alpha 始终线性; UNorm 不做 gamma 转换. Shader 不重复做转换.

Sampler 支持独立 `Nearest`/`Linear` min-mag, `Repeat`/`ClampToEdge`, 使用归一化坐标且只采样 mip 0. 各向异性请求必须有限且至少为 1, 后端钳制到支持的上限, 不支持时使用 1; `GetDesc` 返回实际状态.

`BeginRendering` 的空 `color.texture` 选择当前 swapchain 图像, 非空选择自有附件; 空 depth 表示无深度附件. 非空附件必须同设备, 深度尺寸与颜色尺寸一致. 离屏尺寸可以不同于窗口.

`Clear` 清除整个附件, `Load` 读取此前 `Store` 的内容, `DontCare` load 允许丢弃旧值. 默认颜色 `Clear`/`Store`, 深度 `Clear`/`DontCare`, clear depth 为 1. `DontCare` store 后禁止 `Load` 或采样. 内容标记只判断是否被保留, 不跟踪逐像素覆盖; `Store` 不会初始化未写入像素, 调用方负责写满后续将读取的区域.

## 状态与依赖

在 pass 外通过 `TransitionTexture` 声明下一次访问; `usage` 决定允许的用途, `state` 表示当前访问状态. 自有纹理只能转换为与用途匹配的 `ColorAttachment`, `DepthAttachment` 或 `ShaderRead`. `Undefined` 仅用于未初始化图像, `Present` 仅用于 swapchain.

| 状态 | Vulkan layout | 访问范围 |
| --- | --- | --- |
| `ColorAttachment` | `ColorAttachmentOptimal` | `ColorAttachmentOutput`, 附件读写 |
| `DepthAttachment` | `DepthStencilAttachmentOptimal` | Early/`LateFragmentTests`, 深度读写 |
| `ShaderRead` | `ShaderReadOnlyOptimal` | `FragmentShader`, 采样读 |

跨 pass 后续访问必须显式转换, 相同状态也保留屏障, 以覆盖写后读/写依赖. 状态转换不等待 GPU, 不延长资源寿命. 绘制时采样图必须有保留内容且处于 `ShaderRead`; 禁止附件反馈采样.

swapchain 使用 `TransitionToColorTarget` / `TransitionToPresent`. 每次 acquire 不保留旧内容, 同帧 pass 可按 `Store`/`Load` 复用; 首次颜色转换的源阶段与 acquire semaphore 的 `ColorAttachmentOutput` 等待阶段一致. `Present` 要求已 `Store` 颜色.

典型流程为: 离屏颜色/深度转附件 → 模型 pass → 颜色转 `ShaderRead` → swapchain 转颜色附件 → 合成与 UI → `Store` → `Present`. 具体上层编排见 [应用与帧流程](Architecture.md#应用与帧流程).

## 绘制状态

管线状态创建后不可变. 支持 `Clockwise`/`CounterClockwise` 正面, `None`/`Front`/`Back` 剔除, 8 种深度比较及 straight-alpha 混合. 开启深度写入要求开启测试; 只读深度关闭写入. 管线颜色和深度格式必须与实际 pass 完全一致, 即使深度测试关闭也检查附件存在性与格式.

混合计算为 `RGB = src.rgb * src.a + dst.rgb * (1 - src.a)`, `A = src.a + dst.a * (1 - src.a)`, 输入未预乘. 目标格式必须支持附件混合. 当前无自定义混合因子, 写掩码或 MRT.

视口方向会影响正面判断. 示例模型使用负高度 viewport 和 `CounterClockwise`; 合成使用正高度 viewport. 数据与矩阵约定见 [资产与数据](Assets.md#顶点与矩阵).

## 资源替换

逐槽附件尺寸变化只在该槽 fence 完成, 本帧尚未引用旧附件时处理. 先创建新颜色图, 深度图和合成集合, 全部成功后释放旧集合, 再替换图像. 同尺寸重建复用附件, 零尺寸跳帧不分配; 其他槽在各自被取得后更新.

少量共享资源替换安排在上次 `EndFrame` 之后, 下次 `BeginFrame` 之前: `WaitIdle` → 创建全部新资源/集合 → 发布新资源 → 先销毁旧集合再销毁旧资源. `WaitIdle` 只覆盖已提交工作, 不能保护已录制但未提交的引用. 调用方在 `Application::Tick` 前执行编辑操作, 这个位置本身不提供 GPU 等待保证, 不能直接释放仍在使用的共享资源. `BeginFrame` 内的渲染阶段只拥有当前槽同步保证, 不能直接用于全槽共享资源替换.

## 扩展边界

当前每个缓冲/图像独立分配内存, 每个资源集合独占 descriptor pool. 不实现异步上传, 延迟销毁, 多 set, 动态偏移, 描述符数组或跨管线布局共享. 批量资源需求出现时, 需一起设计完成标记, 分配和回收, 不能仅把等待删除.

Mipmap, 子资源视图/状态, HDR, MSAA, MRT, depth-only pass, 深度采样, compute 和多线程录制尚未支持. 新增能力时同步扩充公开描述, 后端校验, 同步范围和 [验证](Testing.md), 不从当前整图状态假设推导未实现功能.
