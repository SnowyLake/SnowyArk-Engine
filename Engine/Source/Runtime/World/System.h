#pragma once

namespace SnowyArk
{

class World;

enum class SystemPhase
{
    PreUpdate,
    Update,
    LateUpdate
};

class System
{
public:
    virtual ~System() = default;

    /// Called once on registration. Failure faults the World; this system then receives no OnDestroy.
    virtual void OnCreate(World&)
    {
    }

    virtual void Update(World&, float)
    {
    }

    /// Successful registrations are closed in reverse order, after script cleanup and before registry destruction.
    virtual void OnDestroy(World&)
    {
    }
};

}
