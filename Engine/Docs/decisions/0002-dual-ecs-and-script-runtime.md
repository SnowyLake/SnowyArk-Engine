# ADR-0002: 共存 ECS 数据组件与脚本运行时, 且与图形/UI 彻底解耦

- **状态**: Accepted
- **影响范围**: `Engine/Source/Runtime/World/`, `Engine/Source/Runtime/Scripting/`, `Engine/Source/Runtime/Transform/`

## 背景

引擎既需要面向批量处理与未来数据驱动渲染的 ECS 数据组件路径, 也需要便于编写对象局部玩法与原型逻辑的脚本组件路径. 同时, 如果对象运行时直接依赖窗口, Vulkan 或编辑器 UI, 单元测试就无法脱离桌面与 GPU 稳定运行.

## 决策

1. **双模式共享同一 `Scene`**: 以 EnTT registry 保存实体与数据组件, 配合按阶段注册的用户 `System` 承担批量处理; 同时提供 `ScriptComponent` 与 `ScriptSystem` 承担单对象生命周期 (`OnCreate` / `OnEnable` / `Start` / `Update` / `LateUpdate` / `OnDisable` / `OnDestroy`), 两者由进程内单线程唯一的 `World` 统一调度.
2. **纯 CPU 运行时隔离**: `World`, `Scripting` 与 `Transform` 仅依赖 `Core`, EnTT 与 GLM, 禁止依赖 `Application`, GAL, `Platform` 或 `Editor`, 保证完整对象逻辑可在无窗口 CPU 测试中验证.
3. **元数据内嵌于组件实例**: `Component` 内嵌私有 `Component::Info`, `ScriptComponent` 另内嵌私有 `ScriptComponent::Info` (均作为对应类的私有嵌套 `struct`, 不对外暴露), 随组件构造/移动/析构同步存活, 避免 `Scene` 维护额外的外置元数据表与释放钩子.
4. **显式结构修改边界**: 更新回调中禁止直接增删实体或数据组件, 统一通过 `Scene::QueueStructuralChange` 在下次 `World::Update` 开头成批提交, 并采用有限批次启停对账与两段式帧末清理避免递归重入.
5. **不把当前运行时 ID 当持久化契约**: 明确声明 EnTT 实体 ID, `typeid` RTTI 名称与内存地址均非稳定持久化格式.

## 权衡与后果

- **收益**: CPU 测试覆盖完整对象生命周期且运行极快; `struct` (数据组件/Info) 与 `class` (脚本) 职责清晰; 渲染层只读提取活跃变换矩阵, 与对象内部存储完全解耦.
- **代价**: `ScriptComponent` 需独立堆分配和虚函数派发, 不具备 ECS 紧凑内存遍历性能; EnTT 存储重排依赖组件正确实现基类移动语义 (禁止手动移动/交换已挂载组件); 未来引入场景序列化时需另行设计稳定实体 UUID 与类型注册表.
