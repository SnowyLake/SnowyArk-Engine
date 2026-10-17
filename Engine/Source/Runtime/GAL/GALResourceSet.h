#pragma once

#include <cstdint>

namespace SnowyArk
{
class GALBuffer;

struct UniformBufferBinding
{
    uint32_t binding = 0;
    const GALBuffer* buffer = nullptr;
    uint64_t offset = 0;
    uint64_t size = 0;
};

class GALResourceSet
{
public:
    GALResourceSet(const GALResourceSet&) = delete;
    GALResourceSet& operator=(const GALResourceSet&) = delete;

    /// Releases immutable bindings after GPU completion. Referenced buffers and creating pipeline must outlive this set.
    virtual ~GALResourceSet() = default;

protected:
    GALResourceSet() = default;
};
}
