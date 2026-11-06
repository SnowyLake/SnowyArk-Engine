#pragma once

#include <utility>

#include <Runtime/World/Entity.h>

namespace SnowyArk
{

/// Instance identity is reset by copying and transferred only by storage relocation.
struct ComponentInfo
{
    Entity entity;

    ComponentInfo() = default;
    ComponentInfo(const ComponentInfo&)
    {
    }
    ComponentInfo& operator=(const ComponentInfo&)
    {
        return *this;
    }
    ComponentInfo(ComponentInfo&& other) noexcept
        : entity(std::exchange(other.entity, Entity {}))
    {
    }
    ComponentInfo& operator=(ComponentInfo&& other) noexcept
    {
        if (this != &other)
        {
            entity = std::exchange(other.entity, Entity {});
        }
        return *this;
    }
};

struct Component
{
    friend class Entity;
    friend class Scene;

private:
    ComponentInfo m_Info;

protected:
    Component() = default;

    Component(const Component&) = default;
    Component& operator=(const Component&) = default;

    // Moves carry identity for EnTT storage relocation; never manually move or swap attached components.
    Component(Component&&) noexcept = default;
    Component& operator=(Component&&) noexcept = default;
    ~Component() = default;

public:
    /// Borrows the owning Entity after attachment. The Scene must outlive every use of the returned handle.
    Entity GetEntity() const
    {
        return m_Info.entity;
    }
};

}
