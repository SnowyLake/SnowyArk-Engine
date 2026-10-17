#pragma once

#include <cstddef>
#include <span>

#include <Runtime/GAL/GraphicsTypes.h>

namespace SnowyArk
{

enum class TextureUsage
{
    Sampled,
    DepthAttachment,
};

struct TextureDesc
{
    Extent2D extent;
    Format format = Format::R8G8B8A8Srgb;
    TextureUsage usage = TextureUsage::Sampled;
    /// Sampled: tightly packed RGBA8 rows, exactly width * height * 4 bytes. DepthAttachment: empty. Borrowed only for CreateTexture.
    std::span<const std::byte> initialData;
};

/// Owns a single-mip, single-layer, single-sample 2D image with fixed usage and format.
class GALTexture
{
public:
    GALTexture(const GALTexture&) = delete;
    GALTexture& operator=(const GALTexture&) = delete;

    /// The creating device must remain alive, and all GPU use must have finished before destruction.
    virtual ~GALTexture() = default;

    Extent2D GetExtent() const
    {
        return m_Extent;
    }

    Format GetFormat() const
    {
        return m_Format;
    }

    TextureUsage GetUsage() const
    {
        return m_Usage;
    }

protected:
    GALTexture(const Extent2D extent, const Format format, const TextureUsage usage)
        : m_Extent(extent), m_Format(format), m_Usage(usage)
    {
    }

private:
    Extent2D m_Extent;
    Format m_Format;
    TextureUsage m_Usage;
};

}
