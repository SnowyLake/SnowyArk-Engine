#include <Runtime/GAL/GALDevice.h>

#include <memory>

#include <Runtime/Core/Log.h>
#include <Runtime/GAL/Vulkan/VulkanDevice.h>

namespace SnowyArk
{

std::unique_ptr<GALDevice> GALDevice::Create(const GraphicsBackend backend)
{
    switch (backend)
    {
    case GraphicsBackend::Vulkan:
        return VulkanDevice::Create();
    }

    Log::Error("Unsupported graphics backend.");
    return nullptr;
}

}
