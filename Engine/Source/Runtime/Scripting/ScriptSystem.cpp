#include <Runtime/Scripting/ScriptSystem.h>

#include <algorithm>
#include <utility>

#include <Runtime/Scripting/ScriptComponent.h>
#include <Runtime/Scripting/ScriptContainer.h>
#include <Runtime/World/EntityInfo.h>
#include <Runtime/World/Scene.h>
#include <Runtime/World/World.h>

namespace SnowyArk
{

void ScriptSystem::Initialize(World& world)
{
    auto& scene = world.GetScene();
    m_FrameScripts.clear();
    for (const auto handle : scene.m_Registry.view<ScriptContainer>())
    {
        const auto& scripts = scene.m_Registry.get<ScriptContainer>(handle).m_Scripts;
        for (const auto& entry : scripts)
        {
            m_FrameScripts.push_back({ entry.instance.get() });
        }
    }

    // Only instance pointers cross callbacks; container iterators and entries may be invalidated by AddScript.
    for (const auto& item : m_FrameScripts)
    {
        auto& script = *item.instance;
        if (world.CanExecute() && !script.m_AwakeAttempted && !script.m_PendingDestroy && !script.m_Entity.IsPendingDestroy())
        {
            script.m_AwakeAttempted = true;
            script.Awake();
        }
    }
    for (auto& item : m_FrameScripts)
    {
        item.targetActive = WantsActive(world, *item.instance);
    }
    for (const auto& item : m_FrameScripts)
    {
        auto& script = *item.instance;
        if (!world.CanExecute() || !script.m_AwakeAttempted || script.m_PendingDestroy || script.m_Entity.IsPendingDestroy())
        {
            continue;
        }
        if (script.m_EnableNotified != item.targetActive)
        {
            script.m_EnableNotified = item.targetActive;
            if (item.targetActive)
            {
                script.OnEnable();
            }
            else
            {
                script.OnDisable();
            }
        }
    }
    for (const auto& item : m_FrameScripts)
    {
        auto& script = *item.instance;
        if (!script.m_Started && CanRun(world, script))
        {
            script.m_Started = true;
            script.Start();
        }
    }
}

void ScriptSystem::Update(World& world, const float deltaTime)
{
    for (const auto& item : m_FrameScripts)
    {
        auto& script = *item.instance;
        if (script.m_Started && CanRun(world, script))
        {
            script.Update(deltaTime);
        }
    }
}

void ScriptSystem::LateUpdate(World& world, const float deltaTime)
{
    for (const auto& item : m_FrameScripts)
    {
        auto& script = *item.instance;
        if (script.m_Started && CanRun(world, script))
        {
            script.LateUpdate(deltaTime);
        }
    }
}

void ScriptSystem::Cleanup(World& world)
{
    auto& scene = world.GetScene();
    m_DestroyScripts.clear();
    m_DestroyEntities.clear();
    for (const auto handle : scene.m_Registry.view<EntityInfo, ScriptContainer>())
    {
        const bool destroyEntity = scene.m_Registry.get<EntityInfo>(handle).m_PendingDestroy;
        if (destroyEntity)
        {
            m_DestroyEntities.push_back(handle);
        }
        auto& scripts = scene.m_Registry.get<ScriptContainer>(handle).m_Scripts;
        for (const auto& entry : scripts)
        {
            auto& script = *entry.instance;
            if (destroyEntity || script.m_PendingDestroy)
            {
                script.m_PendingDestroy = true;
                m_DestroyScripts.push_back(&script);
            }
        }
    }
    for (auto* script : m_DestroyScripts)
    {
        Destroy(*script);
    }
    if (!m_DestroyScripts.empty())
    {
        for (const auto handle : scene.m_Registry.view<ScriptContainer>())
        {
            auto& scripts = scene.m_Registry.get<ScriptContainer>(handle).m_Scripts;
            std::erase_if(scripts, [](const auto& entry) { return entry.instance->m_DestroyAttempted; });
        }
    }
    for (const auto handle : m_DestroyEntities)
    {
        scene.m_Registry.destroy(handle);
    }
    m_FrameScripts.clear();
    m_DestroyScripts.clear();
    m_DestroyEntities.clear();
}

void ScriptSystem::Shutdown(World& world) noexcept
{
    auto& scene = world.GetScene();
    m_FrameScripts.clear();
    m_DestroyScripts.clear();
    m_DestroyEntities.clear();
    // A const view never creates an absent pool, so even an unused Scene can close without allocating.
    const auto containers = std::as_const(scene.m_Registry).view<ScriptContainer>();
    for (const auto handle : containers)
    {
        for (const auto& entry : scene.m_Registry.get<ScriptContainer>(handle).m_Scripts)
        {
            entry.instance->m_PendingDestroy = true;
        }
    }
    for (const auto handle : containers)
    {
        for (const auto& entry : scene.m_Registry.get<ScriptContainer>(handle).m_Scripts)
        {
            Destroy(*entry.instance);
        }
    }
    for (const auto handle : containers)
    {
        scene.m_Registry.get<ScriptContainer>(handle).m_Scripts.clear();
    }
}

bool ScriptSystem::CanRun(const World& world, const ScriptComponent& script)
{
    return world.CanExecute() && script.m_AwakeAttempted && script.m_EnableNotified && WantsActive(world, script);
}

bool ScriptSystem::WantsActive(const World& world, const ScriptComponent& script)
{
    return !script.m_PendingDestroy && script.m_Enabled && world.GetScene().IsActive(script.m_Entity.GetHandle());
}

void ScriptSystem::Destroy(ScriptComponent& script) noexcept
{
    if (script.m_EnableNotified)
    {
        script.m_EnableNotified = false;
        World::InvokeCleanup("OnDisable", [&] { script.OnDisable(); });
    }
    if (!script.m_DestroyAttempted)
    {
        script.m_DestroyAttempted = true;
        World::InvokeCleanup("OnDestroy", [&] { script.OnDestroy(); });
    }
}

}
