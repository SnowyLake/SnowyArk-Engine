#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include <Runtime/GAL/GALBuffer.h>
#include <Runtime/GAL/GALPipelineState.h>
#include <Runtime/GAL/GALResourceSet.h>
#include <Runtime/GAL/GALSampler.h>
#include <Runtime/GAL/GALTexture.h>

namespace SnowyArk
{

class GALCommandBuffer;
class GALDevice;
class ShaderLibrary;
class GALSwapChain;

class RenderPipeline
{
public:
    RenderPipeline();
    RenderPipeline(const RenderPipeline&) = delete;
    RenderPipeline& operator=(const RenderPipeline&) = delete;
    ~RenderPipeline();

    /// Creates the textured depth-tested geometry, sampling state, and independent uniform/depth resources for each in-flight slot.
    /// Returns false without replacing live resources when already initialized. Call Shutdown after GPU completion before reinitializing.
    [[nodiscard]] bool Initialize(GALDevice& device, ShaderLibrary& shaders, const GALSwapChain& swapChain);

    /// Updates the completed slot's MVP and records two overlapping textured quads; call once per successful BeginFrame on the creating device.
    /// Arguments are borrowed for this call. Reallocates only the completed slot's depth image on extent changes, without extra GPU waits.
    void Render(GALDevice& device, GALCommandBuffer& commandBuffer, const GALSwapChain& swapChain);

    /// Releases pass resources. The creating device must still be alive, and GPU use must already have finished.
    void Shutdown();

private:
    struct FrameResources
    {
        std::unique_ptr<GALBuffer> uniforms;
        std::unique_ptr<GALResourceSet> resources;
        std::unique_ptr<GALTexture> depth;
    };
    struct Vertex
    {
        float position[3];
        float color[3];
        float uv[2];
    };

    static constexpr Vertex k_Vertices[] {
        { .position = { -0.5f, -0.5f, 0.0f }, .color = { 1.0f, 1.0f, 1.0f }, .uv = { 0.0f, 1.0f } },  { .position = { 0.5f, -0.5f, 0.0f }, .color = { 1.0f, 1.0f, 1.0f }, .uv = { 1.0f, 1.0f } },
        { .position = { 0.5f, 0.5f, 0.0f }, .color = { 1.0f, 1.0f, 1.0f }, .uv = { 1.0f, 0.0f } },    { .position = { -0.5f, 0.5f, 0.0f }, .color = { 1.0f, 1.0f, 1.0f }, .uv = { 0.0f, 0.0f } },
        { .position = { -0.5f, -0.5f, -0.5f }, .color = { 0.5f, 0.7f, 1.0f }, .uv = { 0.0f, 1.0f } }, { .position = { 0.5f, -0.5f, -0.5f }, .color = { 0.5f, 0.7f, 1.0f }, .uv = { 1.0f, 1.0f } },
        { .position = { 0.5f, 0.5f, -0.5f }, .color = { 0.5f, 0.7f, 1.0f }, .uv = { 1.0f, 0.0f } },   { .position = { -0.5f, 0.5f, -0.5f }, .color = { 0.5f, 0.7f, 1.0f }, .uv = { 0.0f, 0.0f } },
    };
    static constexpr uint16_t k_Indices[] { 0, 1, 2, 2, 3, 0, 4, 5, 6, 6, 7, 4 };
    static constexpr VertexBinding k_VertexBindings[] {
        { .binding = 0, .stride = sizeof(Vertex), .inputRate = VertexInputRate::PerVertex },
    };
    static constexpr VertexAttribute k_VertexAttributes[] {
        { .location = 0, .binding = 0, .format = Format::R32G32B32Sfloat, .offset = offsetof(Vertex, position) },
        { .location = 1, .binding = 0, .format = Format::R32G32B32Sfloat, .offset = offsetof(Vertex, color) },
        { .location = 2, .binding = 0, .format = Format::R32G32Sfloat, .offset = offsetof(Vertex, uv) },
    };

    std::unique_ptr<GALPipelineState> m_Pipeline;
    std::unique_ptr<GALBuffer> m_VertexBuffer;
    std::unique_ptr<GALBuffer> m_IndexBuffer;
    std::unique_ptr<GALTexture> m_Texture;
    std::unique_ptr<GALSampler> m_Sampler;
    std::vector<FrameResources> m_Frames;
    std::chrono::steady_clock::time_point m_StartTime;
};

}
