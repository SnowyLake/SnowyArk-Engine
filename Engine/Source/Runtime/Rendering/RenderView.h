#pragma once

#include <glm/mat4x4.hpp>

#include <Runtime/GAL/GraphicsTypes.h>

namespace SnowyArk
{
struct RenderView
{
    glm::mat4 view { 1.0f };
    glm::mat4 projection { 1.0f };

    static RenderView CreateDefault(Extent2D extent);
    void Validate() const;
};
}
