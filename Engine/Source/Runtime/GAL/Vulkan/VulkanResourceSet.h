#pragma once

#include <span>
#include <vector>

#include <Runtime/GAL/GALResourceSet.h>
#include <Runtime/GAL/Vulkan/VulkanInclude.h>

namespace SnowyArk
{
class VulkanPipelineState;
class VulkanTexture;

class VulkanResourceSet final : public GALResourceSet
{
private:
    const VulkanPipelineState& m_Pipeline;
    vk::raii::DescriptorPool m_Pool;
    vk::raii::DescriptorSet m_Set;
    std::vector<const VulkanTexture*> m_Textures;

public:
    /// Owns a descriptor pool and its single set; borrows the creating pipeline until destruction.
    VulkanResourceSet(const VulkanPipelineState& pipeline, vk::raii::DescriptorPool pool, vk::raii::DescriptorSet set, std::vector<const VulkanTexture*> textures);

    /// Returns the pipeline whose layout defines these immutable bindings.
    const VulkanPipelineState& GetPipeline() const;

    /// Returns the native descriptor set for recording.
    vk::DescriptorSet GetHandle() const;
    std::span<const VulkanTexture* const> GetTextures() const;
};
}
