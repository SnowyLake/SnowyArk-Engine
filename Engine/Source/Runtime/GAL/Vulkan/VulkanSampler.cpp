#include <Runtime/GAL/Vulkan/VulkanSampler.h>

#include <utility>

namespace SnowyArk
{

VulkanSampler::VulkanSampler(vk::raii::Sampler sampler, const SamplerDesc& desc)
    : GALSampler(desc), m_Sampler(std::move(sampler))
{
}

vk::Sampler VulkanSampler::GetHandle() const
{
    return *m_Sampler;
}

vk::Device VulkanSampler::GetDevice() const
{
    return m_Sampler.getDevice();
}

}
