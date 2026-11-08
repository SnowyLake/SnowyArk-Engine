#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <span>
#include <string_view>
#include <typeindex>
#include <vector>

#include <entt/entity/registry.hpp>

#include <Runtime/World/Entity.h>

namespace SnowyArk
{

class World;
enum class TransformParentMode;

/// World-owned object storage. Its fixed address must outlive every Entity and script reference.
class Scene
{
    friend class World;
    friend class Entity;
    friend class ScriptComponent;
    friend class ScriptSystem;
    friend struct Transform;

private:
    World& m_World;
    entt::registry m_Registry;
    std::vector<std::function<void(Scene&)>> m_QueuedChanges;

public:
    Scene(const Scene&) = delete;
    Scene(Scene&&) = delete;
    Scene& operator=(const Scene&) = delete;
    Scene& operator=(Scene&&) = delete;

private:
    explicit Scene(World& world);
    ~Scene() = default;

public:
    /// Creates an entity with a mandatory Transform and internal name/state/script storage.
    Entity CreateEntity(std::string_view name = {});

    /// Wraps a live ID from this Scene's registry; IDs from other registries must never be passed here.
    Entity GetEntity(entt::entity handle);

    /// Immediately marks the entity and its descendants pending; components remain readable until cleanup.
    void DestroyEntity(Entity entity);
    bool IsValid(Entity entity) const;
    bool IsActive(entt::entity handle) const;

    /// The owning World remains alive throughout this Scene's lifetime.
    World& GetWorld();
    const World& GetWorld() const;

    /// Advanced access: queries and data writes are allowed. Never mutate Scene-owned components or destroy entities through this registry.
    /// Add Component-derived data through Entity::AddComponent; raw emplace/replace bypasses owner binding. Edit attached fields without manually moving or swapping instances.
    /// Structural operations must obey the World's idle/commit boundary; views and references must not cross that boundary.
    entt::registry& GetRegistry()
    {
        return m_Registry;
    }

    const entt::registry& GetRegistry() const
    {
        return m_Registry;
    }

    /// Runs once at the start of the next World::Update. Requests queued by a request wait for another Update. Captures must remain valid until then.
    void QueueStructuralChange(std::function<void(Scene&)> change);

private:
    void CommitStructuralChanges();
    void Clear() noexcept;
    void RequireMutable() const;
    void RequireEntity(Entity entity) const;
    void RequireStructuralChange(Entity entity) const;
    void RequireStructuralPhase() const;
    void SetName(Entity entity, std::string_view name);
    void SetActive(Entity entity, bool active);
    Entity GetParent(Entity entity) const;
    size_t GetChildCount(Entity entity) const;
    Entity GetChild(Entity entity, size_t index) const;
    bool SetParent(Entity entity, Entity parent, TransformParentMode mode);
    void MarkDestroySubtree(Entity entity);
    void DestroyEntities(std::span<const entt::entity> handles);
    bool IsDestroyRequested(Entity entity) const;
    void AddScript(Entity entity, std::unique_ptr<ScriptComponent> instance, std::type_index type);
    ScriptComponent* FindScript(Entity entity, std::type_index type) const;
    void RemoveScript(Entity entity, std::type_index type);
};

}
