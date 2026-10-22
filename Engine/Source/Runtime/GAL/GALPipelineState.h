#pragma once

#include <cstdint>
#include <span>

#include <Runtime/GAL/GraphicsTypes.h>

namespace SnowyArk
{

enum class ShaderStages
{
    Vertex,
    Fragment,
    VertexAndFragment,
};

enum class ResourceType
{
    UniformBuffer,
    SampledTexture,
};

struct ResourceBinding
{
    uint32_t binding = 0;
    ResourceType type = ResourceType::UniformBuffer;
    ShaderStages stages = ShaderStages::Vertex;
};

enum class FrontFace
{
    Clockwise,
    CounterClockwise,
};

enum class CullMode
{
    None,
    Front,
    Back,
};

enum class CompareOp
{
    Never,
    Less,
    Equal,
    LessOrEqual,
    Greater,
    NotEqual,
    GreaterOrEqual,
    Always,
};

struct VertexBinding
{
    uint32_t binding = 0;
    uint32_t stride = 0;
    VertexInputRate inputRate = VertexInputRate::PerVertex;
};

struct VertexAttribute
{
    uint32_t location = 0;
    uint32_t binding = 0;
    Format format = Format::Unknown;
    uint32_t offset = 0;
};

struct DepthState
{
    /// Unknown means no depth attachment. Otherwise must match the rendering attachment even when testing is disabled.
    Format format = Format::Unknown;
    /// Compares zero-to-one depth; stencil and depth bounds are disabled.
    bool testEnabled = false;
    /// Requires testEnabled. Disabled writes permit testing against depth written by earlier draws.
    bool writeEnabled = false;
    CompareOp compareOp = CompareOp::Less;
};

struct GraphicsPipelineDesc
{
    /// SPIR-V words borrowed for the duration of CreateGraphicsPipeline; the device copies them into a shader module.
    std::span<const uint32_t> shaderSpirv;
    const char* vertexEntryName = "MainVertex";
    const char* fragmentEntryName = "MainFragment";
    Format colorFormat = Format::R8G8B8A8Srgb;
    /// Borrowed for the duration of CreateGraphicsPipeline. Empty means the pipeline reads no vertex buffers.
    std::span<const VertexBinding> vertexBindings;
    /// Borrowed for the duration of CreateGraphicsPipeline. Locations must match the vertex shader inputs.
    std::span<const VertexAttribute> vertexAttributes;
    /// Set 0 bindings, borrowed only during creation. Sampled textures are fragment-only; empty requires no resource set.
    std::span<const ResourceBinding> resourceBindings;
    FrontFace frontFace = FrontFace::Clockwise;
    CullMode cullMode = CullMode::None;
    /// Straight alpha: RGB = src * src.a + dst * (1 - src.a), A = src.a + dst.a * (1 - src.a).
    bool alphaBlendEnabled = false;
    DepthState depth;
};

class GALPipelineState
{
public:
    GALPipelineState(const GALPipelineState&) = delete;
    GALPipelineState& operator=(const GALPipelineState&) = delete;
    virtual ~GALPipelineState() = default;

protected:
    GALPipelineState() = default;
};

}
