#pragma once

#include <utility>

#include <Runtime/World/Entity.h>

namespace SnowyArk
{

struct Component
{
    friend class Entity;
    friend class Scene;

private:
    /// Instance identity is reset by copying and transferred only by storage relocation.
    struct Info
    {
        Entity entity;

        Info() = default;
        Info(const Info&)
        {
        }
        Info& operator=(const Info&)
        {
            return *this;
        }
        Info(Info&& other) noexcept
            : entity(std::exchange(other.entity, Entity {}))
        {
        }
        Info& operator=(Info&& other) noexcept
        {
            if (this != &other)
            {
                entity = std::exchange(other.entity, Entity {});
            }
            return *this;
        }
    };

    Info m_Info;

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
