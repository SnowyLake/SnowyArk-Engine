#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include <Runtime/GAL/GALBuffer.h>
#include <Runtime/GAL/GALPipelineState.h>
#include <Runtime/GAL/GALResourceSet.h>
#include <Runtime/GAL/GALSampler.h>
#include <Runtime/GAL/GALTexture.h>
#include <Runtime/Mesh/MeshData.h>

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

    /// Loads and uploads the textured OBJ mesh, sampling state, and independent uniform/depth resources for each in-flight slot.
    /// Returns false without replacing live resources when already initialized. Call Shutdown after GPU completion before reinitializing.
    [[nodiscard]] bool Initialize(GALDevice& device, ShaderLibrary& shaders, const GALSwapChain& swapChain);

    /// Updates the completed slot's MVP and records the textured model; call once per successful BeginFrame on the creating device.
    /// Arguments are borrowed for this call. Reallocates only the completed slot's depth image on extent changes, without extra GPU waits.
    /// drawOverlay is borrowed for this call and runs last inside the active pass, before presentation transitions.
    void Render(GALDevice& device, GALCommandBuffer& commandBuffer, const GALSwapChain& swapChain, float rotationDegrees = 0.0f, const std::function<void(GALCommandBuffer&)>& drawOverlay = {});

    /// Releases pass resources. The creating device must still be alive, and GPU use must already have finished.
    void Shutdown();

private:
    struct FrameResources
    {
        std::unique_ptr<GALBuffer> uniforms;
        std::unique_ptr<GALResourceSet> resources;
        std::unique_ptr<GALTexture> depth;
    };
    static constexpr VertexBinding k_VertexBindings[] {
        { .binding = 0, .stride = sizeof(MeshVertex), .inputRate = VertexInputRate::PerVertex },
    };
    static constexpr VertexAttribute k_VertexAttributes[] {
        { .location = 0, .binding = 0, .format = Format::R32G32B32Sfloat, .offset = offsetof(MeshVertex, position) },
        { .location = 1, .binding = 0, .format = Format::R32G32B32Sfloat, .offset = offsetof(MeshVertex, color) },
        { .location = 2, .binding = 0, .format = Format::R32G32Sfloat, .offset = offsetof(MeshVertex, uv) },
    };

    std::unique_ptr<GALPipelineState> m_Pipeline;
    std::unique_ptr<GALBuffer> m_VertexBuffer;
    std::unique_ptr<GALBuffer> m_IndexBuffer;
    uint32_t m_IndexCount = 0;
    std::unique_ptr<GALTexture> m_Texture;
    std::unique_ptr<GALSampler> m_Sampler;
    std::vector<FrameResources> m_Frames;
};

}
