#include <Runtime/World/Scene.h>

#include <algorithm>
#include <functional>
#include <memory>
#include <string_view>
#include <typeindex>
#include <utility>

#include <Runtime/Core/Log.h>
#include <Runtime/Scripting/ScriptComponent.h>
#include <Runtime/Scripting/ScriptContainer.h>
#include <Runtime/Transform/Transform.h>
#include <Runtime/Transform/TransformSystem.h>
#include <Runtime/World/Entity.h>
#include <Runtime/World/World.h>

namespace SnowyArk
{

Scene::Scene(World& world)
    : m_World(world)
{
}

Entity Scene::CreateEntity(const std::string_view name)
{
    RequireStructuralPhase();
    const auto handle = m_Registry.create();
    try
    {
        m_Registry.emplace<EntityInfo>(handle).m_Name.assign(name);
        m_Registry.emplace<ScriptContainer>(handle);
        Entity(handle, *this).BindComponent(m_Registry.emplace<Transform>(handle));
    }
    catch (...)
    {
        m_Registry.destroy(handle);
        throw;
    }
    return Entity(handle, *this);
}

Entity Scene::GetEntity(const entt::entity handle)
{
    const Entity entity(handle, *this);
    RequireEntity(entity);
    return entity;
}

void Scene::DestroyEntity(const Entity entity)
{
    RequireMutable();
    RequireEntity(entity);
    MarkDestroySubtree(entity);
}

bool Scene::IsValid(const Entity entity) const
{
    return entity.GetScene() == this && m_Registry.valid(entity.GetHandle());
}

bool Scene::IsActive(const entt::entity handle) const
{
    if (!m_Registry.valid(handle))
    {
        return false;
    }
    auto current = handle;
    while (current != entt::null)
    {
        const auto& info = m_Registry.get<EntityInfo>(current);
        if (!info.m_ActiveSelf || info.m_DestroyRequested)
        {
            return false;
        }
        current = info.m_Parent.GetHandle();
    }
    return true;
}

World& Scene::GetWorld()
{
    return m_World;
}

const World& Scene::GetWorld() const
{
    return m_World;
}

void Scene::QueueStructuralChange(std::function<void(Scene&)> change)
{
    RequireMutable();
    if (m_World.m_Phase == World::Phase::Cleanup || !change)
    {
        Log::Fatal("Structural changes require a nonempty callback outside cleanup.");
    }
    m_QueuedChanges.push_back(std::move(change));
}

void Scene::CommitStructuralChanges()
{
    auto changes = std::move(m_QueuedChanges);
    m_QueuedChanges.clear();
    for (auto& change : changes)
    {
        if (m_World.m_ShutdownRequested)
        {
            break;
        }
        change(*this);
    }
}

void Scene::Clear() noexcept
{
    m_QueuedChanges.clear();
    m_Registry.clear();
}

void Scene::RequireMutable() const
{
    m_World.RequireMutable();
}

void Scene::RequireEntity(const Entity entity) const
{
    if (!IsValid(entity))
    {
        Log::Fatal("Entity is invalid or belongs to another Scene.");
    }
}

void Scene::RequireStructuralChange(const Entity entity) const
{
    RequireEntity(entity);
    RequireStructuralPhase();
    if (IsDestroyRequested(entity))
    {
        Log::Fatal("Cannot modify the structure of an entity pending destruction.");
    }
}

void Scene::RequireStructuralPhase() const
{
    m_World.RequireStructuralPhase();
}

void Scene::SetName(const Entity entity, const std::string_view name)
{
    RequireMutable();
    RequireEntity(entity);
    if (IsDestroyRequested(entity))
    {
        Log::Fatal("Cannot rename an entity pending destruction.");
    }
    m_Registry.get<EntityInfo>(entity.GetHandle()).m_Name.assign(name);
}

void Scene::SetActive(const Entity entity, const bool active)
{
    RequireMutable();
    RequireEntity(entity);
    if (IsDestroyRequested(entity))
    {
        Log::Fatal("Cannot activate an entity pending destruction.");
    }
    m_Registry.get<EntityInfo>(entity.GetHandle()).m_ActiveSelf = active;
}

Entity Scene::GetParent(const Entity entity) const
{
    RequireEntity(entity);
    return m_Registry.get<EntityInfo>(entity.GetHandle()).m_Parent;
}

size_t Scene::GetChildCount(const Entity entity) const
{
    RequireEntity(entity);
    return m_Registry.get<EntityInfo>(entity.GetHandle()).m_Children.size();
}

Entity Scene::GetChild(const Entity entity, const size_t index) const
{
    RequireEntity(entity);
    return m_Registry.get<EntityInfo>(entity.GetHandle()).m_Children.at(index);
}

bool Scene::SetParent(const Entity entity, const Entity parent, const TransformParentMode mode)
{
    RequireMutable();
    RequireEntity(entity);
    if (m_World.m_Phase == World::Phase::Cleanup || IsDestroyRequested(entity))
    {
        Log::Fatal("Cannot reparent during cleanup or reparent an entity pending destruction.");
    }
    if (parent.GetHandle() != entt::null || parent.GetScene() != nullptr)
    {
        RequireEntity(parent);
        if (IsDestroyRequested(parent))
        {
            Log::Fatal("Cannot parent to an entity pending destruction.");
        }
        for (auto ancestor = parent; ancestor.GetHandle() != entt::null; ancestor = GetParent(ancestor))
        {
            if (ancestor == entity)
            {
                Log::Fatal("Transform parenting cannot create a cycle.");
            }
        }
    }
    auto& info = m_Registry.get<EntityInfo>(entity.GetHandle());
    if (info.m_Parent == parent)
    {
        return true;
    }
    auto& transform = entity.GetTransform();
    auto position = transform.GetLocalPosition();
    auto rotation = transform.GetLocalRotation();
    auto scale = transform.GetLocalScale();
    if (mode == TransformParentMode::KeepWorld && !transform.CalculateLocalForParent(parent, position, rotation, scale))
    {
        return false;
    }
    // Reserve before unlinking so allocation failure leaves the existing hierarchy intact.
    if (parent.GetHandle() != entt::null)
    {
        auto& children = m_Registry.get<EntityInfo>(parent.GetHandle()).m_Children;
        children.reserve(children.size() + 1);
    }
    if (info.m_Parent.GetHandle() != entt::null)
    {
        std::erase(m_Registry.get<EntityInfo>(info.m_Parent.GetHandle()).m_Children, entity);
    }
    info.m_Parent = parent;
    if (parent.GetHandle() != entt::null)
    {
        m_Registry.get<EntityInfo>(parent.GetHandle()).m_Children.push_back(entity);
    }
    transform.m_LocalPosition = position;
    transform.m_LocalRotation = rotation;
    transform.m_LocalScale = scale;
    TransformSystem::Invalidate(transform);
    return true;
}

void Scene::MarkDestroySubtree(const Entity entity)
{
    auto& info = m_Registry.get<EntityInfo>(entity.GetHandle());
    if (info.m_DestroyRequested)
    {
        return;
    }
    info.m_DestroyRequested = true;
    for (const auto child : info.m_Children)
    {
        MarkDestroySubtree(child);
    }
}

void Scene::DestroyEntities(const std::span<const entt::entity> handles)
{
    // All lifecycle callbacks have finished. Unlink the whole batch before any parent handle becomes invalid.
    for (const auto handle : handles)
    {
        auto& info = m_Registry.get<EntityInfo>(handle);
        if (info.m_Parent.GetHandle() != entt::null)
        {
            std::erase(m_Registry.get<EntityInfo>(info.m_Parent.GetHandle()).m_Children, Entity(handle, *this));
            info.m_Parent = {};
        }
    }
    for (const auto handle : handles)
    {
        m_Registry.destroy(handle);
    }
}

bool Scene::IsDestroyRequested(const Entity entity) const
{
    return m_Registry.get<EntityInfo>(entity.GetHandle()).m_DestroyRequested;
}

void Scene::AddScript(const Entity entity, std::unique_ptr<ScriptComponent> instance, const std::type_index type)
{
    RequireMutable();
    RequireEntity(entity);
    if (m_World.m_Phase == World::Phase::Cleanup || IsDestroyRequested(entity))
    {
        Log::Fatal("Cannot add scripts during cleanup or to an entity pending destruction.");
    }
    auto& scripts = m_Registry.get<ScriptContainer>(entity.GetHandle()).m_Scripts;
    for (const auto& entry : scripts)
    {
        if (entry.type == type)
        {
            Log::Fatal("Entity already has this exact script type, possibly pending destruction.");
        }
    }
    instance->m_Info.entity = entity;
    scripts.push_back({ type, std::move(instance) });
}

ScriptComponent* Scene::FindScript(const Entity entity, const std::type_index type) const
{
    if (IsDestroyRequested(entity))
    {
        return nullptr;
    }
    const auto& scripts = m_Registry.get<ScriptContainer>(entity.GetHandle()).m_Scripts;
    for (const auto& entry : scripts)
    {
        if (entry.type == type && !entry.instance->m_ScriptInfo.destroyRequested)
        {
            return entry.instance.get();
        }
    }
    return nullptr;
}

void Scene::RemoveScript(const Entity entity, const std::type_index type)
{
    RequireMutable();
    RequireEntity(entity);
    if (auto* script = FindScript(entity, type))
    {
        script->m_ScriptInfo.destroyRequested = true;
    }
}

}
