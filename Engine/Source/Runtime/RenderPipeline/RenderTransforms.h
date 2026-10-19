#pragma once

#include <glm/mat4x4.hpp>

#include <Runtime/GAL/GraphicsTypes.h>

namespace SnowyArk
{
struct alignas(16) RenderTransforms
{
    glm::mat4 model;
    glm::mat4 view;
    glm::mat4 projection;

    /// Builds column-major Uniform matrices: Z rotation, a fixed camera, and right-handed zero-to-one depth.
    /// Takes an absolute angle in degrees; throws for a zero extent or non-finite angle. Y is flipped by the viewport.
    static RenderTransforms Create(float rotationDegrees, Extent2D extent);
};

static_assert(sizeof(RenderTransforms) == 192, "Uniform input requires three tightly packed float4x4 matrices.");
}
