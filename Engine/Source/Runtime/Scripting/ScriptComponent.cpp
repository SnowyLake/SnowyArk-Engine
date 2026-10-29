#include <Runtime/Scripting/ScriptComponent.h>

#include <Runtime/Core/Log.h>
#include <Runtime/World/Scene.h>

namespace SnowyArk
{

void ScriptComponent::SetEnabled(const bool enabled)
{
    if (m_Entity.GetScene() != nullptr)
    {
        m_Entity.GetScene()->RequireMutable();
        if (m_PendingDestroy || m_Entity.IsPendingDestroy())
        {
            Log::Fatal("Cannot enable or disable a script pending destruction.");
        }
    }
    m_Enabled = enabled;
}

}
