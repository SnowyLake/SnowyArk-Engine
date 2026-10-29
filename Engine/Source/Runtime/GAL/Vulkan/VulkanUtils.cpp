#include <Runtime/GAL/Vulkan/VulkanUtils.h>

#include <algorithm>
#include <span>

#include <Runtime/Core/Log.h>

namespace SnowyArk
{

vk::Format VulkanUtils::ToVkFormat(const Format format)
{
    switch (format)
    {
    case Format::R8G8B8A8Srgb:
        return vk::Format::eR8G8B8A8Srgb;
    case Format::R8G8B8A8Unorm:
        return vk::Format::eR8G8B8A8Unorm;
    case Format::R32G32Sfloat:
        return vk::Format::eR32G32Sfloat;
    case Format::R32G32B32Sfloat:
        return vk::Format::eR32G32B32Sfloat;
    case Format::D32Sfloat:
        return vk::Format::eD32Sfloat;
    case Format::D16Unorm:
        return vk::Format::eD16Unorm;
    case Format::Unknown:
        break;
    }
    Log::Fatal("Unsupported graphics format.");
}

vk::CullModeFlags VulkanUtils::ToVkCullMode(const CullMode mode)
{
    switch (mode)
    {
    case CullMode::None:
        return vk::CullModeFlagBits::eNone;
    case CullMode::Front:
        return vk::CullModeFlagBits::eFront;
    case CullMode::Back:
        return vk::CullModeFlagBits::eBack;
    }
    Log::Fatal("Unsupported cull mode.");
}

vk::CompareOp VulkanUtils::ToVkCompareOp(const CompareOp op)
{
    switch (op)
    {
    case CompareOp::Never:
        return vk::CompareOp::eNever;
    case CompareOp::Less:
        return vk::CompareOp::eLess;
    case CompareOp::Equal:
        return vk::CompareOp::eEqual;
    case CompareOp::LessOrEqual:
        return vk::CompareOp::eLessOrEqual;
    case CompareOp::Greater:
        return vk::CompareOp::eGreater;
    case CompareOp::NotEqual:
        return vk::CompareOp::eNotEqual;
    case CompareOp::GreaterOrEqual:
        return vk::CompareOp::eGreaterOrEqual;
    case CompareOp::Always:
        return vk::CompareOp::eAlways;
    }
    Log::Fatal("Unsupported depth comparison.");
}

Format VulkanUtils::FromVkFormat(const vk::Format format)
{
    switch (format)
    {
    case vk::Format::eR8G8B8A8Srgb:
        return Format::R8G8B8A8Srgb;
    default:
        Log::Fatal("Surface does not support R8G8B8A8Srgb with SrgbNonlinear.");
    }
}

bool VulkanUtils::HasRequiredSwapSurfaceFormat(const std::span<const vk::SurfaceFormatKHR> formats)
{
    return std::ranges::any_of(formats, [](const vk::SurfaceFormatKHR& format) { return format.format == vk::Format::eR8G8B8A8Srgb && format.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear; });
}

vk::SurfaceFormatKHR VulkanUtils::RequireSwapSurfaceFormat(const std::span<const vk::SurfaceFormatKHR> formats)
{
    const auto found =
        std::ranges::find_if(formats, [](const vk::SurfaceFormatKHR& format) { return format.format == vk::Format::eR8G8B8A8Srgb && format.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear; });
    if (found == formats.end())
    {
        Log::Fatal("Surface does not support R8G8B8A8Srgb with SrgbNonlinear.");
    }
    return *found;
}

}
