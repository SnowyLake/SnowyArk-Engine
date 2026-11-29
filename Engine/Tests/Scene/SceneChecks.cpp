#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include <TestRunner.h>
#include <glm/gtc/quaternion.hpp>

#include <Runtime/Core/Log.h>
#include <Runtime/Core/Time.h>
#include <Runtime/Rendering/MeshRenderer.h>
#include <Runtime/Scripting/ScriptComponent.h>
#include <Runtime/Transform/Transform.h>
#include <Runtime/World/Component.h>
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

        void OnCreate() override
        {
            Emit("OnCreate");
        }

        void OnEnable() override
        {
            Emit("Enable");
        }

        void Start() override
        {
            Emit("Start");
        }

        void Update() override
        {
            Emit("Update");
        }

        void LateUpdate() override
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

        void Update(World& world) override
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

    struct ComponentWithDestructor : public Component
    {
        int value = 0;

        ComponentWithDestructor() = default;
        ComponentWithDestructor(const ComponentWithDestructor&) = default;
        ComponentWithDestructor& operator=(const ComponentWithDestructor&) = default;
        ComponentWithDestructor(ComponentWithDestructor&&) = default;
        ComponentWithDestructor& operator=(ComponentWithDestructor&&) = default;
        ~ComponentWithDestructor() = default;
    };

    class CopyScript : public ScriptComponent
    {
    public:
        std::vector<std::string> values;
        int createCount = 0;
        int startCount = 0;
        int updateCount = 0;

        void OnCreate() override
        {
            ++createCount;
        }
        void Start() override
        {
            ++startCount;
        }
        void Update() override
        {
            ++updateCount;
        }
    };

    struct MetadataProbe
    {
        Entity owner;
        int releases = 0;
        bool valid = true;
    };

    struct MetadataComponent : public Component
    {
    private:
        MetadataProbe* m_Probe;

    public:
        explicit MetadataComponent(MetadataProbe& probe)
            : m_Probe(&probe)
        {
        }
        MetadataComponent(MetadataComponent&&) = default;
        MetadataComponent& operator=(MetadataComponent&&) = default;
        ~MetadataComponent()
        {
            if (GetEntity().GetScene() != nullptr)
            {
                m_Probe->valid &= GetEntity() == m_Probe->owner && GetEntity().IsValid();
                ++m_Probe->releases;
            }
        }
    };

    class MetadataScript : public ScriptComponent
    {
    private:
        MetadataProbe& m_Probe;

    public:
        explicit MetadataScript(MetadataProbe& probe)
            : m_Probe(probe)
        {
            SetEnabled(false);
        }
        ~MetadataScript() override
        {
            m_Probe.valid &= GetEntity() == m_Probe.owner && GetEntity().IsValid() && !IsEnabled();
            ++m_Probe.releases;
        }
    };

    class RotateSystem : public System
    {
    public:
        void Update(World& world) override
        {
            auto& scene = world.GetScene();
            auto view = scene.GetRegistry().view<Transform, RotateSpeed>();
            for (const auto handle : view)
            {
                if (scene.IsActive(handle))
                {
                    Rotate(view.get<Transform>(handle), view.get<RotateSpeed>(handle).degreesPerSecond, Time::GetDeltaTime());
                }
            }
        }
    };

    class RotateSelf : public ScriptComponent
    {
    public:
        void Update() override
        {
            if (auto* transform = GetEntity().TryGetComponent<Transform>())
            {
                Rotate(*transform, 90.0f, Time::GetDeltaTime());
            }
        }
    };

public:
    static void Run()
    {
        CheckTime();
        CheckWorldOwnership();
        CheckHandles();
        CheckComponentOwnership();
        CheckMetadataLifetime();
        CheckComponentCopy();
        CheckLifecycle();
        CheckScriptMutations();
        CheckEnableTransitions();
        CheckStructuralChanges();
        CheckSystemsAndTransforms();
        CheckCleanupTransforms();
        CheckFaultsAndShutdown();
    }

private:
    static void CheckTime()
    {
        Time::Initialize();
        TestRunner::Require(Time::GetDeltaTime() == 0.0f && Time::GetTime() == 0.0, "Initialize starts time at zero");
        Time::Advance(0.25f);
        Time::Advance(0.5f);
        TestRunner::Require(Time::GetDeltaTime() == 0.5f && Time::GetTime() == 0.75, "Explicit steps set delta and accumulate time");
        Time::Advance(0.0f);
        TestRunner::Require(Time::GetDeltaTime() == 0.0f && Time::GetTime() == 0.75, "A zero step pauses elapsed time");
        Time::Advance(0.125f);
        for (const float invalid : { -1.0f, std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN() })
        {
            TestRunner::RequireThrows([&] { Time::Advance(invalid); }, "Invalid time steps are rejected");
            TestRunner::Require(Time::GetDeltaTime() == 0.125f && Time::GetTime() == 0.875, "Rejected steps leave time unchanged");
        }
        Time::Initialize();
        TestRunner::Require(Time::GetDeltaTime() == 0.0f && Time::GetTime() == 0.0, "Initialize clears a running clock");
        Time::Advance(0.25f);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        const auto beforePause = std::chrono::steady_clock::now();
        Time::Update(true);
        TestRunner::Require(Time::GetDeltaTime() == 0.0f && Time::GetTime() == 0.25, "Real-time pause excludes the preceding interval and preserves elapsed game time");
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        Time::Update();
        const auto afterResume = std::chrono::steady_clock::now();
        const auto resumeWindow = std::chrono::duration<double>(afterResume - beforePause).count();
        TestRunner::Require(Time::GetDeltaTime() > 0.0f && Time::GetDeltaTime() <= resumeWindow && Time::GetTime() == 0.25 + static_cast<double>(Time::GetDeltaTime()),
                            "Resuming uses the refreshed pause baseline");
        const double resumedTime = Time::GetTime();
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        const auto beforeStep = std::chrono::steady_clock::now();
        Time::Advance(0.25f);
        Time::Update();
        const auto afterStep = std::chrono::steady_clock::now();
        const auto stepWindow = std::chrono::duration<double>(afterStep - beforeStep).count();
        TestRunner::Require(Time::GetDeltaTime() >= 0.0f && Time::GetDeltaTime() <= stepWindow && Time::GetTime() >= resumedTime + 0.25, "Explicit steps refresh the real-time baseline");
        {
            World first;
            TestRunner::Require(Time::GetDeltaTime() == 0.0f && Time::GetTime() == 0.0, "World construction resets time");
            Time::Advance(0.5f);
        }
        World replacement;
        TestRunner::Require(Time::GetDeltaTime() == 0.0f && Time::GetTime() == 0.0, "A replacement World resets time again");
    }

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
            Time::Advance(0.5f);
            TestRunner::RequireThrows([] { World duplicate; }, "A second live World is rejected");
            TestRunner::Require(Time::GetDeltaTime() == 0.5f && Time::GetTime() == 0.5, "Rejected World construction preserves the active clock");
            TestRunner::RequireThrows([] { World duplicate; }, "Failed construction does not release the existing World guard");
            probe.action = [&](World& owner, std::string_view)
            { TestRunner::Require(&owner == &world && &owner.GetScene() == &scene && entity.IsValid(), "Every system callback receives its World while scene data remains alive"); };
            auto& system = world.AddSystem<ProbeSystem<0>>(SystemPhase::Update, probe);
            TestRunner::Require(world.GetSystem<ProbeSystem<0>>() == &system, "World publishes its registered system");
            Time::Advance(0.0f);
            world.Update();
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
        transform.SetLocalRotation(transform.GetLocalRotation() * glm::angleAxis(glm::radians(speed) * deltaTime, glm::vec3(0.0f, 1.0f, 0.0f)));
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
        TestRunner::Require(entity.IsValid() && entity.IsActiveInHierarchy() && entity.HasComponent<Transform>(), "Scene creates active entities with a Transform");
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

        TestRunner::Require(entity.TryGetComponent<Transform>() != nullptr && entity.GetComponent<Transform>().GetLocalScale() == glm::vec3(1.0f), "Components have deterministic defaults");
        TestRunner::RequireThrows([&] { entity.AddComponent<Transform>(); }, "Duplicate data components are rejected");
        TestRunner::RequireThrows([&] { entity.RemoveComponent<Transform>(); }, "The mandatory Transform cannot be removed");
        entity.RemoveComponent<MeshRenderer>();
        TestRunner::Require(!entity.HasComponent<MeshRenderer>(), "Removing a missing optional component is harmless");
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
        TestRunner::Require(entity.IsValid() && entity.IsDestroyRequested() && !entity.IsActiveInHierarchy(), "Pending entities remain readable but stop participating");
        TestRunner::Require(entity.GetName() == "Renamed", "Pending entity names remain readable until cleanup");
        TestRunner::RequireThrows([&] { entity.SetName("Rejected"); }, "Pending entities reject renaming");
        TestRunner::Require(entity.GetName() == "Renamed", "Rejected renaming preserves the name");
        TestRunner::RequireThrows([&] { entity.AddComponent<Transform>(); }, "Pending entities reject structural additions");
        Time::Advance(0.0f);
        sceneWorld.Update();
        TestRunner::Require(survivor.GetName() == "Survivor" && !survivor.IsActiveSelf() && !survivor.IsDestroyRequested(),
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

    static void CheckComponentOwnership()
    {
        static_assert(std::is_base_of_v<Component, Transform> && std::is_base_of_v<Component, MeshRenderer> && std::is_base_of_v<Component, ScriptComponent>);
        static_assert(!std::is_polymorphic_v<Transform> && !std::is_polymorphic_v<MeshRenderer>);
        static_assert(std::is_copy_constructible_v<Transform> && std::is_copy_assignable_v<Transform>);
        static_assert(std::is_same_v<decltype(std::declval<Transform&>().GetLocalPosition()), glm::vec3>);
        static_assert(std::is_same_v<decltype(std::declval<Transform&>().GetLocalRotation()), glm::quat>);
        static_assert(std::is_same_v<decltype(std::declval<Transform&>().GetLocalScale()), glm::vec3>);
        static_assert(std::is_same_v<decltype(std::declval<Transform&>().GetLocalToWorld()), const glm::mat4&>);
        static_assert(std::is_same_v<decltype(std::declval<Entity>().AddComponent<MeshRenderer>()), MeshRenderer&>);
        Transform detached;
        MeshRenderer detachedRenderer;
        ScriptComponent detachedScript;
        detachedScript.SetEnabled(false);
        TestRunner::Require(!detached.GetEntity().IsValid() && !detachedRenderer.GetEntity().IsValid() && !detachedScript.GetEntity().IsValid() && !detachedScript.IsEnabled(),
                            "Unattached components have an empty owner and scripts can set their initial enabled state");

        std::vector<std::string> events;
        Probe probe { events, "Owner" };
        World world;
        auto& scene = world.GetScene();
        auto first = scene.CreateEntity("First");
        auto second = scene.CreateEntity("Second");
        auto third = scene.CreateEntity("Third");
        first.GetTransform().SetLocalPosition({ 1.0f, 0.0f, 0.0f });
        second.GetTransform().SetLocalPosition({ 2.0f, 0.0f, 0.0f });
        third.GetTransform().SetLocalPosition({ 3.0f, 0.0f, 0.0f });
        first.AddComponent<MeshRenderer>();
        third.AddComponent<MeshRenderer>();
        second.AddComponent<MeshRenderer>();
        auto& script = second.AddScript<ProbeScript<0>>(probe);
        const Component& scriptBase = script;
        const Component& transformBase = second.GetComponent<Transform>();
        const Component& rendererBase = second.GetComponent<MeshRenderer>();
        TestRunner::Require(scriptBase.GetEntity() == second && transformBase.GetEntity() == second && rendererBase.GetEntity() == second,
                            "The common base exposes the same owner for data components and scripts");
        TestRunner::Require(second.TryGetComponent<const MeshRenderer>()->GetEntity() == second && second.GetScript<ProbeScript<0>>() == &script,
                            "Concrete component and script queries preserve their existing storage paths");
        probe.action = [&](ScriptComponent& instance, std::string_view)
        { TestRunner::Require(instance.GetEntity() == second && instance.GetEntity().GetComponent<Transform>().GetEntity() == second, "Script callbacks retain their owner through destruction"); };

        first.RemoveComponent<MeshRenderer>();
        TestRunner::Require(second.GetComponent<MeshRenderer>().GetEntity() == second && third.GetComponent<Transform>().GetLocalPosition().x == 3.0f,
                            "Removing a non-tail optional component preserves survivor owners and Transform data");
        first.AddComponent<MeshRenderer>();
        detached.SetLocalPosition({ 1.0f, 0.0f, 0.0f });
        first.GetTransform() = detached;
        TestRunner::Require(first.GetTransform().GetEntity() == first && first.GetTransform().GetLocalPosition().x == 1.0f, "Assigning detached Transform data retains the destination entity");

        first.AddComponent<ComponentWithDestructor>().value = 1;
        second.AddComponent<ComponentWithDestructor>().value = 2;
        first.RemoveComponent<ComponentWithDestructor>();
        TestRunner::Require(second.GetComponent<ComponentWithDestructor>().GetEntity() == second && second.GetComponent<ComponentWithDestructor>().value == 2,
                            "A component with a declared destructor moves its owner during non-tail deletion");
        first.AddComponent<ComponentWithDestructor>().value = 1;
        const auto beforeCustomSort = scene.GetRegistry().storage<ComponentWithDestructor>().data()[0];
        scene.GetRegistry().sort<ComponentWithDestructor>([](const auto& lhs, const auto& rhs) { return lhs.value > rhs.value; });
        TestRunner::Require(scene.GetRegistry().storage<ComponentWithDestructor>().data()[0] != beforeCustomSort && first.GetComponent<ComponentWithDestructor>().GetEntity() == first &&
                                second.GetComponent<ComponentWithDestructor>().GetEntity() == second,
                            "Explicit component moves preserve ownership during sorting");

        scene.GetRegistry().sort<Transform>([](const Transform& lhs, const Transform& rhs) { return lhs.GetLocalPosition().x > rhs.GetLocalPosition().x; });
        const auto beforeTransformSort = scene.GetRegistry().storage<Transform>().data()[0];
        scene.GetRegistry().sort<Transform>([](const Transform& lhs, const Transform& rhs) { return lhs.GetLocalPosition().x < rhs.GetLocalPosition().x; });
        TestRunner::Require(scene.GetRegistry().storage<Transform>().data()[0] != beforeTransformSort && first.GetComponent<Transform>().GetEntity() == first &&
                                second.GetComponent<Transform>().GetEntity() == second && third.GetComponent<Transform>().GetEntity() == third && first.GetTransform().GetLocalPosition().x == 1.0f &&
                                second.GetTransform().GetLocalPosition().x == 2.0f && third.GetTransform().GetLocalPosition().x == 3.0f,
                            "Transform sorting actually rearranges storage and preserves each owner and value");
        auto group = scene.GetRegistry().group<Transform, MeshRenderer>();
        for (const auto handle : group)
        {
            const auto entity = scene.GetEntity(handle);
            TestRunner::Require(group.get<Transform>(handle).GetEntity() == entity && group.get<MeshRenderer>(handle).GetEntity() == entity,
                                "Sorting and owning-group rearrangement keep each component with its owner");
        }
        Time::Advance(0.0f);
        world.Update();
        scene.DestroyEntity(second);
        TestRunner::Require(script.GetEntity().IsDestroyRequested(), "Component owner handles expose pending entity destruction");
        Time::Advance(0.0f);
        world.Update();
        TestRunner::Require(!second.IsValid() && first.GetComponent<Transform>().GetEntity() == first && third.GetComponent<MeshRenderer>().GetEntity() == third,
                            "Entity cleanup preserves remaining component owners");
        const auto owner = third.GetComponent<MeshRenderer>().GetEntity();
        world.Shutdown();
        TestRunner::Require(!owner.IsValid(), "Borrowed component owners become invalid after shutdown while the World remains alive");
    }

    static void CheckMetadataLifetime()
    {
        static_assert(sizeof(Component) == sizeof(Entity));
        static_assert(!std::is_polymorphic_v<Component>);
        constexpr auto hasPublicInfo = []<typename T>() { return requires { typename T::Info; }; };
        static_assert(!hasPublicInfo.template operator()<Entity>());
        static_assert(!hasPublicInfo.template operator()<Component>());
        static_assert(!hasPublicInfo.template operator()<ScriptComponent>());
        MetadataProbe firstProbe;
        MetadataProbe secondProbe;
        MetadataProbe scriptProbe;
        World world;
        auto& scene = world.GetScene();
        auto first = scene.CreateEntity();
        auto second = scene.CreateEntity();
        firstProbe.owner = first;
        secondProbe.owner = second;
        scriptProbe.owner = second;
        first.AddComponent<MetadataComponent>(firstProbe);
        second.AddComponent<MetadataComponent>(secondProbe);
        auto& script = second.AddScript<MetadataScript>(scriptProbe);
        TestRunner::Require(!script.IsEnabled(), "Attachment preserves the enabled state configured in the script constructor");
        for (int index = 0; index < 256; ++index)
        {
            scene.CreateEntity();
        }
        TestRunner::Require(script.GetEntity() == second && second.GetComponent<MetadataComponent>().GetEntity() == second, "Adding other components preserves data and script metadata");
        first.RemoveComponent<MetadataComponent>();
        TestRunner::Require(firstProbe.valid && firstProbe.releases == 1 && second.GetComponent<MetadataComponent>().GetEntity() == second,
                            "Non-tail deletion keeps metadata alive through the removed component's destructor");
        scene.GetRegistry().remove<MetadataComponent>(second.GetHandle());
        TestRunner::Require(secondProbe.valid && secondProbe.releases == 1, "Registry removal keeps inline metadata alive through the component destructor");
        second.AddComponent<MetadataComponent>(secondProbe);
        Time::Advance(0.0f);
        world.Update();
        second.RemoveScript<MetadataScript>();
        Time::Advance(0.0f);
        world.Update();
        TestRunner::Require(scriptProbe.valid && scriptProbe.releases == 1, "Script metadata remains available through the derived destructor");
        second.AddScript<MetadataScript>(scriptProbe);
        world.Shutdown();
        TestRunner::Require(secondProbe.valid && secondProbe.releases == 2 && scriptProbe.valid && scriptProbe.releases == 2,
                            "Shutdown preserves metadata through all component and script destructors");
    }

    static void CheckComponentCopy()
    {
        World world;
        auto& scene = world.GetScene();
        auto first = scene.CreateEntity();
        auto second = scene.CreateEntity();
        auto third = scene.CreateEntity();
        auto& source = first.GetTransform();
        source.SetLocalPosition({ 1.0f, 2.0f, 3.0f });
        source.GetLocalToWorld();
        source.SetLocalPosition({ 4.0f, 2.0f, 3.0f });
        const auto snapshot = source;
        auto& target = second.GetTransform();
        target = source;
        Transform detached;
        detached = source;
        third.GetTransform() = snapshot;
        TestRunner::Require(!snapshot.GetEntity().IsValid() && snapshot.GetLocalPosition() == source.GetLocalPosition() && snapshot.GetLocalToWorld()[3][0] == 4.0f,
                            "Copy construction preserves pending changes in a detached component");
        TestRunner::Require(target.GetEntity() == second && source.GetEntity() == first && target.GetLocalPosition() == source.GetLocalPosition() && target.GetLocalToWorld()[3][0] == 4.0f,
                            "Copy assignment retains destination ownership and pending changes");
        TestRunner::Require(!detached.GetEntity().IsValid() && detached.GetLocalToWorld()[3][0] == 4.0f, "Copy assignment preserves an unbound target and pending changes");
        TestRunner::Require(third.GetComponent<Transform>().GetEntity() == third && third.GetComponent<Transform>().GetLocalToWorld()[3][0] == 4.0f,
                            "Assigning a copied component retains its owner and pending changes");
        TestRunner::Require(first.GetComponent<Transform>().GetLocalToWorld()[3][0] == 4.0f, "Original component retains pending changes");

        auto& sourceScript = first.AddScript<CopyScript>();
        sourceScript.values = { "Original" };
        auto& targetScript = second.AddScript<CopyScript>();
        Time::Advance(0.0f);
        world.Update();
        targetScript.SetEnabled(false);
        Time::Advance(0.0f);
        world.Update();
        sourceScript.SetEnabled(false);
        const auto scriptSnapshot = sourceScript;
        sourceScript.SetEnabled(true);
        TestRunner::Require(!scriptSnapshot.GetEntity().IsValid() && scriptSnapshot.IsEnabled() && scriptSnapshot.values == sourceScript.values,
                            "Script copies retain business data and start with unbound default runtime metadata");
        sourceScript.values.front() = "Changed";
        TestRunner::Require(scriptSnapshot.values.front() == "Original", "Value containers use their normal independent copy semantics");
        targetScript = sourceScript;
        const auto updates = targetScript.updateCount;
        TestRunner::Require(targetScript.GetEntity() == second && !targetScript.IsEnabled() && targetScript.values == sourceScript.values,
                            "Script assignment preserves the destination owner and disabled state");
        Time::Advance(0.0f);
        world.Update();
        TestRunner::Require(targetScript.updateCount == updates, "Assigning business data does not re-enable a script");
        targetScript.SetEnabled(true);
        Time::Advance(0.0f);
        world.Update();
        TestRunner::Require(targetScript.createCount == 1 && targetScript.startCount == 1, "Assigning script data preserves completed lifecycle stages");
        auto& clonedScript = third.AddScript<CopyScript>(scriptSnapshot);
        Time::Advance(0.0f);
        world.Update();
        TestRunner::Require(clonedScript.GetEntity() == third && clonedScript.createCount == 2 && clonedScript.startCount == 2,
                            "A newly attached copy receives its own owner and initialization lifecycle");
        second.RemoveScript<CopyScript>();
        targetScript = sourceScript;
        TestRunner::Require(second.GetScript<CopyScript>() == nullptr, "Copy assignment cannot clear pending script destruction");
        Time::Advance(0.0f);
        world.Update();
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
        TestRunner::Require(events.empty() && &script == entity.GetScript<ProbeScript<0>>(), "AddScript publishes an instance without running lifecycle callbacks");
        TestRunner::Require(entity.GetScript<ScriptComponent>() == nullptr, "Script lookup uses exact concrete types");
        TestRunner::RequireThrows([&] { entity.AddScript<ProbeScript<0>>(a); }, "Duplicate concrete script types are rejected");
        const int rejectedReleases = a.releases;
        Time::Advance(0.1f);
        sceneWorld.Update();
        Expect(events, { "A.OnCreate", "A.Enable", "A.Start", "A.Update", "A.Late" }, "First lifecycle order is OnCreate, Enable, Start, Update, Late");
        events.clear();
        Time::Advance(0.1f);
        sceneWorld.Update();
        Expect(events, { "A.Update", "A.Late" }, "Initialization does not repeat");
        script.SetEnabled(false);
        events.clear();
        Time::Advance(0.1f);
        sceneWorld.Update();
        Expect(events, { "A.Disable" }, "Disabling produces one notification and no updates");
        events.clear();
        Time::Advance(0.1f);
        sceneWorld.Update();
        TestRunner::Require(events.empty(), "Disabled script remains dormant");
        script.SetEnabled(true);
        Time::Advance(0.1f);
        sceneWorld.Update();
        Expect(events, { "A.Enable", "A.Update", "A.Late" }, "Re-enabling does not repeat Start");
        events.clear();
        script.SetEnabled(false);
        script.SetEnabled(true);
        Time::Advance(0.1f);
        sceneWorld.Update();
        Expect(events, { "A.Update", "A.Late" }, "Pre-boundary toggles coalesce into the final requested state");
        events.clear();
        entity.SetActive(false);
        entity.AddScript<ProbeScript<1>>(b);
        Time::Advance(0.1f);
        sceneWorld.Update();
        Expect(events, { "B.OnCreate", "A.Disable" }, "Inactive scripts receive OnCreate but not OnEnable or Start");
        events.clear();
        entity.SetActive(true);
        Time::Advance(0.1f);
        sceneWorld.Update();
        Expect(events, { "A.Enable", "B.Enable", "B.Start", "A.Update", "B.Update", "A.Late", "B.Late" }, "All enable notifications precede first Start");
        events.clear();
        entity.RemoveScript<ProbeScript<0>>();
        TestRunner::Require(!entity.HasScript<ProbeScript<0>>(), "Pending script removal is hidden immediately");
        TestRunner::RequireThrows([&] { entity.AddScript<ProbeScript<0>>(a); }, "Pending concrete type remains reserved until cleanup");
        Time::Advance(0.1f);
        sceneWorld.Update();
        Expect(events, { "B.Update", "B.Late", "A.Disable", "A.Destroy" }, "Removal disables and destroys after the frame");
        TestRunner::Require(a.releases == rejectedReleases + 2, "Removed script and rejected replacement are released");
        auto& replacement = entity.AddScript<ProbeScript<0>>(a);
        TestRunner::Require(entity.GetScript<ProbeScript<0>>() == &replacement && replacement.GetEntity() == entity, "A removed script type can be attached again after cleanup");
        events.clear();
        scene.DestroyEntity(entity);
        Time::Advance(0.1f);
        sceneWorld.Update();
        Expect(events, { "B.Disable", "B.Destroy", "A.Destroy" }, "Destroy-before-OnCreate skips initialization but still delivers OnDestroy");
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
            if (event == "OnCreate")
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
        Time::Advance(0.1f);
        sceneWorld.Update();
        Expect(events, { "A.OnCreate", "A.Enable", "A.Start", "A.Update", "A.Late" }, "OnCreate, Start and Update additions do not join the current snapshot");
        TestRunner::Require(original == entity.GetScript<ProbeScript<0>>(), "Script instance address survives repeated container growth");
        events.clear();
        Time::Advance(0.1f);
        sceneWorld.Update();
        TestRunner::Require(Count(events, "B.OnCreate") == 1 && Count(events, "C.OnCreate") == 1 && Count(events, "D.OnCreate") == 1 && Count(events, "M.OnCreate") == 20,
                            "New scripts initialize exactly once in the next snapshot");
        TestRunner::Require(Count(events, "A.Update") == 1 && Count(events, "M.Update") == 20, "Growing containers do not duplicate or skip existing script updates");
        const auto lastOnCreate = std::ranges::find(events, "D.OnCreate");
        const auto firstStart = std::ranges::find(events, "B.Start");
        TestRunner::Require(lastOnCreate < firstStart, "All new OnCreate callbacks finish before any new Start");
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
        Time::Advance(0.1f);
        sceneWorld.Update();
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
            Time::Advance(0.1f);
            sceneWorld.Update();
            second.SetEnabled(false);
            Time::Advance(0.1f);
            sceneWorld.Update();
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
            Time::Advance(0.1f);
            sceneWorld.Update();
            Expect(events, { "A.Update", "A.Late" }, "Mid-frame enabling cannot update before OnEnable is delivered");
            events.clear();
            Time::Advance(0.1f);
            sceneWorld.Update();
            Expect(events, { "B.Enable", "A.Update", "B.Update", "A.Late", "B.Late" }, "Deferred enable notification precedes resumed updates");
            a.action = [&](ScriptComponent& script, const std::string_view event)
            {
                if (event == "Update")
                {
                    script.GetEntity().SetActive(false);
                }
            };
            events.clear();
            Time::Advance(0.1f);
            sceneWorld.Update();
            Expect(events, { "A.Update" }, "SetActive in one script immediately suppresses other scripts and LateUpdate");
            events.clear();
            Time::Advance(0.1f);
            sceneWorld.Update();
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
            Time::Advance(0.1f);
            sceneWorld.Update();
            Expect(events, { "A.Enable", "B.Enable", "A.Update", "A.Late" }, "Disabling within OnEnable does not recursively notify or run the script");
            events.clear();
            Time::Advance(0.1f);
            sceneWorld.Update();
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
        Time::Advance(0.0f);
        snapshotSceneWorld.Update();
        Expect(events, { "A.OnCreate", "B.OnCreate", "A.Enable", "B.Enable", "A.Start", "A.Update", "A.Late" }, "Enable targets are captured before notification callbacks mutate requested state");
        events.clear();
        Time::Advance(0.0f);
        snapshotSceneWorld.Update();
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
        entity.AddComponent<MeshRenderer>();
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
                TestRunner::RequireThrows([&] { owner.RemoveComponent<MeshRenderer>(); }, "Direct data removal during a callback is rejected");
                TestRunner::RequireThrows([&] { sceneWorld.Update(); }, "World Update cannot reenter itself");
                scene.QueueStructuralChange(
                    [&, owner](Scene& target) mutable
                    {
                        spawned = target.CreateEntity("Spawned");

                        spawned.AddScript<ProbeScript<1>>(b);
                        owner.RemoveComponent<MeshRenderer>();
                        target.QueueStructuralChange([&](Scene&) { ++nestedChanges; });
                    });
            }
        };
        entity.AddScript<ProbeScript<0>>(a);
        Time::Advance(0.1f);
        sceneWorld.Update();
        TestRunner::Require(!spawned.IsValid() && entity.HasComponent<MeshRenderer>(), "Queued changes do not partially publish during Update");
        events.clear();
        Time::Advance(0.1f);
        sceneWorld.Update();
        TestRunner::Require(spawned.IsValid() && !entity.HasComponent<MeshRenderer>() && Count(events, "B.OnCreate") == 1, "Next commit publishes the new entity before lifecycle initialization");
        TestRunner::Require(nestedChanges == 0, "Commands queued during commit do not recursively drain");
        Time::Advance(0.1f);
        sceneWorld.Update();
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
        Time::Advance(0.1f);
        sceneWorld.Update();
        TestRunner::Require(spawned.IsValid() && spawned.IsDestroyRequested() && b.releases == 0, "Deletion requested by cleanup waits for another finite cleanup batch");
        events.clear();
        Time::Advance(0.1f);
        sceneWorld.Update();
        Expect(events, { "B.Disable", "B.Destroy" }, "Pending entity cannot update before the next cleanup");
        TestRunner::Require(!spawned.IsValid() && b.releases == 1, "Deferred cleanup request releases the entity exactly once");
    }

    static void CheckSystemsAndTransforms()
    {
        {
            Transform transform;
            const Transform& readOnly = transform;
            TestRunner::Require(readOnly.GetLocalToWorld() == glm::mat4(1.0f), "A default transform returns an identity matrix through a const reference");
            transform.SetLocalPosition({ 1.0f, 2.0f, 3.0f });
            TestRunner::Require(readOnly.GetLocalToWorld()[3] == glm::vec4(1.0f, 2.0f, 3.0f, 1.0f), "Position setter updates the matrix on the next read");
            transform.SetLocalRotation(glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 0.0f, 1.0f)));
            TestRunner::Require(std::abs(readOnly.GetLocalToWorld()[0][1] - 1.0f) < 0.00001f && std::abs(readOnly.GetLocalToWorld()[0][0]) < 0.00001f,
                                "Rotation setter updates the matrix on the next read");
            transform.SetLocalScale({ 2.0f, 3.0f, 4.0f });
            const auto matrix = readOnly.GetLocalToWorld();
            TestRunner::Require(std::abs(matrix[0][1] - 2.0f) < 0.00001f && matrix[2][2] == 4.0f, "Scale setter updates the matrix on the next read");
            TestRunner::Require(readOnly.GetLocalToWorld() == matrix, "Repeated reads preserve the matrix");
            transform.SetLocalPosition({ 5.0f, 6.0f, 7.0f });
            transform.SetLocalPosition({ 8.0f, 9.0f, 10.0f });
            transform.SetLocalScale({ 3.0f, 4.0f, 5.0f });
            TestRunner::Require(readOnly.GetLocalToWorld()[3] == glm::vec4(8.0f, 9.0f, 10.0f, 1.0f) && std::abs(readOnly.GetLocalToWorld()[0][1] - 3.0f) < 0.00001f,
                                "Multiple writes before a read publish the final values");
        }
        {
            World sampleWorld;
            auto& sample = sampleWorld.GetScene();
            auto data = sample.CreateEntity("Data Driven Rotator");

            data.AddComponent<RotateSpeed>();
            data.AddComponent<MeshRenderer>();
            auto scripted = sample.CreateEntity("Script Rotator");

            scripted.AddComponent<MeshRenderer>();
            scripted.AddScript<RotateSelf>();
            sampleWorld.AddSystem<RotateSystem>();
            Time::Advance(1.0f / 60.0f);
            sampleWorld.Update();
            const auto expected = glm::angleAxis(glm::radians(1.5f), glm::vec3(0.0f, 1.0f, 0.0f));
            TestRunner::Require(glm::length(data.GetComponent<Transform>().GetLocalRotation() - expected) < 0.00001f &&
                                    glm::length(scripted.GetComponent<Transform>().GetLocalRotation() - expected) < 0.00001f,
                                "Data/System and Script paths rotate independent entities by the same deltaTime");
            TestRunner::Require(std::abs(data.GetComponent<Transform>().GetLocalToWorld()[0][0] - std::cos(glm::radians(1.5f))) < 0.00001f, "The matrix reflects the updated rotation");
            data.SetActive(false);
            scripted.SetActive(false);
            Time::Advance(0.5f);
            sampleWorld.Update();
            TestRunner::Require(glm::length(data.GetComponent<Transform>().GetLocalRotation() - expected) < 0.00001f &&
                                    glm::length(scripted.GetComponent<Transform>().GetLocalRotation() - expected) < 0.00001f,
                                "Both gameplay paths respect Entity active state");
            data.RemoveComponent<MeshRenderer>();
            scripted.SetActive(true);
            Time::Advance(1.0f / 60.0f);
            sampleWorld.Update();
            const auto twice = glm::angleAxis(glm::radians(3.0f), glm::vec3(0.0f, 1.0f, 0.0f));
            TestRunner::Require(glm::length(scripted.GetComponent<Transform>().GetLocalRotation() - twice) < 0.00001f, "Script continues rotating after an optional component removal");
            TestRunner::RequireThrows([&] { scripted.RemoveComponent<Transform>(); }, "A script owner's Transform cannot be removed");
            Time::Advance(0.1f);
            sampleWorld.Update();
            TestRunner::Require(scripted.HasScript<RotateSelf>(), "Script remains attached after rejected Transform removal");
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

        entity.AddScript<ProbeScript<0>>(script);
        sceneWorld.AddSystem<ProbeSystem<0>>(SystemPhase::PreUpdate, pre);
        sceneWorld.AddSystem<ProbeSystem<1>>(SystemPhase::Update, update);
        sceneWorld.AddSystem<ProbeSystem<2>>(SystemPhase::LateUpdate, late);
        TestRunner::RequireThrows([&] { sceneWorld.AddSystem<ProbeSystem<0>>(SystemPhase::PreUpdate, pre); }, "Duplicate system types are rejected before OnCreate");
        const int rejectedReleases = pre.releases;
        int snapshotReads = 0;
        const auto checkSnapshot = [&]
        {
            ++snapshotReads;
            TestRunner::Require(Time::GetDeltaTime() == 0.1f && Time::GetTime() == static_cast<double>(0.1f), "All frame phases see the same time snapshot");
        };
        pre.action = [&](World&, const std::string_view event)
        {
            if (event == "Update")
            {
                checkSnapshot();
            }
        };
        update.action = [&](World&, const std::string_view event)
        {
            if (event == "Update")
            {
                checkSnapshot();
                entity.GetComponent<Transform>().SetLocalPosition({ 3.0f, 0.0f, 0.0f });
            }
        };
        script.action = [&](ScriptComponent& owner, const std::string_view event)
        {
            if (event == "Update" || event == "Late")
            {
                checkSnapshot();
            }
            if (event == "Update")
            {
                auto& transform = owner.GetEntity().GetComponent<Transform>();
                transform.SetLocalPosition({ 2.0f, 0.0f, 0.0f });
                TestRunner::Require(transform.GetLocalToWorld()[3][0] == 2.0f, "Script reads its transform change immediately");
            }
            if (event == "Late")
            {
                TestRunner::Require(owner.GetEntity().GetComponent<Transform>().GetLocalToWorld()[3][0] == 3.0f, "Script LateUpdate sees user Update-system writes");
            }
            if (event == "Destroy")
            {
                TestRunner::Require(owner.GetEntity().HasComponent<Transform>() && sceneWorld.GetSystem<ProbeSystem<0>>() != nullptr, "Script OnDestroy can still read components and systems");
            }
        };
        late.action = [&](World&, const std::string_view event)
        {
            if (event == "Update")
            {
                checkSnapshot();
            }
            if (event == "Destroy")
            {
                TestRunner::Require(script.releases == 1 && entity.HasComponent<Transform>(), "Script instances release before system shutdown, while data remains");
            }
        };
        events.clear();
        Time::Advance(0.1f);
        sceneWorld.Update();
        TestRunner::Require(snapshotReads == 5, "Both script stages and all system phases read the frame snapshot");
        Expect(events, { "A.OnCreate", "A.Enable", "A.Start", "Pre.Update", "A.Update", "Update.Update", "A.Late", "Late.Update" }, "Fixed phases interleave scripts and user systems explicitly");
        TestRunner::Require(entity.GetComponent<Transform>().GetLocalToWorld()[3][0] == 3.0f, "The matrix reflects writes after all LateUpdate phases");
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

            auto removedEntity = scene.CreateEntity();
            removedEntity.AddScript<ProbeScript<0>>(removed);
            world.AddSystem<ProbeSystem<0>>(SystemPhase::LateUpdate, system);
            Time::Advance(0.0f);
            world.Update();
            system.action = [&](World&, const std::string_view event)
            {
                auto& transform = survivor.GetComponent<Transform>();
                if (event == "Update")
                {
                    transform.SetLocalPosition({ 3.0f, 0.0f, 0.0f });
                }
                if (event == "Destroy" && shutdownDuringCleanup)
                {
                    TestRunner::Require(transform.GetLocalPosition().x == 8.0f && transform.GetLocalToWorld()[3][0] == 8.0f, "Shutdown reads the latest transform after cleanup");
                    TestRunner::Require(removed.releases == 1 && !removedEntity.IsValid(), "Cleanup releases its batch before closing user systems");
                }
            };
            removed.action = [&](ScriptComponent&, const std::string_view event)
            {
                if (event == "Destroy")
                {
                    auto& transform = survivor.GetComponent<Transform>();
                    TestRunner::Require(transform.GetLocalPosition().x == 3.0f && transform.GetLocalToWorld()[3][0] == 3.0f, "Cleanup reads the latest transform from the system");
                    transform.SetLocalPosition({ 7.0f, 0.0f, 0.0f });
                    TestRunner::Require(transform.GetLocalToWorld()[3][0] == 7.0f, "Cleanup reads its transform change immediately");
                    if (shutdownDuringCleanup)
                    {
                        transform.SetLocalPosition({ 8.0f, 0.0f, 0.0f });
                        world.Shutdown();
                    }
                }
            };
            scene.DestroyEntity(removedEntity);
            Time::Advance(0.0f);
            world.Update();
            TestRunner::Require(removed.releases == 1 && !removedEntity.IsValid(), "Finite cleanup releases the removed entity exactly once");
            if (shutdownDuringCleanup)
            {
                TestRunner::Require(world.IsClosed() && !survivor.IsValid() && system.releases == 1, "Cleanup-requested shutdown finishes before Update returns");
            }
            else
            {
                TestRunner::Require(survivor.GetComponent<Transform>().GetLocalToWorld()[3][0] == 7.0f, "Cleanup changes remain visible on the surviving Transform");
                scene.DestroyEntity(survivor);
                system.action = {};
                Time::Advance(0.0f);
                world.Update();
                TestRunner::Require(!survivor.IsValid(), "Entities without scripts are reclaimed when there are no script deletions");
                world.Shutdown();
            }
        }
    }

    static void CheckFaultsAndShutdown()
    {
        for (const auto failure : { "OnCreate", "Enable", "Start", "Update", "Late", "Disable" })
        {
            std::vector<std::string> events;
            Probe probe { events, "A" };
            World sceneWorld;
            auto& scene = sceneWorld.GetScene();
            auto entity = scene.CreateEntity();
            auto& script = entity.AddScript<ProbeScript<0>>(probe);
            if (std::string_view(failure) == "Disable")
            {
                Time::Advance(0.0f);
                sceneWorld.Update();
                script.SetEnabled(false);
            }
            probe.action = [failure](ScriptComponent&, const std::string_view event)
            {
                if (event == failure)
                {
                    throw std::runtime_error("Expected script failure");
                }
            };
            TestRunner::RequireThrows([&] { sceneWorld.Update(); }, "Ordinary lifecycle callback failure propagates");
            TestRunner::Require(sceneWorld.IsFaulted(), "Callback failure faults the World");
            TestRunner::Require(entity.GetName().empty(), "Faulted World keeps names readable before cleanup");
            TestRunner::RequireThrows([&] { entity.SetName("Rejected"); }, "Faulted World rejects renaming");
            TestRunner::RequireThrows([&] { sceneWorld.Update(); }, "Faulted World cannot retry a partially executed frame");
            sceneWorld.Shutdown();
            sceneWorld.Shutdown();
            TestRunner::Require(sceneWorld.IsClosed() && probe.releases == 1 && Count(events, "A.Destroy") == 1, "Faulted World still destroys each script once");
        }
        {
            World sceneWorld;
            auto& scene = sceneWorld.GetScene();
            scene.QueueStructuralChange([](Scene&) { throw std::runtime_error("Expected structural failure"); });
            TestRunner::RequireThrows([&] { sceneWorld.Update(); }, "Structural callback failure propagates");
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
            Time::Advance(0.0f);
            sceneWorld.Update();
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
                TestRunner::RequireThrows([&] { sceneWorld.Update(); }, "Failure after requesting shutdown still propagates");
                TestRunner::Require(sceneWorld.IsFaulted() && !sceneWorld.IsClosed() && a.releases == 0, "Faulted callback leaves shutdown to the caller after unwinding");
                sceneWorld.Shutdown();
            }
            else
            {
                Time::Advance(0.0f);
                sceneWorld.Update();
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
