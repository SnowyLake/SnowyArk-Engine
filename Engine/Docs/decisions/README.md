# 架构决策记录 (ADR)

本目录记录 SnowyArk 长期有效的关键架构决策及其背景, 权衡与后果, 帮助开发者与 Agent 理解"为什么采用当前设计", 避免后续演进中无意推翻既有取舍.

- 子系统文档描述**当前契约如何运作**; ADR 记录**决策为何如此制定**.
- 推翻或修订某项决策时, 应新增一条后续 ADR 或在原文档顶部更新状态 (`Accepted` -> `Superseded by NNNN`), 保留演进脉络.

## 决策目录

| 编号 | 决策主题 | 状态 | 关联文档 |
| --- | --- | --- | --- |
| [0001](0001-vcpkg-only-vulkan-toolchain.md) | 零本机 Vulkan SDK 依赖与项目本地验证层部署 | Accepted | [构建系统与依赖](../development/build-system.md) |
| [0002](0002-dual-ecs-and-script-runtime.md) | 共存 ECS 数据组件与脚本运行时, 且与图形/UI 彻底解耦 | Accepted | [场景与对象模型](../world/object-model.md) |
| [0003](0003-transform-coordinate-and-keepworld.md) | 右手 Z-up 坐标系, Unity ZXY 欧拉角与严格原子 `KeepWorld` 重挂 | Accepted | [数学与坐标系](../core/math-and-coordinates.md), [变换与父子层级](../world/transform.md) |
| [0004](0004-gal-fifo-and-explicit-sync.md) | GAL 后端严格隔离, 固定 FIFO 呈现与无回读探针测试边界 | Accepted | [图形抽象层 (GAL)](../graphics/graphics-abstraction-layer.md), [测试与验证](../development/testing.md) |
