#pragma once

#include <vector>

#include <entt/entity/entity.hpp>

namespace SnowyArk
{

class ScriptComponent;
class World;

/// Built-in lifecycle driver. World schedules each phase once; users cannot register another instance.
class ScriptSystem
{
    friend class World;

private:
    struct FrameScript
    {
        ScriptComponent* instance;
        bool targetActive = false;
    };

    std::vector<FrameScript> m_FrameScripts;
    std::vector<ScriptComponent*> m_DestroyScripts;
    std::vector<entt::entity> m_DestroyEntities;

    void Prepare(World& world);
    void Update(World& world, float deltaTime);
    void LateUpdate(World& world, float deltaTime);
    void Cleanup(World& world);
    void Shutdown(World& world) noexcept;

    static bool CanRun(const World& world, const ScriptComponent& script);
    static bool WantsActive(const World& world, const ScriptComponent& script);
    static void InvokeDestroyCallbacks(ScriptComponent& script) noexcept;
};

}
