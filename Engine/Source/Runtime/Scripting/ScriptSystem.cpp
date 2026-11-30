#include <Runtime/Scripting/ScriptSystem.h>

#include <algorithm>
#include <utility>

#include <Runtime/Scripting/ScriptComponent.h>
#include <Runtime/Scripting/ScriptContainer.h>
#include <Runtime/World/Entity.h>
#include <Runtime/World/Scene.h>
#include <Runtime/World/World.h>

namespace SnowyArk
{

void ScriptSystem::Prepare(World& world)
{
    auto& scene = world.GetScene();
    m_FrameScripts.clear();
    for (const auto handle : scene.m_Registry.view<ScriptContainer>())
    {
        const auto& scripts = scene.m_Registry.get<ScriptContainer>(handle).m_Scripts;
        for (const auto& entry : scripts)
        {
            // WHY: AddScript can reallocate entries during a callback, so the frame snapshot points to the separately allocated script instances.
            m_FrameScripts.push_back({ .instance = entry.instance.get() });
        }
    }

    for (const auto& item : m_FrameScripts)
    {
        auto& script = *item.instance;
        auto& info = script.m_ScriptInfo;
        if (world.CanExecute() && !info.onCreateCalled && !info.destroyRequested && !script.GetEntity().IsDestroyRequested())
        {
            info.onCreateCalled = true;
            script.OnCreate();
        }
    }
    // WHY: A toggle from OnEnable or OnDisable belongs to the next notification batch regardless of script iteration order.
    for (auto& item : m_FrameScripts)
    {
        item.targetActive = WantsActive(world, *item.instance);
    }
    for (const auto& item : m_FrameScripts)
    {
        auto& script = *item.instance;
        auto& info = script.m_ScriptInfo;
        if (!world.CanExecute() || !info.onCreateCalled || info.destroyRequested || script.GetEntity().IsDestroyRequested())
        {
            continue;
        }
        if (info.onEnableCalled != item.targetActive)
        {
            info.onEnableCalled = item.targetActive;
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
        auto& info = script.m_ScriptInfo;
        if (!info.startCalled && CanRun(world, script))
        {
            info.startCalled = true;
            script.Start();
        }
    }
}

void ScriptSystem::Update(World& world)
{
    for (const auto& item : m_FrameScripts)
    {
        auto& script = *item.instance;
        if (script.m_ScriptInfo.startCalled && CanRun(world, script))
        {
            script.Update();
        }
    }
}

void ScriptSystem::LateUpdate(World& world)
{
    for (const auto& item : m_FrameScripts)
    {
        auto& script = *item.instance;
        if (script.m_ScriptInfo.startCalled && CanRun(world, script))
        {
            script.LateUpdate();
        }
    }
}

void ScriptSystem::Cleanup(World& world)
{
    auto& scene = world.GetScene();
    m_DestroyScripts.clear();
    m_DestroyEntities.clear();
    for (const auto handle : scene.m_Registry.view<Entity::Info, ScriptContainer>())
    {
        const bool destroyEntity = scene.m_Registry.get<Entity::Info>(handle).destroyRequested;
        if (destroyEntity)
        {
            m_DestroyEntities.push_back(handle);
        }
        auto& scripts = scene.m_Registry.get<ScriptContainer>(handle).m_Scripts;
        for (const auto& entry : scripts)
        {
            auto& script = *entry.instance;
            auto& info = script.m_ScriptInfo;
            if (destroyEntity || info.destroyRequested)
            {
                info.destroyRequested = true;
                m_DestroyScripts.push_back(&script);
            }
        }
    }
    // WHY: Keep the batch alive through every OnDestroy callback so a child can still query a parent that is also pending destruction.
    for (auto* script : m_DestroyScripts)
    {
        InvokeDestroyCallbacks(*script);
    }
    if (!m_DestroyScripts.empty())
    {
        for (const auto handle : scene.m_Registry.view<ScriptContainer>())
        {
            auto& scripts = scene.m_Registry.get<ScriptContainer>(handle).m_Scripts;
            std::erase_if(scripts, [](const auto& entry) { return entry.instance->m_ScriptInfo.onDestroyCalled; });
        }
    }
    scene.DestroyEntities(m_DestroyEntities);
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
            entry.instance->m_ScriptInfo.destroyRequested = true;
        }
    }
    for (const auto handle : containers)
    {
        for (const auto& entry : scene.m_Registry.get<ScriptContainer>(handle).m_Scripts)
        {
            InvokeDestroyCallbacks(*entry.instance);
        }
    }
    for (const auto handle : containers)
    {
        scene.m_Registry.get<ScriptContainer>(handle).m_Scripts.clear();
    }
}

bool ScriptSystem::CanRun(const World& world, const ScriptComponent& script)
{
    // OnEnable is only dispatched after OnCreate has been called.
    return world.CanExecute() && script.m_ScriptInfo.onEnableCalled && WantsActive(world, script);
}

bool ScriptSystem::WantsActive(const World& world, const ScriptComponent& script)
{
    const auto& info = script.m_ScriptInfo;
    return !info.destroyRequested && info.enabled && world.GetScene().IsActive(script.GetEntity().GetHandle());
}

void ScriptSystem::InvokeDestroyCallbacks(ScriptComponent& script) noexcept
{
    auto& info = script.m_ScriptInfo;
    if (info.onEnableCalled)
    {
        info.onEnableCalled = false;
        World::InvokeCleanup("OnDisable", [&] { script.OnDisable(); });
    }
    if (!info.onDestroyCalled)
    {
        info.onDestroyCalled = true;
        World::InvokeCleanup("OnDestroy", [&] { script.OnDestroy(); });
    }
}

}
