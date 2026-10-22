# 内部 UI

## 目录

- [模型旋转面板](#模型旋转面板)
- [模块与帧流程](#模块与帧流程)
- [同步与资源生命周期](#同步与资源生命周期)
- [验证](#验证)

## 模型旋转面板

编辑器使用 Dear ImGui 作为内部即时模式 UI, Runtime 核心不持有 UI 或 ImGui context. 当前编辑器左上角的 `Model` 面板显示 Viking room 模型名称和一个 `Z rotation` 滑块. 滑块范围为 0 到 360 度, 初始值为 0, 拖动后模型保持该角度. Ctrl+单击滑块可输入数值, 输入同样限制在滑块范围内. 旋转轴沿用模型的 Z 轴, 角度由 Editor 保存, 经 `Application::SetModelRotationDegrees` 传入当前模型 pass.

当前只使用单窗口, 单 ImGui context 和默认字体. 不保存面板位置或角度, 重启编辑器后恢复初始状态. Docking, 多 viewport 和场景对象检查器尚未实现.

## 模块与帧流程

Dear ImGui 通过 vcpkg 清单的 override 固定使用官方 1.92.8 port, 启用 `glfw-binding` 和 `vulkan-binding`. 两个官方后端由该 port 编入 `imgui::imgui`, 不维护本地补丁或自定义 port. API 依据 [该版本 Vulkan 后端](https://github.com/ocornut/imgui/blob/v1.92.8/backends/imgui_impl_vulkan.h) 和 [GLFW 后端](https://github.com/ocornut/imgui/blob/v1.92.8/backends/imgui_impl_glfw.h).

`Editor/UI/EditorUI` 持有 context, 主题, 模型面板和 `GALUIRenderer`, 由 `EditorApplication` 创建与关闭. `WindowUI` 是独立平台适配入口, Windows 实现在 `Runtime/Platform/Windows/UI/` 内部接入官方 GLFW backend, 安装并串联已有输入回调, 不公开 GLFW 指针. `GALUIRenderer::Create` 是独立渲染适配入口, Vulkan 实现在 `Runtime/GAL/Vulkan/UI/` 内, 不向 Editor 暴露 Vulkan 类型. 通用 Window 和 GALDevice 不再创建或更新 UI.

`SnowyArkEditorUI` 单独编译上述三个实现目录并链接 ImGui, `SnowyArk` 核心库排除两个可选适配目录. 适配通过窄范围友元借用窗口和设备状态, 不增加公开原生句柄 getter. Runtime 的 Application 和 RenderPipeline 只使用通用帧回调, 不依赖 EditorUI 或 ImGui; 无回调时可独立绘制模型.

`Application::Tick(beforeRender, drawOverlay)` 每次成功 `BeginFrame` 后先同步执行 `beforeRender`. Editor 在该回调中通过 EditorUI 开始 Vulkan backend 帧, GLFW backend 帧和 ImGui 帧, 构建面板并更新本帧模型角度, 最后调用 `ImGui::Render` 生成绘制数据. 另一回调 `drawOverlay` 在最终合成 pass 末尾执行. 两个回调均只借用本次调用, 不保存到后续帧; 零尺寸或取图失败时均不执行. 最小化时仍由外层主循环等待窗口事件.

RenderPipeline 先绘制离屏模型, 再在 swapchain 的无深度合成 pass 中采样模型结果, 并在该 pass 的末尾调用 `drawOverlay`. Editor 在其中调用 `GALUIRenderer::Render`, 最后结束 pass 并转换到 present. UI 不额外清屏, ImGui 管线声明 swapchain 颜色格式且无深度附件, 深度测试与写入均关闭. 两个 pass 的附件和状态顺序见 [离屏附件](OffscreenRendering.md). 官方后端改变 pipeline, descriptor, vertex/index buffer, viewport 和 scissor; Vulkan UI 适配录制后清空 GAL 缓存的绑定状态, 后续 GAL 绘制必须重新绑定.

## 同步与资源生命周期

UI renderer 不保存 swapchain image 或 image view. 当前后端的 `ImageCount` 用于顶点/索引缓冲轮转和纹理延迟回收, 设置为引擎固定的两个在途帧槽, 与 swapchain 的实际图像数量分开. 每个成功提交的帧最多调用一次 UI Render, 缓冲再次轮转到同一项前, 既有帧槽 fence 已保证较早提交完成. 空 UI 帧和取图跳帧不会缩短这个间隔. 仅窗口尺寸或 swapchain 图像数量变化时无需重建 UI backend; 当前 UI pass 的颜色格式固定为 swapchain 格式, 始终无深度附件. UI Render 会在录制绘制前检查颜色和深度格式匹配, 拒绝将此管线用于 UNorm 离屏目标.

Dear ImGui 在字体图集首次使用或新字形加入时分配并上传纹理, 官方后端的上传会等待图形队列完成. UI 几何缓冲也会在首次使用或容量不足时分配, 之后复用. 常规帧沿用现有帧槽同步, 引擎不为 UI 新增逐帧全设备等待. 本次只使用默认字体和少量控件, 未测量 UI 的 CPU/GPU 开销.

EditorUI 借用的窗口和设备必须存活到它关闭之后. `EditorUI::Shutdown` 先等待设备完成 GPU 使用, 再释放 Vulkan UI renderer, 恢复 GLFW 回调并关闭平台 backend, 最后销毁 ImGui context. 随后 Application 关闭模型资源, swapchain 和 device. EditorApplication 按 Window, Application, EditorUI 的顺序构造局部对象, 因而异常退出时也按相反依赖顺序清理. 关闭等待只发生在 UI 释放阶段, 不增加逐帧 GPU 等待; 等待失败后继续既有的不抛异常清理.

Application 的设备和 swapchain getter 返回借用引用, 仅在初始化成功到 Shutdown 之间使用; 扩展资源必须先于设备关闭释放. 回调抛出的异常会终止本次运行并传播到应用边界, 不能捕获后继续 Tick, 因为成功取图后已经重置本帧 fence, 而失败帧不会提交信号.

ImGui Vulkan backend 的 `CheckVkResultFn` 遵循 [官方示例](https://github.com/ocornut/imgui/blob/v1.92.8/examples/example_glfw_vulkan/main.cpp) 的处理方式: `VK_SUCCESS` 直接返回, 正的状态码输出诊断后返回, 负的错误码输出 stderr 并刷新后调用 `std::abort`, 立即终止进程. 回调声明为 `noexcept`, 使用 C 标准 I/O, 不调用会抛异常的 `Log::Fatal`. 官方后端不保证错误回调抛异常后的资源状态, 因此不跨越后端展开栈, 也不在负结果后继续执行.

进程终止不会执行引擎析构, GPU 等待或常规关闭清理. 这是 ImGui 后端发生 Vulkan 错误时的明确故障策略; 其他引擎 Vulkan 调用仍按原有约定抛至应用边界, 并尽力完成清理. GLFW 和 Vulkan 驱动回调仍不向外抛出异常.

## 验证

CPU 矩阵回归检查 0 / 90 / 180 / 360 度, 45 度固定参考值, 超过一圈和负角度, 并拒绝非有限角度与零 extent; Application 未初始化时不执行回调, 且拒绝借用设备和 swapchain. GPU 回归在最终无深度合成 pass 中叠加面板, 覆盖空 UI 帧, 超过两帧的缓冲复用, 零尺寸跳帧, 窗口缩放, 重复初始化拒绝, 重复关闭和重新初始化, 并在活动 pass 内检查 UI 绘制后的 GAL 绑定失效, 以及错误颜色附件的拒绝路径. Develop 同时启用 Vulkan validation 与同步检查.

Application 集成回归在原有 GPU 测试资源, swapchain 和设备全部释放后复用同一窗口, 避免同时为窗口创建两个未退役的 swapchain. 测试先在无 ImGui context 时独立绘制, 再由 EditorUI 接入, 检查两种回调的时序, 跳帧与异常退出的关闭顺序.

面板回归调用实际的 `EditorUI::DrawModelPanel` 检查几何生成. 测试检查绘制数据与 GPU 提交, 不比较屏幕像素, 不模拟鼠标拖动, 也不注入设备丢失. 滑块和真实最小化恢复需启动 `SnowyArkEditor` 交互验证. 构建与测试命令见 [构建与运行](../Building.md#编译与测试).
