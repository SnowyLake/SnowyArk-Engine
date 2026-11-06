#pragma once

#include <cstdint>
#include <memory>

namespace SnowyArk
{
class GALCommandBuffer;
class GALDevice;
class GALSwapChain;
class GALTexture;

class GALUIRenderer
{
public:
    GALUIRenderer(const GALUIRenderer&) = delete;
    GALUIRenderer& operator=(const GALUIRenderer&) = delete;

    /// The creating device and ImGui context must outlive this renderer; destroy after GPU completion.
    virtual ~GALUIRenderer() = default;

protected:
    GALUIRenderer() = default;

public:
    /// Optional ImGui adapter provided by SnowyArkEditorUI, not the core Runtime library.
    /// Requires a current context; device and context must outlive the renderer and its GPU use. Creation failures throw.
    [[nodiscard]] static std::unique_ptr<GALUIRenderer> Create(GALDevice& device, const GALSwapChain& swapChain);

    virtual void NewFrame() = 0;

    /// Call after the frame slot completes and its scene texture transitions to ShaderRead. The returned ID is opaque.
    virtual uint64_t UpdateSceneTexture(const GALTexture& texture, uint32_t frameIndex) = 0;

    /// Borrows this frame's ImGui draw data and command buffer. Call once, last in a swapchain-format color pass without depth.
    /// Invalidates graphics bindings; do not retain frame data across EndFrame, recreation or shutdown.
    virtual void Render(GALCommandBuffer& commandBuffer) = 0;
};
}
