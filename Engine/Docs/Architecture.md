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

`Application` 拥有 `World`, 由 World 管理唯一的 EnTT `Scene`, 推进脚本和系统, 再由 `RenderPipeline` 根据 `Entity` 的 `Transform` 绘制多个对象. 每个 Entity 默认拥有不可移除的 Transform. Scene 同步维护父子层级, 脚本世界查询即时正确, TransformSystem 在帧末按父先子后顺序批量更新. 局部与世界欧拉角 API 使用角度制和 Unity 的 Z → X → Y 顺序, Inspector 使用每个 Transform 的显示提示保持连续编辑. 变换与重挂契约见 [Transform](Transform.md). `Time` 集中管理全局游戏时间, 系统和脚本通过静态方法读取当前步长与累计时间. `Transform`, `MeshRenderer` 和 `ScriptComponent` 共享 `Component` 基类及实体归属接口; metadata 内嵌于各自实例, 组件复制处理 Info 外的数据, 复制构造重置身份而复制赋值保留目标身份. 实体名称通过 `Entity::GetName` / `SetName` 访问, 与生命周期状态一同保存在 Scene 内部的 `EntityInfo` 中; Tag 和 LayerMask 仅预留存储, 尚未接入使用接口或筛选行为.

编辑器提供可停靠的 Hierarchy, Scene, Inspector 和 Console 面板, 支持相机导航和 Transform Gizmo. 可以新建, 选择和删除实体, 即时编辑名称, Active 和 Transform, 通过 Hierarchy 创建子实体和拖放重挂, 添加或移除 MeshRenderer. 示例显示三个共享 Viking room 资源的对象: 中间的 Parent room 为父节点, Left child 和 Right child 为子节点. 选中父节点并修改它的变换, 可观察两个子节点随动; 单独修改子节点只影响自身. `World` 与 `Scene` 只处理 CPU 数据, 可以脱离应用独立运行. 多场景, 场景持久化, Undo, 通用反射, 多资产与材质系统和 RenderGraph 尚未实现. 对象契约见 [场景与对象模型](ObjectModel.md), 后端范围与资源契约见 [GAL](GAL.md).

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
| `Core` | 日志, 全局游戏时间, 可执行文件路径和 [Math 共享数学接口](Math.md) |
| `Platform` | 窗口, 事件和原生窗口信息; Windows 实现使用 GLFW |
| `Application` | 拥有唯一 `World` 和渲染子系统, 组织模拟, 帧推进和关闭 |
| `World` | `World` 运行时调度与关闭, `System` 契约, `Scene` 实体与组件存储, `Entity` 属性接口与内部 `EntityInfo`, `Component` 与内嵌 `ComponentInfo` 元数据, 结构修改提交 |
| `Scripting` | `ScriptComponent` 行为契约与 `ScriptComponentInfo` 运行状态, `ScriptContainer` 实例存储与 `ScriptSystem` 生命周期执行 |
| `Transform` | `Transform` 局部与世界变换, `TransformSystem` 失效传播与父先子后的缓存更新 |
| `GAL` | 后端无关的资源与命令接口, 不抛异常的 GPU 关闭等待; `GAL/Vulkan` 实现 Vulkan 资源和同步 |
| `Rendering` | `MeshRenderer` 渲染组件, `RenderPipeline` 场景提取与模型/合成 pass, `RenderTransforms` Uniform 数据 |
| `Shader`, `Texture`, `Mesh` | SPIR-V 加载, RGBA8 解码和 CPU 网格导入, 见 [资产约定](Assets.md) |

`GAL/Vulkan/UI/` 和 `Platform/Windows/UI/` 不编入 Runtime 核心库, 而与 `Editor/UI/` 一同编入 `SnowyArkEditorUI`. Shader 由 CMake 调用 vcpkg 提供的 `slangc` 构建; 当前没有独立离线编译器程序.

## 应用与帧流程

[`Time`](../Source/Runtime/Core/Time.h) 使用私有静态状态保存游戏时间, `GetDeltaTime()` 返回本次模拟步长 (`float`), `GetTime()` 返回累计游戏时间 (`double`), 单位均为秒. 读取只返回缓存值, 不采样时钟. 所有访问限定在主线程; `Initialize`, `Update` 和 `Advance` 是主循环及测试驱动入口, 不在系统, 脚本或其他帧回调内调用. `Application::Tick` 和 `World::Update` 消费当前时间, 不自行推进, 同次更新的所有阶段读取同一份时间状态.

`Time::Initialize()` 清零步长和累计时间, 并重置 `steady_clock` 基准. 成功创建 World 时自动初始化; 拒绝创建第二个 World 时不改变时间. 关闭和析构保留最后的时间值, 下一次成功创建 World 时重新清零. 首次推进前的系统注册回调读到零; 帧内的结构提交, 脚本初始化及更新回调读到当前步长. 编辑器在加载结束, 进入主循环前调用 `Time::Update(true)`, 将步长设为 0 并刷新计时基准, 保留累计时间, 不将加载耗时计入首帧.

主循环位于 [EditorApplication.cpp](../Source/Editor/EditorApplication.cpp). 可绘制时处理窗口事件; framebuffer 为零时调用 `Window::WaitEvents`, 避免空转. 每轮处理事件后, 通过 `Time::Update(paused)` 采样一次时钟. 窗口在处理事件前或处理后不可绘制时, `paused` 为 true: 步长为 0, 累计时间不增加, 但仍刷新计时基准. 因此最小化等待及恢复后的首帧不会推进游戏时间. 零步长仍执行 World 更新和生命周期处理. `Tick` 本身不等待窗口事件, 但可能等待 GPU fence 或 swapchain acquire.

脱离窗口的测试在创建 World 后调用 `Time::Advance(seconds)`, 再调用 `World::Update()`. `Advance` 接受有限且非负的步长, 包括 0, 并刷新实时计时基准; 非法输入抛出异常且不改变时间状态. 每次模拟更新前由驱动选择一次 `Update` 或 `Advance`, 不同时调用两者. 当前没有时间缩放, 固定步长调度或多 World 独立时钟.

[`Application::Initialize`](../Source/Runtime/Application/Application.h) 创建含一个空 `Scene` 的 `World`; 调用方通过 `GetWorld()` 注册系统, 通过 `GetWorld().GetScene()` 建立实体和脚本. Editor 在推进 Time 后, 调用 `Tick` 前构建 UI, 将属性修改写回选中的实体, 并取得 Scene 内容区矩形与相机矩阵. 每次 `Tick` 按以下顺序执行:

1. `World::Update()` 执行脚本和系统, 完成本批删除清理后由 TransformSystem 刷新存活层级; 关闭请求及回调内数据有效期见 [系统调度](ObjectModel.md#系统调度).
2. 处理窗口尺寸并调用 `BeginFrame`, 等待当前帧槽和 acquire 图像. 不可绘制或无可用帧时到此返回, 已完成的场景更新仍有效.
3. 按 Scene 区域的宽高更新当前槽附件, 提取本帧可渲染对象并更新每对象 `Uniform`, 将模型绘制到局部原点的离屏颜色/深度附件. 没有 Scene 输出回调时先将 `sceneViewport` 裁剪到 swapchain 范围.
4. 场景区域非空时将颜色图转换为采样状态. 有 Scene 输出回调时交出当前槽纹理; 否则在 swapchain 的 color-only pass 中按裁剪后的 viewport/scissor 合成. 最后执行 `drawOverlay`.
5. `Store` 颜色, 转换为 `Present`, `EndFrame` 提交并呈现.

`sceneViewport` 使用 framebuffer 像素, 未指定时覆盖整个窗口; 显式空矩形只跳过场景绘制与附件更新, 仍推进 World, 清屏并绘制可用的 UI. `RenderView` 可注入视图与投影矩阵, 未指定时使用默认相机. `drawOverlay` 和 Scene 输出回调只在成功帧调用, 仅在本次 Tick 内借用, 不保存; 输出纹理是当前帧槽的借用资源, 不能跨帧或重建后保存. 调用方在 Tick 前处理输入与编辑操作, 不依赖成功 acquire; Runtime 无回调时也能更新和绘制 `Scene`. Tick 抛出异常后须结束运行并清理, 不可捕获后继续 Tick; 当前没有失败帧回滚机制. swapchain 使用 FIFO 呈现, 以显示刷新节奏约束提交; 呈现取舍, 帧槽和 swapchain 图像的有效期见 [帧与生命周期](GAL.md#帧与生命周期).

`RenderPipeline` 初始化时只建立帧槽记录, 当前槽首次绘制非空 Scene 或尺寸变化时才创建颜色和深度附件. 直接合成路径首次使用该槽时创建合成资源集并复用, Scene 输出路径不创建该资源集; 合成管线和采样器仍在初始化时建立, 供直接合成使用. 附件重建在当前槽完成后进行, 不增加常规 GPU 等待.

正常和异常退出先关闭 UI, 再由 `Application` 等待 GPU, 关闭 `World` 的脚本和系统, 释放渲染资源与设备, 最后关闭窗口. `GetWorld` 返回的 `World`, 其 `Scene` 和其中的 `Entity` 在 `Application::Shutdown` 后不能继续访问; 重新 `Initialize` 会建立新 `World` 和空 `Scene`. 资源必须同时满足 CPU 所有权与 GPU 完成条件; C++ 析构顺序不能代替同步.

`Application::Shutdown` 忽略关闭回调中的递归调用, 避免提前释放正在清理的 `World`. 完整应用关闭应由外层执行, 不能在 `Tick` 回调或 `World` 更新过程中销毁其拥有者; UI 等借用设备的扩展也须先关闭.

## 编辑器 UI

`EditorUI` 持有单个 ImGui context, 平台适配和 `GALUIRenderer`, 负责开始和结束 UI 帧. [`SceneEditor`](../Source/Editor/UI/SceneEditor.h) 保存单选状态及名称和 Euler 输入缓存, 绘制菜单和面板, 通过现有实体接口写回属性; 它持有的 [`EditorConsole`](../Source/Editor/UI/EditorConsole.h) 显示日志. 当前不使用通用反射或面板注册框架. `EditorApplication` 持有 SceneEditor 并组织帧调用, 示例不挂载自动旋转脚本.

默认布局将 Hierarchy 放在左侧, Inspector 放在右侧, Scene 和 Console 分别放在中央上方和下方. 四个面板可以拖动停靠, 分离, 合并为标签页或关闭; `Window` 菜单可重新显示面板, `Save Layout` 保存布局, `Reset Layout` 恢复默认布局并显示全部面板. 布局和面板显隐保存在可执行文件旁的 `Saved/EditorLayout.ini`, 启动时读取, ImGui 请求保存时及正常退出时写入; 保存失败会记录 warning. 当前只使用一个原生窗口, 未启用多原生窗口 viewport. 界面保留 ImGui 默认深色主题和紧凑控件间距, XYZ 轴按钮分别使用红, 绿, 蓝色.

Scene 内容区按 `DisplayFramebufferScale` 换算为 framebuffer 像素, 离屏图像作为 ImGui `Image` 显示. `EditorUI` 持有稳定的 `ImTextureData` 引用, `RenderPipeline` 将当前槽颜色图转为 `ShaderRead` 后回调绑定纹理, ImGui 绘制时才解析纹理 ID. Vulkan UI 适配按帧槽首次分配 descriptor, 之后更新并复用; 面板尺寸变化可能逐帧槽重建附件, 仍依赖当前槽 fence, 不增加常规 GPU 等待.

顶部菜单为 File, Edit, Window 和 Help. File / Exit 经编辑器主循环正常关闭, Edit / Deselect 清空选择. 新建, 打开, 保存场景和 Undo / Redo 尚未实现, 菜单项保持禁用. Help 显示引擎名称.

Scene 工具栏及快捷键 `Q` / `W` / `E` / `R` 分别选择无 Gizmo, 移动, 旋转和缩放. 快捷键要求 Scene 获得键盘焦点, 且没有文本输入, 活动控件, 弹窗或其他修饰键占用. 选中实体后, Gizmo 使用世界四元数定义的旋转基; 按住 Ctrl 吸附, 平移步长为 0.5 场景单位, 旋转步长为 45 度, 缩放步长为相对拖拽起点的 0.5 倍率, 不按绝对 scale 数值吸附. 平移和旋转通过世界接口写回对应分量, 缩放编辑局部数值并保留零或负缩放; 旋转写回归一化四元数. 缩放保留各轴符号, 任一轴为零时暂时禁用缩放 Gizmo, Scene 提示先在 Inspector 修正.

在 Scene 图像上按住 Alt + 鼠标左键环绕, 鼠标中键平移, Alt + 鼠标右键或滚轮缩放. 手势开始后可拖出视口并持续至释放; 失焦或隐藏 Scene 会取消手势. 编辑器相机采用右手系和 Z 轴向上, 不改变场景实体的 Transform. 场景拾取和运行时相机组件尚未实现.

Hierarchy 按父子关系显示树, 隐藏已请求销毁的实体. 单击选择, 单击空白处清空选择. 空白处右键 Create Empty Entity 创建带默认 Transform 的根实体, 节点菜单 Create Child 创建子实体. 拖到节点上以 KeepWorld 重挂, 拖到空白处成为根; 无法保留世界变换时保持原状态并记录 warning. 所有层级操作在遍历结束后提交. Delete Entity 请求销毁整棵子树, pending 选择立即清空, 随后的 World 更新完成清理. 空名称显示为 `(Unnamed)`, 层级 inactive 名称弱化显示, 自身 Active 仍可编辑. 选择只保存 Entity, 每帧校验归属、代际和销毁状态; 不跨帧保存组件指针或名称 view. 控件 ID 使用实体句柄, 名称中的 `##` 按普通文字显示.

Inspector 的名称输入使用动态字符串并即时调用 `SetName`, 允许空名, 重名和长名称; 复选框即时调用 `SetActive`. Transform 始终显示局部 Position, Rotation 和 Scale, 每行左侧为对齐的属性名, 右侧三个轴控件等宽排列. 每个控件由 XYZ 按钮和紧贴其右侧的数值框组成, 数值可拖动或 Ctrl+单击键入, 默认显示两位小数. 点击轴按钮将该分量复位, Position / Rotation 为 0, Scale 为 1. 窄栏无法容纳三个轴控件时, XYZ 在属性右侧纵向排列. 数值编辑或轴复位后通过 Transform setter 写回并自动标脏, 拒绝 NaN / Inf, 允许零缩放和负缩放. 编辑发生在 `World::Update` 前, 后续读取矩阵时即可取得修改后的结果.

Add Component 仅列出缺少的 MeshRenderer, 已有时显示不可操作的提示. MeshRenderer 标题右侧的 `...` 菜单提供 Remove Component, 展开和折叠状态均可使用. Transform 固定存在, 不提供添加或移除入口. MeshRenderer 显示内置 Viking room 模型, 没有资源选择字段; active 层级中带 MeshRenderer 的实体参与绘制.

Console 显示引擎日志历史, 包括启动日志和对象选择记录. Clear 清空历史, Copy 复制当前筛选后的消息, Filter 按大小写敏感的子串匹配, Options 中可切换 Auto-scroll. 自动滚动只在原先位于底部且有新日志时跟随; 向上翻阅时保留位置. 日志无变化时复用快照, 有变化时复制有界历史; 复制文本只在点击 Copy 时拼接. 轴控件布局参考 [Hazel 的 DrawVec3Control](https://github.com/TheCherno/Hazel/blob/1feb70572fa87fa1c4ba784a2cfeada5b4a500db/Hazelnut/src/Panels/SceneHierarchyPanel.cpp), 对象和组件菜单从同文件适配, 来源与修改说明见 [Hazel 声明](../ThirdParty/Hazel/NOTICE.txt). Console 交互参考 [Dear ImGui 示例](https://github.com/ocornut/imgui/blob/v1.92.8/imgui_demo.cpp), 实现使用本项目的数据与控件接口.

Rotation 显示局部欧拉角, 使用角度制和 Unity 的 Z → X → Y 顺序, 内部仍保存归一化四元数. 控件空闲时同步 Transform 的 Euler hint, 切换选择后保留各对象的多圈输入, 外部旋转变化时选择接近历史显示的等价角度. 具体契约与奇异点限制见 [欧拉角与连续显示](Transform.md#欧拉角与连续显示); 坐标仍采用 [右手系和 Z 轴向上](Assets.md#顶点与矩阵).

属性修改仅保留在当前内存场景, 关闭程序后不保存. 使用 ImGui 默认字体, 未配置完整中文字符集.

`WindowUI` 在平台实现内安装并串联 GLFW 输入回调; `GALUIRenderer` 在 Vulkan 实现内调用官方 ImGui backend. 适配通过局部友元访问后端状态, 不向 Editor 暴露 GLFW/Vulkan 句柄. UI Render 位于最终无深度的 swapchain pass, 完成后使 GAL 绑定缓存失效; 后续 GAL draw 必须重新绑定管线, 资源和几何.

ImGui 默认调色板和绘制数据保留 sRGB 色值. Vulkan UI 适配通过官方 backend 的 fragment shader 接口, 在输出前将顶点 RGB 解码为线性值, 再交给 sRGB 附件混合和编码, 避免界面被额外提亮. Alpha 保持原值, 纹理采样不重复解码; 入口, binding 和 SPIR-V 有效期见 [Shader](Assets.md#shader).

ImGui backend 的 `ImageCount` 对应引擎在途帧槽数, 不等于 swapchain 图像数. 每个成功提交的帧最多调用一次 UI Render, 帧槽 fence 保证其几何缓冲再次轮转前已完成使用. 窗口尺寸变化不要求重建 UI backend, 但颜色格式必须匹配且不得附加深度目标.

字体首次使用或增加字形时, 官方 backend 可能分配纹理并等待图形队列; 几何缓冲首次使用或扩容时也会分配. 引擎不额外增加逐帧设备等待. `EditorUI::Shutdown` 在释放 backend 前等待 GPU, 然后恢复平台回调并销毁 context.

## 日志与故障处理

公开入口为 [Core/Log.h](../Source/Runtime/Core/Log.h). C++20 `std::format` 负责格式化, spdlog 作为私有依赖同步输出: `Info` 写 stdout, `Warning` / `Error` 写 stderr, 每条立即刷新; Windows 同时写调试器输出. 当前没有日志文件或后台日志线程.

日志入口同时保留最近 1024 条拥有文本和级别的消息, 满后淘汰最早条目. `CopyHistory` 在修订号变化时复制快照, 调用方的初始修订号为 0; `ClearHistory` 清空所有读者共享的历史. 追加, 读取和清空通过同一互斥锁同步, 日志线程不调用 ImGui, 也不持有 UI 对象. Console 只显示通过 `Log` 写入的消息, 不截获第三方直接写入 stdout / stderr 的内容.

`Log::Fatal` 记录错误后抛出 `std::runtime_error`. 可恢复的跳帧, 重建和初始化拒绝按现有接口返回值处理; GPU 等异常向应用边界传播. 关闭路径使用 [CleanupWait::TryWait](../Source/Runtime/GAL/CleanupWait.h) 尽力记录等待失败, 继续释放资源, 不让异常逃出析构.

GLFW/Vulkan 回调不允许异常越过 ABI 边界. ImGui 官方 Vulkan backend 的错误回调对正状态码记录后返回, 对负结果写 stderr 后 `abort`; 它不保证抛异常后的内部资源状态. 此路径不会执行常规析构, 与引擎自身的异常清理策略不同.

## 依赖规则

- `Core` 不依赖其他引擎模块; `Texture` 中的 `ImageData` 与 `Mesh` 中的 `MeshData` 只拥有 CPU 数据, 不依赖 GAL.
- `Math` 位于 Core, 使用 GLM 和同模块的错误报告, 不依赖 World, Transform 或 Editor. Time 和其他模块统一调用 `Math::IsFinite` 检查标量及复合值. Transform 自身维护局部与世界状态、层级和显示提示. 接口范围见 [数学接口与 GLM](Math.md).
- `World`, `Scripting` 和 `Transform` 共同实现 CPU 对象运行机制, 使用 Core, EnTT 和 GLM, 不依赖 `Application`, GAL 或 Editor. `World` 调度脚本、用户系统和帧末 TransformSystem, Transform 查询也可即时更新缓存; 脚本通过 `Entity` / `Scene` 访问对象; 目录拆分不表示三者是独立编译模块. 暂停策略由外层主循环决定, 不以 `BeginFrame` 成功为前提.
- `Rendering` 中的 `RenderPipeline` 从 `Scene` 查询 `MeshRenderer` 与 `Transform`, 只通过 GAL 录制, 可使用 Shader/Texture/Mesh, 不 include Vulkan 后端. `RenderTransforms` 包含渲染 Uniform 布局及视图/投影数据, 归属 Rendering; 实体的空间变换及其更新归属 Transform.
- 产品 Vulkan 类型只出现在 `Runtime/GAL/Vulkan/`; `GALDevice.cpp` 仅在工厂边界引用后端类型. 测试原生探针隔离在 `Tests/GAL/Vulkan/`, 不为测试扩充公开 GAL.
- 平台类型留在平台实现目录, 窗口测试留在 `Tests/Platform/Windows/`.
- Editor 依赖 Runtime, Runtime 不依赖 Editor. ImGui 由 `EditorUI` 私有链接, Runtime 核心不链接它.
- include 根为 `Engine/Source/`, 使用 `<Runtime/...>` 或 `<Editor/...>`; 引擎类型位于唯一命名空间 `SnowyArk`.

GAL 保留虚接口和后端工厂, 为上层隔离 API 差异. 新后端应实现这些契约, 而非让 pass 判断后端或透传底层句柄. 当前只有 Vulkan 实现, 没有 RHI 线程或延迟命令编码.

## 目录与扩展

`Engine/Assets/` 保存源资产及独立许可, `Tests/` 保存验证, `CMake/` 保存构建辅助, `Docs/` 保存维护文档. `Samples/` 当前没有示例工程; 有实际需求后再添加独立入口和构建树. 空目录不表示已有模块.

`Engine/Build/` 和未来 `Samples/<Name>/Build/` 保存各自构建产物. 编辑器在可执行文件旁的 `Saved/` 保存布局; `Cache/`, `Saved/`, `Dist/` 用于可再生成数据, 运行输出和分发包, 当前不构成资产系统. 忽略规则限定输出目录, 不全局忽略 `.obj` 等也可能表示源资产的扩展名.

后续多资产, 材质和渲染图应在明确数据流与所有权后扩展当前场景渲染. 当前同步上传, 独立资源分配和不可变资源集合适合少量资源; 达到实际批量需求时再扩展分配, 上传和回收机制, 见 [GAL 扩展边界](GAL.md#扩展边界).
