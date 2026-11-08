#include <cmath>
#include <limits>
#include <vector>

#include <TestRunner.h>
#include <glm/gtc/quaternion.hpp>

#include <Runtime/Core/Math.h>
#include <Runtime/Core/Time.h>
#include <Runtime/Rendering/MeshRenderer.h>
#include <Runtime/Rendering/RenderPipeline.h>
#include <Runtime/Scripting/ScriptComponent.h>
#include <Runtime/Transform/Transform.h>
#include <Runtime/World/Scene.h>
#include <Runtime/World/World.h>

namespace SnowyArk
{

class HierarchyProbe : public ScriptComponent
{
private:
    Entity m_Parent;
    Entity m_DestroyOnExit;
    int& m_Updates;
    int& m_Destroys;
    bool m_Reparent;

public:
    HierarchyProbe(Entity parent, Entity destroyOnExit, int& updates, int& destroys, bool reparent)
        : m_Parent(parent), m_DestroyOnExit(destroyOnExit), m_Updates(updates), m_Destroys(destroys), m_Reparent(reparent)
    {
    }

    void Update() override
    {
        ++m_Updates;
        if (m_Reparent)
        {
            TestRunner::Require(GetEntity().GetTransform().SetParent(m_Parent, TransformParentMode::KeepLocal), "Scripts can reparent during Update");
            m_Reparent = false;
        }
    }

    void OnDestroy() override
    {
        ++m_Destroys;
        auto& transform = GetEntity().GetTransform();
        transform.SetLocalPosition({ 12.0f, 0.0f, 0.0f });
        TestRunner::Require(transform.GetLocalPosition().x == 12.0f && transform.GetLocalToWorld()[3][0] == 18.0f, "Cleanup callbacks can write and read the pending subtree's transforms");
        TestRunner::RequireThrows([&] { (void)transform.SetParent({}, TransformParentMode::KeepLocal); }, "Cleanup callbacks cannot change hierarchy");
        if (m_DestroyOnExit.IsValid())
        {
            m_DestroyOnExit.GetScene()->DestroyEntity(m_DestroyOnExit);
        }
    }
};

void TestRunner::RunHierarchyChecks()
{
    World world;
    auto& scene = world.GetScene();
    auto root = scene.CreateEntity("Root");
    auto child = scene.CreateEntity("Child");
    auto grandchild = scene.CreateEntity("Grandchild");
    auto other = scene.CreateEntity("Other");
    auto shearParent = scene.CreateEntity("Shear parent");
    auto shearChild = scene.CreateEntity("Shear child");
    auto zeroParent = scene.CreateEntity("Zero parent");
    auto actor = scene.CreateEntity("Script actor");
    auto laterRoot = scene.CreateEntity("Later root");
    auto laterChild = scene.CreateEntity("Later child");
    Require(laterChild.GetTransform().SetParent(laterRoot, TransformParentMode::KeepLocal), "Deferred subtree is created");
    auto& parentTransform = root.GetTransform();
    auto& childTransform = child.GetTransform();
    auto& grandTransform = grandchild.GetTransform();
    Require(childTransform.SetParent(root, TransformParentMode::KeepLocal) && grandTransform.SetParent(child, TransformParentMode::KeepLocal), "Three-level hierarchy is created");
    Require(!parentTransform.GetParent().IsValid() && parentTransform.GetChildCount() == 1 && parentTransform.GetChild(0) == child && childTransform.GetParent() == root &&
                childTransform.GetChildCount() == 1 && childTransform.GetChild(0) == grandchild,
            "Parent and child enumeration reflects hierarchy changes immediately");
    Require(childTransform.SetParent(root, TransformParentMode::KeepLocal) && parentTransform.GetChildCount() == 1, "Reparenting to the current parent is a no-op");
    parentTransform.SetLocalPosition({ 2.0f, 0.0f, 0.0f });
    childTransform.SetLocalPosition({ 0.0f, 3.0f, 0.0f });
    grandTransform.SetLocalPosition({ 0.0f, 0.0f, 4.0f });
    Require(grandTransform.GetWorldPosition() == glm::vec3(2.0f, 3.0f, 4.0f), "World position composes the full parent chain");
    parentTransform.SetLocalPosition({ 5.0f, 0.0f, 0.0f });
    Require(grandTransform.GetLocalToWorld()[3] == glm::vec4(5.0f, 3.0f, 4.0f, 1.0f), "Ancestor edits invalidate descendants for immediate reads");
    const auto& borrowed = grandTransform.GetLocalToWorld();
    parentTransform.SetLocalPosition({ 6.0f, 0.0f, 0.0f });
    Time::Advance(0.0f);
    world.Update();
    Require(borrowed[3][0] == 6.0f, "World update refreshes the shared matrix cache");
    Require(childTransform.SetWorldPosition({ 9.0f, 8.0f, 7.0f }) && childTransform.GetLocalPosition() == glm::vec3(3.0f, 8.0f, 7.0f), "World position is converted into parent space");
    const auto quarterTurn = glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    parentTransform.SetLocalRotation(quarterTurn);
    (void)childTransform.SetWorldRotation(quarterTurn);
    Require(std::abs(glm::dot(childTransform.GetWorldRotation(), quarterTurn)) > 0.9999f && std::abs(childTransform.GetLocalRotation().w - 1.0f) < 0.0001f,
            "World rotation uses the parent quaternion chain");
    parentTransform.SetLocalRotation(glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
    other.GetTransform().SetLocalPosition({ -2.0f, 0.0f, 0.0f });
    const auto savedMatrix = childTransform.GetLocalToWorld();
    const auto savedRotation = childTransform.GetWorldRotation();
    Require(childTransform.SetParent(other) && childTransform.GetParent() == other && glm::length(childTransform.GetLocalToWorld()[0] - savedMatrix[0]) < 0.0001f &&
                glm::length(childTransform.GetLocalToWorld()[1] - savedMatrix[1]) < 0.0001f && glm::length(childTransform.GetLocalToWorld()[2] - savedMatrix[2]) < 0.0001f &&
                glm::length(childTransform.GetLocalToWorld()[3] - savedMatrix[3]) < 0.0001f && std::abs(glm::dot(childTransform.GetWorldRotation(), savedRotation)) > 0.9999f,
            "Default KeepWorld preserves world position and rotation while reparenting");
    Require(childTransform.SetParent({}) && !childTransform.GetParent().IsValid() && glm::length(glm::vec3(childTransform.GetLocalToWorld()[3] - savedMatrix[3])) < 0.0001f,
            "KeepWorld detaches to a root without moving it");
    const auto localBefore = childTransform.GetLocalPosition();
    Require(childTransform.SetParent(root, TransformParentMode::KeepLocal) && childTransform.GetLocalPosition() == localBefore, "KeepLocal preserves local TRS when reparenting");
    RequireThrows([&] { (void)root.GetTransform().SetParent(root); }, "Self-parenting is rejected");
    RequireThrows([&] { (void)root.GetTransform().SetParent(grandchild); }, "Parenting to a descendant is rejected");
    Require(root.GetTransform().GetChildCount() == 1 && childTransform.GetParent() == root, "Rejected relationships leave the graph unchanged");

    auto& sheared = shearChild.GetTransform();
    shearParent.GetTransform().SetLocalScale({ 2.0f, 1.0f, 1.0f });
    sheared.SetLocalRotation(glm::angleAxis(glm::radians(45.0f), glm::vec3(0.0f, 0.0f, 1.0f)));
    Require(sheared.SetParent(shearParent, TransformParentMode::KeepLocal), "KeepLocal supports a nonuniformly scaled parent");
    const auto shearedMatrix = sheared.GetLocalToWorld();
    const auto shearedRotation = sheared.GetLocalRotation();
    Require(!sheared.SetParent({}) && sheared.GetParent() == shearParent && sheared.GetLocalRotation() == shearedRotation && sheared.GetLocalToWorld() == shearedMatrix,
            "KeepWorld rejects shear without changing hierarchy or TRS");
    shearParent.GetTransform().SetLocalScale({ -1.0f, 1.0f, 1.0f });
    const auto reflectedMatrix = sheared.GetLocalToWorld();
    Require(std::abs(glm::dot(sheared.GetWorldRotation(), sheared.GetLocalRotation())) > 0.9999f, "World quaternion ignores the parent's negative scale");
    Require(!sheared.SetParent({}) && sheared.GetParent() == shearParent && sheared.GetLocalToWorld() == reflectedMatrix, "KeepWorld rejects incompatible reflection and quaternion without mutation");
    zeroParent.GetTransform().SetLocalScale({ 0.0f, -1.0f, 1.0f });
    const auto oldParent = sheared.GetParent();
    const auto oldLocal = sheared.GetLocalPosition();
    Require(!sheared.SetParent(zeroParent) && sheared.GetParent() == oldParent && sheared.GetLocalPosition() == oldLocal, "KeepWorld rejects a singular parent atomically");
    Require(sheared.SetParent(zeroParent, TransformParentMode::KeepLocal), "KeepLocal accepts zero and negative scales");
    Require(sheared.SetParent(zeroParent), "Reparenting to the same singular parent remains a no-op");
    Require(!sheared.SetWorldPosition({ 1.0f, 2.0f, 3.0f }) && sheared.GetLocalPosition() == oldLocal, "World position rejects a singular parent without mutation");

    const auto copied = childTransform;
    Require(!copied.GetEntity().IsValid() && !copied.GetParent().IsValid() && copied.GetChildCount() == 0 && copied.GetLocalPosition() == childTransform.GetLocalPosition(),
            "Copied Transform retains only local data and no hierarchy");
    const auto previousGrandPosition = grandTransform.GetWorldPosition();
    Transform replacement;
    replacement.SetLocalPosition({ 20.0f, 0.0f, 0.0f });
    childTransform = replacement;
    Require(childTransform.GetEntity() == child && childTransform.GetParent() == root && childTransform.GetChildCount() == 1 && childTransform.GetChild(0) == grandchild &&
                grandTransform.GetWorldPosition() != previousGrandPosition,
            "Transform assignment retains its graph and invalidates descendants");

    int updates = 0;
    int destroys = 0;
    actor.AddScript<HierarchyProbe>(root, laterRoot, updates, destroys, true);
    Time::Advance(0.0f);
    world.Update();
    Require(actor.GetTransform().GetParent() == root && updates == 1, "Script reparenting publishes during the frame");
    actor.AddComponent<MeshRenderer>();
    std::vector<glm::mat4> models;
    RenderPipeline::CollectModels(scene, models);
    Require(models.size() == 1, "An active child is rendered");
    root.SetActive(false);
    Require(actor.IsActiveSelf() && !actor.IsActiveInHierarchy() && !grandchild.IsActiveInHierarchy(), "Inactive ancestors suppress descendants while preserving activeSelf");
    Time::Advance(0.0f);
    world.Update();
    RenderPipeline::CollectModels(scene, models);
    Require(updates == 1 && models.empty(), "Inactive ancestors suppress child scripts and rendering");
    root.SetActive(true);
    Time::Advance(0.0f);
    world.Update();
    Require(updates == 2 && actor.IsActiveInHierarchy(), "Reactivating a parent restores descendants");
    scene.DestroyEntity(root);
    Require(root.IsDestroyRequested() && child.IsDestroyRequested() && grandchild.IsDestroyRequested() && actor.IsDestroyRequested(), "Destroying a parent marks its complete subtree pending");
    RequireThrows([&] { (void)other.GetTransform().SetParent(child); }, "Pending entities cannot become parents");
    Time::Advance(0.0f);
    world.Update();
    Require(!root.IsValid() && !child.IsValid() && !grandchild.IsValid() && !actor.IsValid() && destroys == 1, "Cleanup destroys a pending subtree and its scripts");
    Require(laterRoot.IsValid() && laterChild.IsValid() && laterRoot.IsDestroyRequested() && laterChild.IsDestroyRequested(),
            "A subtree requested during cleanup stays pending for the next finite batch");
    Time::Advance(0.0f);
    world.Update();
    Require(!laterRoot.IsValid() && !laterChild.IsValid(), "The next cleanup batch destroys the newly pending subtree");
    RequireThrows([&] { (void)other.GetTransform().SetParent(child); }, "Stale entities cannot become parents");

    auto singularRoot = scene.CreateEntity("Rotated singular root");
    auto singularParent = scene.CreateEntity("Rotated singular parent");
    auto singularLeaf = scene.CreateEntity("Singular leaf");
    auto reparented = scene.CreateEntity("Reparent candidate");
    auto tinyParent = scene.CreateEntity("Tiny nonzero parent");
    auto tinyLeaf = scene.CreateEntity("Tiny-scale leaf");
    singularRoot.GetTransform().SetLocalRotation(glm::angleAxis(glm::radians(30.0f), glm::normalize(glm::vec3(1.0f, 2.0f, 3.0f))));
    singularRoot.GetTransform().SetLocalScale({ 0.0f, 1.0f, 1.0f });
    singularParent.GetTransform().SetLocalRotation(glm::angleAxis(glm::radians(50.0f), glm::normalize(glm::vec3(2.0f, 3.0f, 1.0f))));
    Require(singularParent.GetTransform().SetParent(singularRoot, TransformParentMode::KeepLocal) && singularLeaf.GetTransform().SetParent(singularParent, TransformParentMode::KeepLocal),
            "Rotated singular hierarchy is created");
    const auto singularLocal = singularLeaf.GetTransform().GetLocalPosition();
    const bool worldPositionAccepted = singularLeaf.GetTransform().SetWorldPosition({ 1.0f, 2.0f, 3.0f });
    Require(!worldPositionAccepted && singularLeaf.GetTransform().GetLocalPosition() == singularLocal, "World position rejects a rotated singular ancestor without changing local position");
    auto& candidate = reparented.GetTransform();
    candidate.SetLocalPosition({ 2.0f, 3.0f, 4.0f });
    candidate.SetLocalRotation(glm::angleAxis(glm::radians(15.0f), glm::vec3(0.0f, 1.0f, 0.0f)));
    candidate.SetLocalScale({ 2.0f, 3.0f, 4.0f });
    Require(candidate.SetParent(other, TransformParentMode::KeepLocal), "Reparent candidate starts under an existing parent");
    const auto previousParent = candidate.GetParent();
    const auto previousPosition = candidate.GetLocalPosition();
    const auto previousRotation = candidate.GetLocalRotation();
    const auto previousScale = candidate.GetLocalScale();
    const auto previousChildCount = singularParent.GetTransform().GetChildCount();
    const auto previousParentChildCount = other.GetTransform().GetChildCount();
    const bool reparentAccepted = candidate.SetParent(singularParent, TransformParentMode::KeepWorld);
    Require(!reparentAccepted && candidate.GetParent() == previousParent && candidate.GetLocalPosition() == previousPosition && candidate.GetLocalRotation() == previousRotation &&
                candidate.GetLocalScale() == previousScale && singularParent.GetTransform().GetChildCount() == previousChildCount && other.GetTransform().GetChildCount() == previousParentChildCount,
            "KeepWorld rejects a rotated singular ancestor without changing hierarchy or local TRS");
    tinyParent.GetTransform().SetLocalScale({ 1.0e-8f, 1.0f, 1.0f });
    Require(tinyLeaf.GetTransform().SetParent(tinyParent, TransformParentMode::KeepLocal), "Tiny nonzero parent is accepted");
    Require(tinyLeaf.GetTransform().SetWorldPosition({ 1.0e-8f, 2.0f, 3.0f }) && glm::length(tinyLeaf.GetTransform().GetLocalPosition() - glm::vec3(1.0f, 2.0f, 3.0f)) < 0.0001f,
            "World position accepts an invertible parent with tiny nonzero scale");

    const auto zxyRotation = [](const glm::vec3 degrees)
    {
        return glm::angleAxis(glm::radians(degrees.y), glm::vec3(0.0f, 1.0f, 0.0f)) * glm::angleAxis(glm::radians(degrees.x), glm::vec3(1.0f, 0.0f, 0.0f)) *
               glm::angleAxis(glm::radians(degrees.z), glm::vec3(0.0f, 0.0f, 1.0f));
    };
    const auto sameRotation = [](const glm::quat left, const glm::quat right) { return std::abs(glm::dot(glm::normalize(left), glm::normalize(right))) >= 0.99999f; };
    const auto canonical = [](const glm::vec3 angles)
    { return Math::IsFinite(angles) && angles.x >= 0.0f && angles.x < 360.0f && angles.y >= 0.0f && angles.y < 360.0f && angles.z >= 0.0f && angles.z < 360.0f; };
    const glm::vec3 samples[] { { 20.0f, 35.0f, 70.0f },   { -25.0f, 210.0f, 725.0f }, { 89.9f, 10.0f, 20.0f },   { 90.0f, 10.0f, 20.0f },     { 90.1f, 10.0f, 20.0f },
                                { -89.9f, 25.0f, -40.0f }, { -90.0f, 25.0f, -40.0f },  { -90.1f, 25.0f, -40.0f }, { 180.0f, -135.0f, 450.0f }, { 270.0f, 359.0f, 1.0f } };
    Transform euler;
    for (const auto angles : samples)
    {
        euler.SetLocalEulerAngles(angles);
        const auto reported = euler.GetLocalEulerAngles();
        Require(sameRotation(euler.GetLocalRotation(), zxyRotation(angles)), "Local Euler setters use Y * X * Z quaternion composition");
        Require(canonical(reported) && sameRotation(zxyRotation(reported), euler.GetLocalRotation()), "Canonical local Euler angles round-trip near all sampled rotations");
        Require(euler.GetLocalEulerAnglesHint() == angles, "Local Euler input preserves its unwrapped display hint");
    }

    auto eulerParent = scene.CreateEntity("Euler parent");
    auto eulerChild = scene.CreateEntity("Euler child");
    eulerParent.GetTransform().SetLocalEulerAngles({ 20.0f, 35.0f, -15.0f });
    Require(eulerChild.GetTransform().SetParent(eulerParent, TransformParentMode::KeepLocal), "Euler world-space fixture has a rotated parent");
    auto& childEuler = eulerChild.GetTransform();
    const glm::vec3 worldAngles { -30.0f, 70.0f, 125.0f };
    childEuler.SetWorldEulerAngles(worldAngles);
    Require(sameRotation(childEuler.GetWorldRotation(), zxyRotation(worldAngles)), "World Euler setter accounts for parent rotation");
    auto reportedWorld = childEuler.GetWorldEulerAngles();
    Require(canonical(reportedWorld) && sameRotation(zxyRotation(reportedWorld), childEuler.GetWorldRotation()), "Canonical world Euler angles preserve world orientation");
    const auto savedLocalRotation = childEuler.GetLocalRotation();
    eulerParent.GetTransform().SetLocalEulerAngles({ -40.0f, 120.0f, 15.0f });
    reportedWorld = childEuler.GetWorldEulerAngles();
    Require(canonical(reportedWorld) && sameRotation(zxyRotation(reportedWorld), zxyRotation({ -40.0f, 120.0f, 15.0f }) * savedLocalRotation),
            "World Euler getter reflects ancestor edits immediately");

    euler.SetLocalEulerAngles({ 0.0f, 0.0f, 359.0f });
    const auto acrossTurn = zxyRotation({ 0.0f, 0.0f, 361.0f });
    euler.SetLocalRotation(acrossTurn);
    const auto turnHint = euler.GetLocalEulerAnglesHint();
    Require(glm::length(turnHint - glm::vec3(0.0f, 0.0f, 361.0f)) < 0.1f, "Quaternion writes keep Euler hints continuous across a full turn");
    euler.SetLocalRotation(-acrossTurn);
    Require(glm::length(euler.GetLocalEulerAnglesHint() - turnHint) < 0.1f, "Equivalent quaternion signs retain the same Euler hint");
    euler.SetLocalEulerAngles({ 0.0f, 0.0f, 7200.0f });
    euler.SetLocalRotation(zxyRotation({ 0.0f, 0.0f, 0.2f }));
    Require(glm::length(euler.GetLocalEulerAnglesHint() - glm::vec3(0.0f, 0.0f, 7200.2f)) < 0.001f, "Multi-turn Euler hints tolerate float rounding after quaternion edits");
    euler.SetLocalRotation(zxyRotation({ 0.0f, 0.0f, 0.201f }));
    Require(euler.GetLocalEulerAnglesHint().z > 7200.2f, "Small quaternion edits still refresh a multi-turn Euler hint");
    euler.SetLocalEulerAngles({ 0.0f, 0.0f, std::numeric_limits<float>::max() });
    euler.SetLocalRotation(zxyRotation({ 30.0f, 40.0f, 50.0f }));
    Require(sameRotation(zxyRotation(euler.GetLocalEulerAnglesHint()), euler.GetLocalRotation()), "Unrepresentable multi-turn hints fall back to angles matching the new rotation");
    euler.SetLocalEulerAngles({ 89.0f, 10.0f, 20.0f });
    euler.SetLocalRotation(zxyRotation({ 91.0f, 10.0f, 20.0f }));
    Require(glm::length(euler.GetLocalEulerAnglesHint() - glm::vec3(91.0f, 10.0f, 20.0f)) < 0.2f, "Quaternion writes select the nearby alternate Euler solution across 90 degrees");
    euler.SetLocalEulerAngles({ -450.0f, 720.0f, 361.0f });
    const auto unwrappedHint = euler.GetLocalEulerAnglesHint();
    const Transform eulerCopy = euler;
    Transform eulerAssignment;
    eulerAssignment = euler;
    Require(eulerCopy.GetLocalEulerAnglesHint() == unwrappedHint && eulerAssignment.GetLocalEulerAnglesHint() == unwrappedHint &&
                sameRotation(eulerCopy.GetLocalRotation(), euler.GetLocalRotation()) && sameRotation(eulerAssignment.GetLocalRotation(), euler.GetLocalRotation()),
            "Transform copies retain the Euler hint and orientation");
    childEuler = euler;
    Require(childEuler.GetParent() == eulerParent && childEuler.GetLocalEulerAnglesHint() == unwrappedHint, "Assignment retains the target parent and copies the Euler hint");
    Require(childEuler.SetParent({}, TransformParentMode::KeepWorld) && sameRotation(zxyRotation(childEuler.GetLocalEulerAnglesHint()), childEuler.GetLocalRotation()),
            "KeepWorld reparenting leaves an Euler hint equivalent to the new local orientation");

    const auto savedEulerRotation = childEuler.GetLocalRotation();
    const auto savedEulerHint = childEuler.GetLocalEulerAnglesHint();
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float infinity = std::numeric_limits<float>::infinity();
    RequireThrows([&] { childEuler.SetLocalEulerAngles({ nan, 0.0f, 0.0f }); }, "Local Euler setter rejects NaN");
    RequireThrows([&] { childEuler.SetLocalEulerAngles({ 0.0f, infinity, 0.0f }); }, "Local Euler setter rejects infinity");
    RequireThrows([&] { childEuler.SetWorldEulerAngles({ 0.0f, 0.0f, nan }); }, "World Euler setter rejects NaN");
    RequireThrows([&] { childEuler.SetWorldEulerAngles({ -infinity, 0.0f, 0.0f }); }, "World Euler setter rejects infinity");
    Require(childEuler.GetLocalRotation() == savedEulerRotation && childEuler.GetLocalEulerAnglesHint() == savedEulerHint, "Rejected Euler inputs preserve the quaternion and display hint");
}

}
