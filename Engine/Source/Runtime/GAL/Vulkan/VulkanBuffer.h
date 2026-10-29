#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include <Runtime/GAL/GALBuffer.h>
#include <Runtime/GAL/Vulkan/VulkanInclude.h>

namespace SnowyArk
{

class VulkanBuffer final : public GALBuffer
{
private:
    vk::raii::DeviceMemory m_Memory;
    vk::raii::Buffer m_Buffer;
    void* m_Mapped = nullptr;

public:
    /// Takes ownership of a buffer and the device memory bound to it. `buffer` is destroyed before `memory`.
    VulkanBuffer(vk::raii::DeviceMemory memory, vk::raii::Buffer buffer, uint64_t size, BufferUsage usage);

    /// Unmaps persistent uniform memory before destroying the buffer and its allocation.
    ~VulkanBuffer() override;

    void Write(std::span<const std::byte> data, uint64_t offset) override;

    /// Returns the native buffer handle.
    vk::Buffer GetHandle() const;

    /// Returns the device that owns this buffer for binding validation.
    vk::Device GetDevice() const;
};

}
