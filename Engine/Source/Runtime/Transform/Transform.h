#pragma once

#include <cstddef>

#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <Runtime/World/Component.h>

namespace SnowyArk
{

enum class TransformParentMode
{
    KeepLocal,
    KeepWorld
};

struct Transform : Component
{
    friend class Scene;
    friend class TransformSystem;

private:
    glm::vec3 m_LocalPosition { 0.0f };
    glm::quat m_LocalRotation { 1.0f, 0.0f, 0.0f, 0.0f };
    glm::vec3 m_LocalScale { 1.0f };
    // WHY: The quaternion has no turn count. A per-transform hint preserves the Inspector's multi-turn input across selection changes.
    mutable glm::vec3 m_LocalEulerHint { 0.0f };
    mutable glm::mat4 m_LocalToWorld { 1.0f };
    mutable glm::quat m_WorldRotation { 1.0f, 0.0f, 0.0f, 0.0f };
    mutable bool m_Dirty = true;

public:
    Transform() = default;
    Transform(const Transform& other);
    Transform& operator=(const Transform& other);
    Transform(Transform&&) noexcept = default;
    Transform& operator=(Transform&&) noexcept = default;

    glm::vec3 GetLocalPosition() const;
    void SetLocalPosition(glm::vec3 position);
    glm::quat GetLocalRotation() const;
    void SetLocalRotation(glm::quat rotation);
    /// Degrees in [0, 360), applied as extrinsic Z, X, then Y rotations.
    glm::vec3 GetLocalEulerAngles() const;
    void SetLocalEulerAngles(glm::vec3 angles);
    /// Equivalent local angles near the last editing hint; updated on each call.
    glm::vec3 GetLocalEulerAnglesHint() const;
    glm::vec3 GetLocalScale() const;
    void SetLocalScale(glm::vec3 scale);

    glm::vec3 GetWorldPosition() const;
    /// Returns false without changing the transform if the parent matrix cannot be inverted.
    [[nodiscard]] bool SetWorldPosition(glm::vec3 position);
    glm::quat GetWorldRotation() const;
    void SetWorldRotation(glm::quat rotation);
    /// Degrees in [0, 360), applied as extrinsic Z, X, then Y rotations.
    glm::vec3 GetWorldEulerAngles() const;
    void SetWorldEulerAngles(glm::vec3 angles);

    /// Borrowed until component removal or storage relocation; call again after any ancestor or local change.
    const glm::mat4& GetLocalToWorld() const;

    Entity GetParent() const;
    size_t GetChildCount() const;
    Entity GetChild(size_t index) const;
    /// KeepWorld returns false if the complete world matrix and world rotation cannot both be preserved.
    [[nodiscard]] bool SetParent(Entity parent, TransformParentMode mode = TransformParentMode::KeepWorld);

private:
    bool CalculateLocalForParent(Entity newParent, glm::vec3& position, glm::quat& rotation, glm::vec3& scale) const;
    static bool InvertMatrix(const Transform& transform, glm::mat4& inverse);
};

}
