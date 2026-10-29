#pragma once

#include <cstddef>
#include <span>

#include <Runtime/GAL/GraphicsTypes.h>

namespace SnowyArk
{

enum class TextureUsage
{
    Sampled = 1,
    DepthAttachment = 2,
    ColorAttachment = 4,
};

constexpr TextureUsage operator|(const TextureUsage left, const TextureUsage right)
{
    return static_cast<TextureUsage>(static_cast<unsigned>(left) | static_cast<unsigned>(right));
}

enum class TextureState
{
    Undefined,
    ColorAttachment,
    DepthAttachment,
    ShaderRead,
    Present,
};

struct TextureDesc
{
    Extent2D extent;
    Format format = Format::R8G8B8A8Srgb;
    TextureUsage usage = TextureUsage::Sampled;
    /// Sampled-only requires tightly packed RGBA8 data. Color attachments may start empty; depth attachments require empty data.
    /// Borrowed only for CreateTexture. Nonempty data must contain exactly width * height * 4 bytes.
    std::span<const std::byte> initialData;
};

/// Owns a single-mip, single-layer, single-sample 2D image with fixed usage and format.
class GALTexture
{
private:
    Extent2D m_Extent;
    Format m_Format;
    TextureUsage m_Usage;

public:
    GALTexture(const GALTexture&) = delete;
    GALTexture& operator=(const GALTexture&) = delete;

    /// The creating device must remain alive, and all GPU use must have finished before destruction.
    virtual ~GALTexture() = default;

protected:
    GALTexture(const Extent2D extent, const Format format, const TextureUsage usage)
        : m_Extent(extent), m_Format(format), m_Usage(usage)
    {
    }

public:
    Extent2D GetExtent() const
    {
        return m_Extent;
    }

    Format GetFormat() const
    {
        return m_Format;
    }

    bool HasUsage(const TextureUsage flag) const
    {
        return (static_cast<unsigned>(m_Usage) & static_cast<unsigned>(flag)) == static_cast<unsigned>(flag);
    }

    TextureUsage GetUsage() const
    {
        return m_Usage;
    }
};

}
