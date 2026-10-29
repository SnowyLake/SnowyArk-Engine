#pragma once

#include <cstdint>

#include <Runtime/GAL/GALTexture.h>
#include <Runtime/GAL/GraphicsTypes.h>

namespace SnowyArk
{

class GALBuffer;
class GALPipelineState;
class GALResourceSet;

enum class AttachmentLoadOp
{
    Clear,
    Load,
    DontCare,
};

enum class AttachmentStoreOp
{
    Store,
    DontCare,
};

struct ColorAttachment
{
    /// Null selects this frame's acquired swapchain image; otherwise borrows a ColorAttachment texture.
    const GALTexture* texture = nullptr;
    AttachmentLoadOp loadOp = AttachmentLoadOp::Clear;
    AttachmentStoreOp storeOp = AttachmentStoreOp::Store;
    Color clearValue;
};

struct DepthAttachment
{
    const GALTexture* texture = nullptr;
    AttachmentLoadOp loadOp = AttachmentLoadOp::Clear;
    AttachmentStoreOp storeOp = AttachmentStoreOp::DontCare;
    float clearValue = 1.0f;
};

struct RenderingDesc
{
    ColorAttachment color;
    DepthAttachment depth;
};

class GALCommandBuffer
{
public:
    GALCommandBuffer(const GALCommandBuffer&) = delete;
    GALCommandBuffer& operator=(const GALCommandBuffer&) = delete;
    virtual ~GALCommandBuffer() = default;

protected:
    GALCommandBuffer() = default;

public:
    /// Returns the slot whose previous GPU work BeginFrame has waited for, not the swapchain image index.
    /// Only valid for this successful BeginFrame recording, until EndFrame, the next BeginFrame, recreation or shutdown.
    virtual uint32_t GetFrameIndex() const = 0;

    /// Transitions the current swapchain image before each color pass, including dependencies for same-state reuse.
    virtual void TransitionToColorTarget() = 0;

    /// Transitions the current swapchain image to the present layout.
    virtual void TransitionToPresent() = 0;

    /// Transitions a whole texture outside a pass, including dependencies when its state is unchanged.
    /// Single-queue, serial recording only. Undefined/Present are not destination states for owned textures.
    /// State advances during recording; a failed acquired frame requires cleanup, not continued rendering.
    /// Does not wait for GPU completion or extend lifetime; callers synchronize cross-frame reuse and destruction.
    virtual void TransitionTexture(GALTexture& texture, TextureState state) = 0;

    /// Begins a single-color pass with optional same-device, same-extent depth. Attachments must already be in their attachment states.
    /// Load requires uploaded contents or a preceding Store; DontCare store invalidates contents for later Load or sampling.
    /// DontCare load leaves unwritten pixels undefined, even when followed by Store.
    /// Borrows attachments until GPU completion. Nested passes and invalid descriptions throw before recording.
    virtual void BeginRendering(const RenderingDesc& desc) = 0;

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
};

}
