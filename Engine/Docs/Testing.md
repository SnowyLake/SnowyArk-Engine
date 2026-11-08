# 测试与验证

## 目录

- [运行入口](#运行入口)
- [回归职责](#回归职责)
- [GPU 探针的含义](#gpu-探针的含义)
- [增量构建](#增量构建)
- [未覆盖范围](#未覆盖范围)

## 运行入口

本文用于选择回归测试并理解测试结果的边界. 先按 [构建与运行](Building.md) 配置 MSVC x64 开发者 PowerShell. 默认运行 CPU 与日志测试; 以下完整回归还需要 Vulkan 1.4 GPU 与桌面窗口环境.

在 `Engine/` 目录依次配置, 构建并运行:

```powershell
cmake --preset Develop -DSNOWYARK_GPU_TESTS=ON
cmake --build Build/Develop
ctest --preset Develop
```

Release 将上述 preset 名和构建目录中的 `Develop` 换成 `Release`. 成功时 CTest 应列出 `SnowyArkTests`, `SnowyArkLogTests`, `SnowyArkGpuTests` 三个测试并报告全部通过. GPU 用例超时为 30 秒; 没有发现测试时 test preset 报错. 注册与执行选项见 [Tests/CMakeLists.txt](../Tests/CMakeLists.txt).

`SNOWYARK_GPU_TESTS` 默认关闭, 设置后保存在对应构建树的 CMake 缓存中. 不具备 GPU 测试环境或只需 CPU 回归时, 在同一目录执行 `cmake --preset Develop -DSNOWYARK_GPU_TESTS=OFF`, 再按上面的命令构建和测试; Release 同理.

Develop 部署并启用项目固定版本的 validation layer 和同步检查. 测试核对实际加载的 DLL 路径; 缺少 layer/扩展, 未捕获异常, 断言失败或 Vulkan validation 消息会使测试失败. Release 不启用 validation, 仍执行同样的功能断言. 负向用例中的预期引擎错误日志不表示测试失败.

失败时先查看 CTest 展示的输出; 完整日志在对应构建树的 `Testing/Temporary/LastTest.log`. 结果只说明所列配置和场景通过, 硬件及交互限制见 [未覆盖范围](#未覆盖范围).

## 回归职责

| 位置 (相对 `Engine/`) | 覆盖场景 |
| --- | --- |
| `Tests/Core/`, `Tests/Main.cpp` 的 CPU 用例 | 日志输出/异常, 有界历史与清空/快照失效, 并发写入与读取, 帧决策, 关闭等待, Shader 文件, 矩阵布局, 共享相机矩阵与模型输入校验 |
| `Tests/Core/MathChecks.cpp` | float/double 的有限值边界、正负零、次正规数及 NaN/Inf 拒绝, 向量、四元数和矩阵每个分量的有限性, 零四元数与不可逆矩阵的有限性语义, 独立旋转转换, ZXY 顺序, 大小幅值四元数归一化, 非单位四元数转换, 无状态 hint 选解和非法输入拒绝 |
| `Tests/Scene/` | Time 指定步长累计, 零步长, 非法输入拒绝, 实时暂停与恢复基准, World 创建时重置及创建失败保留时间, 各更新阶段时间一致; World 唯一性, Scene 所有权与系统回调归属, 名称初始化/修改及读写边界, 清理重排后的名称与状态归属, Component 绑定与移动约束, metadata 析构有效期与数据/脚本复制语义及删除/排序/owning group 重排后的归属, 脚本生命周期/启停, 回调内变更, 延迟清理, 清理与关闭回调中的即时矩阵读取, 清理中请求关闭, Transform const getter 按需刷新与各 TRS setter 写后即读, 连续读取与多次写入, 脏矩阵状态的组件复制, 无脚本实体回收, 系统阶段, 句柄边界和异常关闭 |
| `Tests/Scene/TransformChecks.cpp` | 必备 Transform, 多级矩阵组合, 祖先变化即时读取及帧末刷新, Local/World 写入, 角度制 ZXY 欧拉角转换、奇异点邻域、显示提示与非法输入, KeepLocal/KeepWorld 重挂与原子失败, 层级复制、启停和子树销毁 |
| `Tests/Rendering/` | 场景渲染矩阵提取与快照, 场景矩形默认值, 偏移, 裁剪, 空区域和整数溢出边界 |
| `Tests/Platform/Windows/` | 窗口非法尺寸拒绝; GPU 测试中的窗口操作隔离在此 |
| `Tests/Mesh/` 与图像用例 | 网格布局, 三角化, 精确去重, UV 接缝, `UInt32` 大索引, Unicode 文件路径, RGBA 通道和无效文件 |
| `Tests/Main.cpp` 的 GPU 集成 | 缓冲/布局/资源集合校验, `UInt16`/`UInt32` 绘制, 初始化后的场景帧槽无附件及合成资源集, 帧槽复用, 尺寸变化和重新初始化 |
| `Tests/GAL/Vulkan/DepthChecks.cpp` | 遮挡, 测试/写入开关, 清除及 `Store`/`Load`, MVP 上传布局 |
| `Tests/GAL/Vulkan/OffscreenChecks.cpp` | 多级离屏采样, 方向, 背景保留, 状态误用和丢弃内容拒绝 |
| `Tests/GAL/Vulkan/DrawingStateChecks.cpp` | 剔除组合, 8 种深度比较, UNorm/sRGB 采样, RGB/alpha 混合及格式匹配 |
| `Tests/GAL/Vulkan/ResourceReplacementChecks.cpp` | 共享几何的多对象, 每槽每对象 UBO, 两次共享资源替换与旧颜色负控 |
| `Tests/GAL/Vulkan/SceneRenderingChecks.cpp` | 实际 `RenderPipeline` 输出, 0/1/2/3 个模型, 启停与待删除过滤, 移位后旧区域清除, 每槽绑定扩容与复用, 偏移区域附件尺寸和空区域保留资源并执行 overlay |
| `Tests/GAL/Vulkan/SceneImageChecks.cpp` | Scene 输出回调, 每帧槽 descriptor 复用及附件尺寸变化, UI 绘制数据对当前槽纹理 ID 的延迟解析, 尺寸变化后 Scene 输出不创建合成资源集, 同尺寸切回直接合成时创建并复用资源集 |
| `Tests/GAL/Vulkan/UIColorChecks.cpp` | 生产 ImGui renderer 的中灰/暗灰 sRGB 解码, 半透明 RGB 与 Alpha 混合, 未解码颜色负控 |
| `Tests/UI/SceneEditorChecks.cpp` | 无窗口 ImGui 点击和键盘输入, Scene 区域, 无 MeshRenderer 实体选择, 空名/长名/字面 `##`, Active 与 TRS 写回/轴复位, ZXY 多轴 Euler 输入、多圈角度换选保持、同姿态提示更新与跨 360° 外部同步, 非有限数值拒绝, 窄 Inspector 纵向数值编辑, Console 日志捕获/Filter/Copy/Clear, Hierarchy 新建/右键选择/Space 与 Enter 键盘选择/延迟删除, Add Component 添加与去重, 折叠组件菜单的独立移除, Transform 固定存在且不可移除, 销毁/ID 复用/关闭后的选择失效, DPI 换算与窄窗口/零尺寸 |
| `Tests/UI/EditorCameraChecks.cpp` | Z 向上相机的视图和投影, 环绕/平移/缩放方向, 缩放与俯仰边界, 矩阵注入及非法输入 |
| `Tests/UI/SceneViewportChecks.cpp` | Gizmo 矩阵写回及非法值拒绝, 实际 Gizmo 拖拽与 Ctrl 缩放吸附, Scene 外释放后重新进入不额外改值, 默认布局/合并标签/恢复/重置, 浮动 Hierarchy 标题拖动保留选择, 快捷键与鼠标输入隔离, 导航释放与失焦取消, 隐藏 Scene |
| `Tests/UI/UIChecks.cpp` | 实际编辑器 UI 绘制数据, UI 绑定失效, 空帧, 尺寸变化, Tick 前的 UI 修改在当帧生效, `Application` World 更新先于 acquire, 使用 Scene 输出路径的跳帧模拟, 异常清理与重新初始化 |

实现入口见 [Tests/Main.cpp](../Tests/Main.cpp), 各专题用例位于 [Tests](../Tests/) 的对应目录. 接口回归需同时关注正常调用和参数拒绝, 失效引用等负向路径; 测试专用 Vulkan 查询留在后端探针中.

## GPU 探针的含义

绘制通过生产 GAL, 测试仅借助 Vulkan occlusion query 读取片元是否通过. 深度/剔除测试以查询为零或非零判断结果, 不依赖精确样本数. 颜色探针在 fragment shader 中比较线性 RGBA, 超过 0.01 容差时 discard, 再查询指定区域是否有可见片元; 错误颜色和旧版本颜色作为负控.

场景探针通过 `TestRunner` 的内部访问采样 `RenderPipeline` 的当前槽颜色输出, 不增加公开 GAL 查询接口. 颜色探针使用负的期望 alpha 选择反向比较: 保留与指定背景色不同的片元, alpha 按绝对值比较. 用例分别检查左, 中, 右区域是否有模型, 在每种对象数量下轮转全部帧槽两次, 并验证对象从左移到右后旧区域恢复背景. 结果只依赖零/非零, 不要求启用 precise occlusion query.

离屏用例覆盖两轮帧槽和两级不同尺寸目标, 同一资源版本的帧间不额外 `WaitIdle`. 多对象替换在版本边界等待全部提交完成, 然后先释放旧集合再释放旧资源. 查询结果只在 GPU 完成后读取. 这些测试检查实际资源使用和限定区域颜色, 不等于最终屏幕截图比对.

## 增量构建

依赖验证脚本使用独立的探针构建树, 不随 CTest 自动执行. 它会在 `Engine/Build/DependencyProbeNative/` 下创建并覆盖探针文件, 不应将人工维护的文件保存在该目录. 在 MSVC x64 开发者 PowerShell 中, 以 `Engine/` 为工作目录执行:

```powershell
powershell -NoProfile -File Tests/Build/MsvcDependencies.ps1
```

[MsvcDependencies.ps1](../Tests/Build/MsvcDependencies.ps1) 检查 Debug/Release, response file 开关, ASCII 路径下 CP936/CP65001 交叉构建, 中文头文件在 CP65001 下的依赖, 生成头大小写, 仅重编译消费者, 失败恢复和无修改时不重编译. 每组成功后输出一行 `Passed ...`, 全部完成时退出码为 0; 退出时恢复语言和代码页.

这个矩阵不检查源码自动收集. 调整收集逻辑或生成器时, 需另行验证新增, 重命名和删除源文件后, 直接构建能否自动更新清单并完成编译. 依赖机制与旧缓存迁移见 [缓存与增量构建](Building.md#缓存与增量构建).

## 未覆盖范围

当前自动化未注入设备丢失, GPU 等待失败或分配失败, 未覆盖不同 GPU/驱动组合, 低于 Vulkan 1.4 的 loader, 也未实机覆盖缺少 D32 或各向异性的硬件回退.

测试中的零尺寸/窗口缩放不代替真实最小化/恢复交互. 无窗口 UI 测试模拟点击, 键盘输入和布局操作, 不比较完整 UI 截图或代替实际鼠标操作. DPI 用例检查坐标换算, 不覆盖真实显示器切换. 场景和 UI 颜色探针采样离屏颜色, 不直接读取最终 swapchain, 因此合成位置, 模型 UV, 过滤质量和完整画面仍需运行编辑器目视检查. UI 探针只覆盖所列实心颜色和半透明混合, 不代表全部纹理与渐变情况; 实例化 draw 的多实例访问及长期压力/性能基线也不由现有用例证明.
