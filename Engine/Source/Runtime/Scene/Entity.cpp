#include <Runtime/Scene/Entity.h>

#include <Runtime/Scene/EntityState.h>
#include <Runtime/Scene/Scene.h>
#include <Runtime/Scene/ScriptComponent.h>

namespace SnowyArk
{

Entity::Entity(const entt::entity handle, Scene& scene)
    : m_Handle(handle), m_Scene(&scene)
{
}

void Entity::SetActive(const bool active)
{
    GetRegistryForRead();
    m_Scene->SetActive(*this, active);
}

bool Entity::IsActiveSelf() const
{
    return IsValid() && m_Scene->m_Registry.get<EntityState>(m_Handle).m_ActiveSelf;
}

bool Entity::IsActiveInHierarchy() const
{
    return IsValid() && m_Scene->IsActive(m_Handle);
}

bool Entity::IsValid() const
{
    return m_Scene != nullptr && m_Scene->IsValid(*this);
}

bool Entity::IsPendingDestroy() const
{
    return IsValid() && m_Scene->IsPendingDestroy(*this);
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
