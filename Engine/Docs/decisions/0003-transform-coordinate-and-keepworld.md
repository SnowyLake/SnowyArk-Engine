# ADR-0003: 右手 Z-up 坐标系, Unity ZXY 欧拉角与严格原子 `KeepWorld` 重挂

- **状态**: Accepted
- **影响范围**: `Engine/Source/Runtime/Core/Math.*`, `Engine/Source/Runtime/Transform/`, `Engine/Source/Runtime/Rendering/`, `Engine/Source/Editor/UI/`

## 背景

在场景层级变换, 渲染管线与编辑器 Inspector/Gizmo 之间, 常见两类长期隐患:

- 渲染坐标系, 欧拉角旋转顺序与编辑显示约定不统一, 导致脚本写值, Inspector 显示与 Gizmo 拖拽行为互相打架.
- 存在非均匀缩放或负缩放父节点时, 强行对含剪切的世界矩阵做有损 TRS 分解会悄悄破坏几何形状或旋转四元数; 而单纯依赖帧末批量更新又会导致脚本内"改完立即读世界矩阵"读到过期值.

## 决策

1. **直接使用 GLM 值类型**: 不自建 Vector/Quaternion 包装类; `Core/Math` 仅提供跨模块共享的 `IsFinite` 重载与旋转转换算法.
2. **渲染空间约定**: 统一采用 **右手坐标系**, **Z 轴向上** 与 **`[0, 1]` 深度范围** (`lookAtRH` / `perspectiveRH_ZO`), 模型 pass 通过负高度 viewport 翻转 Y 轴而不改动投影矩阵.
3. **角度制 Z → X → Y 欧拉角 + 每实例显示提示**: 旋转权威数据为归一化 `glm::quat`, 欧拉角统一采用角度制外旋 Z → X → Y (`qY * qX * qZ`); 每个 `Transform` 内嵌 `m_LocalEulerHint`, 配合 `Math::ClosestEulerAngles` 让 Inspector 在切换选择与外部旋转时保持多圈连续编辑体验.
4. **即时求值与帧末批量刷新统一逻辑**: 局部 setter 标脏子树, 任意世界查询沿父链即时刷新缓存 (参考 Unity Transform), 同时保留 `TransformSystem` 在帧末按父先子后批量刷新 (参考 Unity Entities `LocalToWorldSystem`), 两者复用同一求值实现.
5. **严格原子 `KeepWorld` 重挂**: `m_LocalToWorld` 完整保留非均匀缩放产生的世界剪切, 世界旋转独立按四元数乘积定义; `SetParent(parent, KeepWorld)` 要求候选局部 TRS 能同时无损重建完整世界矩阵与世界四元数, 否则返回 `false` 并保持原父节点与原数据不变, 不静默退回 `KeepLocal` 或做有损矩阵分解.

## 权衡与后果

- **收益**: 脚本写后即读永远准确, 渲染提取直接读取刷新后的矩阵, 编辑器层级操作不会在镜像/剪切组合下静默破坏场景数据.
- **代价**: 在零缩放父级或特定镜像父级+旋转子节点组合下, `SetWorldPosition` / `KeepWorld` 会显式失败并要求调用方改用局部接口或 `KeepLocal`; X 接近 `±90°` 的万向节奇异点与 `float` 精度仍限制极端多圈 Euler hint 连续性.
