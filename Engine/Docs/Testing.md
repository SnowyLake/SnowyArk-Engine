# 测试与验证

## 目录

- [运行入口](#运行入口)
- [回归职责](#回归职责)
- [GPU 探针的含义](#gpu-探针的含义)
- [增量构建](#增量构建)
- [未覆盖范围](#未覆盖范围)

## 运行入口

先按 [构建与运行](Building.md) 配置 MSVC 环境. 在 `Engine/` 下执行:

```sh
cmake --preset Develop -DSNOWYARK_GPU_TESTS=ON
cmake --build Build/Develop
ctest --preset Develop
```

Release 使用同名 Release preset 和目录. GPU 测试需要 Vulkan 1.4 GPU 与桌面窗口环境; `SNOWYARK_GPU_TESTS` 默认关闭. 启用后 CTest 包含 `SnowyArkTests`, `SnowyArkLogTests`, `SnowyArkGpuTests`, GPU 用例超时为 30 秒. 没有发现测试时 test preset 报错.

Develop 部署并启用项目固定版本的 validation layer 和同步检查. 测试核对实际加载的 DLL 路径; 缺少 layer/扩展, 未捕获异常, 断言失败或 Vulkan validation 消息会使测试失败. Release 不启用 validation, 仍执行同样的功能断言. 负向用例中的预期引擎错误日志不表示测试失败.

## 回归职责

| 位置 | 主要保证 |
| --- | --- |
| `Tests/Core/`, `Tests/Main.cpp` 的 CPU 用例 | 日志输出/异常, 帧决策, 关闭等待, Shader 文件和矩阵布局 |
| `Tests/Platform/Windows/` | 窗口非法尺寸拒绝; GPU 测试中的窗口操作隔离在此 |
| `Tests/Mesh/` 与图像用例 | 网格布局, 三角化, 精确去重, UV 接缝, UInt32 大索引, Unicode 文件路径, RGBA 通道和无效文件 |
| `Tests/Main.cpp` 的 GPU 集成 | 缓冲/布局/资源集合校验, UInt16/UInt32 绘制, 帧槽复用, 尺寸变化和重新初始化 |
| `Tests/GAL/Vulkan/DepthChecks.cpp` | 遮挡, 测试/写入开关, 清除及 Store/Load, MVP 上传布局 |
| `Tests/GAL/Vulkan/OffscreenChecks.cpp` | 多级离屏采样, 方向, 背景保留, 状态误用和丢弃内容拒绝 |
| `Tests/GAL/Vulkan/DrawingStateChecks.cpp` | 剔除组合, 8 种深度比较, UNorm/sRGB 采样, RGB/alpha 混合及格式匹配 |
| `Tests/GAL/Vulkan/ResourceReplacementChecks.cpp` | 共享几何的多对象, 每槽每对象 UBO, 两次共享资源替换与旧颜色负控 |
| `Tests/UI/` | 实际模型面板数据, UI 绑定失效, 空帧, 尺寸变化, 关闭/重建, Application 回调时序与异常清理 |

修改接口时, 同时检查其直接调用方和这些负向路径. 不以减少测试行数为由删除不同契约的断言, 也不把测试专用原生查询加进公开 GAL.

## GPU 探针的含义

绘制通过生产 GAL, 测试仅借助 Vulkan occlusion query 读取片元是否通过. 深度/剔除测试以查询为零或非零判断结果, 不依赖精确样本数. 颜色探针在 fragment shader 中比较线性 RGBA, 超过 0.01 容差时 discard, 再查询指定区域是否有可见片元; 错误颜色和旧版本颜色作为负控.

离屏用例覆盖两轮帧槽和两级不同尺寸目标, 同一资源版本的帧间不额外 WaitIdle. 多对象替换在版本边界等待全部提交完成, 然后先释放旧集合再释放旧资源. 查询结果只在 GPU 完成后读取. 这些测试检查实际资源使用和限定区域颜色, 不等于最终屏幕截图比对.

## 增量构建

在开发者终端执行 `powershell -NoProfile -File Tests/Build/MsvcDependencies.ps1`. 该独立矩阵验证 Debug/Release, response file 开关, ASCII 路径下 CP936/CP65001 交叉构建, 中文头文件在 CP65001 下的依赖, 生成头大小写, 仅重编译消费者, 失败恢复和 no-op. 输出位于 `Build/DependencyProbeNative/`, 退出恢复语言和代码页.

修改公共头或构建配置需构建两套配置. 调整源文件收集或生成器时, 还要实测新增, 重命名, 删除源文件后的直接构建, 不能只检查配置成功. 依赖机制与旧缓存迁移见 [构建与运行](Building.md#编译与测试).

## 未覆盖范围

当前自动化未注入设备丢失, GPU 等待失败或分配失败, 未覆盖不同 GPU/驱动组合, 低于 Vulkan 1.4 的 loader, 也未实机覆盖缺少 D32 或各向异性的硬件回退.

测试中的零尺寸/窗口缩放不代替真实最小化/恢复交互. UI 测试不模拟鼠标拖动, 不比较 UI 像素; 模型 UV, 过滤质量和完整画面需运行编辑器目视检查. sRGB 目标上的混合数值, 实例化 draw 的多实例访问及长期压力/性能基线也不由现有用例证明.
