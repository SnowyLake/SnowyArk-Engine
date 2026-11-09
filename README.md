# SnowyArk Engine

基于 C++20 的实时渲染引擎, 目标跨平台渲染, 当前仅支持 Vulkan; 兼容 ECS 与脚本组件两套编程模式, AI friendly.

## 开始使用

在 Windows 上使用 MSVC x64, CMake, Ninja 和 vcpkg 构建. 运行编辑器和 GPU 测试需要 Vulkan 1.4 GPU. Slang 与 validation layer 由项目获取, 无需安装 Vulkan SDK. 具体要求见 [环境准备](Engine/Docs/Building.md#环境准备).

在已设置 `VCPKG_ROOT` 的 MSVC x64 开发者 PowerShell 中, 从仓库根目录执行:

```powershell
cd Engine
cmake --preset Develop
cmake --build Build/Develop
ctest --preset Develop
```

Release 构建, 测试和 Rider 设置见 [构建与运行](Engine/Docs/Building.md).

## 开发文档

[文档目录](Engine/Docs/README.md) · [架构与当前范围](Engine/Docs/Architecture.md) · [构建与运行](Engine/Docs/Building.md) · [GAL 契约](Engine/Docs/GAL.md) · [测试](Engine/Docs/Testing.md) · [第三方依赖](Engine/Docs/Dependencies.md)

## 许可证

引擎自有代码使用 [MIT License](LICENSE). 示例模型和纹理的独立许可见 [VikingRoom.LICENSE.txt](Engine/Assets/Models/VikingRoom.LICENSE.txt).
