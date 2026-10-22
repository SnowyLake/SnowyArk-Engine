# SnowyArk 架构

## 目录

- [当前范围](#当前范围)
- [模块与构建边界](#模块与构建边界)
- [应用与帧流程](#应用与帧流程)
- [编辑器 UI](#编辑器-ui)
- [日志与故障处理](#日志与故障处理)
- [依赖规则](#依赖规则)
- [目录与扩展](#目录与扩展)

## 当前范围

当前实现是 Windows 单窗口渲染引擎和轻量编辑器入口. Vulkan 后端支持静态几何上传, Uniform 与采样纹理, 离屏颜色和深度附件, 显式资源依赖, 面剔除, straight-alpha 混合及深度比较. 示例从 OBJ 加载模型, 绘制到离屏目标后采样合成到 swapchain, 最后叠加 ImGui 面板.

GAL 已能支撑多 pass, 多对象和显式资源替换, 但当前 `RenderPipeline` 仍是固定模型示例. 对象模型, 场景, 材质系统和 RenderGraph 尚未实现. 第二阶段设计应以这些上层职责为边界, 不把场景对象, 文件解码或材质策略塞进 GAL. 后端支持范围与资源契约见 [GAL](GAL.md).

## 模块与构建边界

构建入口为 `Engine/CMakeLists.txt`, 仓库根目录没有统一 CMake 工程. 当前目标如下:

| Target | 实现与职责 |
| --- | --- |
| `SnowyArk` | `Source/Runtime/` 运行时静态库 |
| `SnowyArkEditorUI` | `Editor/UI/` 与平台, Vulkan 的可选 UI 适配, 独占 ImGui 依赖 |
| `SnowyArkEditor` | `EditorApplication` 和程序入口, 组织窗口, 主循环与 UI |
| `SnowyArkTests` | `Tests/`, 由 `BUILD_TESTING` 控制 |

Runtime 的职责划分:

| 模块 | 职责 |
| --- | --- |
| `Core` | 日志, 可执行文件路径与不抛异常的关闭等待 |
| `Platform` | 窗口, 事件和原生窗口信息; Windows 实现使用 GLFW |
| `Application` | 运行时初始化, 帧推进和关闭, 提供同步扩展回调 |
| `GAL` | 后端无关的资源与命令接口; `GAL/Vulkan` 实现 Vulkan 资源和同步 |
| `RenderPipeline` | 示例模型资源, 每槽 Uniform/附件, 模型与合成 pass |
| `Shader`, `Image`, `Mesh` | SPIR-V 加载, RGBA8 解码和 CPU 网格导入, 见 [资产约定](Assets.md) |

`GAL/Vulkan/UI/` 和 `Platform/Windows/UI/` 不编入 Runtime 核心库, 而与 `Editor/UI/` 一同编入 `SnowyArkEditorUI`. Shader 由 CMake 调用 vcpkg 提供的 `slangc` 构建; 当前没有独立离线编译器程序.

## 应用与帧流程

`EditorApplication` 持有外层主循环. 可绘制时处理窗口事件并调用 `Application::Tick`; framebuffer 为零时调用 `Window::WaitEvents`, 避免空转. Tick 本身不等待窗口事件, 但可能等待 GPU fence 或 swapchain acquire.

成功帧按以下顺序执行:

1. `BeginFrame` 等待当前帧槽并 acquire 图像; 无可用帧则跳过渲染及回调.
2. 同步执行 `beforeRender`, Editor 在其中构建 UI 并设置模型角度.
3. 更新当前槽 Uniform 和必要的附件尺寸, 将模型绘制到离屏颜色/深度附件.
4. 将颜色图转换为采样状态, 在 swapchain 的 color-only pass 中合成, 末尾执行 `drawOverlay`.
5. Store 颜色, 转换为 Present, `EndFrame` 提交并呈现.

两个回调只在本次 Tick 内借用, 不保存. Runtime 无回调时也能独立绘制. 成功 acquire 后若录制或回调抛出异常, 必须结束运行并清理, 不可捕获后继续 Tick; 当前没有失败帧回滚机制. 帧槽和 swapchain 图像的有效期见 [帧与生命周期](GAL.md#帧与生命周期).

正常和异常退出都按 UI, 运行时 GPU 资源, 设备, 窗口的依赖顺序关闭. 资源必须同时满足 CPU 所有权与 GPU 完成条件; C++ 析构顺序不能代替同步.

## 编辑器 UI

`EditorUI` 持有单个 ImGui context, 平台适配和 `GALUIRenderer`. 模型面板通过 `Application::SetModelRotationDegrees` 设置 Z 轴角度. 当前使用默认字体, 不保存布局或角度, 不支持 docking, 多 viewport 或对象检查器.

`WindowUI` 在平台实现内安装并串联 GLFW 输入回调; `GALUIRenderer` 在 Vulkan 实现内调用官方 ImGui backend. 适配通过局部友元访问后端状态, 不向 Editor 暴露 GLFW/Vulkan 句柄. UI Render 位于最终无深度的 swapchain pass, 完成后使 GAL 绑定缓存失效; 后续 GAL draw 必须重新绑定管线, 资源和几何.

ImGui backend 的 `ImageCount` 对应引擎在途帧槽数, 不等于 swapchain 图像数. 每个成功提交的帧最多调用一次 UI Render, 帧槽 fence 保证其几何缓冲再次轮转前已完成使用. 窗口尺寸变化不要求重建 UI backend, 但颜色格式必须匹配且不得附加深度目标.

字体首次使用或增加字形时, 官方 backend 可能分配纹理并等待图形队列; 几何缓冲首次使用或扩容时也会分配. 引擎不额外增加逐帧设备等待. `EditorUI::Shutdown` 在释放 backend 前等待 GPU, 然后恢复平台回调并销毁 context.

## 日志与故障处理

公开入口为 `Core/Log.h`. C++20 `std::format` 负责格式化, spdlog 作为私有依赖同步输出: Info 写 stdout, Warning/Error 写 stderr, 每条立即刷新; Windows 同时写调试器输出. 当前没有日志文件或后台日志线程.

`Log::Fatal` 记录错误后抛出 `std::runtime_error`. 可恢复的跳帧, 重建和初始化拒绝按现有接口返回值处理; GPU 等异常向应用边界传播. 关闭路径使用 `CleanupWait::TryWait` 尽力记录等待失败, 继续释放资源, 不让异常逃出析构.

GLFW/Vulkan 回调不允许异常越过 ABI 边界. ImGui 官方 Vulkan backend 的错误回调对正状态码记录后返回, 对负结果写 stderr 后 `abort`; 它不保证抛异常后的内部资源状态. 此路径不会执行常规析构, 与引擎自身的异常清理策略不同.

## 依赖规则

- `Core` 不依赖其他引擎模块; `Image`, `Mesh` 只拥有 CPU 数据, 不依赖 GAL.
- `RenderPipeline` 只通过 GAL 录制, 可使用 Shader/Image/Mesh, 不 include Vulkan 后端.
- 产品 Vulkan 类型只出现在 `Runtime/GAL/Vulkan/`; `GALDevice.cpp` 仅在工厂边界引用后端类型. 测试原生探针隔离在 `Tests/GAL/Vulkan/`, 不为测试扩充公开 GAL.
- 平台类型留在平台实现目录, 窗口测试留在 `Tests/Platform/Windows/`.
- Editor 依赖 Runtime, Runtime 不依赖 Editor. ImGui 由 EditorUI 私有链接, Runtime 核心不链接它.
- include 根为 `Engine/Source/`, 使用 `<Runtime/...>` 或 `<Editor/...>`; 引擎类型位于唯一命名空间 `SnowyArk`.

GAL 保留虚接口和后端工厂, 为上层隔离 API 差异. 新后端应实现这些契约, 而非让 pass 判断后端或透传底层句柄. 当前只有 Vulkan 实现, 没有 RHI 线程或延迟命令编码.

## 目录与扩展

`Engine/Assets/` 保存源资产及独立许可, `Tests/` 保存验证, `CMake/` 保存构建辅助, `Docs/` 保存维护文档. `Samples/` 当前没有示例工程; 有实际需求后再添加独立入口和构建树. 空目录不表示已有模块.

`Engine/Build/` 和未来 `Samples/<Name>/Build/` 保存各自构建产物. `Cache/`, `Saved/`, `Dist/` 预留给可再生成数据, 运行输出和分发包, 当前不构成资产系统. 忽略规则限定输出目录, 不全局忽略 `.obj` 等也可能表示源资产的扩展名.

后续对象模型, 场景提取, 材质和渲染图应在明确数据流与所有权后落地. 当前同步上传, 独立资源分配和不可变资源集合适合少量资源; 达到实际批量需求时再扩展分配, 上传和回收机制, 见 [GAL 扩展边界](GAL.md#扩展边界).
