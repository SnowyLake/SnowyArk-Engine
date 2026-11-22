# 数学与坐标系约定

本文说明 SnowyArk 对 GLM 数学类型的使用方式, [`Core/Math.h`](../../Source/Runtime/Core/Math.h) 提供的无状态共享算法, 引擎统一的右手坐标系约定, 以及 Z → X → Y 角度制欧拉角与精度边界.

## 类型策略与职责边界

- **直接使用 GLM 值类型**: 引擎直接使用 `glm::vec2/3/4`, `glm::quat` 与 `glm::mat4`, 不额外封装自定义 Vector / Quaternion 类, 也不对 `glm::dot`, `cross`, `normalize`, `inverse`, `translate`, `radians` 等常规运算做逐项包装.
- **`Math` 的职责边界**: `Math` 位于 `Runtime/Core`, 是无状态静态类, 只承载跨模块共享的有限值校验与引擎统一的旋转转换, 不依赖 `World`, `Transform` 或 `Editor`. 局部/世界变换状态, 父子层级, dirty 传播, 欧拉角显示提示 (`hint`) 与 `KeepWorld` 判定归属 [Transform](../world/transform.md).

## 坐标系与矩阵约定

- **空间坐标系**: 统一采用 **右手坐标系** 与 **Z 轴向上** (同时适用于场景世界空间与编辑器相机).
- **列向量与矩阵乘法**: 采用列向量与列主序矩阵, 局部变换矩阵按 `T * R * S` 组合, 子节点世界矩阵为 `parentWorld * localMatrix`, 顶点变换顺序为 `projection * view * model * position`.
- **深度范围与投影**: 统一使用 **`[0, 1]` 深度范围**, 显式调用 `glm::lookAtRH` 与 `glm::perspectiveRH_ZO`, 不依赖 GLM 全局配置宏.
- **Y 轴翻转**: 模型渲染 pass 通过 **负高度 viewport** 翻转 Y 轴, 投影矩阵不对 Y 取反; 全屏合成 pass 使用正高度 viewport. 详见 [渲染管线与 Shader](../graphics/rendering-pipeline.md).

## 有限值校验 (`Math::IsFinite`)

- 为 `float`, `double`, `glm::vec2`, `vec3`, `vec4`, `quat` 与 `mat4` (全部 16 个分量) 提供重载, 不抛异常; `double` 重载保留其原生数值范围, 不降精度到 `float`.
- 引擎自有源码与测试统一调用 `Math::IsFinite`; `std::isfinite` 仅用于 `Math` 内部标量实现.
- **语义边界**: "有限" 仅表示不含 `NaN` 或 `±Inf`, **不代表**可归一化, 单位长度或可逆 (零四元数与零矩阵均返回 `true`). 业务约束由调用方自行校验 (如 `Transform` setter 抛异常, `Gizmo` 返回 `false`, Inspector 拒绝输入).

## 四元数与欧拉角

所有欧拉角接口统一使用 **角度制 (degrees)**, 向量分量按 `(x, y, z)` 排列, 采用 **外旋 Z → X → Y 顺序** (与 Unity 默认 Transform 顺序一致; 对列向量四元数组合为 `qY * qX * qZ`). 该约定只规定旋转分解/组合顺序, 不改变引擎的右手系与 Z 轴向上约定; GLM 内置欧拉角函数不作为本约定的替代入口.

| 接口 | 输入要求与行为 |
| --- | --- |
| `Math::NormalizeQuaternion(rotation)` | 接受有限且非零四元数, 先按最大分量缩放以稳定极大或极小模长, 返回单位四元数 |
| `Math::EulerToQuaternion(eulerDegrees)` | 接受有限的正负角及多圈角度, 返回 Z → X → Y 对应的单位四元数 |
| `Math::QuaternionToEuler(rotation)` | 归一化有限非零四元数, 返回每轴位于 `[0, 360)` 的规范欧拉角 |
| `Math::ClosestEulerAngles(rotation, hintDegrees)` | 无状态选解: 姿态与 `hintDegrees` 等价时保留原数字, 否则在两支等价解与 `360°` 周期中选取最接近 `hintDegrees` 的角度 |

```cpp
#include <Runtime/Core/Math.h>

const glm::quat rotation = SnowyArk::Math::EulerToQuaternion({ 30.0f, 40.0f, 50.0f });
const glm::vec3 canonicalDegrees = SnowyArk::Math::QuaternionToEuler(rotation);
```

- **错误处理**: 上述旋转接口遇到 `NaN` / `Inf` 或零四元数时通过 `Log::Fatal` 抛异常, 不静默回退为单位四元数. 已知合法的内部单位四元数乘积可直接调用 `glm::normalize`.
- **普通转换不保留圈数**: `QuaternionToEuler` 不恢复原输入的整圈数或特定分支; 需要累计转动圈数的逻辑应自行维护标量累加值.

## 奇异点与连续显示精度

- **万向节奇异点**: X 轴接近 `±90°` 时存在欧拉角奇异性, 无法保证任意连续旋转轨迹下三个显示分量都保持连续.
- **多圈显示误差上限**: `ClosestEulerAngles` 的旋转等价容差受 `float` 精度约束 (约 `0.0115°`); 当圈数过大导致无法在该容差内表示目标姿态时会丢弃多余圈数. 本实现不承诺在全部极端数值边界逐项复刻 Unity 输出.
- 选解提示在对象上的保存与 Inspector 同步机制见 [变换与父子层级](../world/transform.md#欧拉角与连续编辑提示), 对应决策背景见 [ADR-0003](../decisions/0003-transform-coordinate-and-keepworld.md).
