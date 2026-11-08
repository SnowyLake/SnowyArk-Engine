# 场景与对象模型

## 目录

- [范围与职责](#范围与职责)
- [对象与组件](#对象与组件)
- [句柄与引用有效期](#句柄与引用有效期)
- [生命周期状态转移](#生命周期状态转移)
- [API 与结构修改时机](#api-与结构修改时机)
- [系统调度](#系统调度)
- [渲染接入](#渲染接入)
- [故障与场景关闭](#故障与场景关闭)
- [使用示例](#使用示例)
- [验证与后续扩展](#验证与后续扩展)

## 范围与职责

本文面向编写场景, 脚本和系统的开发者. 对象核心位于 [Runtime/World](../Source/Runtime/World/), 脚本机制位于 [Runtime/Scripting](../Source/Runtime/Scripting/), 空间变换位于 [Runtime/Transform](../Source/Runtime/Transform/). 实体和数据组件使用 EnTT 保存, 版本固定在 [依赖清单](../vcpkg.json). `World` 拥有唯一 `Scene`, 用户系统, `ScriptSystem` 和 `TransformSystem`, 统一推进帧阶段. `Scene` 保存 EnTT registry, 实体和结构修改队列; `Entity` 提供对象门面, `ScriptSystem` 驱动对象脚本, World 直接管理用户系统的注册, 执行和关闭. 这三部分只处理 CPU 数据, 不依赖窗口, GAL 或 Editor.

当前实现支持单线程 World 更新, 实体名称属性, 数据组件查询, 脚本生命周期, 对象启停, 延迟销毁, 结构修改提交和无异常关闭. `Transform`, `MeshRenderer` 和 `ScriptComponent` 继承公共基类 `Component`, 通过 `GetEntity()` 取得所属实体. `Application` 与 `RenderPipeline` 已接入场景更新和多个模型显示; [编辑器 UI](Architecture.md#编辑器-ui) 通过现有接口编辑对象和组件. 场景文件与网格/材质资产引用尚未实现. 整体状态见 [当前范围](Architecture.md#当前范围).

| 类型 | 职责 |
| --- | --- |
| [World](../Source/Runtime/World/World.h) | 拥有唯一 Scene, ScriptSystem 和用户系统列表; 管理注册, 帧阶段, 故障与关闭 |
| [Scene](../Source/Runtime/World/Scene.h) | 拥有 registry, 实体和待提交操作; 结构修改检查委托所属 World |
| [Entity](../Source/Runtime/World/Entity.h) | 保存 `entt::entity` 与借用的 `Scene*`, 提供名称属性, 组件和脚本 API |
| [Component](../Source/Runtime/World/Component.h) | 内嵌 ComponentInfo, 通过公共 `GetEntity()` 访问所属实体; 不承担脚本生命周期 |
| [ComponentInfo](../Source/Runtime/World/Component.h) | 组件内部的实体归属 metadata; 复制构造重置, 复制赋值保留目标 |
| [ScriptComponentInfo](../Source/Runtime/Scripting/ScriptComponent.h) | 脚本内部的启用状态和生命周期标志; 不重复存储实体归属 |
| 数据组件 | 保存状态, 由 `System` 批量处理, 不拥有 `Update` 生命周期 |
| [ScriptComponent](../Source/Runtime/Scripting/ScriptComponent.h) | 提供对象局部行为和生命周期回调; 不自行注册全局更新 |
| `ScriptContainer` | `Scene` 私有维护的 registry 组件, 独占脚本实例 |
| `ScriptSystem` | 脚本快照, 初始化, 启停通知, 更新和销毁 |
| [Transform](../Source/Runtime/Transform/Transform.h) | 每个实体必备的空间组件, 提供 Local/World 接口与父子关系门面 |
| [TransformSystem](../Source/Runtime/Transform/TransformSystem.h) | 传播世界缓存失效, 按父先子后顺序更新; 同时服务即时查询与帧末批量更新 |

数据组件是批处理路径, 脚本是对象局部逻辑的使用入口. 两者共享 `Scene` 数据, 由 `World` 统一调度. 脚本仍使用独立分配和虚函数调用, 不承诺与紧凑数据遍历相同的性能.

进程内同一时刻只允许一个存活的 `World`, 关闭后也须等其析构才能创建下一个. 这是单线程运行时约束, 不提供并发构造保证或全局访问入口. `Scene` 只能由 `World` 构造和销毁, 通过 `World::GetScene()` 借用; 当前不能替换或单独卸载. `World` 承担运行时调度, 不作为序列化单位; `Scene` 是未来场景持久化的边界, 多场景与序列化尚未实现.

## 对象与组件

`CreateEntity(name)` 创建实体并复制名称, 省略名称时使用空字符串. Scene 为每个实体建立一份内部 [EntityInfo](../Source/Runtime/World/Entity.h) 结构体, 以私有字段保存名称, 自身启用状态, 待销毁状态和父子关系; 脚本实例仍由独立的 `ScriptContainer` 保存. 每个实体默认拥有唯一的 `Transform`, 通过 `GetTransform()` 访问, 不能移除或重复添加. `Entity` 是可复制句柄, 不持有名称, 组件或脚本数组, 也不拥有 `Update`.

名称通过 `Entity::GetName()` 和 `SetName(std::string_view)` 访问, 复制的句柄共享同一份名称. `GetName` 返回只读 `std::string_view`; `SetName` 复制输入, 允许空字符串, 不要求名称唯一. 改名是数据修改, 可在正常更新回调中直接执行, 无须排队提交. 默认或失效句柄读写名称都会报错; 已请求销毁的实体在实际清理前可读取名称, 但不能改名. World 已请求关闭, 正在关闭, 已关闭或故障时拒绝改名; 关闭或故障清理前, 仍存活的实体名称可读.

`EntityInfo` 还预留空字符串 `Tag` 和 32 位 `LayerMask`, 暂不提供访问接口. `LayerMask` 每一位表示一个层, 可表达同时属于多个层, 默认值为 `1` (仅第 0 层); `0` 表示不属于任何层. 当前没有标签注册或查询, 层筛选及对应的渲染/物理行为, 预留字段不影响对象更新和绘制.

公共数据组件使用 `AddComponent`, `GetComponent`, `TryGetComponent`, `HasComponent` 和 `RemoveComponent`. 重复添加组件报错, 移除不存在的组件无操作. `EntityInfo`, `ScriptContainer` 和组件 metadata 不通过普通组件 API 暴露. 用户不能增删或查询 `EntityInfo` 组件, 名称和启停状态使用 Entity 的属性接口.

`Component` 位于 `Runtime/World`, 内嵌公共 metadata 并提供实体访问能力, 没有虚函数或逐帧回调. `Transform` 与 `MeshRenderer` 仍按具体类型存入 EnTT, `ScriptComponent` 仍由 `ScriptContainer` 独占持有. 启用接口与全部脚本生命周期回调保留在 `ScriptComponent`, 普通组件由相应 System 处理. 公共基类不增加基类匹配查询; 两套组件与脚本 API 继续分开使用. 自定义纯数据类型和空标签仍可不继承 `Component`.

每个组件在基类中内嵌一份 `ComponentInfo`, 每个脚本另外内嵌一份独立的 `ScriptComponentInfo`. 两个 Info 类型均为字段公开的 `struct`, 但组件持有的 `m_Info` 和 `m_ScriptInfo` 成员保持 private, 不向调用者暴露 Info 引用. metadata 不单独分配, 生命周期与所在实例一致; Scene 负责挂载时写入实体归属. 具体组件的 Info 外字段均参与其正常 C++ 复制, Info 自身的复制操作处理身份与运行状态.

组件和脚本的派生析构期间, 内嵌 Info 仍然有效. EnTT 内部搬移组件时通过移动操作转移实体归属并清空源归属, 无需 Scene 的外置 metadata 容器或释放回调. 元数据类型不通过普通组件 API 暴露.

以下约定由组件作者和调用者遵守, 不通过删除复制操作强制限制:

- 数据复制使用 const 左值源, 不对已挂载数据组件进行手动移动或交换. 右值赋值可能选择移动操作并改变实体归属; 要复制临时结果, 先将其保存为 const 局部变量.
- EnTT 数据组件必须有正确转移基类 Info 的移动构造和移动赋值. 声明析构函数或复制操作后, 应显式提供移动操作, 通常可使用 `= default`; 同时需要复制时也显式 default 复制操作. `is_move_constructible` / `is_move_assignable` 只能检查表达式合法, 无法排除右值回退到复制, 不能代替此约定.
- 自定义复制实现应调用基类复制操作, 自定义移动实现应调用基类移动操作. 字符串和容器沿用值复制, 指针和资源句柄沿用自身语义; 需要克隆资源时由具体类型明确实现.
- 给运行中的脚本赋值只替换业务字段, 不重新执行 OnCreate 或 Start. 字段若与已建立的外部资源关联, 调用方负责维持该业务不变量. 同类型自赋值应安全.

直接构造的组件尚未绑定实体, `GetEntity()` 返回默认的无效句柄. `AddComponent<T>()` 返回前为继承 `Component` 的数据组件绑定所属实体; 脚本在 `AddScript<T>()` 返回前绑定, 构造函数内还不能访问所属实体. `Component` 不延长实体或 Scene 的寿命, 也不支持经 `Component*` 删除对象.

组件支持普通复制构造和复制赋值. 复制构造会将实体归属重置为未绑定, 脚本生命周期标志重置为默认值, 启用状态默认为 true. 复制赋值保留目标全部 Info, 包括实体归属, 启用状态和已经发生的生命周期. 业务数据按各自类型的复制语义处理. Transform 复制局部 TRS 和欧拉角显示提示, 派生世界缓存失效后重新计算; 父子关系由 Scene 保存, 不随组件复制, 赋值保留目标的层级归属. 将副本传给 `AddComponent<T>` / `AddScript<T>` 后, 挂载流程为新实例绑定实体归属.

EnTT 默认将空类型作为无实例存储的标签. 标签支持添加, 存在性查询, view 查询和移除; `AddComponent<Tag>` 返回 `void`, `GetComponent` / `TryGetComponent` 不适用于这种标签. 具有实例存储的普通组件仍返回引用或指针. `MeshRenderer` 继承 `Component` 后包含内嵌 metadata, 已不属于空标签; `AddComponent<MeshRenderer>()` 返回引用, 也支持 `GetComponent` / `TryGetComponent`.

`Transform` 的 TRS 和缓存均为私有字段. 局部修改同步生效并标脏子树, 世界查询即时刷新父链, 内建 TransformSystem 在 LateUpdate 和删除清理之后批量更新. 局部与世界接口、父子关系、重挂的数学限制、复制语义及矩阵引用期限见 [Transform 与父子层级](Transform.md).

脚本通过 `AddScript<T>`, `GetScript<T>`, `HasScript<T>` 和 `RemoveScript<T>` 操作. 每个 `Entity` 只允许一个相同具体类型的实例, 查询使用精确类型匹配, 不匹配派生类型. 待销毁实例仍占用该类型直到清理结束, 防止新旧实例混淆. 查询会立即隐藏待销毁的脚本及待销毁 `Entity` 上的全部脚本.

脚本状态保存在实例内嵌的 `ScriptComponentInfo` 中; 容器条目只保存具体类型和实例的 `unique_ptr`, 查询按所属实体和具体脚本类型定位. 脚本没有独立的数值 ID. 脚本容器移动或扩容不会移动实例. 构造函数内 `GetEntity()` 尚未绑定; `SetEnabled` 直接修改同一份 Info, 不需要额外的初始启用字段.

`SetActive` 修改 `Entity` 的期望启用状态. `activeInHierarchy` 要求自身及所有祖先 active 且未待销毁, 不覆盖各节点原有的 `activeSelf`. 用户玩法系统和渲染提取通过 `Scene::IsActive(handle)` 过滤 inactive 与已请求销毁的对象. inactive 对象的矩阵同样在读取时按需更新, 清理系统不按 active 过滤.

## 句柄与引用有效期

| 返回值或身份 | 有效期与失效条件 |
| --- | --- |
| `Entity` | 借用 `Scene`; 所属 `World` 和 `Scene` 均禁止复制和移动, 必须在 `Entity` 的任何使用期间保持存活 |
| `Entity::IsValid` | 只检查仍存活的所属 `Scene` 中实体的完整 ID/版本. 默认 `Entity` 和已清理实体返回 `false`; 不能对已经析构的 `Scene` 执行此检查 |
| `Component::GetEntity()` 返回的 `Entity` | 沿用 Entity 的借用规则. 请求销毁后仍可读; 实体清理或 World 关闭后失效, World 析构后不可再使用 |
| 已请求销毁的 `Entity` | `IsValid` 暂时为 `true`, `IsDestroyRequested` 为 `true`, 不再参与脚本和玩法更新; 普通数据在实际清理前仍可读取 |
| `GetName()` 返回的 `std::string_view` | 借用 Scene 内的名称数据. 改名或 `EntityInfo` 存储重排后须重新获取; 实体清理或 Scene 关闭后不可再使用旧视图 |
| 数据组件的 `T&` / `T*` | 移除自身组件后失效; 默认存储删除其他组件, 排序或 owning group 重排也可能移动它. 结构修改后重新查询, 不跨帧缓存为默认使用方式 |
| 脚本的 `T&` / `T*` | `unique_ptr` 保证容器增长不搬动脚本本体. 实际脚本清理, `Entity` 清理或 `World` 关闭后失效 |
| 用户 `System` 引用 | 成功注册后到 `World` 关闭释放系统为止 |
| registry / view | 受 `Scene` 生存期和 EnTT 的迭代规则约束. 不跨结构提交点或回调保存 view/容器迭代器 |

`Scene::DestroyEntity` 检查 `Entity` 的 `Scene` 身份, 再检查完整实体 ID. 不用另一个 registry 对同值 ID 的 `valid` 结果判断对象归属. `System` 可以通过 `Scene::GetEntity(handle)` 将本 `Scene` 的 view 返回值包装为 `Entity`; 原始 ID 不携带 `Scene` 身份, 此入口不能接受其他 registry 的 ID. `World::Shutdown` 清空实体但保留 `Scene` 存储, 因而 `World` 尚未析构时, 旧 `Entity::IsValid` 返回 `false`. `World` 析构后不能再使用这些借用.

EnTT 默认分页存储在增长时保持组件地址, 这不包含默认删除和重排的保证. 当前没有为 `Transform` 开启特殊稳定存储. 参见 [EnTT 指针稳定性](https://github.com/skypjack/entt/wiki/Entity-Component-System#pointer-stability).

## 生命周期状态转移

每次 `World::Update` 先提交本批结构修改, 再由 `ScriptSystem::Prepare` 收集已有脚本实例的快照并处理创建, 启停和首次启动回调. 结构提交操作中添加的脚本会进入本次快照; 快照收集后, 在初始化或更新回调中添加的脚本可以立即查询和配置, 从下一次 `Update` 开始进入快照. 快照只借用实例地址, 不保存脚本容器的迭代器或条目引用.

实例用 `enabled` 保存用户设置, 用 `destroyRequested` 记录已请求销毁, 该标记在销毁回调和释放前保持为 true. `onCreateCalled`, `startCalled` 和 `onDestroyCalled` 分别记录对应的一次性回调是否已进入调用流程; 标记在调用用户代码前设置, 不表示回调成功完成. `onEnableCalled` 记录当前启用周期, 在调用 `OnEnable` 前置为 true, 在调用 `OnDisable` 前复位为 false, 不表示实例是否曾经收到过启用通知.

脚本的 `OnCreate` 是挂载后的生命周期回调, 不是 C++ 构造函数, 也不在 `AddScript` 中同步执行. 它与用户系统注册时同步执行的 `System::OnCreate` 时机不同. 脚本若在首次进入快照前被请求销毁, 可以只收到 `OnDestroy`, 不收到 `OnCreate`.

| 状态与输入 | 固定阶段的处理 | 后续状态 |
| --- | --- | --- |
| 新脚本, `Entity` 未待销毁 | 初始化阶段调用一次 `OnCreate`, 即使 `Entity` inactive 或脚本 disabled | 已 `OnCreate` |
| 已 `OnCreate`, 启用目标为 `true`, 尚未送达启用通知 | 先记录已启用, 再调用 `OnEnable` | 已启用, 等待首次 `Start` 或继续运行 |
| 已启用, 启用目标为 `false` | 先清除已启用标记, 再调用 `OnDisable` | 已停用, 保留 `Start` 是否发生的记录 |
| 已启用且当前仍允许运行, 尚未 `Start` | 先记录已 `Start`, 再调用 `Start` | 已 `Start` |
| 已 `Start`, 已送达启用通知, 当前仍启用, 无删除或关闭请求 | 调用本阶段 `Update` 或 `LateUpdate` | 状态不变 |
| 请求禁用或 `Entity` inactive | 后续 `Update`/`LateUpdate` 立即跳过; 下一次启停对账送达相应通知 | 等待对账 |
| 已 `Start` 的停用脚本请求启用 | 等待启停对账完成 `OnEnable` 后才能更新 | 不重复 `Start` |
| `RemoveScript` 或 `DestroyEntity` | 立即阻止后续更新, 固定清理阶段处理 | 已请求销毁 |
| 清理已启用脚本 | `OnDisable`, 然后 `OnDestroy`, 各自独立捕获异常 | 已销毁, 随后释放实例 |
| 清理未启用或从未 `OnCreate` 的脚本 | 只调用 `OnDestroy` | 已销毁, 随后释放实例 |

所有本帧可执行的 `OnCreate` 完成后, 捕获一次启停目标, 然后处理启停通知和 `Start`. 目标由 `Entity` active, 脚本 enabled 和删除状态共同决定. 捕获前反复启停合并为最终值, 不保证每次 setter 调用产生一条通知.

启停通知回调中产生的变化不重新计算本批目标. 例如本批目标为 enabled, 另一个 `OnEnable` 回调又请求禁用它, 本批仍可送达已经捕获的 `OnEnable`, 但当前 disabled 会阻止 `Start`/`Update`, 下一帧再送达 `OnDisable`. 删除请求优先, 尚未执行的初始化通知直接跳过, 由清理阶段完成必要的停用和销毁. 这种有限批次避免 `OnEnable`/`OnDisable` 相互调用时递归追赶状态.

每次 `Update`/`LateUpdate` 前都重新检查当前期望状态, 已送达启用通知, `Start` 标记及 `Entity`/脚本删除状态. 同实体脚本 A 禁用 `Entity` 后, 后续脚本 B 不会继续更新. 不承诺不同 `Entity` 的脚本执行先后; 有顺序依赖的批量逻辑应放进明确调度的 `System`.

`DestroyEntity` 立即标记整个后代树待销毁. 帧末清理开始时一次性捕获待删除脚本和实体. 普通清理和关闭流程共用 `InvokeDestroyCallbacks` 发送必要的 `OnDisable` 与 `OnDestroy`, 该函数不释放实例. 清理回调中新请求删除的其他对象留到下一次清理, 不循环清空. 所有本批脚本回调结束后才释放实例, 再统一解除该批父子链接并释放实体数据, 使 `OnDestroy` 可以读取本批尚未移除的组件.

## API 与结构修改时机

空闲期指 `World` 没有执行 `Update` 或回调. 结构提交期指下一次 `Update` 开头执行 `QueueStructuralChange` 中已排队的一批操作. 操作内部追加的请求留到下一次 `Update`. 下表的初始化回调指脚本初始化; 用户系统的 `OnCreate` 规则单独列在表后.

| API / 操作 | 空闲期 | `System` / 脚本更新与初始化回调 | 帧末清理回调 | `World` 关闭回调 |
| --- | --- | --- | --- | --- |
| 查询 `Entity`, 组件和 World 系统 | 允许 | 允许 | 数据保留到本批回调结束 | 数据和系统保留到对应关闭阶段 |
| 修改已有组件数据, 包括 Transform TRS setter | 允许 | 允许, 由调用方遵守组件约定 | 可修改尚未释放的数据, 并立即读取最新 Transform 矩阵 | 可访问尚未释放数据 |
| `Transform::SetParent` | 立即同步关系 | 立即同步关系 | 报错 | 报错 |
| `CreateEntity` / `AddComponent` / `RemoveComponent` | 立即执行 | 直接调用报错; 使用 `QueueStructuralChange` | 报错 | 报错 |
| `QueueStructuralChange` | 下次 `Update` 提交 | 下次 `Update` 提交 | 报错 | 报错 |
| `AddScript` | 立即拥有实例, 下次 `Update` 初始化 | 立即拥有实例, 下一帧初始化 | 报错 | 报错 |
| `RemoveScript` / `DestroyEntity` | 标记待销毁 | 标记待销毁, 立即阻止后续更新 | 标记, 后续清理批次处理 | 报错 |
| `SetActive` / `SetEnabled` | 修改期望状态 | 修改期望状态, 不同步递归调用生命周期 | 可修改仍存活且未待销毁对象的期望状态 | 报错 |
| `World::AddSystem` | 仅首帧前允许 | 报错 | 报错 | 报错 |
| `World::Update` | 允许, 由驱动提前推进 Time | 禁止重入 | 禁止重入 | 报错 |
| `World::Shutdown` | 立即关闭, 可重复调用 | 请求关闭, 外层操作到安全边界后执行 | 请求关闭, 本批清理结束后执行 | 重复调用无操作 |

结构提交操作可以直接创建实体, 增删数据组件和添加脚本, 新脚本在本次 `Update` 初始化. `System::OnCreate` 同样允许建立初始实体/组件和添加脚本, 这些脚本在随后首次 `Update` 初始化; 此回调中禁止递归注册系统或调用 `Update`.

待销毁 `Entity` 不能新增脚本, 增删数据组件或改变启用状态; 这些错误使用项目的异常路径报告.

`QueueStructuralChange` 使用拥有回调的有限队列, 不是异步线程. 被捕获的对象必须存活到提交时, `Entity` 捕获也必须在执行时检查 `IsValid` 和 `IsDestroyRequested`. 当前不提供操作失败回滚, 一个操作抛异常会使 `World` 进入 `Faulted`, 其余操作不再执行.

可写 `GetRegistry` 是高级入口, 用于 EnTT view 和普通组件数据访问. 不能直接 destroy/clear 实体, 增删 `Scene` 内部组件, 或修改内部生命周期状态. 继承 `Component` 的数据组件必须经 `Entity::AddComponent` 添加, 不使用原始 registry 的 `emplace`, `replace` 或 `emplace_or_replace` 绕过实体绑定. 绑定在 `emplace` 返回后完成, 因而 EnTT `on_construct` 回调不能依赖此时的 `GetEntity()`; 回调应使用传入的 registry 与实体 ID. 数据组件结构变化仍须遵守上表; `Entity` API 的检查不能保护绕过它的原始 registry 操作. EnTT 本身只对部分迭代中增删提供保证, 见 [迭代修改限制](https://github.com/skypjack/entt/wiki/Entity-Component-System#what-is-allowed-and-what-is-not).

## 系统调度

`World` 每次 `Update` 执行下列固定顺序:

```text
提交本批结构修改
ScriptSystem: 收集快照, OnCreate, 启停对账, Start
用户 PreUpdate systems
ScriptSystem.Update
用户 Update systems
ScriptSystem.LateUpdate
用户 LateUpdate systems
ScriptSystem: 帧末删除清理
有关闭请求时完成 Shutdown, 否则由 TransformSystem 按父先子后顺序刷新世界缓存
```

用户系统由 World 的单一列表保存, 同一阶段按注册顺序执行, 关闭时按整体注册逆序执行. `World::AddSystem<T>(phase, args...)` 在首帧前注册, 默认阶段为 `Update`; 同一具体类型只允许一个实例. `ScriptSystem` 与 `TransformSystem` 不继承用户 `System` 接口, 由 World 在固定阶段调用; 前者保存脚本生命周期快照, 后者负责层级世界缓存. 所有脚本生命周期都由 `ScriptSystem` 调用, World 组织阶段.

`OnCreate` 成功后系统才加入 World 的系统列表并可由 `GetSystem` 查询. `OnCreate` 可以查询先前已注册的系统, 不能查询尚未发布的自身. 失败时该实例由 RAII 释放, 不调用它的 `OnDestroy`, `World` 进入 `Faulted`; 不承诺回滚它已经修改的场景数据. 已成功注册的系统仍会正常关闭.

`World::Update()` 不调用 `BeginFrame`, 不等待 GPU, 不依赖窗口是否可呈现. `System::Update(World&)`, `ScriptComponent::Update()` 和 `LateUpdate()` 通过 `Time::GetDeltaTime()` 读取步长, 不接收时间参数. `Application` 先推进场景, 再尝试取得渲染帧; 只有每槽 GPU 数据更新发生在成功 `BeginFrame` 后. 时间推进, 重置和暂停契约见 [应用与帧流程](Architecture.md#应用与帧流程). 固定时间步, 物理阶段和任务并行尚未实现.

脚本快照和删除批次容器复用容量, 对象数量增加时可能扩容. 本批没有待删除脚本时跳过脚本容器的压缩扫描, 仍照常回收待删除实体并清空快照. Info 内嵌于组件, 不额外分配 metadata 或容器节点. 新脚本实例和排队操作仍按请求分配, 没有新增逐帧 GPU 等待或 GPU 资源重建. 当前未测量对象模型的性能上限.

## 渲染接入

实体同时拥有 `MeshRenderer` 和 `Transform` 才参与模型绘制. `MeshRenderer` 当前仅保存继承的内嵌 metadata, 所有带此组件的对象共用 `RenderPipeline` 加载的 Viking room 网格, 纹理和管线, 不拥有 GPU 对象. 所有实体都有 Transform; 没有 MeshRenderer, 层级 inactive 或已请求销毁的对象均不绘制. 多资产和材质支持接入时再为它增加明确的资产引用.

`RenderPipeline::Render` 接收所属 `World` 已完成 `Update` 的 `Scene`, 通过 `GetLocalToWorld` 将符合条件的矩阵复制到复用容量的矩阵数组, 不保存 `Entity` 或组件指针. World 的 TransformSystem 已完成批量刷新, 矩阵 getter 仍保证对后续局部或祖先变化即时求值. 每个对象使用完整的平移, 旋转和缩放矩阵; 视图与投影暂时使用固定相机, 详见 [顶点与矩阵](Assets.md#顶点与矩阵).

每个在途帧槽保存独立的对象 `Uniform` 和不可变资源集合. 槽内按本帧绘制序号复用绑定, 不以 `Entity` ID 建立长期映射. `BeginFrame` 保证当前槽的 GPU 使用已完成, 因而可以改写该槽的 `Uniform`. 每个 draw 使用不同的 `Uniform`, 不会因后一次写入覆盖前一次尚未执行的绘制.

对象数量超过某槽历史最大值时, 只为该槽追加 `Uniform` 和资源集合; 对象减少时保留容量直到管线关闭. 矩阵数组同样复用容量. 这些扩容会分配内存或 GPU 资源, 稳定数量下不重新创建每对象绑定, 不增加全设备等待. 窗口尺寸变化仍只重建已完成槽的颜色/深度目标和合成集合. 空场景照常清除并合成背景, 不保留上一帧对象残影.

## 故障与场景关闭

普通 `OnCreate`, `OnEnable`, `OnDisable`, `Start`, `Update`, `LateUpdate`, 用户 `System` 更新或结构提交抛异常时, `World` 标为 `Faulted` 并传播异常. 不继续执行该帧, 不允许再 `Update`, 不重试失败的生命周期. 调用方完成诊断后调用 `World::Shutdown`, World 析构也会执行该清理. 驱动推进 Time 时的步长校验失败不改变 `World` 状态.

`World::Shutdown` 幂等且不抛异常. 回调内调用它只设置关闭请求, 立即阻止后续系统和脚本更新, 在外层 `Update` 正常返回前完成关闭. 若回调请求关闭后又抛异常, 仍按 `Faulted` 路径传播, 由调用方在栈展开后调用 `Shutdown`. `OnCreate` 内请求关闭时, 成功初始化的系统会先发布再关闭, `AddSystem` 报错, 不返回已释放对象的引用. 调用者仍须保证不会在回调中直接析构正在执行的 `World`.

关闭顺序如下:

1. 进入 `Closing`, 拒绝新增实体/脚本/系统, 拒绝状态和结构修改, 不再执行排队操作.
2. `ScriptSystem` 对剩余实例执行必要的 `OnDisable` 和一次 `OnDestroy`. 每个回调独立捕获异常并向 stderr 诊断, 继续处理其他实例.
3. 释放全部脚本实例. 此时普通组件和用户系统仍在.
4. 用户系统按注册逆序执行 `OnDestroy`, 每个回调独立捕获异常; 再释放系统实例.
5. 丢弃未提交操作, 清空 registry, 进入 `Closed`.

脚本 `OnDestroy` 可以读取尚未释放的数据组件和用户系统. 用户 `System::OnDestroy` 可以读取数据组件; 不应依赖已经执行过关闭回调的系统仍有可用资源. 脚本和系统的 C++ 析构函数只负责不抛异常的资源释放, 不用析构函数重新触发生命周期或请求场景修改.

对象模块不拥有 GPU 资源. 当前渲染集成由 `RenderPipeline` 管理资源, 仍须遵守 [GAL 资源生命周期](GAL.md#帧与生命周期), 不能以 `Entity` 已删除代替 GPU 已完成使用.

## 使用示例

以下为 C++ 代码片段, 需要包含 `<glm/gtc/quaternion.hpp>`, `<Runtime/Core/Time.h>`, `<Runtime/World/World.h>`, `<Runtime/Scripting/ScriptComponent.h>` 和 `<Runtime/Transform/Transform.h>`, 并放在 `SnowyArk` 命名空间内. 项目 include 路径与链接依赖由 `SnowyArk` target 提供.

先定义脚本类. 它只访问当前回调取得的 `Transform`, 不缓存跨结构修改的组件指针:

```cpp
class RotateSelf : public ScriptComponent
{
public:
    void Update() override
    {
        auto& transform = GetEntity().GetTransform();
        transform.SetLocalRotation(transform.GetLocalRotation() * glm::angleAxis(glm::radians(90.0f) * Time::GetDeltaTime(), glm::vec3(0.0f, 1.0f, 0.0f)));
    }
};
```

在函数体内创建 World, 取得其唯一场景并推进一次更新:

```cpp
World world;
auto& scene = world.GetScene();
auto entity = scene.CreateEntity("Rotator");
entity.AddScript<RotateSelf>();
Time::Advance(1.0f / 60.0f);
world.Update();
world.Shutdown();
```

下面是另一段调用片段, 假设 `scene` 引用一个所属 World 仍存活且未关闭的场景, `RotateSelf` 使用上面的定义. 在更新回调中生成对象时, 将创建和组件配置放进同一个结构操作, 不让其他系统看到配置了一半的对象:

```cpp
scene.QueueStructuralChange([](Scene& target)
{
    auto spawned = target.CreateEntity("Spawned");
    spawned.AddScript<RotateSelf>();
});
```

该操作在下一次 `World::Update` 开头执行, 新脚本随后进入同次更新的初始化阶段. 示例仅演示 CPU 对象生命周期, 没有添加 `MeshRenderer`, 不会产生模型绘制. 完整的应用与渲染接入见 [EditorApplication](../Source/Editor/EditorApplication.cpp).

批处理 `System` 的 `OnCreate`, `Update` 和 `OnDestroy` 均接收 `World&`, 通过 `world.GetScene()` 取得场景, 再使用 registry view, 并对受 active 控制的玩法逻辑调用 `scene.IsActive(handle)`. 不要求所有系统都过滤 inactive; 数据派生与清理按各自职责处理.

## 验证与后续扩展

[SceneChecks.cpp](../Tests/Scene/SceneChecks.cpp) 覆盖 World 唯一性与所有权, 名称初始化与修改, 句柄共享名称及失效访问, 组件绑定与移动约束, metadata 析构有效期与组件复制语义, 删除/排序/owning group 重排后的归属, 生命周期, 结构修改, 系统阶段和异常关闭; [SceneRenderChecks.cpp](../Tests/Rendering/SceneRenderChecks.cpp) 验证渲染提取和矩阵快照, 两者都在 CPU 路径运行. `Application` 集成与实际管线像素探针的覆盖范围见 [测试与验证](Testing.md).

后续持久化需要稳定的实体和资产身份, 脚本/组件类型注册, 字段规则及引用恢复, 不把当前 EnTT ID, RTTI 名字或地址直接写成长期文件契约. 层级关系的持久化和编辑态脚本的独立执行策略尚待设计. 这些能力尚未实现, 不由当前接口名称推断为已支持.
