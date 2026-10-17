#pragma once

#include <cstdint>

#include <Runtime/GAL/GraphicsTypes.h>

namespace SnowyArk
{

class GALBuffer;
class GALPipelineState;
class GALResourceSet;
class GALTexture;

class GALCommandBuffer
{
public:
    GALCommandBuffer(const GALCommandBuffer&) = delete;
    GALCommandBuffer& operator=(const GALCommandBuffer&) = delete;
    virtual ~GALCommandBuffer() = default;

    /// Returns the slot whose previous GPU work BeginFrame has waited for, not the swapchain image index.
    /// Only valid for this successful BeginFrame recording, until EndFrame, the next BeginFrame, recreation or shutdown.
    virtual uint32_t GetFrameIndex() const = 0;

    /// Transitions the current swapchain image to a color attachment layout.
    virtual void TransitionToColorTarget() = 0;

    /// Transitions the current swapchain image to the present layout.
    virtual void TransitionToPresent() = 0;

    /// Clears the current swapchain color target and optional same-device, same-extent DepthAttachment texture.
    /// Depth is transitioned, cleared to 1, and discarded at pass end; no previous contents are preserved.
    /// Borrow depth until GPU completion, and finish its previous GPU use before reuse (normally via its frame-slot fence).
    /// Nested passes and invalid attachments throw before recording; every draw must match the pipeline's depth format.
    virtual void BeginRendering(const Color& clearColor, const GALTexture* depth = nullptr) = 0;

    /// Ends the current dynamic rendering pass.
    virtual void EndRendering() = 0;

    /// Binds a graphics pipeline for subsequent draw calls.
    virtual void SetPipeline(const GALPipelineState& pipelineState) = 0;

    /// Binds immutable set 0 resources for the currently bound creating pipeline; incompatible sets throw.
    /// Set, pipeline, buffers, textures and samplers must remain alive and uniform contents unchanged until GPU completion.
    /// SetPipeline clears resource binding state; rebind before drawing a pipeline with resources.
    virtual void SetResourceSet(const GALResourceSet& resources) = 0;

    /// Sets the dynamic viewport.
    virtual void SetViewport(const Viewport& viewport) = 0;

    /// Sets the dynamic scissor rectangle.
    virtual void SetScissor(const Rect2D& scissor) = 0;

    /// Binds `buffer` for vertex input. `buffer` is borrowed for recording and must stay alive until the GPU finishes this frame.
    /// Requires Vertex usage, the same device, a supported binding, and offset less than GetSize(); invalid arguments throw.
    virtual void SetVertexBuffer(const GALBuffer& buffer, uint32_t binding = 0, uint64_t offset = 0) = 0;

    /// Binds `buffer` as the index buffer. `buffer` is borrowed for recording and must stay alive until the GPU finishes this frame.
    /// Requires Index usage, the same device, and an aligned offset with at least one complete index remaining; invalid arguments throw.
    virtual void SetIndexBuffer(const GALBuffer& buffer, IndexType indexType, uint64_t offset = 0) = 0;

    /// Draws `vertexCount` vertices and `instanceCount` instances starting at vertex 0.
    virtual void Draw(uint32_t vertexCount, uint32_t instanceCount) = 0;

    /// Draws `indexCount` indices and `instanceCount` instances from the bound index buffer, starting at index 0.
    /// Throws if no index buffer is bound in this recording or indexCount exceeds its remaining range. Index values must address valid vertices.
    virtual void DrawIndexed(uint32_t indexCount, uint32_t instanceCount) = 0;

protected:
    GALCommandBuffer() = default;
};

}
