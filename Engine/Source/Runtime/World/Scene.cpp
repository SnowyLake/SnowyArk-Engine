#include <Runtime/World/Scene.h>

#include <functional>
#include <memory>
#include <string_view>
#include <typeindex>
#include <utility>

#include <Runtime/Core/Log.h>
#include <Runtime/Scripting/ScriptComponent.h>
#include <Runtime/Scripting/ScriptContainer.h>
#include <Runtime/World/EntityInfo.h>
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
    m_Registry.get<EntityInfo>(entity.GetHandle()).m_DestroyRequested = true;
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
    const auto& info = m_Registry.get<EntityInfo>(handle);
    return info.m_ActiveSelf && !info.m_DestroyRequested;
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
