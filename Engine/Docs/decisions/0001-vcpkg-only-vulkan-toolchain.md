# ADR-0001: 零本机 Vulkan SDK 依赖与项目本地验证层部署

- **状态**: Accepted
- **影响范围**: `Engine/vcpkg.json`, `Engine/CMake/Dependencies.cmake`, `Engine/CMake/Shaders.cmake`, `Engine/CMake/VulkanValidation.cmake`

## 背景

在 Windows 开发环境中依赖本机安装的 LunarG Vulkan SDK 与全局环境变量 (`VULKAN_SDK` / `PATH`) 容易引发多类环境漂移:

- 不同开发机安装的 SDK 版本不一致, 导致 Vulkan-Hpp 头文件, loader, validation layers 与 `slangc` 行为差异.
- CMake 缓存可能残留旧版 SDK 路径, 造成其他依赖携带的 Vulkan 头文件副本与目标版本混用.
- 系统全局注册的 validation layer 版本不可控, Debug 测试可能静默加载到过期或缺失同步检查的层.

## 决策

1. **全量经 vcpkg 清单获取**: 将 `vulkan-headers`, `vulkan-loader`, `vulkan-validationlayers` (仅 `Develop` 对应的 `validation` feature) 与 host 工具 `shader-slang` 全部纳入 [`Engine/vcpkg.json`](../../vcpkg.json), 并用 `overrides` 锁定版本与 `port-version`.
2. **禁止隐式回退系统路径**: `slangc` 仅从 vcpkg host 工具目录查找 (`NO_DEFAULT_PATH`), 并在每次配置时清除旧缓存变量; 所有链接 Vulkan 的目标优先注入 `find_package(Vulkan 1.4 REQUIRED)` 选定的头文件目录 (`SYSTEM BEFORE`).
3. **项目本地验证层隔离**: `Develop` 构建将优化构建的 validation layer DLL 与 manifest 部署至可执行文件旁 `VulkanLayers/`, 程序启动在 GLFW 初始化前将进程级 `VK_LAYER_PATH` 指向该目录; GPU 测试校验实际加载的 DLL 路径. `Release` 构建不获取也不部署验证层.
4. **单库升级依赖**: 日常依赖升级仅修改目标库 `overrides`, 独立评估 `builtin-baseline` 滚动.

## 权衡与后果

- **收益**: 克隆仓库后无需手动下载安装 Vulkan SDK 即可复现一致的头文件, Shader 编译器与验证层版本, 彻底消除跨机环境漂移.
- **代价**: 首次配置 `Develop` 需要下载 Slang 并编译 `vulkan-validationlayers` 及其依赖 (后续可通过 vcpkg 二进制缓存复用); 运行图形程序仍依赖操作系统安装的 Vulkan 1.4 显卡驱动.
