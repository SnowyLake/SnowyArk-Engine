#pragma once

#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

namespace SnowyArk
{

/// Shared predicates and engine rotation conventions for GLM values.
class Math
{
public:
    Math() = delete;

    /// True only when every component is finite; zero and nonunit values are valid.
    static bool IsFinite(float value) noexcept;
    static bool IsFinite(double value) noexcept;
    static bool IsFinite(glm::vec2 value) noexcept;
    static bool IsFinite(glm::vec3 value) noexcept;
    static bool IsFinite(glm::vec4 value) noexcept;
    static bool IsFinite(glm::quat value) noexcept;
    static bool IsFinite(const glm::mat4& value) noexcept;

    /// Accepts finite, nonzero quaternions, including very small or large magnitudes.
    /// Throws for invalid input; it does not substitute the identity quaternion.
    static glm::quat NormalizeQuaternion(glm::quat rotation);
    /// Finite degrees in XYZ components, composed as extrinsic Z, X, then Y rotations.
    static glm::quat EulerToQuaternion(glm::vec3 eulerDegrees);
    /// Accepts finite, nonzero quaternions; returns ZXY degrees in [0, 360).
    static glm::vec3 QuaternionToEuler(glm::quat rotation);
    /// Selects ZXY degrees near a finite hint without retaining state; singularities may still jump.
    static glm::vec3 ClosestEulerAngles(glm::quat rotation, glm::vec3 hintDegrees);

private:
    static bool EquivalentRotation(glm::quat lhs, glm::quat rhs, float maxDifference);
};

}
