#include <Runtime/RenderPipeline/RenderTransforms.h>

#include <cmath>
#include <numbers>

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <Runtime/Core/Log.h>

namespace SnowyArk
{
RenderTransforms RenderTransforms::Create(const float rotationDegrees, const Extent2D extent)
{
    if (extent.width == 0 || extent.height == 0 || !std::isfinite(rotationDegrees))
    {
        Log::Fatal("Transforms require a nonzero extent and finite rotation angle.");
    }
    const float angle = std::fmod(rotationDegrees, 360.0f) * (std::numbers::pi_v<float> / 180.0f);
    const float aspect = static_cast<float>(extent.width) / static_cast<float>(extent.height);
    constexpr float nearPlane = 0.1f;
    constexpr float farPlane = 10.0f;
    const auto model = glm::rotate(glm::mat4(1.0f), angle, glm::vec3(0.0f, 0.0f, 1.0f));
    // This pass uses a fixed camera at (2, 2, 2), looking at the origin with Z up.
    const auto view = glm::lookAtRH(glm::vec3(2.0f), glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    const auto projection = glm::perspectiveRH_ZO(std::numbers::pi_v<float> / 4.0f, aspect, nearPlane, farPlane);
    return { .model = model, .view = view, .projection = projection };
}
}
