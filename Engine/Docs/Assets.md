# 资产与数据约定

## 目录

- [加载边界](#加载边界)
- [图像](#图像)
- [网格](#网格)
- [顶点与矩阵](#顶点与矩阵)
- [Shader](#shader)
- [源资产与许可](#源资产与许可)

## 加载边界

本文说明 CPU 资产加载接口及其与 GPU 数据的对应关系. [ImageData](../Source/Runtime/Texture/ImageData.h), [MeshData](../Source/Runtime/Mesh/MeshData.h) 和 [ShaderLibrary](../Source/Runtime/Shader/ShaderLibrary.h) 负责 CPU 数据, 不创建 GPU 对象. 上层通过 [GAL](GAL.md) 上传, 同步创建完成后可释放临时 CPU 网格和像素. 当前没有统一资产缓存, 导入数据库, 材质系统或热重载服务.

`ImageData` 和 `MeshData` 接受原生 `std::filesystem::path`, 支持 Windows Unicode 路径. `ShaderLibrary` 接受 `const char*` 相对路径, 当前示例使用 ASCII 文件名, 没有承诺 UTF-8 路径编码. 各加载器在文件缺失, 大小非法或读取失败时报告错误, 不把零填充数据交给解析器. 构建工具另有中文路径限制, 见 [构建与运行](Building.md#编译与测试).

## 图像

`Texture` 目录保存纹理相关的 CPU 数据加载代码. `ImageData` 表示解码后的图像, 类型名保留其像素数据含义; GPU 资源由 `GALTexture` 表示.

`ImageData::Load` 读取编码文件后通过 stb_image 内存接口解码, 返回紧密排列的 RGBA8, 首行位于图像顶部, 缺少 alpha 时补 255. 输入必须非空且不超过 `INT_MAX` 字节; 解码失败抛异常, 解码内存用 RAII 释放.

像素不携带 GAL 格式. 调用者根据资产含义选择 sRGB 颜色图或 UNorm 数据图, 不在解码器中做 gamma 转换. 上传大小, 用途和同步约定见 [纹理与附件](GAL.md#纹理与附件).

## 网格

`MeshData::LoadObj` 使用 tinyobjloader 从完整字符串解析, 返回拥有顶点和 `UInt32` 索引的值对象. 不沿 `mtllib` 打开外部文件, 不导入材质; 非致命解析警告写日志. 输入必须非空且不超过 `INT_MAX` 字节.

所有 shape 的三角形合并为一个网格, 保留 winding 和源坐标, 不居中或缩放. 多边形由解析器三角化; 不承诺修复自交/退化面. 点和线不参与绘制, 最终无三角形时失败.

每个角必须有合法位置和 UV 索引, 输出分量必须有限. 导入时将 UV 转为 `(u, 1 - v)`, 与顶部首行像素对应; Shader 不再次翻转. 顶点色固定白色, 不消费法线, 平滑组或材质.

去重按完整输出顶点精确相等, 不做 epsilon 焊接; 相同值的不同源索引可合并, 同位置不同 UV 保留接缝, 正负零保持相等. 输出按首次使用顺序排列, 不依赖哈希表遍历. 数量限制在 `UInt32` 绘制范围和容器容量内.

## 顶点与矩阵

[`MeshVertex`](../Source/Runtime/Mesh/MeshData.h) 为 32 字节: `glm::vec3` 位置在偏移 0, `glm::vec3` 颜色在 12, `glm::vec2` UV 在 24. 管线使用 `sizeof` / `offsetof`, Shader location 为 0/1/2. 布局由类型旁的静态断言和 CPU 字节测试约束; 添加属性时同步修改管线与 Shader.

[`RenderTransforms`](../Source/Runtime/Rendering/RenderTransforms.h) 属于上层 `RenderPipeline`. 三个列主序 `glm::mat4` 按 `model` / `view` / `projection` 排列, 16 字节对齐, 总计 192 字节, 偏移 0/64/128. Slang 使用 `column_major` 和 `mul(projection, mul(view, mul(model, position)))`. 编译后 SPIR-V 可表现为转置矩阵配合向量乘法, 不可仅凭 `RowMajor` 装饰判断 CPU 布局错误; 使用测试中的实际绘制探针验证.

示例采用右手坐标系和 0 到 1 深度范围, 使用 `lookAtRH` / `perspectiveRH_ZO`, 不依赖 GLM 默认配置. 模型矩阵通过 `Scene` 中的 `Transform::GetLocalToWorld` 取得. `RenderView` 可注入视图和投影矩阵; 未指定时使用位于 `(2, 2, 2)`, 看向原点且 Z 轴向上的默认相机, 视野角 45 度, 近远裁剪面为 0.1 和 10. 编辑器相机同样以 Z 轴向上, 视野角 45 度, 近远裁剪面为 0.01 和 10000. 相机操作见 [编辑器 UI](Architecture.md#编辑器-ui).

视图和模型矩阵必须有限, 按 extent 创建投影时要求非零尺寸. RenderPipeline 每个成功渲染帧创建一次共享的视图与投影, 随后用 `SetModel` 校验并替换各对象的模型矩阵; 校验失败保留原值. 模型视口通过负 height 翻转 Y, 投影矩阵不额外翻转; 全屏合成使用正高度 viewport 与对应 UV.

## Shader

[`CMake/Shaders.cmake`](../CMake/Shaders.cmake) 从 vcpkg host 工具目录选择 `slangc`, 不搜索系统 SDK 或 `PATH`. Shader 显式登记, 默认以 `MainVertex` / `MainFragment` 为入口编译 SPIR-V; 通过 `ENTRY_POINTS` 可指定实际入口. 构建规则同时依赖源文件和编译器文件.

`ShaderLibrary::Load(relativePath)` 从可执行文件旁的 `Shaders/` 目录读取 SPIR-V, 拒绝缺失, 空, 非 4 字节倍数及超出可表示范围的文件, 打开, 定长或读取失败时返回 `false`. 同路径成功加载会替换原内容.

`GetSpirv(relativePath)` 返回库拥有的 `std::vector<uint32_t>` 的只读引用, 请求未加载的路径时抛异常. 容器引用有效到库销毁; 同路径再次成功加载会替换其内容, 旧的元素指针, `data()` 指针和 span 失效, 需要重新取得. 管线创建期间借用 SPIR-V; 当前不使用反射, binding, 阶段和实际访问范围由调用方与 Shader 保持一致.

模型 Shader 使用 set 0 的 MVP `Uniform` 和 combined texture sampler. 全屏合成通过 `SV_VulkanVertexID` 生成三角形, 无顶点缓冲. 颜色编码和资源状态见 [GAL](GAL.md).

[`ImGui.slang`](../Assets/Shaders/Passes/ImGui.slang) 只编译 fragment 入口 `main`, 匹配官方 ImGui Vulkan backend 的固定入口. 输入 location 0/1 分别为颜色和 UV; Texture2D 位于 set 0 / binding 0, SamplerState 位于 set 1 / binding 0. Shader 使用标准 sRGB 分段函数解码顶点 RGB, Alpha 与采样值保持原有含义. `VulkanUIRenderer` 通过 `CustomShaderFragCreateInfo` 提供此 SPIR-V, 其成员 `ShaderLibrary` 保留数据直到 backend 关闭, 满足官方接口的借用期限.

## 源资产与许可

源资产在 `Engine/Assets/`, 构建按内容变化部署到程序旁, 不要求重新链接. Editor 需要模型, 配套纹理和模型/合成/ImGui Shader; Tests 另需 Checker 图和专用探针 Shader. 公共示例资产由 `CMake/Assets.cmake` 部署, 各目标 CMake 只追加自身所需的测试资产.

Viking room 模型和纹理由 nigelgoh 创作, 本仓库使用 Vulkan 教程分发版本, 采用 CC BY 4.0, 独立于代码的 MIT 许可. 来源, 修改说明与许可证以 [VikingRoom.LICENSE.txt](../Assets/Models/VikingRoom.LICENSE.txt) 为准, 许可文件必须随模型分发. `Checker.png` 为仓库自有测试图.
