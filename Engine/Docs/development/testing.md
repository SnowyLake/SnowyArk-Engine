# 测试与验证

本文说明 SnowyArk 的回归测试运行入口, 各测试套件覆盖职责, GPU 探针工作原理, MSVC 增量依赖验证脚本以及当前未覆盖范围.

## 运行入口

先按 [构建与运行](../getting-started/building.md) 配置 MSVC x64 开发者 PowerShell. 默认 CTest 仅运行 CPU 与日志测试; 完整 GPU 回归还需要 Vulkan 1.4 显卡与桌面窗口环境.

在 `Engine/` 目录下执行:

```powershell
# 开启 GPU 测试并运行完整回归 (Release 将 Develop 替换为 Release)
cmake --preset Develop -DSNOWYARK_GPU_TESTS=ON
cmake --build --preset Develop
ctest --preset Develop
```

成功时 CTest 输出三个全部通过的测试项: `SnowyArkTests`, `SnowyArkLogTests` 与 `SnowyArkGpuTests` (GPU 测试超时 `30s`, 并通过 `FAIL_REGULAR_EXPRESSION "Vulkan:"` 将任意 validation 诊断判为失败). 只需 CPU 回归时可传入 `-DSNOWYARK_GPU_TESTS=OFF` 关闭该缓存项.

- **验证层核对**: `Develop` 部署并启用项目固定版本的 validation layer 与同步检查, GPU 测试会核对实际加载的 DLL 路径; 缺少 layer/扩展, 断言失败, 未捕获异常或出现任何 Vulkan validation 消息均导致失败. `Release` 不启用验证层, 但执行相同功能断言.
- **失败排查**: 先查看 CTest 摘要输出, 完整日志位于 `Engine/Build/<Preset>/Testing/Temporary/LastTest.log`. 负向用例中产生的预期引擎错误日志不代表测试失败.

## 测试套件职责

入口为 [`Engine/Tests/Main.cpp`](../../Tests/Main.cpp), 注册逻辑位于 [`Engine/Tests/CMakeLists.txt`](../../Tests/CMakeLists.txt):

| 位置 (相对 `Engine/Tests/`) | 类型 | 核心覆盖范围 |
| --- | --- | --- |
| `Core/LogChecks.cpp`, `Core/LogOutput.cmake` | CPU / 进程输出 | 日志分级流向 (stdout/stderr), `Log::Fatal` 异常, 1024 条有界历史/清空/修订号快照, 并发读写 |
| `Core/MathChecks.cpp` | CPU | `Math::IsFinite` 标量与复合类型边界 (`±0`, 次正规数, NaN/Inf, 零四元数/零矩阵语义), ZXY 欧拉角转换, 极值模长归一化, 无状态 `ClosestEulerAngles` 与非法输入拒绝 |
| `Scene/SceneChecks.cpp` | CPU | `Time` 步长/暂停/重置/非法输入; `World` 唯一性, 实体命名与句柄归属, `Component` 绑定与移动/复制语义, EnTT 重排后归属正确性, 脚本生命周期与启停对账, 结构修改队列, 系统阶段, 故障与无异常关闭 |
| `Scene/TransformChecks.cpp` | CPU | 必备 `Transform`, 多级父子矩阵合成, 写后即读与帧末刷新, Local/World 读写, ZXY 欧拉角/奇异点邻域/显示提示, `KeepLocal` / `KeepWorld` 原子失败, 层级复制, 启停与子树销毁 |
| `Rendering/SceneRenderChecks.cpp` | CPU | 场景矩阵提取与快照, `sceneViewport` 缺省/偏移/裁剪/空矩形与整数溢出边界 |
| `Mesh/MeshChecks.cpp` 与图像用例 | CPU | `MeshVertex` 32 字节布局, 三角化, 精确去重, UV 接缝, `UInt32` 大索引, Unicode 路径, RGBA8 解码与无效文件拒绝 |
| `Platform/Windows/WindowChecks.cpp` | CPU / 窗口 | 非法窗口尺寸拒绝; GPU 测试中的窗口交互隔离 |
| `UI/EditorCameraChecks.cpp` | CPU | Z 向上相机视图/投影, 环绕/平移/缩放方向与边界, 矩阵注入校验 |
| `UI/SceneEditorChecks.cpp` | CPU (无窗口 ImGui) | 点击与键盘交互, 实体选择/命名 (`##` 字面量, 空名, 长名), Active 与 TRS 写回/轴复位, ZXY 多圈欧拉角同步, 窄栏纵向布局, Console 过滤/复制/清空, Hierarchy 增删与延迟清理, `MeshRenderer` 增删, DPI 换算 |
| `UI/SceneViewportChecks.cpp` | CPU (无窗口 ImGui) | Gizmo 拖拽写回与 `Ctrl` 缩放吸附, 非法值拒绝, 面板停靠/合并/重置布局, 快捷键与输入焦点隔离, 失焦/隐藏取消导航 |
| `UI/UIChecks.cpp` | GPU 集成 | 真实编辑器 UI 绘制数据, UI 绑定失效, 空帧与尺寸变化, Tick 前编辑当帧生效, World 先于 acquire 更新, Scene 输出跳帧模拟, 异常清理与重初始化 |
| `Main.cpp` GPU 集成用例 | GPU | 缓冲/布局/资源集合校验, `UInt16`/`UInt32` 绘制, 帧槽按需附件分配, 复用, 尺寸变化与重初始化 |
| `GAL/Vulkan/DepthChecks.cpp` | GPU 探针 | 深度遮挡, 测试/写入开关, Clear 与 `Store`/`Load`, MVP Uniform 上传布局 |
| `GAL/Vulkan/OffscreenChecks.cpp` | GPU 探针 | 多级不同尺寸离屏渲染与采样, 方向, 背景保留, 状态误用与丢弃内容拒绝 |
| `GAL/Vulkan/DrawingStateChecks.cpp` | GPU 探针 | 正面/面剔除组合, 8 种深度比较函数, UNorm/sRGB 采样, straight-alpha RGB/A 混合与格式校验 |
| `GAL/Vulkan/ResourceReplacementChecks.cpp` | GPU 探针 | 共享几何多对象绘制, 每槽每对象 UBO, 两次共享资源版本替换与旧色负控 |
| `GAL/Vulkan/SceneRenderingChecks.cpp` | GPU 探针 | 真实 `RenderPipeline` 0/1/2/3 对象绘制, 启停/待删过滤, 位移后旧区清空, 每槽绑定扩容复用, 偏移与空区域行为 |
| `GAL/Vulkan/SceneImageChecks.cpp` | GPU 探针 | Scene 输出回调, 每槽 descriptor 复用与尺寸变化, UI 延迟纹理 ID 解析, Scene 输出与直接合成切换 |
| `GAL/Vulkan/UIColorChecks.cpp` | GPU 探针 | 生产 `VulkanUIRenderer` 的中灰/暗灰 sRGB 顶点解码, 半透明混合与未解码颜色负控 |

## GPU 探针工作原理

所有绘制均走生产 GAL 接口; 后端回归探针隔离在 [`Engine/Tests/GAL/Vulkan/`](../../Tests/GAL/Vulkan/) 内部, 借助 Vulkan **occlusion query** 检查指定区域是否存在通过测试的片元, 避免为测试便利污染公开 GAL (设计取舍见 [ADR-0004](../decisions/0004-gal-fifo-and-explicit-sync.md)):

- **二值判定**: 深度与剔除用例仅检查查询样本数为零或非零, 不依赖 precise occlusion query 或特定硬件样本数.
- **颜色探针 (`ColorProbe.slang`)**: 在 fragment shader 中比较采样线性 RGBA 与期望值 (容差 `0.01`), 超差即 `discard`, 再以 occlusion query 检测目标区域是否有存活片元. 负的期望 alpha 启用反向比较 (保留与指定背景色不同的片元), 用于检测场景对象存在与移位后背景恢复.
- **场景访问边界**: 场景探针经 `TestRunner` 友元采样 `RenderPipeline` 当前帧槽离屏颜色输出, 轮转多轮帧槽检查每槽绑定与资源版本替换, 查询结果仅在 GPU 完成后读取.

## 增量构建

MSVC + Ninja 头文件依赖矩阵回归脚本 [`Engine/Tests/Build/MsvcDependencies.ps1`](../../Tests/Build/MsvcDependencies.ps1) 使用独立探针构建树 (`Engine/Build/DependencyProbeNative/`, 勿存放人工文件), 不随 CTest 自动运行. 在 MSVC x64 开发者 PowerShell 中从 `Engine/` 执行:

```powershell
powershell -NoProfile -File Tests/Build/MsvcDependencies.ps1
```

脚本验证 `Debug`/`Release`, response file 开关, ASCII 路径下的 CP936/CP65001 交叉构建, CP65001 下中文头文件依赖, 生成头大小写, 局部重编, 失败恢复与无修改零重编; 全部通过时退出码为 `0` 并自动恢复终端语言和代码页.

> 该脚本不验证 `GLOB_RECURSE CONFIGURE_DEPENDS` 源码自动发现; 改动收集规则或更换生成器时须另行实测新增, 重命名与删除源文件的直接构建.

## 未覆盖范围

自动化测试通过仅证明所列配置与场景满足契约, 以下场景当前未自动覆盖:

- **故障与硬件差异**: 未注入设备丢失 (`VK_ERROR_DEVICE_LOST`), GPU 等待失败或显存分配失败; 未跨多厂商 GPU/驱动矩阵测试; 未实机验证低于 Vulkan 1.4 的 loader, 缺少 `D32` 深度格式回退或无各向异性过滤硬件.
- **窗口与视觉质量**: 零尺寸与缩放用例不能完全替代真实最小化/恢复交互; 无窗口 UI 测试不比对完整屏幕截图; DPI 测试仅检查坐标换算, 不覆盖多显示器动态切换. 场景与 UI 颜色探针采样离屏附件而非最终 swapchain, 合成位置, 贴图过滤质量与整帧画面仍需运行编辑器目视确认.
- **规模与压力**: 实例化绘制的多实例越界与长期高负载/深层级性能基线尚未建立自动化验证.
