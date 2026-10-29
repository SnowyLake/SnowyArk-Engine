#include <Runtime/GAL/Vulkan/VulkanPipelineState.h>

#include <span>
#include <utility>
#include <vector>

namespace SnowyArk
{

VulkanPipelineState::VulkanPipelineState(vk::raii::DescriptorSetLayout resourceLayout, vk::raii::PipelineLayout layout, vk::raii::Pipeline pipeline, std::vector<ResourceBinding> resourceBindings,
                                         const Format colorFormat, const Format depthFormat)
    : m_ResourceLayout(std::move(resourceLayout)),
      m_Layout(std::move(layout)),
      m_Pipeline(std::move(pipeline)),
      m_ResourceBindings(std::move(resourceBindings)),
      m_ColorFormat(colorFormat),
      m_DepthFormat(depthFormat)
{
}

Format VulkanPipelineState::GetColorFormat() const
{
    return m_ColorFormat;
}

Format VulkanPipelineState::GetDepthFormat() const
{
    return m_DepthFormat;
}

vk::Pipeline VulkanPipelineState::GetPipeline() const
{
    return *m_Pipeline;
}

vk::Device VulkanPipelineState::GetDevice() const
{
    return m_Pipeline.getDevice();
}

vk::PipelineLayout VulkanPipelineState::GetLayout() const
{
    return *m_Layout;
}

vk::DescriptorSetLayout VulkanPipelineState::GetResourceLayout() const
{
    return *m_ResourceLayout;
}

std::span<const ResourceBinding> VulkanPipelineState::GetResourceBindings() const
{
    return m_ResourceBindings;
}

}
