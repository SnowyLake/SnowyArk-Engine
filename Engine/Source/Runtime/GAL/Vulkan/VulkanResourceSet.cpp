#include <Runtime/GAL/Vulkan/VulkanResourceSet.h>

#include <span>
#include <utility>
#include <vector>

namespace SnowyArk
{
VulkanResourceSet::VulkanResourceSet(const VulkanPipelineState& pipeline, vk::raii::DescriptorPool pool, vk::raii::DescriptorSet set, std::vector<const VulkanTexture*> textures)
    : m_Pipeline(pipeline), m_Pool(std::move(pool)), m_Set(std::move(set)), m_Textures(std::move(textures))
{
}

const VulkanPipelineState& VulkanResourceSet::GetPipeline() const
{
    return m_Pipeline;
}

vk::DescriptorSet VulkanResourceSet::GetHandle() const
{
    return *m_Set;
}

std::span<const VulkanTexture* const> VulkanResourceSet::GetTextures() const
{
    return m_Textures;
}
}
