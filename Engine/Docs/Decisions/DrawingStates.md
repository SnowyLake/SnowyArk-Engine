# 绘制状态与资源替换

## 目录

- [管线状态](#管线状态)
- [颜色格式与附件匹配](#颜色格式与附件匹配)
- [多对象绘制](#多对象绘制)
- [资源替换](#资源替换)
- [验证与边界](#验证与边界)

## 管线状态

`GraphicsPipelineDesc` 在创建管线时声明剔除, 混合和深度状态. 这些状态创建后不可变, 需要不同组合时创建不同管线. 默认仍为不剔除, 不混合, 不启用深度测试与写入.

| 字段 | 取值与行为 |
| --- | --- |
| `frontFace` | Clockwise 或 CounterClockwise, 默认 Clockwise |
| `cullMode` | None, Front 或 Back, 默认 None |
| `alphaBlendEnabled` | 默认 false; true 启用 straight alpha 混合 |
| `depth.compareOp` | Never, Less, Equal, LessOrEqual, Greater, NotEqual, GreaterOrEqual, Always; 默认 Less |

剔除按光栅化后的正面方向判断. 当前模型 pass 使用负高度 viewport 与 CounterClockwise, 全屏合成使用正高度 viewport; 开启剔除时须同时核对顶点绕序和 viewport 方向.

混合在所有 RGBA 通道允许写入的前提下计算 `RGB = src.rgb * src.a + dst.rgb * (1 - src.a)`, `A = src.a + dst.a * (1 - src.a)`. 输入为未预乘的颜色, RGB 与 alpha 使用各自的因子. 后端检查所选颜色格式支持附件写入, 开启混合时还检查 ColorAttachmentBlend 能力. 当前没有自定义混合因子, premultiplied alpha, 独立通道写掩码或 MRT 状态.

深度比较使用片元值与附件中已有值, 测试和写入开关仍分别声明. 开启写入要求开启测试, 只读比较则关闭写入. 比较操作的非法枚举值即使在测试关闭时也会被拒绝. 深度附件, clear / load / store 和同步约定见 [深度缓冲](DepthBuffering.md).

## 颜色格式与附件匹配

RGBA8 图像支持 `R8G8B8A8Srgb` 和 `R8G8B8A8Unorm`. 前者采样时将 RGB 解码到线性值, 写入附件时编码; 后者按字节归一化到 0 到 1, 不做 gamma 转换. 两者的 alpha 都是线性值. 颜色贴图按资产含义选择 sRGB, 数据贴图和需要直接存储线性值的目标可选择 UNorm. 上传的字节数量和布局一致, 详见 [纹理图像](TextureImages.md).

管线声明的颜色和深度格式必须与实际 pass 一致. `Draw` / `DrawIndexed` 在录制绘制命令前检查, RGBA8 的字节布局相同也不允许 sRGB 管线与 UNorm 附件混用. swapchain 仍要求 R8G8B8A8Srgb / SrgbNonlinear; UNorm 扩展用于自有纹理和离屏附件. UI 管线使用创建时的 swapchain 颜色格式和无深度配置, `Render` 同样拒绝不匹配的附件.

## 多对象绘制

同一 pass 可以复用顶点缓冲, 索引缓冲和管线, 在每次 draw 前切换 `GALResourceSet`. 每个对象的集合分别引用其变换 UBO 和纹理, 不要求新增对象模型或材质系统. 现有集合仍绑定 set 0, 且只能与创建它的管线实例配合使用.

对于会逐帧更新的变换, 按“帧槽 x 对象”分配独立 UBO 和集合. `BeginFrame` 返回后只更新当前槽的 UBO, 然后录制各对象的 draw. 不在已录制第一个对象后重写同一段 UBO 来表示第二个对象: GPU 执行时可能只读到最后一次写入. 共享几何, 不变纹理与采样器可以跨槽使用, 其销毁与替换需等待所有使用者完成. 缓冲写入与槽号借用期见 [Uniform 缓冲](UniformBuffers.md#帧槽与生命周期).

## 资源替换

当前使用显式同步和不可变资源集合完成替换. 替换少量共享纹理, 采样器或绑定时, 调用方采用以下顺序:

1. 在上次 `EndFrame` 之后, 下次 `BeginFrame` 之前执行 `WaitIdle`, 确认已提交的 GPU 工作结束, 且没有录制中尚未提交的引用.
2. 保留旧资源, 创建新纹理, 采样器, 所需 UBO 和所有受影响的资源集合. 全部成功后再发布新资源; 创建失败则传播到应用边界清理.
3. 先释放全部旧集合, 再释放其借用的旧缓冲, 纹理和采样器. 新集合仍须满足对应管线的身份和布局约束.
4. 下一帧使用新集合录制绘制. 逐槽资源只在当前槽已完成 GPU 使用, 且尚未录制旧资源引用时替换, 离屏尺寸更新采用此路径.

`WaitIdle` 只等待已提交工作, 不会提交或撤销正在录制的命令. `Application` 的 `beforeRender` 回调发生在成功 `BeginFrame` 之后, 只取得当前槽的同步保证, 不能据此安全替换所有槽共享的资源. 共享替换需要安排在上述帧边界.

同步纹理上传和共享替换可能等待 GPU, 适合当前少量资源的初始化与显式更新. 常规帧仍只更新当前槽 UBO 并绑定已有集合, 不新增动态分配或设备等待. 本阶段没有异步上传, 延迟销毁队列或自动资源热重载; 批量流式资源需求出现后再扩展完成标记和回收机制.

## 验证与边界

`Engine/Tests/GAL/Vulkan/DrawingStateChecks.cpp` 经 GAL 创建和绘制, 用测试内 occlusion query 验证两种 front face 与三种 cull mode 的组合, 以及全部 8 种深度比较对小于, 等于, 大于片元的结果. 同一组 RGBA8 中间值分别按 UNorm 和 sRGB 上传, 在关闭与开启混合时写入 UNorm 目标, 再由颜色探针检查线性 RGB 和 alpha. 非法状态, 两个方向的颜色格式不匹配和 UI 附件格式不匹配均有拒绝用例.

`ResourceReplacementChecks.cpp` 使用生产 `Triangle.slang`, 两个对象共用几何体和管线, 各帧槽分别持有两个对象的 UBO 与集合. 测试经历三个资源版本, 中间两次替换共享纹理, 采样器及所有对象 UBO / 集合. 每个版本运行两轮完整帧槽, 每槽重用时交换两个对象的屏幕位置. 颜色探针检查两个对象各自的颜色, 未绘制背景, 并以错误颜色或上一版本颜色作负控, 确认资源替换和变换独立性.

颜色探针沿用 [离屏验证](OffscreenRendering.md#验证与边界) 的 Shader 比较, discard 与查询方式, RGBA 容差为 0.01. 它验证限定区域的采样结果, 不读回整幅最终图像, 不验证 UI 像素或所有过滤模式的质量. 资源替换用例的设备等待仅发生在版本边界和结束时, 同一版本的帧之间不额外 WaitIdle. 查询留在测试后端, 不扩展公开 GAL.

构建与测试入口见 [编译与测试](../Building.md#编译与测试). 设备丢失, 分配失败注入和多 GPU / 驱动兼容性仍需独立验证.
