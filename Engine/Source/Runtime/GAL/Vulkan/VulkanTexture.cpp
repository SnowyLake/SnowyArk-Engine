#include <Runtime/GAL/Vulkan/VulkanTexture.h>

#include <utility>

namespace SnowyArk
{

VulkanTexture::VulkanTexture(vk::raii::DeviceMemory memory, vk::raii::Image image, vk::raii::ImageView view, const Extent2D extent, const Format format)
    : GALTexture(extent, format), m_Memory(std::move(memory)), m_Image(std::move(image)), m_View(std::move(view))
{
}

vk::ImageView VulkanTexture::GetView() const
{
    return *m_View;
}

vk::Device VulkanTexture::GetDevice() const
{
    return m_Image.getDevice();
}

}
