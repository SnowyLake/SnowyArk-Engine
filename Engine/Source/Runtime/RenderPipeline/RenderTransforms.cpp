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
RenderTransforms RenderTransforms::Create(const glm::mat4& model, const Extent2D extent)
{
    if (extent.width == 0 || extent.height == 0)
    {
        Log::Fatal("Transforms require a nonzero extent.");
    }
    RenderTransforms transforms;
    transforms.SetModel(model);
    const float aspect = static_cast<float>(extent.width) / static_cast<float>(extent.height);
    constexpr float nearPlane = 0.1f;
    constexpr float farPlane = 10.0f;
    // This pass uses a fixed camera at (2, 2, 2), looking at the origin with Z up.
    transforms.view = glm::lookAtRH(glm::vec3(2.0f), glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    transforms.projection = glm::perspectiveRH_ZO(std::numbers::pi_v<float> / 4.0f, aspect, nearPlane, farPlane);
    return transforms;
}

void RenderTransforms::SetModel(const glm::mat4& modelMatrix)
{
    for (int column = 0; column < 4; ++column)
    {
        for (int row = 0; row < 4; ++row)
        {
            if (!std::isfinite(modelMatrix[column][row]))
            {
                Log::Fatal("Transforms require a finite model matrix.");
            }
        }
    }
    model = modelMatrix;
}
}
