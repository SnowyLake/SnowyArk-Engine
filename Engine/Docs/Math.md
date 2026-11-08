# 数学接口与 GLM

## 目录

- [类型与职责](#类型与职责)
- [有限值判断](#有限值判断)
- [四元数与欧拉角](#四元数与欧拉角)
- [连续显示与精度](#连续显示与精度)

## 类型与职责

引擎直接使用 GLM 的向量、矩阵和四元数类型. [`Math`](../Source/Runtime/Core/Math.h) 是无状态的静态类, 提供共享判断和引擎约定的旋转转换. 不需要创建 Scene 或 Transform, 也不引入另一套 Vector 或 Quaternion 数据类型.

Unity 的 `Quaternion.Euler` 属于实际保存四元数数据的值类型. 本项目的值类型是 `glm::quat`, 因此使用 `Math::EulerToQuaternion` 明确转换方向, 不创建只存静态方法的空 Quaternion 类. `glm::dot`, `cross`, `normalize`, `inverse`, `translate` 和 `radians` 等普通运算继续直接使用, Math 不逐项包装 GLM.

Math 位于 `Runtime/Core`, 使用 GLM 和同模块的错误报告, 不依赖 World、Transform 或 Editor. Time 等 Core 组件可以直接使用它, 不产生对其他引擎模块的反向依赖. 局部与世界状态、父子关系、dirty 传播和 Euler hint 的保存属于 [Transform](Transform.md). 父链零缩放检查、KeepWorld 可表达性和相机控制参数也由所属对象处理.

## 有限值判断

`Math::IsFinite` 为 `float`, `double`, `glm::vec2`, `vec3`, `vec4`, `quat` 和 `mat4` 提供重载. 标量或所有分量均不是 NaN 或正负无穷时返回 `true`, 检查不抛异常. 矩阵检查覆盖全部 16 个分量; double 检查保留其数值范围, 不转换成 float.

有限不等于可归一化、单位长度或可逆: 零四元数和零矩阵仍通过此判断. 调用方继续负责业务约束和失败处理, 例如 Transform setter 抛出异常, Gizmo 返回 `false`, Inspector 拒绝非法输入. 产品代码和测试统一使用 `Math::IsFinite`; `std::isfinite` 仅用于 Math 内部的标量实现, 复合值检查复用标量重载.

## 四元数与欧拉角

| 接口 | 输入与结果 |
| --- | --- |
| `NormalizeQuaternion(rotation)` | 接受有限且非零的四元数, 返回单位四元数; 先按最大分量缩放以处理很大或很小的幅值 |
| `EulerToQuaternion(eulerDegrees)` | 接受有限的正负角度和多圈角度, 返回单位四元数 |
| `QuaternionToEuler(rotation)` | 接受有限且非零的四元数并归一化, 返回每轴 `[0, 360)` 的规范欧拉角 |
| `ClosestEulerAngles(rotation, hintDegrees)` | 根据有效四元数和有限参考角度选取接近 hint 的欧拉角; 函数自身不保存提示 |

这些旋转接口的非法输入通过 `Log::Fatal` 抛出异常, 不自动替换为单位四元数. `NormalizeQuaternion` 用于需要这一校验契约的入口; 已知有效的内部单位四元数乘积可以直接用 `glm::normalize`.

欧拉角统一使用度数, 向量分量按 `(x, y, z)` 排列, 采用 Unity 传统 Transform 默认的外旋 Z → X → Y 顺序. 对列向量, 四元数组合为 `qY * qX * qZ`. 这只规定旋转顺序, 不改变引擎的右手系和 Z 轴向上约定. GLM 的欧拉角构造不作为该接口的替代入口.

```cpp
#include <Runtime/Core/Math.h>

const auto rotation = SnowyArk::Math::EulerToQuaternion({ 30.0f, 40.0f, 50.0f });
const auto canonicalDegrees = SnowyArk::Math::QuaternionToEuler(rotation);
```

普通转换不恢复原输入的整圈数或唯一的三个分量. 需要累计圈数的调用方应自行保存累计角度.

## 连续显示与精度

`ClosestEulerAngles` 在当前旋转与 hint 等价时保留原数字, 否则比较两支等价欧拉解, 并按 360° 周期选择接近 hint 的结果. 输入和输出均为度数. hint 可以包含负角和整圈数, 不改变输入四元数. Transform 如何推进提示及与 Inspector 同步, 见 [欧拉角与连续显示](Transform.md#欧拉角与连续显示).

X 接近 ±90° 时存在欧拉角奇异性, 不保证所有旋转轨迹的三个显示分量始终连续. 多圈提示受 float 精度限制, 候选允许约 0.0115° 的旋转舍入误差; 圈数过大、无法在该误差内表示新姿态时会丢弃圈数. 本实现不承诺在所有数值边界逐项复刻 Unity 的输出.

独立接口覆盖见 [`MathChecks.cpp`](../Tests/Core/MathChecks.cpp), Transform 与 Inspector 集成覆盖见 [测试与验证](Testing.md).
