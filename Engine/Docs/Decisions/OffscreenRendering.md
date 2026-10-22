# 离屏附件与资源状态

## 目录

- [当前范围](#当前范围)
- [附件与内容](#附件与内容)
- [状态与依赖](#状态与依赖)
- [帧流程与资源寿命](#帧流程与资源寿命)
- [验证与边界](#验证与边界)

## 当前范围

GAL 支持先绘制到自有颜色与深度附件, 再采样颜色图输出到 swapchain. `RenderPipeline` 已使用这条路径: 模型 pass 写离屏附件, 合成 pass 绘制全屏三角形, 最后在同一合成 pass 内叠加 UI.

当前支持单 graphics queue, 串行录制, 每个 pass 一个颜色附件和可选深度附件. 纹理为二维, 单 mip, 单 layer, 单采样; 颜色格式为 `R8G8B8A8Srgb` 或 `R8G8B8A8Unorm`, 深度格式为 D32 或 D16. MRT, depth-only pass, 深度采样, HDR 格式, MSAA, compute, 子资源状态和 RenderGraph 尚未实现.

## 附件与内容

`TextureUsage` 表示创建时允许的用途, 当前接受以下组合. 空附件创建不提交上传, 也不等待 GPU.

| 用途 | 初始数据 | 创建后的状态 |
| --- | --- | --- |
| `Sampled` | 必须提供完整 RGBA8 数据 | `ShaderRead` |
| `ColorAttachment` | 必须为空 | `Undefined` |
| `ColorAttachment \| Sampled` | 可为空; 非空时必须提供完整 RGBA8 数据 | 空数据为 `Undefined`, 上传后为 `ShaderRead` |
| `DepthAttachment` | 必须为空 | `Undefined` |

`BeginRendering(RenderingDesc)` 通过 `color.texture` 选择颜色目标, 为空时选择本帧 acquire 的 swapchain image, 非空时选择自有颜色附件. `depth.texture` 为空表示没有深度附件. 非空附件必须属于同一设备, depth extent 必须与所选颜色目标一致; 离屏目标尺寸可以不同于 swapchain. 后端在绘制前检查管线与 pass 的颜色和深度格式一致, 包括禁用深度测试的管线.

颜色与深度各自声明 load / store 操作. `Clear` 清除整个附件, `Load` 保留此前存储的内容, `DontCare` load 允许丢弃旧内容. 默认颜色为 Clear / Store, 深度为 Clear / DontCare, clear depth 为 1. 深度清除值必须有限且在 0 到 1 之间.

`Store` 保留本 pass 的结果; `DontCare` store 结束后不允许直接 Load 或采样. 后端拒绝加载未初始化附件, 并检查采样图有上传数据或前一 pass 的 Store. 这一检查只跟踪内容是否被丢弃, 不跟踪逐像素覆盖: 使用 DontCare load 后, 调用方必须写满后续将读取的区域. Store 本身不会初始化未写入的像素.

## 状态与依赖

用途与状态分开表达. 在 pass 外调用 `TransitionTexture(texture, state)` 声明下一次访问, 后端使用图像当前状态生成 synchronization2 屏障并更新记录. 自有纹理的目标状态只接受与 usage 匹配的 `ColorAttachment`, `DepthAttachment` 或 `ShaderRead`; `Undefined` 仅用于新建空附件, `Present` 仅用于 swapchain.

| 状态 | Vulkan layout | 阶段与访问 |
| --- | --- | --- |
| `Undefined` | `Undefined` | 无先前访问 |
| `ColorAttachment` | `ColorAttachmentOptimal` | ColorAttachmentOutput, 附件读 / 写 |
| `DepthAttachment` | `DepthStencilAttachmentOptimal` | Early / LateFragmentTests, 深度读 / 写 |
| `ShaderRead` | `ShaderReadOnlyOptimal` | FragmentShader, 采样读 |

每次从一个 pass 转到后续访问, 都需要调用转换, 即使状态没有改变. 例如颜色附件 Store 后再 Load, 或深度图用于下一 pass, 同 layout 仍有写后读或写后写依赖. 后端不会将相同状态的转换省略. 颜色写入到采样以及采样后再次写入的依据见 [Vulkan Guide 同步示例](https://docs.vulkan.org/guide/latest/synchronization_examples.html#_first_draw_writes_to_a_color_attachment_second_draw_samples_from_that_color_image_in_the_fragment_shader).

swapchain 继续使用 `TransitionToColorTarget` 和 `TransitionToPresent`. 每次 acquire 从不保留旧内容开始; 同帧多个 pass 之间保留已记录的状态与 Store 结果. 首次布局转换的源阶段为 ColorAttachmentOutput, 与 acquire semaphore 的等待阶段衔接. 呈现要求颜色内容已经 Store.

资源集合仍为不可变 set 0, 可以先引用尚未初始化的离屏图, 但 Draw / DrawIndexed 时所有采样纹理必须处于 ShaderRead 且具有保留内容. 正在作为附件写入的图不能同时采样. 纹理当前仅允许 Fragment 阶段采样, 与上述屏障范围一致.

状态在 CPU 录制时推进, 当前不提供命令回滚或多线程录制. 成功 acquire 后若录制过程失败并放弃该帧, 必须进入应用清理, 不能捕获后继续下一帧. 输入验证在写入命令前拒绝的调用不会修改状态, 测试中的预期负例可以继续完成该帧. 状态转换只建立 GPU 访问依赖, 不等待 GPU 完成, 不延长资源寿命.

## 帧流程与资源寿命

`RenderPipeline::FrameResources` 为每个在途帧槽持有颜色图, 深度图, 模型 UBO / 资源集合和合成资源集合. 模型纹理与采样器仍在帧间共享. 每个成功的帧按以下顺序录制, 保持一次提交:

1. `BeginFrame` 等待当前槽的 fence, 返回该槽的借用命令缓冲.
2. 检查当前槽附件尺寸, 更新 MVP, 将颜色与深度图转换为附件状态.
3. 模型 pass 清除颜色与深度, 绘制模型, Store 颜色并丢弃深度.
4. 将离屏颜色转换为 ShaderRead, 将 swapchain image 转换为颜色附件.
5. 合成 pass 用 `Composite.slang` 采样离屏颜色, 绘制全屏三角形, 随后调用 UI overlay. 该 pass 无深度附件, UI 管线也声明无深度.
6. Store swapchain 颜色, 转为 Present, `EndFrame` 提交与呈现.

模型 pass 保留既有的负高度 viewport. 合成 pass 使用正高度 viewport 和对应 UV, 将离屏图原方向映射到屏幕. 全屏三角形通过 Slang 的 `SV_VulkanVertexID` 生成, 无顶点缓冲; 该语义直接对应 VertexIndex, 见 [Slang 的 SPIR-V 系统语义](https://docs.shader-slang.org/en/latest/external/slang/docs/user-guide/a2-01-spirv-target-specific.html#using-sv_instanceid-and-sv_vertexid-with-spir-v-target). sRGB 附件写入编码, 后续采样解码, 合成 Shader 不额外做 gamma 转换.

尺寸变化时, 当前槽已完成 GPU 使用且本帧尚未录制对旧附件的访问. 先创建新颜色图, 深度图及合成集合, 全部成功后释放旧合成集合, 再替换旧图. 其他槽在各自通过 fence 后更新. 同尺寸 swapchain 重建复用已有附件, 零尺寸跳帧不创建资源. 创建失败时旧资源仍可用于清理, 异常向应用边界传播.

常规帧只使用已有图像和集合, 不新增动态分配或 GPU 等待. 初始化和尺寸变化时分配颜色图, 深度图及合成描述符; swapchain 重建沿用现有设备等待. 关闭仍先等待 GPU, 再释放集合及其借用的资源. 单独 WaitIdle 不能保护已经录制但尚未提交的引用; 替换与销毁必须同时排除这类引用. 资源集合还要求其借用的纹理存活到集合销毁. 跨槽共享纹理与绑定的更新流程见 [资源替换](DrawingStates.md#资源替换).

## 验证与边界

`Engine/Tests/GAL/Vulkan/OffscreenChecks.cpp` 为每个帧槽建立 64 x 64 与 32 x 32 两张颜色图, 连续运行两轮帧槽, 期间不逐帧 WaitIdle. 第一张图 Clear / Store 后用 Load 保留背景, 仅在左上区域绘制绿色; 再通过生产合成 Shader 采样到第二张图, 最后由颜色探针采样输出到 swapchain.

探针 fragment shader 将采样值与预期线性 RGBA 比较, 超过 0.01 容差时 discard. 测试内的 Vulkan occlusion query 检查左上绿色, 右侧与下方保留的背景色均产生可见片元, 并用错误红色期望检查结果为零. 中间值背景覆盖 sRGB 编码 / 解码, 不对查询的精确样本数作硬件相关假设. 查询在 GPU 完成后读取, 未向产品 GAL 增加 readback 或 query 接口.

负例覆盖未初始化与丢弃内容的 Load / 采样, 非法状态和用途, 未转换附件, pass 内转换和附件反馈采样. 深度探针另行检查 Store 后 Load 保留遮挡. 既有模型与 UI 用例使用新的两 pass 产品路径, 覆盖尺寸变化, 零尺寸跳帧, 帧槽复用, 重新初始化与退出清理. 命令和 validation 设置见 [编译与测试](../Building.md#编译与测试).

颜色探针验证限定区域的采样结果, 不比较整张最终截图, 不证明 UI 像素, 所有过滤模式或真实最小化交互正确. 多 GPU / 驱动兼容性与设备丢失仍需单独验证.
