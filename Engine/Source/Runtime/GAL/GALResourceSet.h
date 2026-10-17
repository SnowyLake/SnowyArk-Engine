#pragma once

#include <cstdint>

namespace SnowyArk
{
class GALBuffer;
class GALSampler;
class GALTexture;

struct UniformBufferBinding
{
    uint32_t binding = 0;
    const GALBuffer* buffer = nullptr;
    uint64_t offset = 0;
    uint64_t size = 0;
};

struct SampledTextureBinding
{
    uint32_t binding = 0;
    const GALTexture* texture = nullptr;
    const GALSampler* sampler = nullptr;
};

class GALResourceSet
{
public:
    GALResourceSet(const GALResourceSet&) = delete;
    GALResourceSet& operator=(const GALResourceSet&) = delete;

    /// Releases immutable bindings after GPU completion. Referenced buffers, textures, samplers and creating pipeline must outlive this set.
    virtual ~GALResourceSet() = default;

protected:
    GALResourceSet() = default;
};
}
