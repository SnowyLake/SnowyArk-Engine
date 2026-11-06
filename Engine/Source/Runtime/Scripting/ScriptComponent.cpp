#include <Runtime/Scripting/ScriptComponent.h>

#include <Runtime/Core/Log.h>
#include <Runtime/World/Scene.h>

namespace SnowyArk
{

bool ScriptComponent::IsEnabled() const
{
    return m_ScriptInfo.enabled;
}

void ScriptComponent::SetEnabled(const bool enabled)
{
    if (const auto entity = GetEntity(); entity.GetScene() != nullptr)
    {
        entity.GetScene()->RequireMutable();
        if (m_ScriptInfo.destroyRequested || entity.IsDestroyRequested())
        {
            Log::Fatal("Cannot enable or disable a script pending destruction.");
        }
    }
    m_ScriptInfo.enabled = enabled;
}

}
