# 编辑器架构

本文面向引擎与工具开发者, 说明编辑器 UI 模块的依赖隔离设计, 状态所有权, 离屏视口纹理绑定, ImGui Vulkan 适配以及 sRGB 线性化机制. 面向使用者的面板操作与快捷键见 [编辑器使用指南](../getting-started/editor-guide.md).

## 依赖隔离与模块边界

编辑器 UI 与其平台/图形后端适配独立编译为静态库 `SnowyArkEditorUI`, 源码跨三个目录但严格私有化外部 UI 依赖:

| 目录 (`Engine/Source/`) | 职责 |
| --- | --- |
| `Editor/UI/` | [`EditorUI`](../../Source/Editor/UI/EditorUI.h), [`SceneEditor`](../../Source/Editor/UI/SceneEditor.h), [`SceneViewport`](../../Source/Editor/UI/SceneViewport.h), [`EditorCamera`](../../Source/Editor/UI/EditorCamera.h), [`EditorConsole`](../../Source/Editor/UI/EditorConsole.h) |
| `Runtime/Platform/Windows/UI/` | `WindowUI` 的 GLFW 平台适配, 在平台实现内串联 GLFW 输入回调 |
| `Runtime/GAL/Vulkan/UI/` | `GALUIRenderer` 的 Vulkan 适配 (`VulkanUIRenderer`), 封装官方 ImGui Vulkan backend |

- **Runtime 零 UI 依赖**: `SnowyArk` 运行时静态库排除上述 `UI/` 目录, 不链接 ImGui 或 ImGuizmo.
- **句柄封装**: `WindowUI` 与 `VulkanUIRenderer` 通过局部友元访问原生窗口与 Vulkan 设备状态, 不向 `Editor` 上层暴露 GLFW / Vulkan 原生句柄.
- **无通用反射框架**: `SceneEditor` 直接通过公开 `Entity` / `Scene` / `Transform` 接口读写场景数据, 不引入通用属性反射或面板注册表.

## 状态管理与场景编辑安全

- **单选与有效性校验**: `SceneEditor` 仅保存单选 `Entity` 句柄以及名称/欧拉角编辑缓存, 不跨帧缓存组件指针或 `std::string_view`. 每帧绘制前校验归属, 代际与销毁状态; 销毁或清空场景前由调用方调用 `ClearSelection()`.
- **延迟结构提交**: Hierarchy 的右键新建, 删除子树与拖拽 `KeepWorld` 重挂均在遍历当前树结构结束后执行, 避免迭代期间修改层级列表. 控件 ID 使用实体句柄区分, 实体名称中的 `##` 按普通文字渲染.
- **编辑发生时机**: `EditorApplication` 在推进 `Time` 后, 调用 `Application::Tick` 之前执行 `SceneEditor::Draw`, 确保所有 Inspector 与 Gizmo 修改在当帧 `World::Update()` 与渲染提取前生效.
- **日志快照复用**: `EditorConsole` 持有一个修订号与本地日志拷贝; 仅在 `Log::CopyHistory` 检测到修订号变化时复制有界历史 (1024 条), `Copy` 按钮仅在点击时拼接筛选文本, 避免每帧字符串分配.
- **布局持久化**: `SceneEditor::LoadLayout` / `SaveLayout` 将停靠布局与面板显隐写入可执行文件旁 `Saved/EditorLayout.ini` (ImGui 请求保存及正常退出时落盘, 失败记录 warning).

## 离屏视口纹理绑定

Scene 视口内容区按 `DisplayFramebufferScale` 换算为 framebuffer 像素矩形返回给 `Application::Tick`:

1. `EditorUI` 持有稳定的 `ImTextureData` 引用供 `SceneEditor` 绘制 ImGui `Image`.
2. `RenderPipeline` 在当前帧槽完成离屏模型 pass 并将颜色图转为 `ShaderRead` 后, 调用 `sceneOutput` 回调通知 `EditorUI::UpdateSceneTexture(texture, slot)`.
3. `VulkanUIRenderer` 按帧槽首次分配 descriptor, 后续同槽更新复用; ImGui 在最终 swapchain pass 实际渲染绘制数据时才解析当前帧槽的纹理 ID.
4. 当 Scene 面板尺寸变化时, 仅在轮转到各帧槽且该槽 fence 已完成后逐槽重建离屏附件与 descriptor, 不引入额外全设备 `WaitIdle`.

## ImGui Vulkan 适配与渲染集成

### 帧槽对齐与绑定失效

- ImGui Vulkan backend 的 `ImageCount` 对齐引擎在途帧槽数 (`GALDevice::GetFrameCount()`), 而非 swapchain 图像数. 每个成功帧最多调用一次 `GALUIRenderer::Render`, 由当前帧槽 fence 保障 ImGui 内部顶点/索引缓冲在下次轮转前已完成 GPU 使用.
- UI 绘制位于最终无深度附件的 swapchain color-only pass, 颜色格式必须与 swapchain 匹配. `Render` 完成后使 GAL 命令缓冲的管线/资源绑定缓存失效, 后续若有 GAL 绘制须重新绑定.
- 窗口尺寸变化不要求重建 UI backend; 字体首次使用或字形扩容及几何缓冲扩容时, 官方 backend 内部可能触发队列等待, 常规稳态帧无额外设备等待.
- `EditorUI::Shutdown` 在释放 ImGui Vulkan backend 前等待 GPU 空闲, 再恢复 GLFW 回调并销毁 ImGui context.

### sRGB 颜色线性化

ImGui 默认调色板与顶点色数据均为 sRGB 数值, 直接写入 `R8G8B8A8Srgb` swapchain 附件会被硬件再次施加 sRGB 编码导致界面发白过亮.

为此, `VulkanUIRenderer` 通过官方 backend 的 `CustomShaderFragCreateInfo` 注入自定义 fragment shader [`ImGui.slang`](../../Assets/Shaders/Passes/ImGui.slang) (`main` 入口):

- Shader 使用标准 sRGB 分段传递函数将顶点色 RGB 解码为线性空间, 再与采样纹理相乘后交由 sRGB 附件混合与硬件编码; Alpha 通道与纹理采样值保持原样不重复解码.
- `VulkanUIRenderer` 内部以成员 `ShaderLibrary` 持有 `ImGui.spv` 字节码直至 backend 关闭, 满足官方接口对 SPIR-V 内存的借用期限要求.
