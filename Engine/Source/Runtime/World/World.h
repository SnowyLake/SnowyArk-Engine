#pragma once

#include <cstdio>
#include <exception>
#include <memory>
#include <type_traits>
#include <typeindex>
#include <utility>
#include <vector>

#include <Runtime/Scripting/ScriptSystem.h>
#include <Runtime/World/Scene.h>
#include <Runtime/World/System.h>

namespace SnowyArk
{

/// Single-threaded runtime owner of one Scene and all systems. Only one live World may exist; its address is fixed.
class World
{
    friend class Scene;
    friend class ScriptSystem;

private:
    enum class Phase
    {
        Idle,
        CreatingSystem,
        Commit,
        Update,
        Cleanup,
        Closing,
        Closed,
        Faulted
    };
    struct SystemEntry
    {
        std::type_index type;
        SystemPhase phase;
        std::unique_ptr<System> instance;
    };

    static bool s_HasInstance;

    Scene m_Scene;
    std::vector<SystemEntry> m_Systems;
    ScriptSystem m_ScriptSystem;
    Phase m_Phase = Phase::Idle;
    bool m_HasUpdated = false;
    bool m_ShutdownRequested = false;

public:
    /// Initializes Time. Throws without changing Time if another World still exists, even if that World has been shut down.
    World();
    World(const World&) = delete;
    World(World&&) = delete;
    World& operator=(const World&) = delete;
    World& operator=(World&&) = delete;
    ~World() noexcept;

    /// Commits one Scene batch, runs fixed system/script phases, cleans up, then refreshes derived transforms unless closing.
    /// Derived matrices are current after a successful non-closing Update, not during callbacks. An uncaught callback error faults the World.
    /// The driver advances Time before calling Update; this method does not advance the clock.
    void Update();

    /// Register before the first Update; explicit phase precedes constructor arguments. Registration during OnCreate is rejected.
    template <typename T, typename... Args>
    T& AddSystem(const SystemPhase phase = SystemPhase::Update, Args&&... args)
    {
        static_assert(std::is_base_of_v<System, T>, "T must derive from System.");
        return static_cast<T&>(AddSystemInstance(std::make_unique<T>(std::forward<Args>(args)...), typeid(T), phase));
    }

    /// Idempotent, best-effort cleanup. In a running callback this requests shutdown at the next safe outer boundary.
    /// Scene storage remains alive until World destruction; Entity and component borrows must not outlive this World.
    void Shutdown() noexcept;

    /// The unique Scene is never replaced. After Shutdown it remains readable but empty, until World destruction.
    Scene& GetScene();
    const Scene& GetScene() const;

    template <typename T>
    T* GetSystem() const
    {
        static_assert(std::is_base_of_v<System, T>, "T must derive from System.");
        return static_cast<T*>(FindSystem(typeid(T)));
    }

    bool IsClosed() const;
    bool IsFaulted() const;

private:
    void RequireMutable() const;
    void RequireStructuralPhase() const;
    bool CanExecute() const;
    System& AddSystemInstance(std::unique_ptr<System> system, std::type_index type, SystemPhase phase);
    void UpdateSystems(SystemPhase phase);
    void ShutdownSystems() noexcept;
    System* FindSystem(std::type_index type) const;

    template <typename Callback>
    static void InvokeCleanup(const char* label, Callback&& callback) noexcept
    {
        try
        {
            std::forward<Callback>(callback)();
        }
        catch (const std::exception& exception)
        {
            std::fprintf(stderr, "World cleanup %s failed: %s\n", label, exception.what());
        }
        catch (...)
        {
            std::fprintf(stderr, "World cleanup %s failed with an unknown exception.\n", label);
        }
    }
};

}
