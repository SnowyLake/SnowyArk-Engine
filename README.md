# SnowyArk Engine

C++20 实时渲染引擎, 当前使用 Windows / Vulkan 1.4, 提供 GAL, 离屏渲染和 Dear ImGui 编辑器入口. 引擎架构, 对象模型和渲染管线仍在持续建设.

## 目录

- [开始使用](#开始使用)
- [开发文档](#开发文档)
- [许可证](#许可证)

## 开始使用

准备 MSVC x64 (含英文编译器资源), CMake 3.24+, Ninja 和 vcpkg. 运行需要 Vulkan 1.4 GPU; Slang 和 validation layer 由项目获取, 无需本机 Vulkan SDK.

在 MSVC 开发者终端设置 `VCPKG_ROOT`, 然后执行:

```sh
cd Engine
cmake --preset Develop
cmake --build Build/Develop
ctest --preset Develop
```

在同一终端运行 `Build/Develop/Source/Editor/SnowyArkEditor.exe`. Rider 打开 `Engine/` 并选择 `Develop` 配置和 `SnowyArkEditor` 目标.

## 开发文档

[文档目录](Engine/Docs/README.md) · [架构与当前范围](Engine/Docs/Architecture.md) · [构建与运行](Engine/Docs/Building.md) · [GAL 契约](Engine/Docs/GAL.md) · [测试](Engine/Docs/Testing.md)

## 许可证

引擎代码使用 [MIT License](LICENSE). 示例模型和纹理的独立许可见 [VikingRoom.LICENSE.txt](Engine/Assets/Models/VikingRoom.LICENSE.txt).
