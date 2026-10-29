#pragma once

#include <span>
#include <vector>

#include <Runtime/GAL/GALPipelineState.h>
#include <Runtime/GAL/GraphicsTypes.h>
#include <Runtime/GAL/Vulkan/VulkanInclude.h>

namespace SnowyArk
{

class VulkanPipelineState final : public GALPipelineState
{
private:
    vk::raii::DescriptorSetLayout m_ResourceLayout;
    vk::raii::PipelineLayout m_Layout;
    vk::raii::Pipeline m_Pipeline;
    std::vector<ResourceBinding> m_ResourceBindings;
    Format m_ColorFormat;
    Format m_DepthFormat;

public:
    /// Takes ownership of a Vulkan pipeline and its layout.
    VulkanPipelineState(vk::raii::DescriptorSetLayout resourceLayout, vk::raii::PipelineLayout layout, vk::raii::Pipeline pipeline, std::vector<ResourceBinding> resourceBindings, Format colorFormat,
                        Format depthFormat);

    Format GetColorFormat() const;
    Format GetDepthFormat() const;

    /// Returns the native pipeline handle.
    vk::Pipeline GetPipeline() const;

    /// Returns the owning device for cross-device validation.
    vk::Device GetDevice() const;

    /// Returns the layout used for binding descriptor sets.
    vk::PipelineLayout GetLayout() const;

    /// Returns set 0's native layout, or null for a pipeline without resources.
    vk::DescriptorSetLayout GetResourceLayout() const;

    /// Returns the immutable layout copied at pipeline creation.
    std::span<const ResourceBinding> GetResourceBindings() const;
};

}
