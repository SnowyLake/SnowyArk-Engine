# SnowyArk Engine

## 目录

- [项目介绍](#项目介绍)
- [当前状态](#当前状态)
- [开始使用](#开始使用)
- [文档](#文档)
- [许可证](#许可证)

## 项目介绍

SnowyArk 是一个用于学习和实验实时渲染的 C++20 游戏引擎项目.

引擎代码, 工具, 资产和测试放在 `Engine/`. `Samples/` 用于示例工程, 目前为空. 引擎与各个示例分别构建.

## 当前状态

项目已能从 OBJ 文件加载 Viking room 模型, 完成顶点去重与 UInt32 索引上传, 在编辑器窗口中绘制带纹理和深度遮挡的模型. 编辑器 UI 使用 Dear ImGui, `Model` 面板中的 `Z rotation` 滑块可直接控制模型角度. UI 生命周期由 Editor 管理, Runtime 核心库可独立绘制, 不链接 ImGui. 顶点属性和 Uniform 使用 GLM 类型, GLM 负责模型, 视图和投影矩阵计算. 每个在途帧槽持有独立的离屏颜色图, 深度图和 Uniform 缓冲. 模型先绘制到离屏附件, 再采样输出到 swapchain, 最后叠加 UI, 支持窗口尺寸变化和最小化恢复. 窗口由 GLFW 创建, 渲染走 Vulkan 1.4 Dynamic Rendering, Shader 用 Slang 编成 SPIR-V. GAL 是虚函数形式的小型 RHI, 目前只有 Vulkan 后端, 支持 Uniform 与纹理资源绑定, RGBA8 sRGB / UNorm 二维纹理上传, 独立采样器, D32 / D16 深度附件, 附件 Clear / Load / Store, 显式整图状态依赖, 面剔除, straight-alpha 混合和可选深度比较. 已覆盖 Vulkan 教程的 Texture mapping, Depth buffering 和 Loading models 章节. Mipmap, 材质系统, 完整编辑器和离线 ShaderCompiler 尚未实现.

取图失败时跳过本帧, 最小化时等待窗口事件. 当前要求 surface 支持 `R8G8B8A8Srgb` 与 `SrgbNonlinear`. 窗口, GAL 和 Dynamic Rendering 的约定见 [第一个三角形相关决策](Engine/Docs/Decisions/FirstTriangle.md). 几何上传见 [顶点缓冲](Engine/Docs/Decisions/VertexBuffers.md), 帧槽更新和资源绑定见 [Uniform 缓冲](Engine/Docs/Decisions/UniformBuffers.md), 文件解码, 上传与采样见 [纹理图像](Engine/Docs/Decisions/TextureImages.md), 深度附件与尺寸更新见 [深度缓冲](Engine/Docs/Decisions/DepthBuffering.md), OBJ 导入与模型资产见 [模型加载](Engine/Docs/Decisions/ModelLoading.md), 多 pass 绘制与资源状态见 [离屏附件](Engine/Docs/Decisions/OffscreenRendering.md).

| 构建目标 | 当前内容 |
| --- | --- |
| `SnowyArk` | 引擎运行时静态库, 含 spdlog 日志, 窗口, GAL, 图像解码, OBJ 网格导入, Uniform / 纹理绑定, 离屏模型绘制与合成 pass |
| `SnowyArkEditor` | 绘制具有深度遮挡的纹理模型, 通过 ImGui 面板调整旋转角度 |
| `SnowyArkShaderCompiler` | 离线 Shader 编译工具入口, 尚未实现编译功能 |
| `SnowyArkTests` | 帧决策, 清理等待, 窗口尺寸, Shader 加载, 图像解码, OBJ 导入和矩阵回归; 可选 GPU 回归检查上传, 采样, 资源绑定, 深度遮挡, 离屏采样颜色, 内容保留, 尺寸变化, 绘制状态, 多对象与资源替换颜色回归, 见 [编译与测试](Engine/Docs/Building.md#编译与测试) |

## 开始使用

构建需要 CMake 3.24 或更高版本, Ninja, 支持 C++20 的编译器和 vcpkg. Slang 和 Develop 使用的 Vulkan validation layer 由项目获取, 无需安装 Vulkan SDK. 运行需要支持 Vulkan 1.4 的 GPU 和驱动. Windows 开发使用带英文编译器资源的 MSVC x64 工具链; 环境要求与增量构建验证见 [构建与运行](Engine/Docs/Building.md).

使用 Rider 时, 打开 `Engine/CMakeLists.txt` 或 `Engine/` 文件夹. 日常开发选择 `Develop`, 对应 CMake 的 `Debug`; 优化构建选择 `Release`. 启动目标为 `SnowyArkEditor`.

完整的环境配置, 命令行构建和 Rider 操作步骤见 [构建与运行](Engine/Docs/Building.md).

## 文档

从 [文档库](Engine/Docs/README.md) 查看各主题的阅读入口.

- [构建与运行](Engine/Docs/Building.md): 编译配置, 测试命令和 Rider 设置.
- [工程结构](Engine/Docs/Architecture.md): 目录用途, 模块职责和依赖关系.
- [第一个三角形相关决策](Engine/Docs/Decisions/FirstTriangle.md): GLFW, GAL 虚接口, Slang 和 Dynamic Rendering.
- [顶点缓冲](Engine/Docs/Decisions/VertexBuffers.md): 设备内上传, 顶点布局, 索引绘制.
- [Uniform 缓冲](Engine/Docs/Decisions/UniformBuffers.md): 资源布局, 描述符绑定, 帧槽同步与 MVP.
- [纹理图像](Engine/Docs/Decisions/TextureImages.md): 文件解码, GAL 纹理与采样器, 上传, 资源绑定和 Shader 采样.
- [深度缓冲](Engine/Docs/Decisions/DepthBuffering.md): 深度附件, 管线状态, 每帧槽资源与遮挡验证.
- [模型加载](Engine/Docs/Decisions/ModelLoading.md): OBJ 导入, 顶点去重, 网格上传和资产许可.
- [离屏附件](Engine/Docs/Decisions/OffscreenRendering.md): 附件 load / store, 整图状态依赖, 离屏采样合成和 GPU 颜色验证.
- [绘制状态与资源替换](Engine/Docs/Decisions/DrawingStates.md): 剔除, 混合, 深度比较, 颜色格式, 多对象绘制与安全替换.
- [内部 UI](Engine/Docs/Decisions/InternalUI.md): Dear ImGui 接入, 模型旋转面板和资源生命周期.
- [AI 开发约定](AGENTS.md): AI 修改本项目时应遵循的代码, 构建和验证要求.

## 许可证

引擎代码使用 [MIT License](LICENSE). Viking room 模型及配套纹理使用 CC BY 4.0, 作者与许可说明见 [VikingRoom.LICENSE.txt](Engine/Assets/Models/VikingRoom.LICENSE.txt).
