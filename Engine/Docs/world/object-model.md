# 场景与对象模型

本文说明 [`Runtime/World`](../../Source/Runtime/World/) 与 [`Runtime/Scripting`](../../Source/Runtime/Scripting/) 的对象模型, 句柄有效期, 脚本生命周期状态机, 结构修改边界, 固定调度阶段与关闭顺序. 空间变换与父子层级细则见 [变换与父子层级](transform.md).

## 设计定位与核心类型

对象运行时基于 EnTT 构建, 仅处理 CPU 数据, 完全独立于 `Application`, 窗口, GAL 与 Editor. 引擎同时支持两条互补路径, 共享同一份 `Scene` 数据并由 `World` 统一调度 (设计背景见 [ADR-0002](../decisions/0002-dual-ecs-and-script-runtime.md)):

- **ECS 数据组件 + `System`**: 面向批量数据处理, 数据组件不拥有 `Update` 生命周期.
- **`ScriptComponent`**: 面向单对象局部行为, 提供完整生命周期回调, 以独立堆分配与虚函数调用实现 (不承诺与紧凑 ECS 遍历相同的性能).

| 类型 | 头文件 | 职责 |
| --- | --- | --- |
| `World` | [`World.h`](../../Source/Runtime/World/World.h) | 拥有唯一 `Scene`, `ScriptSystem` 与用户系统列表; 管理注册, 固定阶段调度, 故障与关闭 |
| `Scene` | [`Scene.h`](../../Source/Runtime/World/Scene.h) | 拥有 EnTT registry, 实体属性与结构修改队列; 结构边界校验委托所属 `World` |
| `Entity` | [`Entity.h`](../../Source/Runtime/World/Entity.h) | 可复制的非拥有句柄 (`entt::entity` + `Scene*`), 提供名称, Active, 组件与脚本门面 |
| `Component` | [`Component.h`](../../Source/Runtime/World/Component.h) | 无虚函数的公共基类, 私有嵌套 `Component::Info` 并通过 `GetEntity()` 返回所属实体 |
| `ScriptComponent` | [`ScriptComponent.h`](../../Source/Runtime/Scripting/ScriptComponent.h) | 脚本基类, 另私有嵌套 `ScriptComponent::Info` 保存启用状态与生命周期标志 |
| `ScriptContainer` / `ScriptSystem` | [`Scripting/`](../../Source/Runtime/Scripting/) | `Scene` 私有维护的脚本存储与生命周期执行器 |
| `Transform` / `TransformSystem` | [`Transform/`](../../Source/Runtime/Transform/) | 每个实体必备的空间组件与父先子后批量刷新器 |

### 唯一性与所有权

- **单进程唯一 `World`**: 同一时刻进程内仅允许存在一个存活的 `World` 实例 (即使已调用 `Shutdown`, 也须待其析构后才能创建下一个). 该约束服务单线程运行时, 不提供并发构造保护或全局单例入口.
- **`Scene` 归属**: `Scene` 仅由 `World` 构造和销毁, 经 `World::GetScene()` 借用, 不可复制, 移动, 替换或单独卸载. `World` 是运行时调度边界, `Scene` 是未来场景序列化的逻辑边界 (多场景与持久化尚未实现).

## 实体, 组件与脚本语义

### 实体属性 (`Entity::Info`)

`Scene::CreateEntity(name)` 为实体创建内部 `Entity::Info` 与必备 `Transform` (`Transform` 不可移除或重复添加).

- **名称**: 经 `Entity::GetName()` / `SetName(std::string_view)` 读写, 允许空串与重名. 改名属于数据修改, 可在正常更新回调内直接执行, 无需排队. 已请求销毁的实体在清理前可读不可改; `World` 关闭或故障时拒绝改名.
- **Active 状态**: `SetActive` 修改实体自身开关 (`activeSelf`); `IsActiveInHierarchy()` 与 `Scene::IsActive(handle)` 要求自身及所有祖先均 active 且未待销毁.
- **预留字段**: `Entity::Info` 内预留 `tag` (空串) 与 32 位 `layerMask` (默认 `1u` 仅第 0 层; `0` 表示无层), 暂未接入公开访问或筛选逻辑.

### 数据组件与内嵌元数据

公开数据组件经 `Entity::AddComponent`, `GetComponent`, `TryGetComponent`, `HasComponent` 与 `RemoveComponent` 操作 (重复添加报错, 移除不存在组件无操作). `Entity::Info`, `Component::Info` 与 `ScriptComponent::Info` 均为对应类的私有嵌套 `struct`, 不对外提供访问; `ScriptContainer` 与 `ScriptComponent` 在编译期亦禁止通过普通组件 API 操作.

`Transform`, `MeshRenderer` 与 `ScriptComponent` 继承 `Component`, 但按各自存储机制管理, 不提供基类多态查询. 自定义纯数据类型或空标签可不继承 `Component` (EnTT 对空标签不分配实例存储, `AddComponent<Tag>` 返回 `void`, 不适用 `GetComponent` / `TryGetComponent`; `MeshRenderer` 因内嵌 `Component::Info` 已非空标签).

组件复制与移动约定:

- **绑定时机**: 直接构造的组件未绑定实体 (`GetEntity()` 返回无效句柄). `AddComponent<T>` 与 `AddScript<T>` 返回前写入实体归属, 构造函数内尚不可访问 `GetEntity()`.
- **复制构造**: 重置实体归属为未绑定, 脚本生命周期标志归零, 启用状态复位为 `true`; 仅复制业务数据.
- **复制赋值**: 保留目标的全部元数据 (实体归属, 启用状态与已完成生命周期), 仅覆写业务字段; 给运行中的脚本赋值不会重跑 `OnCreate` / `Start`.
- **移动与 EnTT 存储重排**: `Component::Info` 的移动操作用于 EnTT 内部搬迁组件时转移归属并清空源对象. 继承 `Component` 的数据组件必须提供正确转移基类的移动构造/赋值 (声明析构或自定义复制时显式补齐 `= default` 移动操作), 且**禁止手动 `std::move` 或 `std::swap` 已挂载组件**, 数据复制应使用 `const` 左值源.

### 脚本组件

经 `AddScript<T>`, `GetScript<T>`, `HasScript<T>` 与 `RemoveScript<T>` 操作:

- 每个实体对同一具体类型仅允许一个实例, 查找使用精确 `typeid(T)` 匹配 (不匹配派生类型).
- 实例由 `ScriptContainer` 以 `std::unique_ptr` 独占, 容器扩容不搬动实例地址.
- 待销毁脚本 (及待销毁实体上的全部脚本) 在查询中立即隐藏, 但仍占位至清理完成, 防止清理前新旧实例混淆.

## 句柄与引用有效期

| 对象或引用 | 有效期与失效条件 |
| --- | --- |
| `Entity` / `Component::GetEntity()` | 借用所属 `Scene`; `Scene` 须在所有访问 (含 `IsValid`) 期间存活. `World::Shutdown` 后至析构前 `IsValid()` 返回 `false`; `World` 析构后禁止再使用 |
| 待销毁 `Entity` | `IsValid()` 暂为 `true`, `IsDestroyRequested()` 为 `true`; 立即退出脚本/玩法更新, 组件在清理前仍可读 |
| `GetName()` 返回的 `std::string_view` | 借用 `Entity::Info` 内部存储; 改名, 存储重排或实体清理后立即失效 |
| 数据组件 `T&` / `T*` | 移除自身, 删除其他组件触发 swap-and-pop, 排序或 owning group 重排均可能使其失效; 结构修改后应重新获取 |
| 脚本 `T&` / `T*` | 跨容器增长稳定; 实际脚本清理, 实体清理或 `World::Shutdown` 后失效 |
| 用户 `System` 引用 | 成功注册后至 `World::Shutdown` 释放系统前有效 |
| registry / EnTT view | 禁止跨结构提交边界或回调保存 |

> `Scene::GetEntity(entt::entity)` 仅用于将本 `Scene` registry view 返回的原始 ID 包装为 `Entity`, 严禁传入其他 registry 的 ID.

## 脚本生命周期状态转移

每次 `World::Update` 提交结构修改后, `ScriptSystem::Prepare` 收集已有脚本快照并推进初始化. 结构提交阶段添加的脚本进入本次快照; 快照收集后在回调内添加的脚本虽立即可查, 但从下一次 `Update` 才进入生命周期.

`ScriptComponent::Info` 使用 `enabled`, `destroyRequested`, `onCreateCalled`, `onEnableCalled`, `startCalled` 与 `onDestroyCalled` 追踪状态; 一次性标志在进入用户代码前即置位, `onEnableCalled` 在 `OnEnable` 前置 `true`, `OnDisable` 前置 `false`.

| 状态与输入 | 固定阶段动作 | 后续状态 |
| --- | --- | --- |
| 新脚本且实体未待销毁 | 调用一次 `OnCreate` (即使实体 inactive 或脚本 disabled; 不同于 C++ 构造函数与同步的 `System::OnCreate`) | 已 `OnCreate` |
| 已 `OnCreate`, 目标启用为 `true` 且未送达启用通知 | 置位 `onEnableCalled`, 调用 `OnEnable` | 已启用 |
| 已启用且目标启用为 `false` | 清除 `onEnableCalled`, 调用 `OnDisable` | 已停用 (保留 `startCalled`) |
| 已启用, 当前仍允许运行且未 `Start` | 置位 `startCalled`, 调用 `Start` | 已 `Start` |
| 已 `Start`, 已启用, 当前仍启用且无删除/关闭请求 | 执行 `Update` 或 `LateUpdate` | 保持运行 |
| 运行中被禁用或实体变 inactive | 立即跳过后续 `Update` / `LateUpdate`, 下次对账送达 `OnDisable` | 待对账 |
| 已 `Start` 脚本重新启用 | 下次对账送达 `OnEnable` 后恢复更新, **不重复 `Start`** | 恢复运行 |
| 清理已启用脚本 | 依次执行 `OnDisable` 与 `OnDestroy` (独立捕获异常) | 已销毁并随后释放 |
| 清理未启用或从未 `OnCreate` 的脚本 | 仅执行一次 `OnDestroy` (首次进入快照前即被删的脚本可跳过 `OnCreate`) | 已销毁并随后释放 |

关键批次语义:

- **有限批次对账**: 全部 `OnCreate` 完成后统一捕获一次启停目标 (`Entity` 层级 active && 脚本 `enabled` && 非待销毁). 捕获前的多次切换合并为最终值; 启停回调中引发的新切换留到下一次对账, 防止 `OnEnable` / `OnDisable` 相互递归.
- **即时更新门控**: 每次 `Update` / `LateUpdate` 前实时校验启用与删除状态, 同实体脚本 A 禁用实体后脚本 B 立即跳过. 不同实体间的脚本顺序不作承诺, 有序批处理应使用 `System`.
- **两段式清理**: `DestroyEntity` 立即标记整棵子树; 帧末清理先一次性捕获待删脚本与实体, 全部 `OnDisable` / `OnDestroy` 回调执行完毕后才释放脚本实例, 解除父子链接并销毁实体数据, 确保 `OnDestroy` 可读取本批组件. 清理回调中新请求的删除留至下一帧清理.

## API 调用与结构修改时机

| 操作 | 空闲期 | 更新 / 脚本初始化回调 | 帧末清理回调 | `World` 关闭回调 |
| --- | --- | --- | --- | --- |
| 查询实体, 组件与系统 | 允许 | 允许 | 数据保留至本批回调结束 | 保留至对应关闭阶段 |
| 修改已有组件数据 / Transform TRS | 允许 | 允许 | 可写未释放数据并即时读矩阵 | 可读未释放数据 |
| `Transform::SetParent` | 立即生效 | 立即生效 | 报错 | 报错 |
| `CreateEntity` / `AddComponent` / `RemoveComponent` | 立即执行 | 直接调用报错; 须经 `QueueStructuralChange` | 报错 | 报错 |
| `QueueStructuralChange` | 下次 `Update` 开头提交 | 下次 `Update` 开头提交 | 报错 | 报错 |
| `AddScript` | 立即持有, 下次 `Update` 初始化 | 立即持有, 下一帧初始化 | 报错 | 报错 |
| `RemoveScript` / `DestroyEntity` | 标记待销毁 | 标记待销毁, 立即阻断后续更新 | 标记, 下批清理 | 报错 |
| `SetActive` / `SetEnabled` | 更新期望状态 | 更新期望状态 (不递归同步回调) | 仅允许未待销毁存活对象 | 报错 |
| `World::AddSystem` | 仅首帧前允许 | 报错 | 报错 | 报错 |
| `World::Update` | 允许 (驱动须先推进 `Time`) | 禁止重入 | 禁止重入 | 报错 |
| `World::Shutdown` | 立即关闭 (幂等) | 登记请求, 至安全边界执行 | 登记请求, 本批清理后执行 | 无操作 |

补充约定:

- `System::OnCreate` 在系统注册时同步执行, 允许直接建立初始实体/组件/脚本, 但禁止递归 `AddSystem` 或调用 `Update`.
- `QueueStructuralChange` 回调在下次 `Update` 开头按批执行 (回调内部新排队的请求顺延至再下一次 `Update`). 回调捕获的 `Entity` 须校验 `IsValid()` 与 `!IsDestroyRequested()`; 任一操作抛异常会使 `World` 进入 `Faulted` 并中止剩余队列.
- 可写 `Scene::GetRegistry()` 属于高级入口: 禁止直接销毁/清空实体, 禁止操作内部组件, 继承 `Component` 的数据组件必须经 `Entity::AddComponent` 添加以完成归属绑定 (EnTT `on_construct` 回调触发时 `GetEntity()` 尚未绑定, 应使用回调参数传入的 registry 与实体 ID).

## 固定调度阶段与关闭顺序

```mermaid
flowchart TD
    S1["1. Scene::CommitStructuralChanges()<br/>提交排队的结构修改"] --> S2["2. ScriptSystem::Prepare()<br/>快照 · OnCreate · 启停对账 · Start"]
    S2 --> S3["3. 用户 PreUpdate Systems"]
    S3 --> S4["4. ScriptSystem::Update()"]
    S4 --> S5["5. 用户 Update Systems"]
    S5 --> S6["6. ScriptSystem::LateUpdate()"]
    S6 --> S7["7. 用户 LateUpdate Systems"]
    S7 --> S8["8. ScriptSystem::Cleanup()<br/>帧末脚本与实体删除清理"]
    S8 --> S9{"是否已请求 Shutdown?"}
    S9 -->|"是"| S10["执行 World::Shutdown()"]
    S9 -->|"否"| S11["9. TransformSystem::Update()<br/>父先子后批量刷新存活层级世界缓存"]
```

- 用户系统经 `World::AddSystem<T>(phase, args...)` 在首帧前注册 (默认 `Update`, 同一具体类型仅限一个实例), 同阶段按注册顺序执行, 关闭时按全局注册逆序销毁. `OnCreate` 成功后系统才发布并可被 `GetSystem<T>` 查询; 失败则由 RAII 释放 (不调用其 `OnDestroy`), `World` 进入 `Faulted`.
- `World::Update()` 不接收 `deltaTime`, 不调用 `BeginFrame` 也不等待 GPU; 所有回调统一通过 `Time::GetDeltaTime()` 读取当前步长. 内部快照与清理容器复用容量, 稳定规模下不产生逐帧额外分配.
- 渲染层如何从 `Scene` 提取活跃 `MeshRenderer` 与变换矩阵, 见 [渲染管线与 Shader](../graphics/rendering-pipeline.md#场景提取与逐帧槽绑定).

### 故障与无异常关闭

普通生命周期, 系统更新或结构提交中抛出的未捕获异常会使 `World` 进入 `Faulted` 并向外传播; 之后禁止再 `Update`, 调用方须调用 `World::Shutdown()` (析构函数同样兜底). `World::Shutdown()` 幂等且不抛异常, 严格按以下顺序执行:

1. 进入 `Closing`, 拒绝新增实体/脚本/系统与任何修改, 停止执行排队请求.
2. `ScriptSystem` 对剩余脚本触发必要的 `OnDisable` 与一次 `OnDestroy` (逐条捕获异常写 stderr).
3. 释放全部脚本实例 (脚本 `OnDestroy` 期间仍可读取数据组件与用户系统).
4. 用户系统按注册逆序执行 `OnDestroy` (逐条捕获异常), 随后释放系统实例.
5. 丢弃未提交结构操作, 清空 EnTT registry, 进入 `Closed`.

## 使用示例

以下片段位于 `SnowyArk` 命名空间内, 需包含 `<glm/gtc/quaternion.hpp>`, `<Runtime/Core/Time.h>`, `<Runtime/World/World.h>`, `<Runtime/Scripting/ScriptComponent.h>` 与 `<Runtime/Transform/Transform.h>`:

```cpp
class RotateSelf : public ScriptComponent
{
public:
    void Update() override
    {
        auto& transform = GetEntity().GetTransform();
        const float angle = glm::radians(90.0f) * Time::GetDeltaTime();
        transform.SetLocalRotation(transform.GetLocalRotation() * glm::angleAxis(angle, glm::vec3(0.0f, 1.0f, 0.0f)));
    }
};

void RunSingleStep()
{
    World world;
    auto& scene = world.GetScene();
    auto entity = scene.CreateEntity("Rotator");
    entity.AddScript<RotateSelf>();

    Time::Advance(1.0f / 60.0f);
    world.Update();
    world.Shutdown();
}
```

在更新回调内动态生成实体时, 将创建与组件配置放在同一次 `QueueStructuralChange` 中:

```cpp
scene.QueueStructuralChange([](Scene& target)
{
    auto spawned = target.CreateEntity("Spawned");
    spawned.AddScript<RotateSelf>();
});
```
