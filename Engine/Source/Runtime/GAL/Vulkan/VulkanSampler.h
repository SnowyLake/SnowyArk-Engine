#pragma once

#include <Runtime/GAL/GALSampler.h>
#include <Runtime/GAL/Vulkan/VulkanInclude.h>

namespace SnowyArk
{

class VulkanSampler final : public GALSampler
{
public:
    VulkanSampler(vk::raii::Sampler sampler, const SamplerDesc& desc);

    vk::Sampler GetHandle() const;
    vk::Device GetDevice() const;

private:
    vk::raii::Sampler m_Sampler;
};

}
