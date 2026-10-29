#include <Runtime/World/World.h>

#include <cmath>
#include <memory>
#include <typeindex>
#include <utility>

#include <Runtime/Core/Log.h>
#include <Runtime/Transform/TransformSystem.h>

namespace SnowyArk
{

bool World::s_HasInstance = false;

World::World()
    : m_Scene(*this)
{
    if (s_HasInstance)
    {
        Log::Fatal("Only one World may exist at a time.");
    }
    s_HasInstance = true;
}

World::~World() noexcept
{
    Shutdown();
    s_HasInstance = false;
}

void World::Update(const float deltaTime)
{
    RequireMutable();
    if (m_Phase != Phase::Idle || !std::isfinite(deltaTime) || deltaTime < 0.0f)
    {
        Log::Fatal("World::Update requires an idle World and a finite, nonnegative deltaTime.");
    }
    m_HasUpdated = true;
    try
    {
        m_Phase = Phase::Commit;
        m_Scene.CommitStructuralChanges();
        m_Phase = Phase::Update;
        if (CanExecute())
        {
            m_ScriptSystem.Initialize(*this);
            UpdateSystems(SystemPhase::PreUpdate, deltaTime);
            m_ScriptSystem.Update(*this, deltaTime);
            UpdateSystems(SystemPhase::Update, deltaTime);
            m_ScriptSystem.LateUpdate(*this, deltaTime);
            UpdateSystems(SystemPhase::LateUpdate, deltaTime);
        }
        m_Phase = Phase::Cleanup;
        m_ScriptSystem.Cleanup(*this);
        m_Phase = Phase::Idle;
        if (m_ShutdownRequested)
        {
            Shutdown();
        }
        else
        {
            TransformSystem::Update(m_Scene);
        }
    }
    catch (...)
    {
        m_Phase = Phase::Faulted;
        throw;
    }
}

void World::Shutdown() noexcept
{
    if (m_Phase == Phase::Closed || m_Phase == Phase::Closing)
    {
        return;
    }
    if (m_Phase != Phase::Idle && m_Phase != Phase::Faulted)
    {
        m_ShutdownRequested = true;
        return;
    }
    m_Phase = Phase::Closing;
    m_ShutdownRequested = true;
    m_ScriptSystem.Shutdown(*this);
    ShutdownSystems();
    m_Scene.Clear();
    m_Phase = Phase::Closed;
}

Scene& World::GetScene()
{
    return m_Scene;
}

const Scene& World::GetScene() const
{
    return m_Scene;
}

bool World::IsClosed() const
{
    return m_Phase == Phase::Closed;
}

bool World::IsFaulted() const
{
    return m_Phase == Phase::Faulted;
}

void World::RequireMutable() const
{
    if (m_ShutdownRequested || m_Phase == Phase::Closing || m_Phase == Phase::Closed || m_Phase == Phase::Faulted)
    {
        Log::Fatal("World is shutting down, closed or faulted.");
    }
}

void World::RequireStructuralPhase() const
{
    RequireMutable();
    if (m_Phase != Phase::Idle && m_Phase != Phase::CreatingSystem && m_Phase != Phase::Commit)
    {
        Log::Fatal("Entity creation and data component changes require an idle World or QueueStructuralChange.");
    }
}

bool World::CanExecute() const
{
    return m_Phase == Phase::Update && !m_ShutdownRequested;
}

System& World::AddSystemInstance(std::unique_ptr<System> system, const std::type_index type, const SystemPhase phase)
{
    RequireMutable();
    if (m_Phase != Phase::Idle || m_HasUpdated || FindSystem(type) != nullptr)
    {
        Log::Fatal("Systems must be registered once, before the first Update and outside callbacks.");
    }
    if (phase != SystemPhase::PreUpdate && phase != SystemPhase::Update && phase != SystemPhase::LateUpdate)
    {
        Log::Fatal("Unknown system phase.");
    }
    m_Phase = Phase::CreatingSystem;
    try
    {
        // Prepare storage before OnCreate; publishing a successfully initialized system must not allocate.
        m_Systems.reserve(m_Systems.size() + 1);
        system->OnCreate(*this);
        auto& result = *system;
        m_Systems.push_back({ type, phase, std::move(system) });
        m_Phase = Phase::Idle;
        if (m_ShutdownRequested)
        {
            Shutdown();
            Log::Fatal("World was shut down during system creation.");
        }
        return result;
    }
    catch (...)
    {
        if (m_Phase != Phase::Closed)
        {
            m_Phase = Phase::Faulted;
        }
        throw;
    }
}

void World::UpdateSystems(const SystemPhase phase, const float deltaTime)
{
    for (const auto& entry : m_Systems)
    {
        if (!CanExecute())
        {
            break;
        }
        if (entry.phase == phase)
        {
            entry.instance->Update(*this, deltaTime);
        }
    }
}

void World::ShutdownSystems() noexcept
{
    for (auto iterator = m_Systems.rbegin(); iterator != m_Systems.rend(); ++iterator)
    {
        InvokeCleanup("System::OnDestroy", [&] { iterator->instance->OnDestroy(*this); });
    }
    m_Systems.clear();
}

System* World::FindSystem(const std::type_index type) const
{
    for (const auto& entry : m_Systems)
    {
        if (entry.type == type)
        {
            return entry.instance.get();
        }
    }
    return nullptr;
}

}
