#pragma once

#include <glm/mat4x4.hpp>

#include <Runtime/Rendering/RenderView.h>

namespace SnowyArk
{
struct alignas(16) RenderTransforms
{
    glm::mat4 model;
    glm::mat4 view;
    glm::mat4 projection;

    /// Combines a Scene model matrix with the fixed camera and right-handed zero-to-one projection.
    /// Throws for a zero extent or non-finite model matrix. Y is flipped by the viewport.
    static RenderTransforms Create(const glm::mat4& model, Extent2D extent);
    /// Combines a finite model with validated caller-provided view and projection matrices.
    static RenderTransforms CreateWithView(const glm::mat4& model, const RenderView& renderView);

    /// Replaces the model while retaining this frame's camera matrices. Rejects non-finite input without changing the model.
    void SetModel(const glm::mat4& modelMatrix);
};

static_assert(sizeof(RenderTransforms) == 192, "Uniform input requires three tightly packed float4x4 matrices.");
}
