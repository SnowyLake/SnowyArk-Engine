# 纹理图像

## 目录

- [当前范围](#当前范围)
- [文件解码](#文件解码)
- [GAL 资源接口](#gal-资源接口)
- [上传与布局转换](#上传与布局转换)
- [采样器与资源绑定](#采样器与资源绑定)
- [示例与验证](#示例与验证)

## 当前范围

本阶段对应 Vulkan 官方教程 Texture mapping 的 [Images](https://docs.vulkan.org/tutorial/latest/06_Texture_mapping/00_Images.html), [Image view and sampler](https://docs.vulkan.org/tutorial/latest/06_Texture_mapping/01_Image_view_and_sampler.html) 和 [Combined image sampler](https://docs.vulkan.org/tutorial/latest/06_Texture_mapping/02_Combined_image_sampler.html). 引擎从文件解码像素, 创建设备内图像与默认视图, 上传后通过独立采样器和资源集合在 fragment shader 中采样. 编辑器当前绘制带纹理和深度遮挡的 OBJ 模型, 见 [模型加载](ModelLoading.md) 和 [深度缓冲](DepthBuffering.md).

本文描述 RGBA8 sRGB / UNorm 采样图, 二维, 单 mip, 单 layer 和单采样. 离屏附件及渲染后的采样见 [离屏附件与资源状态](OffscreenRendering.md); 深度附件见 [深度缓冲](DepthBuffering.md); OBJ 模型加载见 [模型加载](ModelLoading.md); mipmap 生成, 多 set 和 Shader 反射留在后续阶段.

## 文件解码

`Runtime/Image/ImageData::Load` 接收原生 `std::filesystem::path`, 返回宽, 高和紧密排列的 RGBA8 像素, 首行是图像顶部. 文件由标准文件流读取, 再交给 stb_image 从内存解码, 因此 Windows 的 Unicode 路径不依赖 stb 的窄字符文件接口. 解码器通过 vcpkg 的 `stb` 包提供, 实现只编译在 `ImageData.cpp` 中, GAL 不读取文件或依赖 stb.

缺失, 空, 无法读取或无法解码的文件抛出异常. 编码文件不能超过 stb 内存接口接受的 `INT_MAX` 字节. 输出统一为四通道, 源图没有 alpha 时补为 255; 解码内存由 RAII 释放. 当前以 RGBA8 颜色图上传, 不提供资产缓存, 导入设置或离线转换.

## GAL 资源接口

`GALDevice::CreateTexture` 接收 `TextureDesc`: `extent`, `format`, `usage` 和只在调用期间借用的 `initialData`. 默认 `usage = Sampled`, 格式默认为 `R8G8B8A8Srgb`, 也支持 `R8G8B8A8Unorm`, 非零二维尺寸, 单 mip, 单 layer 和单采样. 仅使用 Sampled 用途时, 初始数据必须恰好为 `width * height * 4` 字节, 按行连续排列, 不含行填充. 无效尺寸, 格式和数据长度均抛出异常, 不提交上传命令. Vulkan 后端同时检查设备尺寸限制, optimal tiling 下格式与 `TransferDst | Sampled` 用途的支持, 以及线性过滤能力.

返回的 `GALTexture` 独占图像资源和覆盖整个图像的默认二维 view, 并保存 extent / format / usage 元信息. 带初始数据的采样纹理创建成功返回时, 上传已完成, 图像处于 fragment shader 可读取的状态. `ColorAttachment | Sampled` 还可创建空的离屏颜色图, 由绘制初始化后再采样, 见 [附件与内容](OffscreenRendering.md#附件与内容). 图像布局, view, 内存, 暂存缓冲和提交对象留在 Vulkan 后端, 上层通过 GAL 整图状态声明跨 pass 依赖, 不直接操作 Vulkan 屏障, 子资源视图或传输队列.

纹理必须在 GPU 使用结束后释放, 且创建它的设备仍然存活. `VulkanTexture` 依次销毁 view, image 和绑定的 device memory. 每张纹理当前独立分配一次内存; 资源数量需要时再引入子分配.

## 上传与布局转换

上传复用顶点和索引缓冲使用的图形队列及 transient command pool. CPU 将像素写入 host-visible, host-coherent 暂存缓冲, 目标图像使用 device-local 内存, optimal tiling 和 exclusive sharing. 图像覆盖 color aspect 的 mip 0 / layer 0, 不进行队列族所有权转移.

一次命令录制依次完成以下操作:

| 操作 | 源阶段与访问 | 目标阶段与访问 |
| --- | --- | --- |
| `Undefined -> TransferDstOptimal` | `None` / `None` | `Copy` / `TransferWrite` |
| `copyBufferToImage` | 紧密排列的暂存缓冲 | 完整二维图像 |
| `TransferDstOptimal -> ShaderReadOnlyOptimal` | `Copy` / `TransferWrite` | `FragmentShader` / `ShaderSampledRead` |

屏障使用项目已启用的 synchronization2. 两次转换与拷贝在同一次提交内完成, `BeginUpload` / `EndUpload` 与缓冲上传共享命令分配, fence 提交和等待逻辑. 成功返回前等待上传 fence, 随后才释放暂存资源. 等待失败时在局部图像, 内存, 暂存缓冲, command buffer 和 fence 析构前尽力等待设备, 再传播异常进入应用清理; 设备丢失时沿用既有故障清理策略.

同步创建可能等待队列中的更早工作, 适用于当前初始化路径. 它不增加每帧分配, 等待或资源重建. 后续有运行时批量上传需求时再扩展异步完成管理.

## 采样器与资源绑定

`GALDevice::CreateSampler` 接收 `SamplerDesc`, 返回独立的 `GALSampler`. 同一采样器可以供不同纹理和资源集合复用. min / mag filter 支持 Nearest 和 Linear, U / V 地址模式支持 Repeat 和 ClampToEdge, 默认 Linear / Repeat. 使用归一化坐标, 关闭比较采样, 仅采样 mip 0. 为使 min / mag 可独立选择, Vulkan 使用 nearest mip 选择与 `minLod = 0`, `maxLod = 0.25`; 这是 [VkSamplerCreateInfo 的无 mip 过滤配置](https://docs.vulkan.org/refpages/latest/refpages/source/VkSamplerCreateInfo.html).

`maxAnisotropy` 必须是至少为 1 的有限值, 默认 1 表示关闭. 后端只在设备报告支持时启用 `samplerAnisotropy`, 创建采样器时将请求钳制到硬件上限; 不支持则使用 1, 不因此排除设备. `GALSampler::GetDesc` 返回实际生效的状态. 示例请求 16, 普通过滤和各向异性路径均有 GPU 用例; 不支持各向异性的硬件分支尚未实机验证.

`GraphicsPipelineDesc::resourceBindings` 使用 `ResourceBinding` 统一声明 UniformBuffer 与 SampledTexture. 编号在 set 0 内跨类型唯一; 纹理当前只接受 Fragment 可见阶段, 与上传屏障的目标阶段一致. 后端检查 Uniform, sampled image, sampler 以及每阶段资源数量限制. `CreateResourceSet` 分别接收 `UniformBufferBinding` 和 `SampledTextureBinding` 列表, 按编号匹配而不依赖输入顺序. 每项纹理绑定同时借用一个 `GALTexture` 和一个 `GALSampler`; 资源必须非空且属于同一设备, 纹理必须具有 Sampled 用途, 各列表合起来必须恰好覆盖管线布局. Uniform-only, texture-only 和混合布局共用同一绑定路径.

Vulkan 将每项 SampledTexture 映射为 combined image sampler, 在 pool 中预留对应容量, 写入默认 view, sampler 和 `ShaderReadOnlyOptimal`. `Triangle.slang` 用 `[[vk::binding(1, 0)]] Sampler2D<float4>` 声明并调用 `Sample(uv)`, 对应 [Slang combined texture sampler](https://docs.shader-slang.org/en/latest/external/slang/docs/user-guide/a2-01-spirv-target-specific.html#combined-texture-sampler). set 0 / binding 0 仍为 MVP Uniform. 绑定和绘制的状态检查, 管线身份限制与 Uniform 相同, 见 [GAL 接口](UniformBuffers.md#gal-接口).

UV 从 location 2 读入, 由顶点阶段插值传给 fragment shader. 模型 UV 在 OBJ 导入时翻转 V, 对应解码数据的顶部首行, 见 [导入规则](ModelLoading.md#cpu-网格与导入规则). Shader 将纹理采样值乘以顶点颜色; 导入模型的顶点色为白色, 保留纹理本色. sRGB 纹理采样时将 RGB 解码为线性值, sRGB 颜色附件在写入时编码, Shader 不额外做 gamma 转换, alpha 保持线性. UNorm 不做 sRGB 编解码, 格式选择与附件匹配见 [颜色格式与附件匹配](DrawingStates.md#颜色格式与附件匹配).

上传后的模型纹理与采样器由所有帧槽共享, 各槽单独持有模型 UBO 和资源集合. swapchain 重建不重建这些模型采样资源; 离屏颜色图及其合成集合则按帧槽持有, 尺寸更新见 [帧流程与资源寿命](OffscreenRendering.md#帧流程与资源寿命). 资源集合借用的管线, 缓冲, 纹理和采样器必须存活到集合释放且 GPU 使用结束. 关闭时先等待 GPU, 再销毁各槽的集合, 最后释放其引用的资源和设备. 跨槽共享资源的运行时更新见 [资源替换](DrawingStates.md#资源替换).

## 示例与验证

`RenderPipeline::Initialize` 从可执行文件旁的 `Textures/VikingRoom.png` 解码并通过 `CreateTexture` 上传, 同时创建共享采样器和各槽的资源集合. 模型资产来源及许可见 [模型加载](ModelLoading.md#资产与许可). `Checker.png` 是仓库自有的 4 x 4 RGB 测试图, 像素按红, 绿, 蓝, 白交错排列, 继续用于回归测试. Editor 和 Tests 的构建资产目标每次构建检查并复制 Shader 与纹理, 只更新内容变化的文件, 不依赖程序重新链接. 初始化在持有资源时返回 false, 关闭继续由 Application 等待 GPU 后释放 pass 资源.

CPU 回归逐字节检查 PNG 解码, 通道顺序, 缺省 alpha 和顶部行顺序, 并检查带 alpha 的图像及 Unicode 路径, 缺失 / 空 / 损坏文件. GPU 回归经 GAL 检查上传元信息, 无效格式, 尺寸和字节数, 同时提交普通, 奇数宽度和单像素上传. 采样用例覆盖 sampler 状态及无效输入, 跨类型重复编号, 阶段限制, 缺失 / 空 / 未知 / 错误类型资源, 跨设备纹理与采样器, 无序输入, texture-only 集合和绑定状态重置. 实际提交纹理模型与 UV 超出 0 到 1 的三角形, 覆盖帧槽复用, swapchain 重建及重新初始化.

上传与绑定用例执行实际采样并检查提交与 Vulkan validation. [离屏颜色探针](OffscreenRendering.md#验证与边界) 进一步通过 Shader 比较和查询验证限定区域的采样颜色及方向, 但不比对完整画面. [绘制状态验证](DrawingStates.md#验证与边界) 还检查 UNorm / sRGB 来源采样, alpha 混合和资源替换后的多对象颜色. 模型 UV, 过滤质量和图案仍需目视检查. 运行命令, Develop / Release 的 validation 差异及其余验证边界见 [编译与测试](../Building.md#编译与测试).
