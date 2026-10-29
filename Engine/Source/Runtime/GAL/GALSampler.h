#pragma once

namespace SnowyArk
{

enum class Filter
{
    Nearest,
    Linear,
};

enum class SamplerAddressMode
{
    Repeat,
    ClampToEdge,
};

struct SamplerDesc
{
    Filter minFilter = Filter::Linear;
    Filter magFilter = Filter::Linear;
    SamplerAddressMode addressU = SamplerAddressMode::Repeat;
    SamplerAddressMode addressV = SamplerAddressMode::Repeat;
    /// Finite and at least 1; clamped to the device limit, or 1 when anisotropy is unsupported.
    float maxAnisotropy = 1.0f;
};

class GALSampler
{
private:
    SamplerDesc m_Desc;

public:
    GALSampler(const GALSampler&) = delete;
    GALSampler& operator=(const GALSampler&) = delete;

    /// Destroy after GPU completion and before the creating device.
    virtual ~GALSampler() = default;

protected:
    explicit GALSampler(const SamplerDesc& desc)
        : m_Desc(desc)
    {
    }

public:
    /// Returns the effective state, including the supported anisotropy value.
    const SamplerDesc& GetDesc() const
    {
        return m_Desc;
    }
};

}
