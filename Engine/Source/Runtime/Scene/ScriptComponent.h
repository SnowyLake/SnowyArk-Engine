#pragma once

#include <cstdint>

#include <Runtime/Scene/Entity.h>

namespace SnowyArk
{

using ScriptId = std::uint64_t;

class ScriptComponent
{
    friend class Scene;
    friend class ScriptSystem;

private:
    Entity m_Entity;
    ScriptId m_Id = 0;
    bool m_Enabled = true;
    bool m_AwakeAttempted = false;
    bool m_EnableNotified = false;
    bool m_Started = false;
    bool m_PendingDestroy = false;
    bool m_DestroyAttempted = false;

public:
    ScriptComponent() = default;
    ScriptComponent(const ScriptComponent&) = delete;
    ScriptComponent& operator=(const ScriptComponent&) = delete;
    virtual ~ScriptComponent() = default;

    virtual void Awake()
    {
    }

    virtual void OnEnable()
    {
    }

    virtual void Start()
    {
    }

    virtual void Update(float)
    {
    }

    virtual void LateUpdate(float)
    {
    }

    virtual void OnDisable()
    {
    }

    virtual void OnDestroy()
    {
    }

    bool IsEnabled() const
    {
        return m_Enabled;
    }

    /// Changes the requested state. Notifications are reconciled once per frame; disabling suppresses subsequent updates immediately.
    void SetEnabled(bool enabled);

    Entity GetEntity() const
    {
        return m_Entity;
    }

    ScriptId GetId() const
    {
        return m_Id;
    }
};

}
