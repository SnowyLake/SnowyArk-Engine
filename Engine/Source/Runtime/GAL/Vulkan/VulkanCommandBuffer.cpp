#include <Runtime/GAL/Vulkan/VulkanCommandBuffer.h>

#include <Runtime/Core/Log.h>
#include <Runtime/Core/Math.h>
#include <Runtime/GAL/Vulkan/VulkanBuffer.h>
#include <Runtime/GAL/Vulkan/VulkanPipelineState.h>
#include <Runtime/GAL/Vulkan/VulkanResourceSet.h>
#include <Runtime/GAL/Vulkan/VulkanTexture.h>

namespace SnowyArk
{

VulkanCommandBuffer::VulkanCommandBuffer(const vk::CommandBuffer commandBuffer, const vk::Device device, const uint32_t maxVertexBindings, const uint32_t frameIndex)
    : m_Device(device), m_MaxVertexBindings(maxVertexBindings), m_FrameIndex(frameIndex), m_CommandBuffer(commandBuffer)
{
}

uint32_t VulkanCommandBuffer::GetFrameIndex() const
{
    return m_FrameIndex;
}

void VulkanCommandBuffer::TransitionToColorTarget()
{
    TransitionImage(m_Image, false, m_TargetState, TextureState::ColorAttachment);
    m_TargetState = TextureState::ColorAttachment;
}

void VulkanCommandBuffer::TransitionToPresent()
{
    if (m_TargetState != TextureState::ColorAttachment || !m_TargetStored)
    {
        Log::Fatal("Presentation requires stored swapchain color contents.");
    }
    TransitionImage(m_Image, false, m_TargetState, TextureState::Present);
    m_TargetState = TextureState::Present;
}

void VulkanCommandBuffer::TransitionTexture(GALTexture& texture, const TextureState state)
{
    auto* const native = dynamic_cast<VulkanTexture*>(&texture);
    if (native == nullptr || native->GetDevice() != m_Device ||
        !((state == TextureState::ColorAttachment && texture.HasUsage(TextureUsage::ColorAttachment)) || (state == TextureState::DepthAttachment && texture.HasUsage(TextureUsage::DepthAttachment)) ||
          (state == TextureState::ShaderRead && texture.HasUsage(TextureUsage::Sampled))))
    {
        Log::Fatal("Texture transition requires the same device and a state supported by its usage.");
    }
    if (state == TextureState::ShaderRead && !native->m_ContentsStored)
    {
        Log::Fatal("Sampling requires uploaded contents or a preceding attachment Store.");
    }
    TransitionImage(native->GetImage(), texture.HasUsage(TextureUsage::DepthAttachment), native->m_State, state);
    native->m_State = state;
}

void VulkanCommandBuffer::BeginRendering(const RenderingDesc& desc)
{
    if (m_Rendering)
    {
        Log::Fatal("Rendering passes cannot be nested.");
    }
    const auto colorLoad = ToLoadOp(desc.color.loadOp);
    const auto colorStore = ToStoreOp(desc.color.storeOp);
    const auto* const color = dynamic_cast<const VulkanTexture*>(desc.color.texture);
    if (desc.color.texture != nullptr && (color == nullptr || color->GetDevice() != m_Device || !color->HasUsage(TextureUsage::ColorAttachment) || color->m_State != TextureState::ColorAttachment))
    {
        Log::Fatal("Color attachment requires the same device, ColorAttachment usage and state.");
    }
    if (color == nullptr && m_TargetState != TextureState::ColorAttachment)
    {
        Log::Fatal("Swapchain color target must be transitioned before rendering.");
    }
    if (desc.color.loadOp == AttachmentLoadOp::Load && !(color == nullptr ? m_TargetStored : color->m_ContentsStored))
    {
        Log::Fatal("Color Load requires stored contents.");
    }
    const vk::Extent2D extent = color == nullptr ? m_Extent : vk::Extent2D { color->GetExtent().width, color->GetExtent().height };
    const auto* const depth = dynamic_cast<const VulkanTexture*>(desc.depth.texture);
    vk::RenderingAttachmentInfo depthAttachment;
    if (desc.depth.texture != nullptr)
    {
        if (depth == nullptr || depth->GetDevice() != m_Device || !depth->HasUsage(TextureUsage::DepthAttachment) || depth->m_State != TextureState::DepthAttachment ||
            depth->GetExtent().width != extent.width || depth->GetExtent().height != extent.height)
        {
            Log::Fatal("Depth attachment requires the same device, extent, DepthAttachment usage and state.");
        }
        if (desc.depth.loadOp == AttachmentLoadOp::Load && !depth->m_ContentsStored)
        {
            Log::Fatal("Depth Load requires stored contents.");
        }
        if (!Math::IsFinite(desc.depth.clearValue) || desc.depth.clearValue < 0.0f || desc.depth.clearValue > 1.0f)
        {
            Log::Fatal("Depth clear value must be finite and between zero and one.");
        }
        depthAttachment = vk::RenderingAttachmentInfo {
            .imageView = depth->GetView(),
            .imageLayout = vk::ImageLayout::eDepthStencilAttachmentOptimal,
            .loadOp = ToLoadOp(desc.depth.loadOp),
            .storeOp = ToStoreOp(desc.depth.storeOp),
            .clearValue = vk::ClearDepthStencilValue { desc.depth.clearValue, 0 },
        };
    }
    const auto& clear = desc.color.clearValue;
    const vk::RenderingAttachmentInfo colorAttachment {
        .imageView = color == nullptr ? m_ImageView : color->GetView(),
        .imageLayout = vk::ImageLayout::eColorAttachmentOptimal,
        .loadOp = colorLoad,
        .storeOp = colorStore,
        .clearValue = vk::ClearColorValue { clear.r, clear.g, clear.b, clear.a },
    };
    const vk::RenderingInfo renderingInfo {
        .renderArea = { .offset = { .x = 0, .y = 0 }, .extent = extent },
        .layerCount = 1,
        .colorAttachmentCount = 1,
        .pColorAttachments = &colorAttachment,
        .pDepthAttachment = depth == nullptr ? nullptr : &depthAttachment,
    };
    m_CommandBuffer.beginRendering(renderingInfo);
    m_ColorAttachment = color;
    m_DepthAttachment = depth;
    m_StoreColor = desc.color.storeOp == AttachmentStoreOp::Store;
    m_StoreDepth = desc.depth.storeOp == AttachmentStoreOp::Store;
    m_DepthFormat = depth == nullptr ? Format::Unknown : depth->GetFormat();
    m_ColorFormat = color == nullptr ? m_TargetFormat : color->GetFormat();
    m_Rendering = true;
}

void VulkanCommandBuffer::EndRendering()
{
    if (!m_Rendering)
    {
        Log::Fatal("No active rendering pass to end.");
    }
    m_CommandBuffer.endRendering();
    if (m_ColorAttachment == nullptr)
    {
        m_TargetStored = m_StoreColor;
    }
    else
    {
        m_ColorAttachment->m_ContentsStored = m_StoreColor;
    }
    if (m_DepthAttachment != nullptr)
    {
        m_DepthAttachment->m_ContentsStored = m_StoreDepth;
    }
    m_Rendering = false;
    m_DepthFormat = Format::Unknown;
}

void VulkanCommandBuffer::SetPipeline(const GALPipelineState& pipelineState)
{
    const auto* vulkanPipeline = dynamic_cast<const VulkanPipelineState*>(&pipelineState);
    if (vulkanPipeline == nullptr || vulkanPipeline->GetDevice() != m_Device)
    {
        Log::Fatal("Pipeline must belong to this command buffer's device.");
    }
    m_CommandBuffer.bindPipeline(vk::PipelineBindPoint::eGraphics, vulkanPipeline->GetPipeline());
    m_Pipeline = vulkanPipeline;
    m_Resources = nullptr;
}

void VulkanCommandBuffer::SetResourceSet(const GALResourceSet& resources)
{
    const auto* set = dynamic_cast<const VulkanResourceSet*>(&resources);
    if (set == nullptr || m_Pipeline == nullptr || &set->GetPipeline() != m_Pipeline)
    {
        Log::Fatal("Resource set must be bound with its creating pipeline.");
    }
    m_CommandBuffer.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, m_Pipeline->GetLayout(), 0, set->GetHandle(), {});
    m_Resources = set;
}

void VulkanCommandBuffer::SetViewport(const Viewport& viewport)
{
    const vk::Viewport vkViewport {
        .x = viewport.x,
        .y = viewport.y,
        .width = viewport.width,
        .height = viewport.height,
        .minDepth = viewport.minDepth,
        .maxDepth = viewport.maxDepth,
    };
    m_CommandBuffer.setViewport(0, vkViewport);
}

void VulkanCommandBuffer::SetScissor(const Rect2D& scissor)
{
    const vk::Rect2D vkScissor {
        .offset = { .x = scissor.x, .y = scissor.y },
        .extent = { .width = scissor.width, .height = scissor.height },
    };
    m_CommandBuffer.setScissor(0, vkScissor);
}

void VulkanCommandBuffer::SetVertexBuffer(const GALBuffer& buffer, const uint32_t binding, const uint64_t offset)
{
    const auto& vulkanBuffer = dynamic_cast<const VulkanBuffer&>(buffer);
    if (vulkanBuffer.GetDevice() != m_Device || buffer.GetUsage() != BufferUsage::Vertex || binding >= m_MaxVertexBindings || offset >= buffer.GetSize())
    {
        Log::Fatal("Vertex buffer binding requires the same device, Vertex usage, a supported binding, and an in-range offset.");
    }
    const vk::DeviceSize vkOffset = offset;
    m_CommandBuffer.bindVertexBuffers(binding, vulkanBuffer.GetHandle(), vkOffset);
}

void VulkanCommandBuffer::SetIndexBuffer(const GALBuffer& buffer, const IndexType indexType, const uint64_t offset)
{
    const auto& vulkanBuffer = dynamic_cast<const VulkanBuffer&>(buffer);
    if (vulkanBuffer.GetDevice() != m_Device || buffer.GetUsage() != BufferUsage::Index || offset >= buffer.GetSize())
    {
        Log::Fatal("Index buffer binding requires the same device, Index usage, and an in-range offset.");
    }

    vk::IndexType vkIndexType = vk::IndexType::eUint16;
    uint64_t indexSize = 0;
    switch (indexType)
    {
    case IndexType::UInt16:
        vkIndexType = vk::IndexType::eUint16;
        indexSize = sizeof(uint16_t);
        break;
    case IndexType::UInt32:
        vkIndexType = vk::IndexType::eUint32;
        indexSize = sizeof(uint32_t);
        break;
    default:
        Log::Fatal("Unsupported index type.");
    }
    if (offset % indexSize != 0 || buffer.GetSize() - offset < indexSize)
    {
        Log::Fatal("Index buffer offset must be aligned and leave at least one complete index.");
    }
    m_CommandBuffer.bindIndexBuffer(vulkanBuffer.GetHandle(), offset, vkIndexType);
    m_BoundIndexCount = (buffer.GetSize() - offset) / indexSize;
}

void VulkanCommandBuffer::Draw(const uint32_t vertexCount, const uint32_t instanceCount)
{
    ValidateResources();
    m_CommandBuffer.draw(vertexCount, instanceCount, 0, 0);
}

void VulkanCommandBuffer::DrawIndexed(const uint32_t indexCount, const uint32_t instanceCount)
{
    ValidateResources();
    if (m_BoundIndexCount == 0 || indexCount > m_BoundIndexCount)
    {
        Log::Fatal("Indexed draw requires a bound index buffer with enough indices.");
    }
    m_CommandBuffer.drawIndexed(indexCount, instanceCount, 0, 0, 0);
}

void VulkanCommandBuffer::BindTarget(const vk::Image image, const vk::ImageView imageView, const vk::Extent2D extent, const Format colorFormat)
{
    m_Image = image;
    m_ImageView = imageView;
    m_Extent = extent;
    m_TargetFormat = colorFormat;
    m_ColorFormat = Format::Unknown;
    m_TargetState = TextureState::Undefined;
    m_TargetStored = false;
    m_ColorAttachment = nullptr;
    m_DepthAttachment = nullptr;
    m_BoundIndexCount = 0;
    m_Pipeline = nullptr;
    m_Resources = nullptr;
    m_Rendering = false;
    m_DepthFormat = Format::Unknown;
}

vk::CommandBuffer VulkanCommandBuffer::GetHandle() const
{
    return m_CommandBuffer;
}

void VulkanCommandBuffer::ValidateResources() const
{
    if (m_Pipeline == nullptr || (!m_Pipeline->GetResourceBindings().empty() && m_Resources == nullptr))
    {
        Log::Fatal("Draw requires a pipeline and all declared resource bindings.");
    }
    if (m_Resources != nullptr)
    {
        for (const auto* texture : m_Resources->GetTextures())
        {
            if (texture->m_State != TextureState::ShaderRead || !texture->m_ContentsStored)
            {
                Log::Fatal("Draw requires sampled textures in ShaderRead state with stored contents.");
            }
        }
    }
    if (!m_Rendering || m_Pipeline->GetDepthFormat() != m_DepthFormat || m_Pipeline->GetColorFormat() != m_ColorFormat)
    {
        Log::Fatal("Draw requires an active rendering pass with matching color and depth attachment formats.");
    }
}

VulkanCommandBuffer::ImageAccess VulkanCommandBuffer::GetImageAccess(const TextureState state)
{
    switch (state)
    {
    case TextureState::Undefined:
        return { vk::ImageLayout::eUndefined, vk::PipelineStageFlagBits2::eNone, vk::AccessFlagBits2::eNone };
    case TextureState::ColorAttachment:
        return { vk::ImageLayout::eColorAttachmentOptimal, vk::PipelineStageFlagBits2::eColorAttachmentOutput, vk::AccessFlagBits2::eColorAttachmentRead | vk::AccessFlagBits2::eColorAttachmentWrite };
    case TextureState::DepthAttachment:
        return { vk::ImageLayout::eDepthStencilAttachmentOptimal, vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests,
                 vk::AccessFlagBits2::eDepthStencilAttachmentRead | vk::AccessFlagBits2::eDepthStencilAttachmentWrite };
    case TextureState::ShaderRead:
        return { vk::ImageLayout::eShaderReadOnlyOptimal, vk::PipelineStageFlagBits2::eFragmentShader, vk::AccessFlagBits2::eShaderSampledRead };
    case TextureState::Present:
        return { vk::ImageLayout::ePresentSrcKHR, vk::PipelineStageFlagBits2::eNone, vk::AccessFlagBits2::eNone };
    }
    Log::Fatal("Unsupported texture state.");
}

void VulkanCommandBuffer::TransitionImage(const vk::Image image, const bool depth, const TextureState before, const TextureState after)
{
    if (m_Rendering)
    {
        Log::Fatal("Image transitions must be recorded outside rendering passes.");
    }
    auto source = GetImageAccess(before);
    if (image == m_Image && before == TextureState::Undefined)
    {
        // Chain the acquired image's first layout transition after the semaphore wait at ColorAttachmentOutput.
        source.stages = vk::PipelineStageFlagBits2::eColorAttachmentOutput;
    }
    const auto destination = GetImageAccess(after);
    const vk::ImageMemoryBarrier2 barrier {
        .srcStageMask = source.stages,
        .srcAccessMask = source.access,
        .dstStageMask = destination.stages,
        .dstAccessMask = destination.access,
        .oldLayout = source.layout,
        .newLayout = destination.layout,
        .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
        .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
        .image = image,
        .subresourceRange = { .aspectMask = depth ? vk::ImageAspectFlagBits::eDepth : vk::ImageAspectFlagBits::eColor, .levelCount = 1, .layerCount = 1 },
    };
    // WHY: Identical layouts still need a memory dependency when the preceding pass wrote the attachment.
    m_CommandBuffer.pipelineBarrier2(vk::DependencyInfo { .imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &barrier });
}

vk::AttachmentLoadOp VulkanCommandBuffer::ToLoadOp(const AttachmentLoadOp op)
{
    switch (op)
    {
    case AttachmentLoadOp::Clear:
        return vk::AttachmentLoadOp::eClear;
    case AttachmentLoadOp::Load:
        return vk::AttachmentLoadOp::eLoad;
    case AttachmentLoadOp::DontCare:
        return vk::AttachmentLoadOp::eDontCare;
    }
    Log::Fatal("Unsupported attachment load operation.");
}

vk::AttachmentStoreOp VulkanCommandBuffer::ToStoreOp(const AttachmentStoreOp op)
{
    switch (op)
    {
    case AttachmentStoreOp::Store:
        return vk::AttachmentStoreOp::eStore;
    case AttachmentStoreOp::DontCare:
        return vk::AttachmentStoreOp::eDontCare;
    }
    Log::Fatal("Unsupported attachment store operation.");
}

}
