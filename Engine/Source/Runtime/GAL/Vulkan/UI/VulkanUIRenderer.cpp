#include <Runtime/GAL/Vulkan/UI/VulkanUIRenderer.h>

#include <cstdio>
#include <cstdlib>
#include <memory>

#include <imgui.h>
#include <imgui_impl_vulkan.h>

#include <Runtime/Core/Log.h>
#include <Runtime/GAL/GALSwapChain.h>
#include <Runtime/GAL/Vulkan/VulkanCommandBuffer.h>
#include <Runtime/GAL/Vulkan/VulkanDevice.h>
#include <Runtime/GAL/Vulkan/VulkanTexture.h>
#include <Runtime/GAL/Vulkan/VulkanUtils.h>

namespace SnowyArk
{
std::unique_ptr<GALUIRenderer> GALUIRenderer::Create(GALDevice& device, const GALSwapChain& swapChain)
{
    auto* const vulkanDevice = dynamic_cast<VulkanDevice*>(&device);
    if (vulkanDevice == nullptr)
    {
        Log::Fatal("ImGui requires a Vulkan device.");
    }
    return std::make_unique<VulkanUIRenderer>(*vulkanDevice->m_Instance, *vulkanDevice->m_PhysicalDevice, *vulkanDevice->m_Device, vulkanDevice->m_GraphicsQueueFamily, *vulkanDevice->m_GraphicsQueue,
                                              swapChain.GetColorFormat(), device.GetFrameCount());
}

VulkanUIRenderer::VulkanUIRenderer(const vk::Instance instance, const vk::PhysicalDevice physicalDevice, const vk::Device device, const uint32_t queueFamily, const vk::Queue queue,
                                   const Format colorFormat, const uint32_t frameCount)
    : m_Device(device), m_ColorFormat(colorFormat), m_SceneTextures(frameCount, VK_NULL_HANDLE)
{
    if (ImGui::GetCurrentContext() == nullptr || ImGui::GetIO().BackendRendererUserData != nullptr || frameCount < 2)
    {
        Log::Fatal("ImGui requires a current context without a renderer and at least two in-flight slots.");
    }
    if (!m_Shaders.Load("Passes/ImGui.spv"))
    {
        Log::Fatal("Failed to load the ImGui fragment shader.");
    }
    const auto& fragmentShader = m_Shaders.GetSpirv("Passes/ImGui.spv");
    const VkFormat color = static_cast<VkFormat>(VulkanUtils::ToVkFormat(colorFormat));
    ImGui_ImplVulkan_InitInfo info {};
    info.ApiVersion = VK_API_VERSION_1_4;
    info.Instance = instance;
    info.PhysicalDevice = physicalDevice;
    info.Device = device;
    info.QueueFamily = queueFamily;
    info.Queue = queue;
    info.DescriptorPoolSize = IMGUI_IMPL_VULKAN_MINIMUM_SAMPLED_IMAGE_POOL_SIZE + frameCount;
    // This backend uses ImageCount for its buffer/texture retirement ring, not for engine-owned swapchain images.
    info.MinImageCount = frameCount;
    info.ImageCount = frameCount;
    info.UseDynamicRendering = true;
    info.CheckVkResultFn = CheckResult;
    info.CustomShaderFragCreateInfo = { .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = fragmentShader.size() * sizeof(uint32_t), .pCode = fragmentShader.data() };
    info.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    auto& rendering = info.PipelineInfoMain.PipelineRenderingCreateInfo;
    rendering.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachmentFormats = &color;
    rendering.depthAttachmentFormat = VK_FORMAT_UNDEFINED;
    if (!ImGui_ImplVulkan_Init(&info))
    {
        Log::Fatal("Failed to initialize the ImGui Vulkan renderer.");
    }
}

VulkanUIRenderer::~VulkanUIRenderer() noexcept
{
    ImGui_ImplVulkan_Shutdown();
}

void VulkanUIRenderer::NewFrame()
{
    ImGui_ImplVulkan_NewFrame();
}

uint64_t VulkanUIRenderer::UpdateSceneTexture(const GALTexture& texture, const uint32_t frameIndex)
{
    const auto* const vulkanTexture = dynamic_cast<const VulkanTexture*>(&texture);
    if (vulkanTexture == nullptr || vulkanTexture->GetDevice() != m_Device || !texture.HasUsage(TextureUsage::Sampled) || frameIndex >= m_SceneTextures.size())
    {
        Log::Fatal("ImGui scene texture requires a sampled Vulkan texture on its creating device and a valid frame slot.");
    }
    auto& descriptor = m_SceneTextures[frameIndex];
    if (descriptor == VK_NULL_HANDLE)
    {
        descriptor = ImGui_ImplVulkan_AddTexture(vulkanTexture->GetView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    else
    {
        const VkDescriptorImageInfo image { .imageView = vulkanTexture->GetView(), .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        const VkWriteDescriptorSet write { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                                           .dstSet = descriptor,
                                           .dstBinding = 0,
                                           .descriptorCount = 1,
                                           .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                                           .pImageInfo = &image };
        vkUpdateDescriptorSets(m_Device, 1, &write, 0, nullptr);
    }
    return reinterpret_cast<uint64_t>(descriptor);
}

void VulkanUIRenderer::Render(GALCommandBuffer& commandBuffer)
{
    auto* const vulkanCommands = dynamic_cast<VulkanCommandBuffer*>(&commandBuffer);
    if (vulkanCommands == nullptr)
    {
        Log::Fatal("ImGui requires a Vulkan command buffer.");
    }
    if (m_Device != vulkanCommands->m_Device || !vulkanCommands->m_Rendering || m_ColorFormat != vulkanCommands->m_ColorFormat || vulkanCommands->m_DepthFormat != Format::Unknown)
    {
        Log::Fatal("ImGui requires an active pass with its creating device and matching color and depth formats.");
    }
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), vulkanCommands->m_CommandBuffer);
    vulkanCommands->m_Pipeline = nullptr;
    vulkanCommands->m_Resources = nullptr;
    vulkanCommands->m_BoundIndexCount = 0;
}

void VulkanUIRenderer::CheckResult(const VkResult result) noexcept
{
    if (result == VK_SUCCESS)
    {
        return;
    }
    std::fprintf(stderr, "[%s] ImGui Vulkan operation returned result %d.\n", result < VK_SUCCESS ? "error" : "warning", static_cast<int>(result));
    std::fflush(stderr);
    if (result < VK_SUCCESS)
    {
        // The official backend is not exception-safe; failed Vulkan operations must not continue or unwind through it.
        std::abort();
    }
}
}
