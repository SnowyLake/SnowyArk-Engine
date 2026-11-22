# 应用与帧生命周期

本文说明全局游戏时间 (`Time`), 编辑器主循环, [`Application::Tick`](../../Source/Runtime/Application/Application.h) 的逐帧执行顺序, 日志与故障语义, 以及应用关闭顺序.

## 全局游戏时间 (`Time`)

[`Time`](../../Source/Runtime/Core/Time.h) 通过私有静态状态维护主线程单 `World` 的时间快照: `GetDeltaTime()` 返回本帧模拟步长 (`float`, 秒), `GetTime()` 返回累计游戏时间 (`double`, 秒). 读取接口仅返回缓存值, 不采样系统时钟.

- **驱动边界**: `Initialize`, `Update` 与 `Advance` 仅允许由外层主循环或测试驱动在模拟阶段外调用, 禁止在 `System`, 脚本或其他帧回调中调用. `Application::Tick` 与 `World::Update` 只消费当前快照, 同一次更新的所有阶段读到完全一致的时间值.
- **初始化与重置**: 成功构造 `World` 时自动调用 `Time::Initialize()` 清零时间并刷新 `steady_clock` 基准 (创建第二个 `World` 被拒绝时不改时间). 关闭与析构保留最后时间值, 下一次成功创建 `World` 时重新清零.
- **暂停与首帧加载**: 编辑器加载完初始场景, 进入主循环前调用 `Time::Update(true)`, 将步长设为 `0` 并刷新计时基准, 避免把资源加载耗时计入首帧. 窗口最小化或不可绘制时同样传入 `paused = true`, 保证恢复后的首帧不会产生时间跳变; 零步长仍照常执行 `World::Update` 与生命周期处理.
- **测试推进**: 脱离窗口的测试调用 `Time::Advance(seconds)` 传入有限且非负步长 (含 `0`), 并刷新实时基准; 非法输入抛异常且不改变时间状态. 每次更新前由驱动二选一调用 `Update` 或 `Advance`, 不混用.

当前尚未实现时间缩放, 固定时间步调度或多 `World` 独立时钟.

## 主循环与 `Application::Tick`

编辑器主循环位于 [`EditorApplication.cpp`](../../Source/Editor/EditorApplication.cpp). 窗口可绘制时调用 `Window::PumpEvents()`, framebuffer 为零尺寸时调用 `Window::WaitEvents()` 避免空转. 每轮事件处理完成后推进一次 `Time`, 接着构建编辑器 UI 并将属性编辑写回 `Scene`, 最后调用 `Application::Tick`.

```mermaid
flowchart LR
    A["1. World::Update()<br/>结构提交 · 脚本/系统 · 清理 · Transform 刷新"] --> B["2. 尺寸检查与 BeginFrame<br/>等待当前帧槽 fence · acquire 图像"]
    B -->|"不可绘制或跳帧"| Z["直接返回 (Scene 更新已生效)"]
    B -->|"成功取得帧槽"| C["3. 离屏场景 Pass<br/>按需创建/重建本槽附件 · 提取矩阵并绘制模型"]
    C --> D["4. 最终 SwapChain Pass<br/>交付离屏纹理给 UI 或直接合成 · 执行 drawOverlay"]
    D --> E["5. EndFrame<br/>转 Present · 提交并 FIFO 呈现"]
```

关键执行契约:

- **模拟与渲染解耦**: `World::Update()` 始终先于窗口尺寸检查和 `BeginFrame` 执行; 即使本帧因最小化或 swapchain `OutOfDate` 跳过渲染, 已完成的场景与 UI 编辑仍然生效.
- **`sceneViewport` 与 `RenderView`**: `sceneViewport` 单位为 framebuffer 像素. 未指定时覆盖整个 swapchain; 显式空矩形跳过场景绘制与附件更新, 但仍推进 `World`, 清屏并绘制 UI. `RenderView` 可注入视图与投影矩阵, 缺省时使用默认固定相机.
- **回调与资源借用期**: `drawOverlay` 与 `sceneOutput` 仅在成功帧内同步调用且不保留. 回调中的 `GALCommandBuffer` 与当前槽离屏颜色纹理均为借用资源, 禁止跨帧或在 swapchain 重建/关闭后保存.
- **异常无回滚**: `Tick` 抛出异常后不可捕获并继续调用, 须进入清理流程 (当前无失败帧回滚机制). SwapChain 呈现策略与帧槽生命周期见 [GAL 帧槽与生命周期](../graphics/graphics-abstraction-layer.md#帧槽与生命周期).

## 日志与故障处理

### 日志输出与历史缓存

公开入口为 [`Core/Log.h`](../../Source/Runtime/Core/Log.h), 使用 C++20 `std::format` 与私有依赖 spdlog 同步输出:

- `Info` 写 stdout, `Warning` / `Error` 写 stderr, 每条立即刷新; Windows 同步写入调试器输出 (当前无日志文件或后台日志线程).
- 内部以互斥锁维护最近 `1024` 条带单调修订号的消息环形历史 (满后淘汰最早条目). `CopyHistory` 在修订号变化时复制快照 (调用方初始修订号为 `0`), `ClearHistory` 清空所有读者共享的历史. Console 仅展示经 `Log` 写入的消息, 不截获第三方直接写入标准流的内容.

### 故障语义与 ABI 边界

- **可恢复 vs 致命错误**: 跳帧, 窗口零尺寸, swapchain 重建, 不可逆父矩阵等正常可恢复状态通过返回值表达; 契约违背与不可恢复的 GPU 故障通过 `Log::Fatal` (写日志并抛 `std::runtime_error`) 向应用边界传播.
- **无异常关闭等待**: 关闭路径使用 [`CleanupWait::TryWait`](../../Source/Runtime/GAL/CleanupWait.h) 尽力记录等待失败并继续释放剩余资源, 防止异常逃出析构函数.
- **外部 C/ABI 回调**: GLFW 与 Vulkan 回调禁止异常越过 ABI 边界. 官方 ImGui Vulkan backend 错误回调遇到正状态码记录后返回, 遇到负 `VkResult` 写 stderr 后调用 `abort` (该路径不执行常规 C++ 析构).

## 关闭顺序

正常退出或异常退出须严格满足 CPU 所有权顺序与 GPU 执行完成条件 (C++ 析构顺序不能代替 fence / `WaitIdle` 同步):

1. 保存编辑器布局并调用 `EditorUI::Shutdown()` (先等待 GPU, 再释放 ImGui Vulkan/GLFW 适配与 context).
2. `Application::Shutdown()` 通过 `CleanupWait::TryWait` 等待设备空闲.
3. 调用 `World::Shutdown()` 并销毁 `World` (依次执行脚本与用户系统 `OnDestroy` 并清空 `Scene`).
4. 释放 `RenderPipeline`, `GALSwapChain` 与 `GALDevice`.
5. 关闭原生 `Window`.

`Application::Shutdown()` 会忽略关闭回调中的递归调用; 外层调用者必须保证不在 `Tick` 回调或 `World::Update` 进行中销毁 `Application`. 关闭后通过 `GetWorld()` 取得的 `World`, `Scene` 与 `Entity` 均失效; 重新 `Initialize()` 会建立全新 `World` 与空 `Scene`.
