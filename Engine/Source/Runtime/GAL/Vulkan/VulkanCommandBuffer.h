#pragma once

#include <cstdint>

#include <Runtime/GAL/GALCommandBuffer.h>
#include <Runtime/GAL/GALTexture.h>
#include <Runtime/GAL/GraphicsTypes.h>
#include <Runtime/GAL/Vulkan/VulkanInclude.h>

namespace SnowyArk
{
class VulkanPipelineState;
class VulkanResourceSet;
class VulkanTexture;

class VulkanCommandBuffer final : public GALCommandBuffer
{
    friend class VulkanUIRenderer;

private:
    struct ImageAccess
    {
        vk::ImageLayout layout;
        vk::PipelineStageFlags2 stages;
        vk::AccessFlags2 access;
    };

    vk::Device m_Device;
    uint32_t m_MaxVertexBindings;
    uint32_t m_FrameIndex;
    const VulkanPipelineState* m_Pipeline = nullptr;
    const VulkanResourceSet* m_Resources = nullptr;
    bool m_Rendering = false;
    Format m_TargetFormat = Format::Unknown;
    Format m_ColorFormat = Format::Unknown;
    Format m_DepthFormat = Format::Unknown;
    TextureState m_TargetState = TextureState::Undefined;
    bool m_TargetStored = false;
    const VulkanTexture* m_ColorAttachment = nullptr;
    const VulkanTexture* m_DepthAttachment = nullptr;
    bool m_StoreColor = false;
    bool m_StoreDepth = false;
    uint64_t m_BoundIndexCount = 0;
    vk::CommandBuffer m_CommandBuffer {};
    vk::Image m_Image {};
    vk::ImageView m_ImageView {};
    vk::Extent2D m_Extent {};

public:
    /// Wraps a command buffer with its owning device and vertex binding limit.
    VulkanCommandBuffer(vk::CommandBuffer commandBuffer, vk::Device device, uint32_t maxVertexBindings, uint32_t frameIndex);

    uint32_t GetFrameIndex() const override;
    void TransitionToColorTarget() override;
    void TransitionToPresent() override;
    void TransitionTexture(GALTexture& texture, TextureState state) override;
    void BeginRendering(const RenderingDesc& desc) override;
    void EndRendering() override;
    void SetPipeline(const GALPipelineState& pipelineState) override;
    void SetResourceSet(const GALResourceSet& resources) override;
    void SetViewport(const Viewport& viewport) override;
    void SetScissor(const Rect2D& scissor) override;
    void SetVertexBuffer(const GALBuffer& buffer, uint32_t binding, uint64_t offset) override;
    void SetIndexBuffer(const GALBuffer& buffer, IndexType indexType, uint64_t offset) override;
    void Draw(uint32_t vertexCount, uint32_t instanceCount) override;
    void DrawIndexed(uint32_t indexCount, uint32_t instanceCount) override;

    /// Starts a fresh frame recording target and clears tracked pipeline, resource and index binding state.
    void BindTarget(vk::Image image, vk::ImageView imageView, vk::Extent2D extent, Format colorFormat);

    /// Returns the wrapped Vulkan command buffer.
    vk::CommandBuffer GetHandle() const;

private:
    /// Rejects drawing without the current pipeline's required resource set.
    void ValidateResources() const;

    static ImageAccess GetImageAccess(TextureState state);
    void TransitionImage(vk::Image image, bool depth, TextureState before, TextureState after);
    static vk::AttachmentLoadOp ToLoadOp(AttachmentLoadOp op);
    static vk::AttachmentStoreOp ToStoreOp(AttachmentStoreOp op);
};

}
