# SnowyArk 文档

## 目录

- [阅读入口](#阅读入口)
- [当前文档范围](#当前文档范围)

## 阅读入口

| 需要了解的内容 | 文档 |
| --- | --- |
| 项目用途和当前进度 | [项目介绍](../../README.md) |
| 配置开发环境, 编译, 运行测试和使用 Rider | [构建与运行](Building.md) |
| 修改源文件收集, 平台选择和编译选项 | [CMake 维护](Building.md#cmake-维护) |
| 目录用途, 模块职责和依赖关系 | [工程结构](Architecture.md) |
| 日志接口, 输出位置和 Fatal 行为 | [日志](Architecture.md#日志) |
| 第一个三角形的窗口, GAL 和 Shader 决策 | [第一个三角形相关决策](Decisions/FirstTriangle.md) |
| 顶点缓冲, 索引缓冲和矩形示例 | [顶点缓冲](Decisions/VertexBuffers.md) |
| Uniform 缓冲, 资源集合, 帧槽与 MVP | [Uniform 缓冲](Decisions/UniformBuffers.md) |
| 图像解码, GAL 纹理与采样器, 上传和 Shader 采样 | [纹理图像](Decisions/TextureImages.md) |
| 深度附件, 深度测试, 帧槽资源与尺寸变化 | [深度缓冲](Decisions/DepthBuffering.md) |
| OBJ 导入, 顶点去重, UInt32 网格与模型资产许可 | [模型加载](Decisions/ModelLoading.md) |
| 离屏颜色附件, load / store, 状态依赖与采样合成 | [离屏附件与资源状态](Decisions/OffscreenRendering.md) |
| 剔除, 混合, 深度比较, 线性格式, 多对象与资源替换 | [绘制状态与资源替换](Decisions/DrawingStates.md) |
| Dear ImGui 接入, 模型旋转面板与 UI 生命周期 | [内部 UI](Decisions/InternalUI.md) |
| AI 修改代码, 验证结果和维护文档的要求 | [开发约定](../../AGENTS.md) |

第一次接触项目时, 先阅读项目介绍, 再按构建文档配置环境. 修改代码前, 查看工程结构中对应模块的职责.

## 当前文档范围

文档覆盖工程结构, CMake 配置和模块开发约定. 功能进度以 [当前状态](../../README.md#当前状态) 为准, 架构文档中的职责约定与已实现功能需要分开看.

新增模块文档, 同步说明和润色要求见 [文档与记录](../../AGENTS.md#文档与记录).
