#pragma once

#include <cstdint>
#include <string>

namespace SnowyArk
{

/// Scene-owned entity properties; accessed through Entity's property API.
struct EntityInfo
{
    friend class Entity;
    friend class Scene;
    friend class ScriptSystem;

private:
    std::string m_Name;
    // Reserved metadata; no tag lookup or layer filtering is implemented yet.
    std::string m_Tag;
    uint32_t m_LayerMask = 1u;
    bool m_ActiveSelf = true;
    bool m_DestroyRequested = false;
};

}
