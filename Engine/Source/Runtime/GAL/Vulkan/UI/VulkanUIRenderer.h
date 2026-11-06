#pragma once

#include <cstdint>
#include <vector>

#include <Runtime/GAL/GALUIRenderer.h>
#include <Runtime/GAL/GraphicsTypes.h>
#include <Runtime/GAL/Vulkan/VulkanInclude.h>
#include <Runtime/Shader/ShaderLibrary.h>

namespace SnowyArk
{
class VulkanUIRenderer final : public GALUIRenderer
{
private:
    vk::Device m_Device;
    Format m_ColorFormat;
    ShaderLibrary m_Shaders;
    std::vector<VkDescriptorSet> m_SceneTextures;

public:
    VulkanUIRenderer(vk::Instance instance, vk::PhysicalDevice physicalDevice, vk::Device device, uint32_t queueFamily, vk::Queue queue, Format colorFormat, uint32_t frameCount);
    ~VulkanUIRenderer() noexcept override;

    void NewFrame() override;
    uint64_t UpdateSceneTexture(const GALTexture& texture, uint32_t frameIndex) override;
    void Render(GALCommandBuffer& commandBuffer) override;

private:
    /// Logs nonzero results; negative errors abort the process without unwinding through the official backend.
    static void CheckResult(VkResult result) noexcept;
};
}
