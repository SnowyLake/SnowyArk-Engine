# ADR-0004: GAL 后端严格隔离, 固定 FIFO 呈现与无回读探针测试边界

- **状态**: Accepted
- **影响范围**: `Engine/Source/Runtime/GAL/`, `Engine/Source/Runtime/Rendering/`, `Engine/Source/Editor/UI/`, `Engine/Tests/GAL/Vulkan/`

## 背景

引擎目标支持跨平台多图形后端 (当前仅实现 Vulkan 1.4), 同时需要在早期阶段保持清晰的同步模型, 可靠的自动化 GPU 回归能力以及克制的工程复杂度.

## 决策

1. **后端与 UI 严格隔离**:
   - 所有 Vulkan 类型, 格式转换与原生句柄隔离在 `Runtime/GAL/Vulkan/`, 仅 `GALDevice.cpp` 作为工厂选择边界; `Rendering` 禁止 include 任何 Vulkan 头文件.
   - ImGui / ImGuizmo 依赖及其 GLFW / Vulkan 适配私有隔离在 `SnowyArkEditorUI`, Runtime 核心库零 UI 依赖.
2. **SwapChain 固定使用 FIFO 呈现**: 固定采用 Vulkan 必选的 `FIFO` 模式, 以显示刷新节奏约束提交, 避免无帧率限制的 `Mailbox` 循环持续空转提交并引发卡顿或高负载.
3. **显式同步与按需简约实现**:
   - 资源跨 pass 访问必须显式调用 `TransitionTexture`, GPU 资源销毁同时满足 CPU 存活顺序与 GPU 完成条件 (不把 `WaitIdle` 当常规帧同步).
   - 当前采用每资源独立分配, 不可变 `GALResourceSet` 与同步初始化上传; 在实际批量渲染需求出现前, 不提前引入延迟销毁队列, 异步传输线程或 RenderGraph 等复杂抽象层.
4. **GPU 回归探针隔离在后端测试目录**: 通过 `Engine/Tests/GAL/Vulkan/` 内部的 Vulkan occlusion query 与自定义 `ColorProbe.slang` 验证深度, 剔除, 离屏采样, 场景渲染与 ImGui sRGB 线性化, **禁止为测试便利向公开 GAL 添加回读或查询接口**.

## 权衡与后果

- **收益**: 上层渲染与编辑器代码完全不感知 Vulkan 细节, 为后续接入 DX12/Metal 保留干净契约; 公开 GAL 接口紧凑稳定; GPU 回归在无完整像素回读管线的情况下依然能严格验证渲染结果.
- **代价**: FIFO 可能增加排队呈现延迟且当前无呈现模式配置; 同步上传与单资源独立分配不适合大规模动态流式资产场景 (未来扩展时需协同设计分配器, 异步上传与延迟回收); 颜色/遮挡探针采样离屏目标而非最终 swapchain 像素, 最终画面质量仍需运行编辑器目视复核.
