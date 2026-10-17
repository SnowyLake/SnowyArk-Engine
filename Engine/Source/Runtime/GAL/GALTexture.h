#pragma once

#include <cstddef>
#include <span>

#include <Runtime/GAL/GraphicsTypes.h>

namespace SnowyArk
{

struct TextureDesc
{
    Extent2D extent;
    Format format = Format::R8G8B8A8Srgb;
    /// Tightly packed RGBA8 rows, borrowed only for CreateTexture; exactly width * height * 4 bytes.
    std::span<const std::byte> initialData;
};

/// Owns an immutable, single-mip, single-layer 2D sampled image, uploaded and ready for fragment shader reads.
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

protected:
    GALTexture(const Extent2D extent, const Format format)
        : m_Extent(extent), m_Format(format)
    {
    }

private:
    Extent2D m_Extent;
    Format m_Format;
};

}
