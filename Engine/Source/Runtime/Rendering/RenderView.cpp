#include <Runtime/Rendering/RenderView.h>

#include <numbers>

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/vec3.hpp>

#include <Runtime/Core/Log.h>
#include <Runtime/Core/Math.h>

namespace SnowyArk
{
RenderView RenderView::CreateDefault(const Extent2D extent)
{
    if (extent.width == 0 || extent.height == 0)
    {
        Log::Fatal("Render view requires a nonzero extent.");
    }
    const float aspect = static_cast<float>(extent.width) / static_cast<float>(extent.height);
    return { glm::lookAtRH(glm::vec3(2.0f), glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f)), glm::perspectiveRH_ZO(std::numbers::pi_v<float> / 4.0f, aspect, 0.1f, 10.0f) };
}

void RenderView::Validate() const
{
    if (!Math::IsFinite(view) || !Math::IsFinite(projection))
    {
        Log::Fatal("Render view requires finite matrices.");
    }
}
}
