# Transform 与父子层级

## 目录

- [组件与层级归属](#组件与层级归属)
- [局部与世界变换](#局部与世界变换)
- [欧拉角与连续显示](#欧拉角与连续显示)
- [脚本读取与批量更新](#脚本读取与批量更新)
- [重设父节点](#重设父节点)
- [启停与销毁](#启停与销毁)
- [设计依据与范围](#设计依据与范围)

## 组件与层级归属

每个 `Scene::CreateEntity` 创建的实体都带有唯一的 [Transform](../Source/Runtime/Transform/Transform.h), 通过 `Entity::GetTransform()` 访问. 重复添加和移除 Transform 都会报错. 可写 registry 是高级接口, 不能绕过 Scene 的创建、销毁和层级管理约束.

Scene 在私有 `EntityInfo` 中维护父节点和子节点列表, 关系使用带代际的 `Entity` 句柄, 不保存可能因 EnTT 重排失效的组件指针. `GetParent()` 返回父实体, 默认空句柄表示根; `GetChildCount()` 和 `GetChild(index)` 按当前挂接顺序枚举直接子节点. 子索引越界会报错. 关系变更立即更新双方列表, 不等待下一帧修复.

Transform 可以作为脱离 Scene 的值使用. 复制构造复制局部 TRS 和欧拉角显示提示, 新副本不绑定实体、不复制层级, 世界缓存重新计算. 复制赋值保留目标实体及其父子关系, 复制局部 TRS 和显示提示并使目标子树失效. 移动操作供 EnTT 存储搬迁使用, 不手动移动或交换已挂载的组件. 脱离 Scene 的 Transform 可以读取矩阵, 但不能设置父节点.

## 局部与世界变换

TRS、世界缓存和 dirty 都是私有成员, 不提供可写字段或世界矩阵 setter. 默认局部位置为零, 旋转为单位四元数, 缩放为一.

| 接口 | 语义 |
| --- | --- |
| `GetLocalPosition` / `SetLocalPosition` | 相对父节点的位置 |
| `GetLocalRotation` / `SetLocalRotation` | 相对父节点的四元数旋转 |
| `GetLocalEulerAngles` / `SetLocalEulerAngles` | 相对父节点的欧拉角, 单位为度, Z → X → Y 顺序 |
| `GetLocalScale` / `SetLocalScale` | 相对父节点的各轴缩放, 支持负值和零 |
| `GetWorldPosition` / `SetWorldPosition` | 世界位置; 写入通过父世界矩阵的逆换算 |
| `GetWorldRotation` / `SetWorldRotation` | 父链四元数乘积定义的世界旋转; 写入通过父世界旋转的逆换算 |
| `GetWorldEulerAngles` / `SetWorldEulerAngles` | 世界四元数的欧拉角表示, 单位为度, Z → X → Y 顺序 |
| `GetLocalEulerAnglesHint` | 用于编辑显示, 返回接近该 Transform 历史提示的等价局部欧拉角, 并更新提示 |
| `GetLocalToWorld` | 根据当前整个父链取得完整世界矩阵 |

位置、缩放必须有限, 旋转必须有限且非零; 非法输入抛出异常并保留原值, 合法旋转会归一化. `SetWorldPosition` 在父矩阵不可逆或换算结果无法表示为有限值时返回 `false`, 不改变局部位置. 该接口不求伪逆, 零缩放父级下可改用局部位置接口. 世界旋转写入不依赖缩放矩阵的逆.

采用列向量, 局部矩阵为 `T * R * S`, 子节点世界矩阵为 `parentWorld * localMatrix`. 非均匀缩放与旋转可以在世界矩阵中形成剪切, 矩阵完整保留该结果. 世界旋转单独按 `parentWorldRotation * localRotation` 合成, 不从剪切矩阵分解, 也不将负缩放反射计入四元数. 因此旋转表示的方向与镜像、剪切后的几何基向量可能不同. 不提供含义不唯一的世界 scale setter.

Inspector 编辑局部 TRS. Gizmo 使用世界位置与世界四元数建立旋转基, 平移和旋转通过世界接口写回, 缩放修改局部各轴数值并保留符号. 这不要求把带剪切的世界矩阵强行分解为局部 TRS. 数学与渲染约定见 [顶点与矩阵](Assets.md#顶点与矩阵).

## 欧拉角与连续显示

Transform 的欧拉角接口使用角度制和 ZXY 顺序, 调用无状态的 `Math` 算法. 转换、归一化和输入规则见 [数学接口与 GLM](Math.md#四元数与欧拉角). hint 的保存和推进由 Transform 负责; 父链求逆检查和 KeepWorld 重挂也保留在 Transform 中.

两个普通 getter 从当前四元数提取一组等价角度, 每个分量位于 `[0, 360)`, 不依赖编辑器的读取历史. setter 接受有限的正负角度和多圈角度, 拒绝 NaN / Inf 并保留原状态. 世界 setter 先构造目标世界四元数, 再通过已有世界旋转接口换算为局部旋转. Transform 的旋转仍以归一化四元数为准, 世界查询与 dirty 传播沿用原有机制.

例如 `SetLocalEulerAngles({ 0.0f, 0.0f, 450.0f })` 与绕 Z 轴旋转 90° 表示相同姿态. 普通 getter 不保证返回原输入的三个数字或整圈数; 欧拉角在 X 接近 ±90° 时存在奇异性, 也可能返回另一组等价角度. 需要累计转动圈数的脚本应自行保存累计角度, 不依赖 getter 恢复历史.

每个 Transform 保存一个局部 Euler hint, 作为编辑显示的参考. 局部欧拉角 setter 保存原始输入; `GetLocalEulerAnglesHint()` 根据当前局部四元数返回接近 hint 的等价角度并更新 hint. 姿态与 hint 一致时保留原数字, 否则在等价表示与 360° 周期中选择接近历史值的结果. hint 允许负角度和多圈角度, 不参与世界矩阵或世界旋转计算.

Inspector 通过 hint 读取 Rotation, 通过局部欧拉角 setter 写入. 切换选择后提示仍属于原 Transform; 控件未编辑时每帧同步, 因而脚本把 90° 改成 450° 时, 即使姿态相同, 显示也会更新. 四元数 setter、Gizmo 和 KeepWorld 重挂保留旧 hint 作为下次选解的参考; 世界欧拉角不能直接作为局部 hint 使用. KeepLocal 和失败的重挂不改变局部提示.

提示查询会保存新的显示结果, 用于连续编辑, 不修改权威四元数. 奇异点和大圈数的显示限制见 [连续显示与精度](Math.md#连续显示与精度). hint 当前随组件存在于内存中, 尚未序列化.

## 脚本读取与批量更新

局部 setter 同步写入 TRS, 并将自身和子孙的世界缓存标脏. 已经标脏的子树不重复遍历. 查询脏子节点时先更新父节点, 再重算自身, 因此脚本中的写后即读立即生效, 不需要手动更新系统. 无变化的矩阵查询复用缓存.

```cpp
auto& transform = GetEntity().GetTransform();
transform.SetLocalPosition({ 1.0f, 2.0f, 3.0f });
const auto worldMatrix = transform.GetLocalToWorld();
```

[TransformSystem](../Source/Runtime/Transform/TransformSystem.h) 是 World 内建系统, 在所有脚本和用户系统的 LateUpdate、删除清理结束之后, 按父先子后的顺序刷新存活层级. 这个阶段包含 inactive 节点, 使用与即时查询相同的缓存更新逻辑, 不增加常规帧分配或 GPU 等待. 重挂节点时子列表扩容可能分配内存. 渲染提取随后复制当前世界矩阵, 不保存组件引用. 清理期间请求关闭时跳过批量刷新; 关闭回调中仍存活的组件可以正常读写 TRS 和查询世界矩阵.

`GetLocalToWorld()` 返回缓存的只读引用. 后续重算会覆盖该对象, 需要快照时按值复制. 保存引用本身不会触发更新; 修改自身或祖先后, 应重新调用 getter, 不依赖某个后续帧来获得即时结果. 缓存字段为 `mutable`, const 查询也可能更新缓存; 所有访问遵循当前单线程对象模型.

## 重设父节点

`SetParent(parent, mode)` 修改当前实体的父节点; `parent = {}` 表示脱离父节点成为根. 模式为 `TransformParentMode::KeepLocal` 或默认的 `KeepWorld`.

- `KeepLocal` 保留局部 TRS, 挂接后世界变换随新父节点改变. 它允许零缩放父级和世界剪切.
- `KeepWorld` 同时保留完整世界矩阵与上述四元数世界旋转. 实现先求候选局部 TRS 并验证重建误差, 成功后再更新图和数据. 父矩阵不可逆, 或候选变换无法同时满足这两个条件时返回 `false`, 原父节点和 TRS 保持不变. 不自动退回 KeepLocal 或有损分解.

KeepWorld 比单纯的矩阵 TRS 分解更严格. 例如镜像父级与旋转子节点的组合, 即使存在另一组四元数和有符号缩放能表达相同矩阵, 也可能无法同时保留当前世界四元数. 需要改变这一语义时应由调用方明确选择, 不能用轴长近似悄悄丢弃剪切. 设置相同父节点为成功的无操作, 包括零缩放父级.

自环、将子孙设为父节点、跨 Scene、失效句柄以及任一端待销毁的关系都会被拒绝并抛出异常. 重挂可在普通脚本和系统更新中进行, 不创建或移除 registry 组件; 删除清理与关闭阶段禁止重挂. 枚举子节点期间若要改变关系, 先记录操作, 再在枚举结束后执行.

## 启停与销毁

`IsActiveSelf()` 只反映实体自身开关. `IsActiveInHierarchy()` 和 `Scene::IsActive()` 要求自身及所有祖先 active 且未待销毁. 重挂后查询立即反映新的祖先状态; 脚本启停通知继续由 ScriptSystem 的阶段对账处理, setter 不同步递归执行脚本回调. inactive 层级仍可查询和编辑 Transform.

`DestroyEntity(parent)` 当场标记整个子树待销毁, 立即停止其后续脚本更新并从渲染提取中排除. 当前清理批次的所有脚本回调及脚本释放完成后, Scene 先解除该批的父子链接, 再删除组件, 避免子节点访问已销毁的父句柄. OnDestroy 中新请求删除的其他子树按既有有限批次规则留到下一次清理. 全部关闭回调完成后才清空 Scene. 详细生命周期见 [场景与对象模型](ObjectModel.md).

## 设计依据与范围

设计核对了本地 Unity 2019 原生源码、Entities 1.4.8 和 Entities Graphics 1.4.21. 采用它们的职责划分, 不承诺 API 或所有数学边界与 Unity 一致.

| 来源 | 已核对的行为 | 本项目的选择 |
| --- | --- | --- |
| Unity `Runtime/Transform/TransformHierarchy.h`, `Transform.cpp` | setter 修改局部数据, 世界矩阵查询沿父链即时计算; 变化通知由各消费者处理 | 脚本世界查询保证即时正确, 修改入口封装在 setter |
| Unity `Runtime/Graphics/RendererUpdateManager.cpp`, `Runtime/Core/Callbacks/PlayerLoopCallbacks.h` | 脚本 LateUpdate 后更新 renderer; 物理另有同步入口 | 保留内建批量更新阶段, 当前放在 LateUpdate 和删除清理之后 |
| Entities `Unity.Transforms/LocalToWorld.cs`, `LocalToWorldSystem.cs`, `TransformHelpers.cs` | LocalToWorld 是批量更新的渲染用矩阵, 模拟期间可能过期; 即时计算另走父链 helper | 通过同一刷新逻辑同时支持即时查询与批量更新, 不把滞后缓存暴露成实时值 |
| Entities `Unity.Transforms/ParentSystem.cs`, `Parent.cs` | Parent 为权威关系, 系统延迟维护 Child; 父销毁不等同于 GameObject 子树销毁 | Scene 同步维护父子图, 采用明确的子树销毁语义 |
| Unity `SetGlobalMatrixLossy` 与 Entities `LocalTransform.FromMatrixSafe` | 非均匀缩放和剪切无法总是无损压回 TRS | 保留完整世界矩阵, 不可表达的 KeepWorld 操作原子失败 |

当前没有多线程变换任务、物理同步、动画驱动、渲染插值、独立 PostTransformMatrix 或层级序列化. 新增消费者时需要定义自己的读取阶段, 不把现有帧末刷新视为所有未来消费者的统一同步点. 深层、大规模层级的更新成本尚未建立性能基准.
