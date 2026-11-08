#include <Runtime/World/Entity.h>

#include <memory>
#include <string_view>
#include <typeindex>
#include <utility>

#include <Runtime/Core/Log.h>
#include <Runtime/Scripting/ScriptComponent.h>
#include <Runtime/Transform/Transform.h>
#include <Runtime/World/Component.h>
#include <Runtime/World/Scene.h>

namespace SnowyArk
{

Entity::Entity(const entt::entity handle, Scene& scene)
    : m_Handle(handle), m_Scene(&scene)
{
}

std::string_view Entity::GetName() const
{
    return GetRegistryForRead().get<EntityInfo>(m_Handle).m_Name;
}

void Entity::SetName(const std::string_view name)
{
    GetRegistryForRead();
    m_Scene->SetName(*this, name);
}

Transform& Entity::GetTransform() const
{
    return GetComponent<Transform>();
}

void Entity::SetActive(const bool active)
{
    GetRegistryForRead();
    m_Scene->SetActive(*this, active);
}

bool Entity::IsActiveSelf() const
{
    return IsValid() && m_Scene->m_Registry.get<EntityInfo>(m_Handle).m_ActiveSelf;
}

bool Entity::IsActiveInHierarchy() const
{
    return IsValid() && m_Scene->IsActive(m_Handle);
}

bool Entity::IsValid() const
{
    return m_Scene != nullptr && m_Scene->IsValid(*this);
}

bool Entity::IsDestroyRequested() const
{
    return IsValid() && m_Scene->IsDestroyRequested(*this);
}

entt::registry& Entity::GetRegistryForRead() const
{
    if (m_Scene == nullptr)
    {
        Log::Fatal("Entity has no Scene.");
    }

    m_Scene->RequireEntity(*this);
    return m_Scene->m_Registry;
}

entt::registry& Entity::GetRegistryForMutation() const
{
    auto& registry = GetRegistryForRead();
    m_Scene->RequireStructuralChange(*this);
    return registry;
}

void Entity::BindComponent(Component& component) const
{
    component.m_Info.entity = *this;
}

void Entity::AddScriptInstance(std::unique_ptr<ScriptComponent> instance, const std::type_index type)
{
    GetRegistryForRead();
    m_Scene->AddScript(*this, std::move(instance), type);
}

ScriptComponent* Entity::FindScript(const std::type_index type) const
{
    return IsValid() ? m_Scene->FindScript(*this, type) : nullptr;
}

void Entity::RemoveScriptInstance(const std::type_index type)
{
    GetRegistryForRead();
    m_Scene->RemoveScript(*this, type);
}

}
