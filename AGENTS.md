# SnowyArk Agent 开发规范

本文件面向参与开发和维护的 Agent, 记录仓库长期有效的架构判断, 约束边界与工作流程. 通用编码和对话规则遵循全局约定; 可以通过阅读源码直接获知的实现细节不在此重复.

## 文档分工与维护入口

| 位置 | 定位与职责 | 维护红线 |
| --- | --- | --- |
| `README.md` | 面向用户介绍功能, 快速开始与文档入口 | 不写内部架构细则, 完整教程或 AI 规则 |
| `AGENTS.md` | 面向 Agent 记录长期技术决策, 边界约束与工作流程 | 不重复代码可见的目录/接口清单, 不写模块设计正文 |
| `Engine/Docs/` | 面向用户和开发者维护详细架构设计, 子系统契约, 使用指南与 ADR | 不写 AI 专用流程, 临时任务日志或个人本机环境设置 |

- **单一事实来源**: 每项技术契约只在 `Engine/Docs/` 对应主题中完整维护一份, 其他位置用链接引用; API 签名与参数细节以公开头文件注释为准, 不在文档中手写易腐化的逐函数参考手册.
- **同步更新**: 改动功能范围, 模块边界, 接口契约, 构建配置或依赖策略时, 在同一次任务中同步更新 `Engine/Docs/` (必要时更新 `README.md`), 并明确区分已实现能力与后续规划. 引入或变更重大长期取舍时, 在 `Engine/Docs/decisions/` 补充或更新 ADR. 文档未同步前不得标记完成.
- **渐进扩展目录**: `Engine/Docs/` 按引擎支柱组织为 2 层目录 (`Engine/Docs/<domain>/<topic>.md`), 只为已有真实内容的领域建目录, 不预先创建空目录或占位文档.
- **按任务阅读设计契约**: 修改前先查阅受影响的文档, 避免破坏未体现在单一文件中的跨模块契约:
  - 模块边界, 依赖方向与当前能力范围: [Engine/Docs/architecture/overview.md](Engine/Docs/architecture/overview.md)
  - 应用启动, `Time`, 主循环帧流程, 日志与关闭顺序: [Engine/Docs/architecture/application-lifecycle.md](Engine/Docs/architecture/application-lifecycle.md)
  - GLM 约定, 坐标系与 ZXY 欧拉角: [Engine/Docs/core/math-and-coordinates.md](Engine/Docs/core/math-and-coordinates.md)
  - 对象生命周期, 结构修改时机与关闭顺序: [Engine/Docs/world/object-model.md](Engine/Docs/world/object-model.md)
  - 父子层级, 即时/批量刷新与 `KeepWorld` 语义: [Engine/Docs/world/transform.md](Engine/Docs/world/transform.md)
  - GPU 同步, 资源生命周期与状态依赖: [Engine/Docs/graphics/graphics-abstraction-layer.md](Engine/Docs/graphics/graphics-abstraction-layer.md)
  - 渲染管线, 顶点/Uniform 布局与 Shader 约定: [Engine/Docs/graphics/rendering-pipeline.md](Engine/Docs/graphics/rendering-pipeline.md)
  - CPU 资产加载契约与第三方资产许可: [Engine/Docs/assets/importing-and-formats.md](Engine/Docs/assets/importing-and-formats.md)
  - 编辑器 UI 隔离, 面板架构与 sRGB 线性化: [Engine/Docs/editor/architecture.md](Engine/Docs/editor/architecture.md)
  - CMake 维护, 依赖策略, 增量构建与格式化: [Engine/Docs/development/build-system.md](Engine/Docs/development/build-system.md), [Engine/Docs/development/code-formatting.md](Engine/Docs/development/code-formatting.md)
  - 测试套件与验证边界: [Engine/Docs/development/testing.md](Engine/Docs/development/testing.md)
  - 历史架构决策记录 (ADR): [Engine/Docs/decisions/README.md](Engine/Docs/decisions/README.md)

## 长期技术决策与架构边界

### 模块隔离与依赖方向

- `Core` 不依赖任何其他引擎模块; `Texture` 与 `Mesh` 保持纯 CPU 数据, 不依赖 GAL.
- `World`, `Scripting` 与 `Transform` 共同构成纯 CPU 对象运行时, 不依赖 `Application`, GAL 或 Editor, 必须保持可脱离窗口与 GPU 独立运行和测试.
- `Rendering` 只通过公开 GAL 接口录制命令, 禁止 include 任何 Vulkan 后端头文件.
- Vulkan 原生类型, 格式转换与底层句柄严格隔离在 `Engine/Source/Runtime/GAL/Vulkan/`; `GALDevice.cpp` 是唯一的后端工厂选择边界. 后端回归探针隔离在 `Engine/Tests/GAL/Vulkan/`, 不得为测试便利向公开 GAL 添加探针或回读接口.
- 编辑器 UI 及其平台/Vulkan 适配由 `SnowyArkEditorUI` 私有持有 ImGui / ImGuizmo 依赖; Runtime 核心库 (`SnowyArk`) 不得链接 UI 库或暴露原生窗口/图形句柄.

### C++ 组织与类型约定

- **语言基线**: 保持 C++20 与 Windows MSVC 基线; 除非任务明确要求升级工具链, 否则不引入 C++23+ 特性.
- **命名空间**: 所有引擎代码统一位于唯一命名空间 `SnowyArk`, 不按 Runtime / Editor 拆分嵌套命名空间. 自有 C++ 代码禁止使用匿名命名空间; 类专属辅助类型, 常量与函数归入类的私有成员 (`private static` 或实例成员), 不堆砌泛化 `Utils` 类. 保留 `main`, 必要非成员运算符, ADL 定制点及外部 API 要求的自由函数.
- **`struct` 与 `class` 职责区分**: 数据型组件与承载数据的内部 `Info` 使用 `struct`, 带生命周期行为的 `ScriptComponent` 及其派生脚本使用 `class`. 此约定表达职责而非暗示字段公开或可平凡复制; 各类型的 `Info` 为对应类的私有嵌套 `struct` (不对外暴露), 其公开字段使用 camelCase.
- **目录与文件命名**: `Engine/` 下的源码与顶层工程目录, C++ 文件使用 PascalCase (工具约定如 `CMakeLists.txt` 除外); `Engine/Docs/` 下的子目录与文档使用小写 kebab-case (`README.md` 除外).

### 对象模型与数据不变量

- 进程内单线程唯一 `World` 是当前运行时前提; 结构修改 (`CreateEntity`, `AddComponent`, `RemoveComponent`) 必须在空闲期或通过 `Scene::QueueStructuralChange` 提交, 禁止在更新回调中绕过检查直接用原始 EnTT registry 变更内部组件或销毁实体.
- 继承 `Component` 的数据组件必须通过 `Entity::AddComponent` 挂载以完成实体绑定, 并提供正确转移基类 `Component::Info` 的移动语义; 禁止手动移动或交换已挂载组件.
- 当前 EnTT 实体 ID, RTTI 类型名与内存地址均非持久化契约; 未来引入序列化时须独立设计稳定身份与类型注册.

### GPU 生命周期, 同步与性能取舍

- **所有权与同步分离**: GPU 资源必须同时满足 CPU 存活顺序和 GPU 使用完成条件. RAII 不能替代 fence / semaphore 同步; 销毁, 重用或重建资源前必须确认 GPU 使用已结束, 或走明确的设备故障清理路径.
- **借用期限显式化**: 帧级借用接口 (命令缓冲, 离屏输出纹理等) 必须在契约中明确跨帧, swapchain 重建和关闭时的失效边界.
- **避免全设备停顿**: 不把 `WaitIdle` 当作常规帧同步手段. 每帧路径若新增动态分配, GPU 等待或资源重建, 须在变更说明中交代必要性; 性能优化以实测为依据, 不为假想收益引入额外抽象层 (如延迟销毁队列, RHI 线程或 RenderGraph).

### 错误处理与回调边界

- 正常可恢复状态 (如跳帧, 窗口零尺寸, swapchain 重建, 不可逆父矩阵导致的 `SetWorldPosition` / `KeepWorld` 拒绝) 通过返回值表达; 契约违背与不可恢复故障通过异常传播至应用边界处理.
- 关闭路径中等待 GPU 失败时, 通过 `CleanupWait::TryWait` 记录诊断并继续执行不抛异常的清理, 不让异常逃出析构.
- GLFW, Vulkan 与 ImGui 回调禁止异常越过 C/ABI 边界.

### 构建与依赖维护策略

- **零本机 Vulkan SDK 依赖**: Vulkan headers, loader, validation layers (`Develop` 专属) 与 `slangc` 统一经 `Engine/vcpkg.json` 获取和部署, 不依赖系统 `VULKAN_SDK` 或全局 `PATH`.
- **单库升级依赖**: 在 `Engine/vcpkg.json` 中通过 `overrides` 固定关键依赖版本; 日常升级只调整目标库 override 并检查传递依赖与两套构建结果, 不把滚动 `builtin-baseline` 当作附带操作.
- **源码自动收集取舍**: 各目标使用局部 `GLOB_RECURSE CONFIGURE_DEPENDS` 减少清单维护成本; 保持工程路径为 ASCII 以兼容 MSVC + Ninja 原生 `/showIncludes` 增量依赖.

## 变更与验证工作流

1. **C++ 格式化**: 每批自有 C++ 改动完成后, 仅对本次新增或修改的自有 `.h` / `.cpp` 文件使用仓库根目录 `.clang-format` 格式化, 并在交付前执行 `clang-format --dry-run --Werror` 验证 (工具版本与命令见 [Engine/Docs/development/code-formatting.md](Engine/Docs/development/code-formatting.md)). 禁止格式化第三方代码, 生成文件或无关文件.
2. **编译与测试**: 构建受影响目标并运行相关测试 (`ctest --preset Develop` 等, 命令见 [Engine/Docs/getting-started/building.md](Engine/Docs/getting-started/building.md#编译与测试)). 修改公共头文件, 依赖清单或构建配置后, 必须同时验证 `Develop` 与 `Release` 两套配置.
3. **CMake 收集变更专项验证**: 修改源文件收集规则或更换生成器时, 必须实测新增, 重命名和删除源文件后的直接构建, 确认自动重配置生效, 验证后清理临时探针文件.
4. **纯文档改动**: 仅修改文档时无需重新编译, 但须核对交叉链接与事实一致性.
