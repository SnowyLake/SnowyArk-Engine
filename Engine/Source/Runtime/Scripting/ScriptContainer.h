#pragma once

#include <memory>
#include <typeindex>
#include <vector>

#include <Runtime/Scripting/ScriptComponent.h>

namespace SnowyArk
{

/// Internal registry bridge. The container may move; the separately owned script instances do not.
class ScriptContainer
{
private:
    struct ScriptEntry
    {
        std::type_index type;
        std::unique_ptr<ScriptComponent> instance;
    };

    friend class Scene;
    friend class ScriptSystem;

    std::vector<ScriptEntry> m_Scripts;

public:
    ScriptContainer() = default;
    ScriptContainer(const ScriptContainer&) = delete;
    ScriptContainer& operator=(const ScriptContainer&) = delete;
    ScriptContainer(ScriptContainer&&) noexcept = default;
    ScriptContainer& operator=(ScriptContainer&&) noexcept = default;
};

}
