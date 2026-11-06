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

本文说明当前实现的模块职责, 调用流程与依赖边界, 供使用和扩展引擎时查阅. 当前实现是 Windows 单窗口渲染引擎和轻量编辑器入口. Vulkan 后端支持静态几何上传, `Uniform` 与采样纹理, 离屏颜色和深度附件, 显式资源依赖, 面剔除, straight-alpha 混合及深度比较. 示例从 OBJ 加载模型, 绘制到离屏目标后采样合成到 swapchain, 最后叠加 ImGui 面板.

`Application` 拥有 `World`, 由 World 管理唯一的 EnTT `Scene`, 推进脚本和系统, 再由 `RenderPipeline` 根据 `Entity` 的 `Transform` 绘制多个对象. `Transform`, `MeshRenderer` 和 `ScriptComponent` 共享 `Component` 基类及实体归属接口; metadata 内嵌于各自实例, 组件复制处理 Info 外的数据, 复制构造重置身份而复制赋值保留目标身份. 实体名称通过 `Entity::GetName` / `SetName` 访问, 与生命周期状态一同保存在 Scene 内部的 `EntityInfo` 中; Tag 和 LayerMask 仅预留存储, 尚未接入使用接口或筛选行为. 编辑器示例显示三个共享 Viking room 资源的对象, 两侧对象由脚本旋转, 中间对象由简单面板控制. `World` 与 `Scene` 只处理 CPU 数据, 可以脱离应用独立运行. 多场景, 层级, 持久化, 多资产与材质系统, Inspector 和 RenderGraph 尚未实现. 对象契约见 [场景与对象模型](ObjectModel.md), 后端范围与资源契约见 [GAL](GAL.md).

## 模块与构建边界

构建入口为 [Engine/CMakeLists.txt](../CMakeLists.txt), 仓库根目录没有统一 CMake 工程. 当前目标如下:

| Target | 实现与职责 |
| --- | --- |
| `SnowyArk` | `Source/Runtime/` 运行时静态库 |
| `SnowyArkEditorUI` | `Editor/UI/` 与平台, Vulkan 的可选 UI 适配, 独占 ImGui 依赖 |
| `SnowyArkEditor` | `EditorApplication` 和程序入口, 组织窗口, 主循环与 UI |
| `SnowyArkTests` | `Tests/`, 由 `BUILD_TESTING` 控制 |

Runtime 的职责划分:

| 模块 | 职责 |
| --- | --- |
| `Core` | 日志与可执行文件路径 |
| `Platform` | 窗口, 事件和原生窗口信息; Windows 实现使用 GLFW |
| `Application` | 拥有唯一 `World` 和渲染子系统, 组织模拟, 帧推进和关闭 |
| `World` | `World` 运行时调度与关闭, `System` 契约, `Scene` 实体与组件存储, `Entity` 属性接口与内部 `EntityInfo`, `Component` 与内嵌 `ComponentInfo` 元数据, 结构修改提交 |
| `Scripting` | `ScriptComponent` 行为契约与 `ScriptComponentInfo` 运行状态, `ScriptContainer` 实例存储与 `ScriptSystem` 生命周期执行 |
| `Transform` | `Transform` 空间变换数据与 `TransformSystem` 派生矩阵更新 |
| `GAL` | 后端无关的资源与命令接口, 不抛异常的 GPU 关闭等待; `GAL/Vulkan` 实现 Vulkan 资源和同步 |
| `Rendering` | `MeshRenderer` 渲染组件, `RenderPipeline` 场景提取与模型/合成 pass, `RenderTransforms` Uniform 数据 |
| `Shader`, `Texture`, `Mesh` | SPIR-V 加载, RGBA8 解码和 CPU 网格导入, 见 [资产约定](Assets.md) |

`GAL/Vulkan/UI/` 和 `Platform/Windows/UI/` 不编入 Runtime 核心库, 而与 `Editor/UI/` 一同编入 `SnowyArkEditorUI`. Shader 由 CMake 调用 vcpkg 提供的 `slangc` 构建; 当前没有独立离线编译器程序.

## 应用与帧流程

主循环位于 [EditorApplication.cpp](../Source/Editor/EditorApplication.cpp), 使用 `steady_clock` 计算以秒为单位的 `deltaTime`. 可绘制时处理窗口事件; framebuffer 为零时调用 `Window::WaitEvents`, 避免空转. 编辑器在不可绘制及恢复后的首个 `Tick` 传入 0, 不把最小化等待时间累加到模拟. `Tick` 本身不等待窗口事件, 但可能等待 GPU fence 或 swapchain acquire.

[`Application::Initialize`](../Source/Runtime/Application/Application.h) 创建含一个空 `Scene` 的 `World`; 调用方通过 `GetWorld()` 注册系统, 通过 `GetWorld().GetScene()` 建立实体和脚本. Editor 在调用 `Tick` 前直接构建 UI, 修改中间对象的 `Transform` 并标脏. `Tick(deltaTime, drawOverlay)` 要求 `deltaTime` 有限且非负, 每次按以下顺序执行:

1. `World::Update(deltaTime)` 执行脚本和系统, 完成本批删除清理后更新派生矩阵; 关闭请求及回调内数据有效期见 [系统调度](ObjectModel.md#系统调度).
2. 处理窗口尺寸并调用 `BeginFrame`, 等待当前帧槽和 acquire 图像. 不可绘制或无可用帧时到此返回, 已完成的场景更新仍有效.
3. 提取本帧可渲染对象, 更新当前槽每对象 `Uniform` 和必要的附件尺寸, 将模型绘制到离屏颜色/深度附件.
4. 将颜色图转换为采样状态, 在 swapchain 的 color-only pass 中合成, 末尾执行 `drawOverlay`.
5. `Store` 颜色, 转换为 `Present`, `EndFrame` 提交并呈现.

`drawOverlay` 只在成功帧调用, 仅在本次 Tick 内借用, 不保存. 调用方在 Tick 前处理输入与编辑操作, 不依赖成功 acquire; Runtime 无回调时也能更新和绘制 `Scene`. Tick 抛出异常后须结束运行并清理, 不可捕获后继续 Tick; 当前没有失败帧回滚机制. swapchain 使用 FIFO 呈现, 以显示刷新节奏约束提交; 呈现取舍, 帧槽和 swapchain 图像的有效期见 [帧与生命周期](GAL.md#帧与生命周期).

正常和异常退出先关闭 UI, 再由 `Application` 等待 GPU, 关闭 `World` 的脚本和系统, 释放渲染资源与设备, 最后关闭窗口. `GetWorld` 返回的 `World`, 其 `Scene` 和其中的 `Entity` 在 `Application::Shutdown` 后不能继续访问; 重新 `Initialize` 会建立新 `World` 和空 `Scene`. 资源必须同时满足 CPU 所有权与 GPU 完成条件; C++ 析构顺序不能代替同步.

`Application::Shutdown` 忽略关闭回调中的递归调用, 避免提前释放正在清理的 `World`. 完整应用关闭应由外层执行, 不能在 `Tick` 回调或 `World` 更新过程中销毁其拥有者; UI 等借用设备的扩展也须先关闭.

## 编辑器 UI

`EditorUI` 持有单个 ImGui context, 平台适配和 `GALUIRenderer`. 简单场景面板返回中间对象的 Z 轴角度, `EditorApplication` 将其写入 `Entity` 的 `Transform`; 两侧对象分别以不同角速度运行脚本. 当前使用默认字体, 不保存布局或角度, 不支持 docking, 多 viewport 或对象检查器.

`WindowUI` 在平台实现内安装并串联 GLFW 输入回调; `GALUIRenderer` 在 Vulkan 实现内调用官方 ImGui backend. 适配通过局部友元访问后端状态, 不向 Editor 暴露 GLFW/Vulkan 句柄. UI Render 位于最终无深度的 swapchain pass, 完成后使 GAL 绑定缓存失效; 后续 GAL draw 必须重新绑定管线, 资源和几何.

ImGui backend 的 `ImageCount` 对应引擎在途帧槽数, 不等于 swapchain 图像数. 每个成功提交的帧最多调用一次 UI Render, 帧槽 fence 保证其几何缓冲再次轮转前已完成使用. 窗口尺寸变化不要求重建 UI backend, 但颜色格式必须匹配且不得附加深度目标.

字体首次使用或增加字形时, 官方 backend 可能分配纹理并等待图形队列; 几何缓冲首次使用或扩容时也会分配. 引擎不额外增加逐帧设备等待. `EditorUI::Shutdown` 在释放 backend 前等待 GPU, 然后恢复平台回调并销毁 context.

## 日志与故障处理

公开入口为 [Core/Log.h](../Source/Runtime/Core/Log.h). C++20 `std::format` 负责格式化, spdlog 作为私有依赖同步输出: `Info` 写 stdout, `Warning` / `Error` 写 stderr, 每条立即刷新; Windows 同时写调试器输出. 当前没有日志文件或后台日志线程.

`Log::Fatal` 记录错误后抛出 `std::runtime_error`. 可恢复的跳帧, 重建和初始化拒绝按现有接口返回值处理; GPU 等异常向应用边界传播. 关闭路径使用 [CleanupWait::TryWait](../Source/Runtime/GAL/CleanupWait.h) 尽力记录等待失败, 继续释放资源, 不让异常逃出析构.

GLFW/Vulkan 回调不允许异常越过 ABI 边界. ImGui 官方 Vulkan backend 的错误回调对正状态码记录后返回, 对负结果写 stderr 后 `abort`; 它不保证抛异常后的内部资源状态. 此路径不会执行常规析构, 与引擎自身的异常清理策略不同.

## 依赖规则

- `Core` 不依赖其他引擎模块; `Texture` 中的 `ImageData` 与 `Mesh` 中的 `MeshData` 只拥有 CPU 数据, 不依赖 GAL.
- `World`, `Scripting` 和 `Transform` 共同实现 CPU 对象运行机制, 使用 Core, EnTT 和 GLM, 不依赖 `Application`, GAL 或 Editor. `World` 调度脚本和变换更新, 脚本通过 `Entity` / `Scene` 访问对象; 目录拆分不表示三者是独立编译模块. 暂停策略由外层主循环决定, 不以 `BeginFrame` 成功为前提.
- `Rendering` 中的 `RenderPipeline` 从 `Scene` 查询 `MeshRenderer` 与 `Transform`, 只通过 GAL 录制, 可使用 Shader/Texture/Mesh, 不 include Vulkan 后端. `RenderTransforms` 包含渲染 Uniform 布局及视图/投影数据, 归属 Rendering; 实体的空间变换及其更新归属 Transform.
- 产品 Vulkan 类型只出现在 `Runtime/GAL/Vulkan/`; `GALDevice.cpp` 仅在工厂边界引用后端类型. 测试原生探针隔离在 `Tests/GAL/Vulkan/`, 不为测试扩充公开 GAL.
- 平台类型留在平台实现目录, 窗口测试留在 `Tests/Platform/Windows/`.
- Editor 依赖 Runtime, Runtime 不依赖 Editor. ImGui 由 `EditorUI` 私有链接, Runtime 核心不链接它.
- include 根为 `Engine/Source/`, 使用 `<Runtime/...>` 或 `<Editor/...>`; 引擎类型位于唯一命名空间 `SnowyArk`.

GAL 保留虚接口和后端工厂, 为上层隔离 API 差异. 新后端应实现这些契约, 而非让 pass 判断后端或透传底层句柄. 当前只有 Vulkan 实现, 没有 RHI 线程或延迟命令编码.

## 目录与扩展

`Engine/Assets/` 保存源资产及独立许可, `Tests/` 保存验证, `CMake/` 保存构建辅助, `Docs/` 保存维护文档. `Samples/` 当前没有示例工程; 有实际需求后再添加独立入口和构建树. 空目录不表示已有模块.

`Engine/Build/` 和未来 `Samples/<Name>/Build/` 保存各自构建产物. `Cache/`, `Saved/`, `Dist/` 预留给可再生成数据, 运行输出和分发包, 当前不构成资产系统. 忽略规则限定输出目录, 不全局忽略 `.obj` 等也可能表示源资产的扩展名.

后续多资产, 材质和渲染图应在明确数据流与所有权后扩展当前场景渲染. 当前同步上传, 独立资源分配和不可变资源集合适合少量资源; 达到实际批量需求时再扩展分配, 上传和回收机制, 见 [GAL 扩展边界](GAL.md#扩展边界).
