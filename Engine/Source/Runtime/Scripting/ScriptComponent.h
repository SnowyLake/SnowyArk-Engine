#pragma once

#include <Runtime/World/Component.h>

namespace SnowyArk
{

struct ScriptComponentInfo
{
    bool enabled = true;
    bool destroyRequested = false;

    // Set before invoking callbacks; true does not imply successful completion.
    bool onCreateCalled = false;
    // Reset before OnDisable; tracks the current enable cycle.
    bool onEnableCalled = false;
    bool startCalled = false;
    bool onDestroyCalled = false;

    ScriptComponentInfo() = default;
    // A copied script starts fresh; assigning business fields preserves the target lifecycle.
    ScriptComponentInfo(const ScriptComponentInfo&)
    {
    }
    ScriptComponentInfo& operator=(const ScriptComponentInfo&)
    {
        return *this;
    }
};

class ScriptComponent : public Component
{
    friend class Scene;
    friend class ScriptSystem;

private:
    ScriptComponentInfo m_ScriptInfo;

public:
    ScriptComponent() = default;
    ScriptComponent(const ScriptComponent&) = default;
    ScriptComponent& operator=(const ScriptComponent&) = default;
    virtual ~ScriptComponent() = default;

    /// Called once at a frame boundary after attachment, even if disabled or inactive; skipped when destruction or shutdown prevents initialization.
    virtual void OnCreate()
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

    bool IsEnabled() const;

    /// Changes the requested state. Notifications are reconciled once per frame; disabling suppresses subsequent updates immediately.
    void SetEnabled(bool enabled);
};

}
