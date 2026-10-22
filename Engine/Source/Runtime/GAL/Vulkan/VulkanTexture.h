#pragma once

#include <Runtime/GAL/GALTexture.h>
#include <Runtime/GAL/Vulkan/VulkanInclude.h>

namespace SnowyArk
{

class VulkanTexture final : public GALTexture
{
public:
    /// Takes ownership of the image, allocation and default view; destroys view, image, then memory.
    VulkanTexture(vk::raii::DeviceMemory memory, vk::raii::Image image, vk::raii::ImageView view, Extent2D extent, Format format, TextureUsage usage, bool uploaded);

    vk::Image GetImage() const;
    vk::ImageView GetView() const;
    vk::Device GetDevice() const;

private:
    friend class VulkanCommandBuffer;

    TextureState m_State;
    mutable bool m_ContentsStored;
    vk::raii::DeviceMemory m_Memory;
    vk::raii::Image m_Image;
    vk::raii::ImageView m_View;
};

}
