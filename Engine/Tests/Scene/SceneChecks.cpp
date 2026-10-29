#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <TestRunner.h>
#include <glm/gtc/quaternion.hpp>

#include <Runtime/Core/Log.h>
#include <Runtime/Rendering/MeshRenderer.h>
#include <Runtime/Scripting/ScriptComponent.h>
#include <Runtime/Transform/Transform.h>
#include <Runtime/World/Scene.h>
#include <Runtime/World/World.h>

namespace SnowyArk
{

class SceneChecks
{
private:
    struct Probe
    {
        std::vector<std::string>& events;
        std::string label;
        std::function<void(ScriptComponent&, std::string_view)> action;
        int releases = 0;
    };

    template <int index>
    class ProbeScript : public ScriptComponent
    {
    private:
        Probe& m_Probe;

    public:
        explicit ProbeScript(Probe& probe)
            : m_Probe(probe)
        {
        }

        ~ProbeScript() override
        {
            ++m_Probe.releases;
        }

        void Awake() override
        {
            Emit("Awake");
        }

        void OnEnable() override
        {
            Emit("Enable");
        }

        void Start() override
        {
            Emit("Start");
        }

        void Update(float) override
        {
            Emit("Update");
        }

        void LateUpdate(float) override
        {
            Emit("Late");
        }

        void OnDisable() override
        {
            Emit("Disable");
        }

        void OnDestroy() override
        {
            Emit("Destroy");
        }

    private:
        void Emit(const std::string_view event)
        {
            m_Probe.events.push_back(m_Probe.label + "." + std::string(event));
            if (m_Probe.action)
            {
                m_Probe.action(*this, event);
            }
        }
    };

    struct SystemProbe
    {
        std::vector<std::string>& events;
        std::string label;
        std::function<void(World&, std::string_view)> action;
        int releases = 0;
    };

    template <int index>
    class ProbeSystem : public System
    {
    private:
        SystemProbe& m_Probe;

    public:
        explicit ProbeSystem(SystemProbe& probe)
            : m_Probe(probe)
        {
        }

        ~ProbeSystem() override
        {
            ++m_Probe.releases;
        }

        void OnCreate(World& world) override
        {
            Emit(world, "Create");
        }

        void Update(World& world, float) override
        {
            Emit(world, "Update");
        }

        void OnDestroy(World& world) override
        {
            Emit(world, "Destroy");
        }

    private:
        void Emit(World& world, const std::string_view event)
        {
            m_Probe.events.push_back(m_Probe.label + "." + std::string(event));
            if (m_Probe.action)
            {
                m_Probe.action(world, event);
            }
        }
    };

    struct RotateSpeed
    {
        float degreesPerSecond = 90.0f;
    };

    struct Selected
    {
    };

    class RotateSystem : public System
    {
    public:
        void Update(World& world, const float deltaTime) override
        {
            auto& scene = world.GetScene();
            auto view = scene.GetRegistry().view<Transform, RotateSpeed>();
            for (const auto handle : view)
            {
                if (scene.IsActive(handle))
                {
                    Rotate(view.get<Transform>(handle), view.get<RotateSpeed>(handle).degreesPerSecond, deltaTime);
                }
            }
        }
    };

    class RotateSelf : public ScriptComponent
    {
    public:
        void Update(const float deltaTime) override
        {
            if (auto* transform = GetEntity().TryGetComponent<Transform>())
            {
                Rotate(*transform, 90.0f, deltaTime);
            }
        }
    };

public:
    static void Run()
    {
        CheckWorldOwnership();
        CheckHandles();
        CheckLifecycle();
        CheckScriptMutations();
        CheckEnableTransitions();
        CheckStructuralChanges();
        CheckSystemsAndTransforms();
        CheckCleanupTransforms();
        CheckFaultsAndShutdown();
    }

private:
    static void CheckWorldOwnership()
    {
        static_assert(!std::is_copy_constructible_v<World> && !std::is_move_constructible_v<World>);
        static_assert(!std::is_default_constructible_v<Scene> && !std::is_destructible_v<Scene>);
        std::vector<std::string> events;
        SystemProbe probe { events, "Owner" };
        {
            World world;
            auto& scene = world.GetScene();
            const auto entity = scene.CreateEntity("Owned");
            TestRunner::Require(&scene.GetWorld() == &world && &std::as_const(world).GetScene() == &scene && &std::as_const(scene).GetWorld() == &world,
                                "Scene and World retain the same owner through const and mutable access");
            TestRunner::RequireThrows([] { World duplicate; }, "A second live World is rejected");
            TestRunner::RequireThrows([] { World duplicate; }, "Failed construction does not release the existing World guard");
            probe.action = [&](World& owner, std::string_view)
            { TestRunner::Require(&owner == &world && &owner.GetScene() == &scene && entity.IsValid(), "Every system callback receives its World while scene data remains alive"); };
            auto& system = world.AddSystem<ProbeSystem<0>>(SystemPhase::Update, probe);
            TestRunner::Require(world.GetSystem<ProbeSystem<0>>() == &system, "World publishes its registered system");
            world.Update(0.0f);
            world.Shutdown();
            TestRunner::Require(!entity.IsValid() && &world.GetScene() == &scene && world.GetSystem<ProbeSystem<0>>() == nullptr,
                                "Shutdown clears systems and entities while preserving Scene storage");
            TestRunner::RequireThrows([] { World duplicate; }, "A closed World retains uniqueness until destruction");
        }
        Expect(events, { "Owner.Create", "Owner.Update", "Owner.Destroy" }, "World owns all system lifecycle phases");
        World replacement;
        TestRunner::Require(replacement.GetScene().CreateEntity().IsValid(), "A new World can be created after the previous owner is destroyed");
    }

    static void Rotate(Transform& transform, const float speed, const float deltaTime)
    {
        transform.rotation *= glm::angleAxis(glm::radians(speed) * deltaTime, glm::vec3(0.0f, 1.0f, 0.0f));
        transform.dirty = true;
    }

    static int Count(const std::vector<std::string>& events, const std::string_view event)
    {
        return static_cast<int>(std::ranges::count(events, event));
    }

    static void Expect(const std::vector<std::string>& events, const std::initializer_list<const char*> expected, const char* label)
    {
        const bool equal = std::ranges::equal(events, expected);
        TestRunner::Require(equal, label);
        if (!equal)
        {
            for (const auto& event : events)
            {
                Log::Error("Scene trace: {}", event);
            }
        }
    }

    static void CheckHandles()
    {
        static_assert(!std::is_copy_constructible_v<Scene> && !std::is_move_constructible_v<Scene>);
        static_assert(sizeof(Entity) <= 2 * sizeof(void*));
        Entity empty;
        TestRunner::Require(!empty.IsValid() && !empty.HasComponent<Transform>() && !empty.IsActiveSelf(), "Default entity is an empty borrowed handle");
        TestRunner::RequireThrows([&] { empty.GetComponent<Transform>(); }, "Get on an empty entity rejects access");
        TestRunner::RequireThrows([&] { empty.AddComponent<Transform>(); }, "Add on an empty entity rejects access");
        TestRunner::RequireThrows([&] { empty.GetName(); }, "Reading the name of an empty entity is rejected");
        TestRunner::RequireThrows([&] { empty.SetName("Invalid"); }, "Renaming an empty entity is rejected");
        World sceneWorld;
        auto& scene = sceneWorld.GetScene();
        auto entity = scene.CreateEntity("Named");
        TestRunner::Require(entity.IsValid() && entity.IsActiveInHierarchy() && !entity.HasComponent<Transform>(), "Scene creates active entities without an implicit Transform");
        TestRunner::Require(entity.GetName() == "Named", "Name is initialized by Scene");
        static_assert(std::is_same_v<decltype(std::as_const(entity).GetName()), std::string_view>);
        TestRunner::Require(scene.GetEntity(entity.GetHandle()) == entity, "Systems can wrap IDs obtained from their own registry");
        auto alias = entity;
        std::string input = "Renamed";
        alias.SetName(input);
        input.assign("Changed input");
        TestRunner::Require(entity.GetName() == "Renamed" && alias.GetName() == entity.GetName(), "Copied handles share an owned name independent of the input");
        alias.SetName(entity.GetName().substr(2, 3));
        TestRunner::Require(entity.GetName() == "nam", "Renaming supports a substring of the current name");
        entity.SetName({});
        TestRunner::Require(entity.GetName().empty(), "Names may be empty");
        entity.SetName(std::string_view("A\0B", 3));
        TestRunner::Require(entity.GetName() == std::string_view("A\0B", 3), "Names preserve the string view length");
        entity.SetName("Renamed");
        auto survivor = scene.CreateEntity("Survivor");
        survivor.SetActive(false);
        entity.AddComponent<Transform>();
        TestRunner::Require(entity.TryGetComponent<Transform>() != nullptr && entity.GetComponent<Transform>().scale == glm::vec3(1.0f), "Components have deterministic defaults");
        TestRunner::RequireThrows([&] { entity.AddComponent<Transform>(); }, "Duplicate data components are rejected");
        entity.RemoveComponent<Transform>();
        entity.RemoveComponent<Transform>();
        TestRunner::Require(!entity.HasComponent<Transform>(), "Removing a missing component is harmless");
        static_assert(std::is_same_v<decltype(entity.AddComponent<Transform>()), Transform&>);
        static_assert(std::is_void_v<decltype(entity.AddComponent<Selected>())>);
        TestRunner::Require(!empty.HasComponent<Selected>() && !entity.HasComponent<Selected>(), "Tag queries handle empty and untagged entities");
        entity.AddComponent<Selected>();
        TestRunner::Require(entity.HasComponent<Selected>() && scene.GetRegistry().view<Selected>().contains(entity.GetHandle()), "Empty tags support presence and view queries without an instance");
        TestRunner::RequireThrows([&] { entity.AddComponent<Selected>(); }, "Duplicate tags are rejected");
        entity.RemoveComponent<Selected>();
        TestRunner::Require(!entity.HasComponent<Selected>(), "Empty tags can be removed");
        scene.DestroyEntity(entity);
        scene.DestroyEntity(entity);
        TestRunner::Require(entity.IsValid() && entity.IsPendingDestroy() && !entity.IsActiveInHierarchy(), "Pending entities remain readable but stop participating");
        TestRunner::Require(entity.GetName() == "Renamed", "Pending entity names remain readable until cleanup");
        TestRunner::RequireThrows([&] { entity.SetName("Rejected"); }, "Pending entities reject renaming");
        TestRunner::Require(entity.GetName() == "Renamed", "Rejected renaming preserves the name");
        TestRunner::RequireThrows([&] { entity.AddComponent<Transform>(); }, "Pending entities reject structural additions");
        sceneWorld.Update(0.0f);
        TestRunner::Require(survivor.GetName() == "Survivor" && !survivor.IsActiveSelf() && !survivor.IsPendingDestroy(),
                            "Cleanup preserves another entity's name and state when storage is rearranged");
        survivor.SetName("Inactive survivor");
        TestRunner::Require(!survivor.IsActiveSelf(), "Renaming preserves the entity's inactive state");
        survivor.SetActive(true);
        TestRunner::Require(survivor.GetName() == "Inactive survivor" && survivor.IsActiveInHierarchy(), "Activation preserves the entity's name");
        TestRunner::Require(!entity.IsValid(), "Cleanup invalidates the complete entity handle");
        TestRunner::RequireThrows([&] { entity.GetName(); }, "Reading a cleaned entity name is rejected");
        TestRunner::RequireThrows([&] { entity.SetName("Rejected"); }, "Renaming a cleaned entity is rejected");
        const auto replacement = scene.CreateEntity();
        TestRunner::Require(replacement.IsValid() && !entity.IsValid() && entity != replacement, "Entity reuse does not revive an old generation");
        TestRunner::Require(replacement.GetName().empty(), "A new entity defaults to an empty name");
        TestRunner::RequireThrows([&] { entity.SetName("Stale"); }, "Stale handles cannot rename a replacement entity");
        TestRunner::Require(replacement.GetName().empty(), "Rejected stale writes preserve the replacement name");
        TestRunner::RequireThrows([&] { scene.DestroyEntity(entity); }, "Destroy rejects a stale generation");
        sceneWorld.Shutdown();
        TestRunner::Require(sceneWorld.IsClosed() && !replacement.IsValid(), "Closed but live Scene safely reports invalid handles");
        TestRunner::RequireThrows([&] { replacement.GetName(); }, "Closed Scene rejects name reads");
        TestRunner::RequireThrows([&] { scene.CreateEntity(); }, "Closed Scene rejects creation");
        sceneWorld.Shutdown();
    }

    static void CheckLifecycle()
    {
        std::vector<std::string> events;
        Probe a { events, "A" };
        Probe b { events, "B" };
        World sceneWorld;
        auto& scene = sceneWorld.GetScene();
        auto entity = scene.CreateEntity();
        auto& script = entity.AddScript<ProbeScript<0>>(a);
        const auto id = script.GetId();
        TestRunner::Require(events.empty() && &script == entity.GetScript<ProbeScript<0>>() && id != 0, "AddScript publishes an instance without running lifecycle callbacks");
        TestRunner::Require(entity.GetScript<ScriptComponent>() == nullptr, "Script lookup uses exact concrete types");
        TestRunner::RequireThrows([&] { entity.AddScript<ProbeScript<0>>(a); }, "Duplicate concrete script types are rejected");
        const int rejectedReleases = a.releases;
        sceneWorld.Update(0.1f);
        Expect(events, { "A.Awake", "A.Enable", "A.Start", "A.Update", "A.Late" }, "First lifecycle order is Awake, Enable, Start, Update, Late");
        events.clear();
        sceneWorld.Update(0.1f);
        Expect(events, { "A.Update", "A.Late" }, "Initialization does not repeat");
        script.SetEnabled(false);
        events.clear();
        sceneWorld.Update(0.1f);
        Expect(events, { "A.Disable" }, "Disabling produces one notification and no updates");
        events.clear();
        sceneWorld.Update(0.1f);
        TestRunner::Require(events.empty(), "Disabled script remains dormant");
        script.SetEnabled(true);
        sceneWorld.Update(0.1f);
        Expect(events, { "A.Enable", "A.Update", "A.Late" }, "Re-enabling does not repeat Start");
        events.clear();
        script.SetEnabled(false);
        script.SetEnabled(true);
        sceneWorld.Update(0.1f);
        Expect(events, { "A.Update", "A.Late" }, "Pre-boundary toggles coalesce into the final requested state");
        events.clear();
        entity.SetActive(false);
        entity.AddScript<ProbeScript<1>>(b);
        sceneWorld.Update(0.1f);
        Expect(events, { "B.Awake", "A.Disable" }, "Inactive scripts Awake but do not Enable or Start");
        events.clear();
        entity.SetActive(true);
        sceneWorld.Update(0.1f);
        Expect(events, { "A.Enable", "B.Enable", "B.Start", "A.Update", "B.Update", "A.Late", "B.Late" }, "All enable notifications precede first Start");
        events.clear();
        entity.RemoveScript<ProbeScript<0>>();
        TestRunner::Require(!entity.HasScript<ProbeScript<0>>(), "Pending script removal is hidden immediately");
        TestRunner::RequireThrows([&] { entity.AddScript<ProbeScript<0>>(a); }, "Pending concrete type remains reserved until cleanup");
        sceneWorld.Update(0.1f);
        Expect(events, { "B.Update", "B.Late", "A.Disable", "A.Destroy" }, "Removal disables and destroys after the frame");
        TestRunner::Require(a.releases == rejectedReleases + 2, "Removed script and rejected replacement are released");
        auto& replacement = entity.AddScript<ProbeScript<0>>(a);
        TestRunner::Require(replacement.GetId() > id, "Script IDs are not reused after removal");
        events.clear();
        scene.DestroyEntity(entity);
        sceneWorld.Update(0.1f);
        Expect(events, { "B.Disable", "B.Destroy", "A.Destroy" }, "Destroy-before-Awake skips initialization but still delivers OnDestroy");
        TestRunner::Require(!entity.IsValid(), "Entity storage is removed after script destruction");
    }

    template <std::size_t... indices>
    static void AddMany(Entity entity, Probe& probe, std::index_sequence<indices...>)
    {
        (entity.AddScript<ProbeScript<static_cast<int>(indices) + 10>>(probe), ...);
    }

    static void CheckScriptMutations()
    {
        std::vector<std::string> events;
        Probe a { events, "A" };
        Probe b { events, "B" };
        Probe c { events, "C" };
        Probe d { events, "D" };
        Probe many { events, "M" };
        World sceneWorld;
        auto& scene = sceneWorld.GetScene();
        auto entity = scene.CreateEntity();
        bool added = false;
        a.action = [&](ScriptComponent& script, const std::string_view event)
        {
            if (event == "Awake")
            {
                script.GetEntity().AddScript<ProbeScript<1>>(b);
                AddMany(script.GetEntity(), many, std::make_index_sequence<20> {});
            }
            if (event == "Start")
            {
                script.GetEntity().AddScript<ProbeScript<2>>(c);
            }
            if (event == "Update" && !added)
            {
                added = true;
                script.GetEntity().AddScript<ProbeScript<3>>(d);
            }
        };
        auto* original = &entity.AddScript<ProbeScript<0>>(a);
        sceneWorld.Update(0.1f);
        Expect(events, { "A.Awake", "A.Enable", "A.Start", "A.Update", "A.Late" }, "Awake, Start and Update additions do not join the current snapshot");
        TestRunner::Require(original == entity.GetScript<ProbeScript<0>>(), "Script instance address survives repeated container growth");
        events.clear();
        sceneWorld.Update(0.1f);
        TestRunner::Require(Count(events, "B.Awake") == 1 && Count(events, "C.Awake") == 1 && Count(events, "D.Awake") == 1 && Count(events, "M.Awake") == 20,
                            "New scripts initialize exactly once in the next snapshot");
        TestRunner::Require(Count(events, "A.Update") == 1 && Count(events, "M.Update") == 20, "Growing containers do not duplicate or skip existing script updates");
        const auto lastAwake = std::ranges::find(events, "D.Awake");
        const auto firstStart = std::ranges::find(events, "B.Start");
        TestRunner::Require(lastAwake < firstStart, "All new Awakes finish before any new Start");
        events.clear();
        a.action = [&](ScriptComponent& script, const std::string_view event)
        {
            if (event == "Update")
            {
                auto owner = script.GetEntity();
                owner.RemoveScript<ProbeScript<0>>();
                owner.RemoveScript<ProbeScript<1>>();
                owner.SetName("Renamed during Update");
                TestRunner::Require(owner.IsValid() && owner.GetName() == "Renamed during Update", "Self removal preserves name access and nonstructural writes throughout the callback");
            }
        };
        sceneWorld.Update(0.1f);
        TestRunner::Require(Count(events, "A.Update") == 1 && Count(events, "A.Late") == 0 && Count(events, "B.Update") == 0 && Count(events, "B.Late") == 0,
                            "Removing self and a later script suppresses subsequent callbacks");
        TestRunner::Require(Count(events, "A.Destroy") == 1 && Count(events, "B.Destroy") == 1 && !entity.HasScript<ProbeScript<0>>(), "Removed scripts are cleaned once");
        sceneWorld.Shutdown();
    }

    static void CheckEnableTransitions()
    {
        std::vector<std::string> events;
        Probe a { events, "A" };
        Probe b { events, "B" };
        {
            World sceneWorld;
            auto& scene = sceneWorld.GetScene();
            auto entity = scene.CreateEntity();
            entity.AddScript<ProbeScript<0>>(a);
            auto& second = entity.AddScript<ProbeScript<1>>(b);
            sceneWorld.Update(0.1f);
            second.SetEnabled(false);
            sceneWorld.Update(0.1f);
            bool enable = true;
            a.action = [&](ScriptComponent&, const std::string_view event)
            {
                if (event == "Update" && enable)
                {
                    enable = false;
                    second.SetEnabled(true);
                }
            };
            events.clear();
            sceneWorld.Update(0.1f);
            Expect(events, { "A.Update", "A.Late" }, "Mid-frame enabling cannot update before OnEnable is delivered");
            events.clear();
            sceneWorld.Update(0.1f);
            Expect(events, { "B.Enable", "A.Update", "B.Update", "A.Late", "B.Late" }, "Deferred enable notification precedes resumed updates");
            a.action = [&](ScriptComponent& script, const std::string_view event)
            {
                if (event == "Update")
                {
                    script.GetEntity().SetActive(false);
                }
            };
            events.clear();
            sceneWorld.Update(0.1f);
            Expect(events, { "A.Update" }, "SetActive in one script immediately suppresses other scripts and LateUpdate");
            events.clear();
            sceneWorld.Update(0.1f);
            Expect(events, { "A.Disable", "B.Disable" }, "Entity deactivation produces one notification per enabled script");
            a.action = {};
            b.action = [](ScriptComponent& script, const std::string_view event)
            {
                if (event == "Enable")
                {
                    script.SetEnabled(false);
                }
            };
            entity.SetActive(true);
            events.clear();
            sceneWorld.Update(0.1f);
            Expect(events, { "A.Enable", "B.Enable", "A.Update", "A.Late" }, "Disabling within OnEnable does not recursively notify or run the script");
            events.clear();
            sceneWorld.Update(0.1f);
            Expect(events, { "B.Disable", "A.Update", "A.Late" }, "OnEnable-triggered disable is reconciled in the next batch");
            sceneWorld.Shutdown();
        }

        events.clear();
        World snapshotSceneWorld;
        auto& snapshotScene = snapshotSceneWorld.GetScene();
        auto snapshotEntity = snapshotScene.CreateEntity();
        snapshotEntity.AddScript<ProbeScript<0>>(a);
        auto& snapshotSecond = snapshotEntity.AddScript<ProbeScript<1>>(b);
        b.action = {};
        a.action = [&](ScriptComponent&, const std::string_view event)
        {
            if (event == "Enable")
            {
                snapshotSecond.SetEnabled(false);
            }
        };
        snapshotSceneWorld.Update(0.0f);
        Expect(events, { "A.Awake", "B.Awake", "A.Enable", "B.Enable", "A.Start", "A.Update", "A.Late" }, "Enable targets are captured before notification callbacks mutate requested state");
        events.clear();
        snapshotSceneWorld.Update(0.0f);
        Expect(events, { "B.Disable", "A.Update", "A.Late" }, "Notification-induced state change is reconciled in the next finite batch");
        snapshotSceneWorld.Shutdown();
    }

    static void CheckStructuralChanges()
    {
        std::vector<std::string> events;
        Probe a { events, "A" };
        Probe b { events, "B" };
        Probe rejected { events, "Rejected" };
        World sceneWorld;
        auto& scene = sceneWorld.GetScene();
        auto entity = scene.CreateEntity();
        entity.AddComponent<Transform>();
        Entity spawned;
        bool queued = false;
        int nestedChanges = 0;
        a.action = [&](ScriptComponent& script, const std::string_view event)
        {
            if (event == "Update" && !queued)
            {
                queued = true;
                auto owner = script.GetEntity();
                TestRunner::RequireThrows([&] { scene.CreateEntity(); }, "Direct creation during a callback is rejected");
                TestRunner::RequireThrows([&] { owner.AddComponent<RotateSpeed>(); }, "Direct data insertion during a callback is rejected");
                TestRunner::RequireThrows([&] { owner.RemoveComponent<Transform>(); }, "Direct data removal during a callback is rejected");
                TestRunner::RequireThrows([&] { sceneWorld.Update(0.0f); }, "World Update cannot reenter itself");
                scene.QueueStructuralChange(
                    [&, owner](Scene& target) mutable
                    {
                        spawned = target.CreateEntity("Spawned");
                        spawned.AddComponent<Transform>();
                        spawned.AddScript<ProbeScript<1>>(b);
                        owner.RemoveComponent<Transform>();
                        target.QueueStructuralChange([&](Scene&) { ++nestedChanges; });
                    });
            }
        };
        entity.AddScript<ProbeScript<0>>(a);
        sceneWorld.Update(0.1f);
        TestRunner::Require(!spawned.IsValid() && entity.HasComponent<Transform>(), "Queued changes do not partially publish during Update");
        events.clear();
        sceneWorld.Update(0.1f);
        TestRunner::Require(spawned.IsValid() && !entity.HasComponent<Transform>() && Count(events, "B.Awake") == 1, "Next commit publishes the new entity before lifecycle initialization");
        TestRunner::Require(nestedChanges == 0, "Commands queued during commit do not recursively drain");
        sceneWorld.Update(0.1f);
        TestRunner::Require(nestedChanges == 1, "Nested structural request runs in the next batch");
        a.action = [&](ScriptComponent&, const std::string_view event)
        {
            if (event == "Destroy")
            {
                scene.DestroyEntity(spawned);
                TestRunner::RequireThrows([&] { spawned.AddScript<ProbeScript<2>>(rejected); }, "Cleanup cannot add scripts");
                TestRunner::RequireThrows([&] { scene.QueueStructuralChange([](Scene&) {}); }, "Cleanup cannot enqueue new structure");
            }
        };
        entity.RemoveScript<ProbeScript<0>>();
        sceneWorld.Update(0.1f);
        TestRunner::Require(spawned.IsValid() && spawned.IsPendingDestroy() && b.releases == 0, "Deletion requested by cleanup waits for another finite cleanup batch");
        events.clear();
        sceneWorld.Update(0.1f);
        Expect(events, { "B.Disable", "B.Destroy" }, "Pending entity cannot update before the next cleanup");
        TestRunner::Require(!spawned.IsValid() && b.releases == 1, "Deferred cleanup request releases the entity exactly once");
    }

    static void CheckSystemsAndTransforms()
    {
        {
            World sampleWorld;
            auto& sample = sampleWorld.GetScene();
            auto data = sample.CreateEntity("Data Driven Rotator");
            data.AddComponent<Transform>();
            data.AddComponent<RotateSpeed>();
            data.AddComponent<MeshRenderer>();
            auto scripted = sample.CreateEntity("Script Rotator");
            scripted.AddComponent<Transform>();
            scripted.AddComponent<MeshRenderer>();
            scripted.AddScript<RotateSelf>();
            sampleWorld.AddSystem<RotateSystem>();
            sampleWorld.Update(1.0f / 60.0f);
            const auto expected = glm::angleAxis(glm::radians(1.5f), glm::vec3(0.0f, 1.0f, 0.0f));
            TestRunner::Require(glm::length(data.GetComponent<Transform>().rotation - expected) < 0.00001f && glm::length(scripted.GetComponent<Transform>().rotation - expected) < 0.00001f,
                                "Data/System and Script paths rotate independent entities by the same deltaTime");
            TestRunner::Require(!data.GetComponent<Transform>().dirty && !scripted.GetComponent<Transform>().dirty, "Built-in TransformSystem consumes dirty state after updates");
            TestRunner::Require(std::abs(data.GetComponent<Transform>().localToWorld[0][0] - std::cos(glm::radians(1.5f))) < 0.00001f, "TransformSystem publishes the derived matrix");
            data.SetActive(false);
            scripted.SetActive(false);
            sampleWorld.Update(0.5f);
            TestRunner::Require(glm::length(data.GetComponent<Transform>().rotation - expected) < 0.00001f && glm::length(scripted.GetComponent<Transform>().rotation - expected) < 0.00001f,
                                "Both gameplay paths respect Entity active state");
            data.RemoveComponent<Transform>();
            scripted.SetActive(true);
            sampleWorld.Update(1.0f / 60.0f);
            const auto twice = glm::angleAxis(glm::radians(3.0f), glm::vec3(0.0f, 1.0f, 0.0f));
            TestRunner::Require(glm::length(scripted.GetComponent<Transform>().rotation - twice) < 0.00001f, "Script reacquires its Transform after another component's removal");
            scripted.RemoveComponent<Transform>();
            sampleWorld.Update(0.1f);
            TestRunner::Require(scripted.HasScript<RotateSelf>(), "Script handles an absent optional Transform without a stale pointer");
            TestRunner::RequireThrows([&] { sampleWorld.AddSystem<RotateSystem>(); }, "Systems cannot be registered after the first Update");
        }

        std::vector<std::string> events;
        Probe script { events, "A" };
        SystemProbe pre { events, "Pre" };
        SystemProbe update { events, "Update" };
        SystemProbe late { events, "Late" };
        World sceneWorld;
        auto& scene = sceneWorld.GetScene();
        auto entity = scene.CreateEntity();
        entity.AddComponent<Transform>();
        entity.AddScript<ProbeScript<0>>(script);
        sceneWorld.AddSystem<ProbeSystem<0>>(SystemPhase::PreUpdate, pre);
        sceneWorld.AddSystem<ProbeSystem<1>>(SystemPhase::Update, update);
        sceneWorld.AddSystem<ProbeSystem<2>>(SystemPhase::LateUpdate, late);
        TestRunner::RequireThrows([&] { sceneWorld.AddSystem<ProbeSystem<0>>(SystemPhase::PreUpdate, pre); }, "Duplicate system types are rejected before OnCreate");
        const int rejectedReleases = pre.releases;
        update.action = [&](World&, const std::string_view event)
        {
            if (event == "Update")
            {
                entity.GetComponent<Transform>().position.x = 3.0f;
                entity.GetComponent<Transform>().dirty = true;
            }
        };
        script.action = [&](ScriptComponent& owner, const std::string_view event)
        {
            if (event == "Late")
            {
                TestRunner::Require(owner.GetEntity().GetComponent<Transform>().position.x == 3.0f, "Script LateUpdate sees user Update-system writes");
            }
            if (event == "Destroy")
            {
                TestRunner::Require(owner.GetEntity().HasComponent<Transform>() && sceneWorld.GetSystem<ProbeSystem<0>>() != nullptr, "Script OnDestroy can still read components and systems");
            }
        };
        late.action = [&](World&, const std::string_view event)
        {
            if (event == "Destroy")
            {
                TestRunner::Require(script.releases == 1 && entity.HasComponent<Transform>(), "Script instances release before system shutdown, while data remains");
            }
        };
        events.clear();
        sceneWorld.Update(0.1f);
        Expect(events, { "A.Awake", "A.Enable", "A.Start", "Pre.Update", "A.Update", "Update.Update", "A.Late", "Late.Update" }, "Fixed phases interleave scripts and user systems explicitly");
        TestRunner::Require(entity.GetComponent<Transform>().localToWorld[3][0] == 3.0f, "Derived transforms are ready after all LateUpdate phases");
        events.clear();
        sceneWorld.Shutdown();
        Expect(events, { "A.Disable", "A.Destroy", "Late.Destroy", "Update.Destroy", "Pre.Destroy" }, "Shutdown closes scripts before systems in reverse registration order");
        TestRunner::Require(pre.releases == rejectedReleases + 1 && late.releases == 1 && !entity.IsValid(), "Shutdown releases systems and registry data");
    }

    static void CheckCleanupTransforms()
    {
        for (const bool shutdownDuringCleanup : { false, true })
        {
            std::vector<std::string> events;
            Probe removed { events, "Removed" };
            SystemProbe system { events, "Observer" };
            World world;
            auto& scene = world.GetScene();
            auto survivor = scene.CreateEntity();
            survivor.AddComponent<Transform>();
            auto removedEntity = scene.CreateEntity();
            removedEntity.AddScript<ProbeScript<0>>(removed);
            world.AddSystem<ProbeSystem<0>>(SystemPhase::LateUpdate, system);
            world.Update(0.0f);
            system.action = [&](World&, const std::string_view event)
            {
                auto& transform = survivor.GetComponent<Transform>();
                if (event == "Update")
                {
                    transform.position.x = 3.0f;
                    transform.dirty = true;
                }
                if (event == "Destroy" && shutdownDuringCleanup)
                {
                    TestRunner::Require(transform.position.x == 7.0f && transform.localToWorld[3][0] == 0.0f && transform.dirty,
                                        "Shutdown skips derived updates after finishing the requested cleanup batch");
                    TestRunner::Require(removed.releases == 1 && !removedEntity.IsValid(), "Cleanup releases its batch before closing user systems");
                }
            };
            removed.action = [&](ScriptComponent&, const std::string_view event)
            {
                if (event == "Destroy")
                {
                    auto& transform = survivor.GetComponent<Transform>();
                    TestRunner::Require(transform.position.x == 3.0f && transform.localToWorld[3][0] == 0.0f, "Cleanup observes current TRS before the frame's derived-matrix refresh");
                    transform.position.x = 7.0f;
                    transform.dirty = true;
                    if (shutdownDuringCleanup)
                    {
                        world.Shutdown();
                    }
                }
            };
            scene.DestroyEntity(removedEntity);
            world.Update(0.0f);
            TestRunner::Require(removed.releases == 1 && !removedEntity.IsValid(), "Finite cleanup releases the removed entity exactly once");
            if (shutdownDuringCleanup)
            {
                TestRunner::Require(world.IsClosed() && !survivor.IsValid() && system.releases == 1, "Cleanup-requested shutdown finishes before Update returns");
            }
            else
            {
                TestRunner::Require(survivor.GetComponent<Transform>().localToWorld[3][0] == 7.0f && !survivor.GetComponent<Transform>().dirty,
                                    "Cleanup changes to a surviving Transform reach the same frame's derived matrix");
                scene.DestroyEntity(survivor);
                system.action = {};
                world.Update(0.0f);
                TestRunner::Require(!survivor.IsValid(), "Entities without scripts are reclaimed when there are no script deletions");
                world.Shutdown();
            }
        }
    }

    static void CheckFaultsAndShutdown()
    {
        for (const auto failure : { "Awake", "Enable", "Start", "Update", "Late", "Disable" })
        {
            std::vector<std::string> events;
            Probe probe { events, "A" };
            World sceneWorld;
            auto& scene = sceneWorld.GetScene();
            auto entity = scene.CreateEntity();
            auto& script = entity.AddScript<ProbeScript<0>>(probe);
            if (std::string_view(failure) == "Disable")
            {
                sceneWorld.Update(0.0f);
                script.SetEnabled(false);
            }
            probe.action = [failure](ScriptComponent&, const std::string_view event)
            {
                if (event == failure)
                {
                    throw std::runtime_error("Expected script failure");
                }
            };
            TestRunner::RequireThrows([&] { sceneWorld.Update(0.0f); }, "Ordinary lifecycle callback failure propagates");
            TestRunner::Require(sceneWorld.IsFaulted(), "Callback failure faults the World");
            TestRunner::Require(entity.GetName().empty(), "Faulted World keeps names readable before cleanup");
            TestRunner::RequireThrows([&] { entity.SetName("Rejected"); }, "Faulted World rejects renaming");
            TestRunner::RequireThrows([&] { sceneWorld.Update(0.0f); }, "Faulted World cannot retry a partially executed frame");
            sceneWorld.Shutdown();
            sceneWorld.Shutdown();
            TestRunner::Require(sceneWorld.IsClosed() && probe.releases == 1 && Count(events, "A.Destroy") == 1, "Faulted World still destroys each script once");
        }
        {
            World sceneWorld;
            auto& scene = sceneWorld.GetScene();
            TestRunner::RequireThrows([&] { sceneWorld.Update(-1.0f); }, "Negative deltaTime is rejected");
            TestRunner::RequireThrows([&] { sceneWorld.Update(std::numeric_limits<float>::quiet_NaN()); }, "Non-finite deltaTime is rejected");
            TestRunner::Require(!sceneWorld.IsFaulted(), "Invalid Update parameters do not fault an idle World");
            scene.QueueStructuralChange([](Scene&) { throw std::runtime_error("Expected structural failure"); });
            TestRunner::RequireThrows([&] { sceneWorld.Update(0.0f); }, "Structural callback failure propagates");
            TestRunner::Require(sceneWorld.IsFaulted(), "Failed structural batch cannot be resumed");
        }
        {
            std::vector<std::string> events;
            Probe a { events, "A" };
            Probe b { events, "B" };
            SystemProbe system { events, "S" };
            World sceneWorld;
            auto& scene = sceneWorld.GetScene();
            auto entity = scene.CreateEntity();
            entity.AddScript<ProbeScript<0>>(a);
            entity.AddScript<ProbeScript<1>>(b);
            sceneWorld.AddSystem<ProbeSystem<0>>(SystemPhase::Update, system);
            sceneWorld.Update(0.0f);
            a.action = [](ScriptComponent&, const std::string_view event)
            {
                if (event == "Disable" || event == "Destroy")
                {
                    throw std::runtime_error("Expected cleanup failure");
                }
            };
            system.action = [](World&, const std::string_view event)
            {
                if (event == "Destroy")
                {
                    throw 7;
                }
            };
            bool queued = false;
            scene.QueueStructuralChange([&](Scene&) { queued = true; });
            events.clear();
            sceneWorld.Shutdown();
            Expect(events, { "A.Disable", "A.Destroy", "B.Disable", "B.Destroy", "S.Destroy" }, "Cleanup exceptions do not skip later callbacks or systems");
            TestRunner::Require(sceneWorld.IsClosed() && a.releases == 1 && b.releases == 1 && system.releases == 1 && !queued, "Shutdown releases all owners and discards uncommitted changes");
        }
        for (const bool throwAfterRequest : { false, true })
        {
            std::vector<std::string> events;
            Probe a { events, "A" };
            Probe b { events, "B" };
            World sceneWorld;
            auto& scene = sceneWorld.GetScene();
            auto entity = scene.CreateEntity();
            entity.AddScript<ProbeScript<0>>(a);
            entity.AddScript<ProbeScript<1>>(b);
            a.action = [&](ScriptComponent& script, const std::string_view event)
            {
                if (event == "Update")
                {
                    sceneWorld.Shutdown();
                    TestRunner::Require(script.GetEntity().GetName().empty() && a.releases == 0, "Shutdown requested inside callback preserves name access and the active stack");
                    TestRunner::RequireThrows([&] { script.GetEntity().SetName("Rejected"); }, "A shutdown request immediately rejects renaming");
                    if (throwAfterRequest)
                    {
                        throw std::runtime_error("Expected failure after requesting shutdown");
                    }
                }
            };
            if (throwAfterRequest)
            {
                TestRunner::RequireThrows([&] { sceneWorld.Update(0.0f); }, "Failure after requesting shutdown still propagates");
                TestRunner::Require(sceneWorld.IsFaulted() && !sceneWorld.IsClosed() && a.releases == 0, "Faulted callback leaves shutdown to the caller after unwinding");
                sceneWorld.Shutdown();
            }
            else
            {
                sceneWorld.Update(0.0f);
            }
            TestRunner::Require(sceneWorld.IsClosed() && a.releases == 1 && b.releases == 1 && Count(events, "B.Update") == 0 && Count(events, "A.Late") == 0,
                                "Callback-requested shutdown stops further execution and releases each instance once");
        }
        {
            std::vector<std::string> events;
            SystemProbe good { events, "Good" };
            SystemProbe bad { events, "Bad" };
            World sceneWorld;
            sceneWorld.AddSystem<ProbeSystem<0>>(SystemPhase::Update, good);
            bad.action = [](World&, const std::string_view event)
            {
                if (event == "Create")
                {
                    throw std::runtime_error("Expected OnCreate failure");
                }
            };
            TestRunner::RequireThrows([&] { sceneWorld.AddSystem<ProbeSystem<1>>(SystemPhase::Update, bad); }, "OnCreate failure propagates");
            TestRunner::Require(sceneWorld.IsFaulted() && sceneWorld.GetSystem<ProbeSystem<1>>() == nullptr && bad.releases == 1, "Failed system is not published and is released by RAII");
            sceneWorld.Shutdown();
            Expect(events, { "Good.Create", "Bad.Create", "Good.Destroy" }, "Only successfully created systems receive OnDestroy");
        }
        {
            std::vector<std::string> events;
            SystemProbe probe { events, "S" };
            World sceneWorld;
            probe.action = [](World& target, const std::string_view event)
            {
                if (event == "Create")
                {
                    target.Shutdown();
                }
            };
            TestRunner::RequireThrows([&] { sceneWorld.AddSystem<ProbeSystem<0>>(SystemPhase::Update, probe); }, "Shutdown in OnCreate cannot return a dangling system reference");
            TestRunner::Require(sceneWorld.IsClosed() && probe.releases == 1, "OnCreate shutdown request is finalized at the registration boundary");
            Expect(events, { "S.Create", "S.Destroy" }, "Successfully initialized system is closed even when OnCreate requests shutdown");
        }
        {
            std::vector<std::string> events;
            Probe probe { events, "A" };
            {
                World sceneWorld;
                auto& scene = sceneWorld.GetScene();
                scene.CreateEntity().AddScript<ProbeScript<0>>(probe);
            }
            Expect(events, { "A.Destroy" }, "World destructor closes scripts even before the first Update");
            TestRunner::Require(probe.releases == 1, "Destructor releases uninitialized script instances");
        }
    }
};

void TestRunner::RunSceneChecks()
{
    SceneChecks::Run();
}

}
