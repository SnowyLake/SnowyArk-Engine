#include <Runtime/Core/Math.h>

#include <algorithm>
#include <cmath>
#include <limits>

#include <Runtime/Core/Log.h>

namespace SnowyArk
{

bool Math::IsFinite(const float value) noexcept
{
    return std::isfinite(value);
}

bool Math::IsFinite(const double value) noexcept
{
    return std::isfinite(value);
}

bool Math::IsFinite(const glm::vec2 value) noexcept
{
    return IsFinite(value.x) && IsFinite(value.y);
}

bool Math::IsFinite(const glm::vec3 value) noexcept
{
    return IsFinite(value.x) && IsFinite(value.y) && IsFinite(value.z);
}

bool Math::IsFinite(const glm::vec4 value) noexcept
{
    return IsFinite(value.x) && IsFinite(value.y) && IsFinite(value.z) && IsFinite(value.w);
}

bool Math::IsFinite(const glm::quat value) noexcept
{
    return IsFinite(value.w) && IsFinite(value.x) && IsFinite(value.y) && IsFinite(value.z);
}

bool Math::IsFinite(const glm::mat4& value) noexcept
{
    for (int column = 0; column < 4; ++column)
    {
        if (!IsFinite(value[column]))
            return false;
    }
    return true;
}

glm::quat Math::NormalizeQuaternion(const glm::quat rotation)
{
    if (!IsFinite(rotation))
    {
        Log::Fatal("Rotation must be finite and nonzero.");
    }
    const float largest = std::max({ std::abs(rotation.w), std::abs(rotation.x), std::abs(rotation.y), std::abs(rotation.z) });
    if (largest == 0.0f)
    {
        Log::Fatal("Rotation must be finite and nonzero.");
    }
    return glm::normalize(rotation / largest);
}

glm::quat Math::EulerToQuaternion(const glm::vec3 eulerDegrees)
{
    if (!IsFinite(eulerDegrees))
    {
        Log::Fatal("Euler angles must be finite.");
    }
    const auto x = glm::radians(std::remainder(static_cast<double>(eulerDegrees.x), 360.0));
    const auto y = glm::radians(std::remainder(static_cast<double>(eulerDegrees.y), 360.0));
    const auto z = glm::radians(std::remainder(static_cast<double>(eulerDegrees.z), 360.0));
    const auto rotation = glm::angleAxis(y, glm::dvec3(0.0, 1.0, 0.0)) * glm::angleAxis(x, glm::dvec3(1.0, 0.0, 0.0)) * glm::angleAxis(z, glm::dvec3(0.0, 0.0, 1.0));
    return NormalizeQuaternion(glm::quat(rotation));
}

glm::vec3 Math::QuaternionToEuler(const glm::quat rotation)
{
    const glm::dmat3 matrix = glm::mat3_cast(glm::normalize(glm::dquat(NormalizeQuaternion(rotation))));
    const double cosX = std::hypot(matrix[0][1], matrix[1][1]);
    const double x = std::atan2(-matrix[2][1], cosX);
    const double y = cosX > 1.0e-7 ? std::atan2(matrix[2][0], matrix[2][2]) : std::atan2(-matrix[0][2], matrix[0][0]);
    const double z = cosX > 1.0e-7 ? std::atan2(matrix[0][1], matrix[1][1]) : 0.0;
    const glm::dvec3 degrees = glm::degrees(glm::dvec3(x, y, z));
    glm::vec3 result;
    for (int axis = 0; axis < 3; ++axis)
    {
        const double wrapped = std::fmod(degrees[axis] + 360.0, 360.0);
        result[axis] = static_cast<float>(wrapped);
        if (result[axis] >= 360.0f)
        {
            result[axis] = 0.0f;
        }
    }
    return result;
}

glm::vec3 Math::ClosestEulerAngles(const glm::quat rotation, const glm::vec3 hintDegrees)
{
    const auto normalized = NormalizeQuaternion(rotation);
    if (EquivalentRotation(EulerToQuaternion(hintDegrees), normalized, 1.0e-6f))
    {
        return hintDegrees;
    }

    const auto principal = QuaternionToEuler(normalized);
    const glm::vec3 alternate(180.0f - principal.x, principal.y + 180.0f, principal.z + 180.0f);
    auto nearest = [hintDegrees, normalized](const glm::vec3 angles)
    {
        glm::vec3 result;
        for (int axis = 0; axis < 3; ++axis)
        {
            const double value = angles[axis] + 360.0 * std::round((static_cast<double>(hintDegrees[axis]) - angles[axis]) / 360.0);
            if (std::abs(value) > std::numeric_limits<float>::max())
            {
                return angles;
            }
            result[axis] = static_cast<float>(value);
        }
        // Unwrapped float angles need room for rounding at the Inspector's display precision.
        return EquivalentRotation(EulerToQuaternion(result), normalized, 1.0e-4f) ? result : angles;
    };
    const auto first = nearest(principal);
    const auto second = nearest(alternate);
    const glm::dvec3 firstDelta = glm::dvec3(first) - glm::dvec3(hintDegrees);
    const glm::dvec3 secondDelta = glm::dvec3(second) - glm::dvec3(hintDegrees);
    return glm::dot(firstDelta, firstDelta) <= glm::dot(secondDelta, secondDelta) ? first : second;
}

bool Math::EquivalentRotation(const glm::quat lhs, const glm::quat rhs, const float maxDifference)
{
    const auto difference = lhs - rhs;
    const auto negatedDifference = lhs + rhs;
    return std::min(glm::dot(difference, difference), glm::dot(negatedDifference, negatedDifference)) <= maxDifference * maxDifference;
}

}
