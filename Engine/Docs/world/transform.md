# 变换与父子层级

本文说明 [`Transform`](../../Source/Runtime/Transform/Transform.h) 的局部/世界变换语义, 欧拉角连续编辑提示, 即时求值与 [`TransformSystem`](../../Source/Runtime/Transform/TransformSystem.h) 帧末批量刷新, `SetParent` 的 `KeepLocal` / `KeepWorld` 约束以及层级启停与销毁行为. 底层数学算法与坐标系约定见 [数学与坐标系](../core/math-and-coordinates.md).

## 组件归属与层级存储

- 每个由 `Scene::CreateEntity` 创建的实体都强制拥有唯一的 `Transform` (通过 `Entity::GetTransform()` 访问), 重复添加或移除均报错.
- 父子关系保存在 `Scene` 内部 `Entity::Info` 的带代际 `Entity` 句柄中, 不保存可能因 EnTT 重排失效的 `Transform*`. `GetParent()`, `GetChildCount()` 与 `GetChild(index)` 按挂接顺序即时反映关系 (子索引越界报错).
- `Transform` 可作为脱离 `Scene` 的独立值使用并查询矩阵, 但脱离 `Scene` 时禁止调用 `SetParent`.
- **复制与移动**:
  - 复制构造复制局部 TRS 与局部 Euler hint, 重置实体归属且不复制层级, 世界缓存重算.
  - 复制赋值保留目标实体及其父子关系, 覆写局部 TRS 与 hint 并标脏整棵目标子树.
  - 移动操作专供 EnTT 存储重排使用, 禁止手动移动或交换已挂载的 `Transform`.

## 局部与世界变换

TRS, 世界缓存 (`m_LocalToWorld`, `m_WorldRotation`) 与脏标记均为私有成员, 不暴露可写字段或直接的世界矩阵 setter. 默认局部位置为 `(0, 0, 0)`, 旋转为单位四元数, 缩放为 `(1, 1, 1)`.

| 接口 | 语义与错误处理 |
| --- | --- |
| `GetLocalPosition` / `SetLocalPosition` | 相对父节点的位置; 要求有限值 |
| `GetLocalRotation` / `SetLocalRotation` | 相对父节点的四元数旋转; 要求有限且非零, 自动归一化 |
| `GetLocalEulerAngles` / `SetLocalEulerAngles` | 相对父节点的 Z → X → Y 角度制欧拉角; getter 返回 `[0, 360)`, setter 同步记录原始输入至 hint |
| `GetLocalEulerAnglesHint` | 返回接近历史编辑提示的等价局部欧拉角并更新 hint (不修改权威四元数) |
| `GetLocalScale` / `SetLocalScale` | 相对父节点的各轴缩放; 要求有限值, 允许 `0` 与负值 |
| `GetWorldPosition` / `SetWorldPosition` | 世界位置; 写入通过父世界矩阵求逆换算. 父矩阵不可逆或结果非有限时返回 `false` 且保留原值 (不求伪逆) |
| `GetWorldRotation` / `SetWorldRotation` | 按父链四元数乘积 `parentWorldRotation * localRotation` 合成的世界旋转; 写入通过父世界旋转求逆换算 (不依赖缩放求逆) |
| `GetWorldEulerAngles` / `SetWorldEulerAngles` | 世界四元数的 Z → X → Y 角度制表示 |
| `GetLocalToWorld` | 返回列主序完整世界矩阵 `parentWorld * (T * R * S)` 的缓存只读引用 |

- **剪切与负缩放**: 局部矩阵按 `T * R * S` 组合, 非均匀缩放叠加旋转在世界矩阵中产生的剪切完整保留在 `m_LocalToWorld` 中. 世界旋转仅由四元数乘积定义, 不从带剪切矩阵分解, 也不将负缩放反射折入四元数; 引擎不提供语义不唯一的世界 scale setter.

## 欧拉角与连续编辑提示

Transform 的旋转权威数据始终为归一化四元数. 普通 `GetLocalEulerAngles` / `GetWorldEulerAngles` 仅调用无状态 `Math::QuaternionToEuler` 返回 `[0, 360)` 规范角度, 不受编辑历史影响.

每个 `Transform` 额外维护私有 `m_LocalEulerHint` (仅存于内存, 不参与矩阵或世界旋转计算) 以支撑连续编辑体验:

- `SetLocalEulerAngles` 直接将原始输入 (支持负角与多圈角度) 写入 hint.
- `GetLocalEulerAnglesHint()` 调用 `Math::ClosestEulerAngles`, 在旋转与 hint 等价时保留原数字, 否则在等价表示与 `360°` 周期内选出最接近历史 hint 的结果并更新 hint.
- Inspector 通过 `GetLocalEulerAnglesHint()` 读取 `Rotation` 并通过 `SetLocalEulerAngles()` 写回; 切换选择后各自保留多圈输入; 外部修改四元数, Gizmo 拖拽或 `KeepWorld` 重挂时沿用旧 hint 作为参考; `KeepLocal` 与失败的重挂不改变局部 hint.

## 即时求值与 `TransformSystem` 批量刷新

- **写后即读**: 任意局部 setter 同步写入 TRS 并将自身及所有子孙标脏 (已脏子树短路跳过). 查询任一脏节点的世界属性或矩阵时, 自动沿父链递归刷新, 保证脚本内修改后立即读取即可得到最新世界变换:

  ```cpp
  auto& transform = GetEntity().GetTransform();
  transform.SetLocalPosition({ 1.0f, 2.0f, 3.0f });
  const glm::mat4 worldMatrix = transform.GetLocalToWorld();
  ```

- **帧末批量刷新**: 内建 `TransformSystem` 在 `World::Update` 的 `LateUpdate` 与删除清理之后 (未请求关闭时) 按父先子后顺序批量刷新全部存活层级 (含 inactive 节点), 与即时查询共享同一计算逻辑, 不引入常规帧动态分配或 GPU 等待.
- **矩阵引用期限**: `GetLocalToWorld()` 返回 `mutable` 缓存字段的 `const glm::mat4&`, 后续重算会覆写其内容, 组件移除或 EnTT 存储重排会使其失效; 需要长期快照时须按值拷贝. `const` 查询也会按需更新缓存, 遵循当前单线程模型.

## 重设父节点 (`SetParent`)

`SetParent(parent, mode)` 同步更新父子双向列表 (`parent = {}` 表示脱离为根节点):

- **`TransformParentMode::KeepLocal`**: 保留局部 TRS, 世界变换随新父节点改变; 允许零缩放父级与世界剪切.
- **`TransformParentMode::KeepWorld`** (默认): 严格要求**同时保留完整世界矩阵与四元数世界旋转**. 先计算候选局部 TRS 并校验重建误差, 通过后再原子提交图与数据; 若父矩阵不可逆或无法无损同时满足两项条件 (例如带镜像的父级叠加旋转子节点), 返回 `false` 并保持原父节点与 TRS 不变, 不静默回退 `KeepLocal` 或做有损分解.
- 设置为当前相同父节点恒成功且无操作 (含零缩放父级).
- 自环, 将子孙设为父节点, 跨 `Scene`, 失效句柄或任一端待销毁均抛异常拒绝; 删除清理与 `World` 关闭阶段禁止重挂. 遍历直接子节点期间若需调整层级, 应先记录操作并在枚举结束后提交.

## 启停与子树销毁

- 重挂后 `IsActiveInHierarchy()` 与 `Scene::IsActive()` 立即反映新祖先的启用状态; 脚本 `OnEnable` / `OnDisable` 仍由 `ScriptSystem` 阶段对账统一送达.
- `Scene::DestroyEntity(parent)` 立即标记整棵后代子树待销毁, 阻断脚本更新与渲染提取. 清理批次完成脚本回调与释放后, `Scene` 先统一解除该批父子链接再删除实体组件, 避免清理期间产生悬空父句柄.

## 设计边界

核心设计取舍 (结合 Unity Transform 即时求值与 Unity Entities 批量刷新的混合策略, 以及严格的 `KeepWorld` 原子语义) 详见 [ADR-0003](../decisions/0003-transform-coordinate-and-keepworld.md). 当前尚未实现多线程变换任务, 物理/动画同步点, 渲染插值, 独立 `PostTransformMatrix` 与层级序列化, 深层大规模层级的性能基准亦尚未建立.
