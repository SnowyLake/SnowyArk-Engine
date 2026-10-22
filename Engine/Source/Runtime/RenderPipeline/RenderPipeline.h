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

    /// Loads the textured OBJ mesh and creates independent uniform, color/depth and composition resources for each in-flight slot.
    /// Returns false without replacing live resources when already initialized. Call Shutdown after GPU completion before reinitializing.
    [[nodiscard]] bool Initialize(GALDevice& device, ShaderLibrary& shaders, const GALSwapChain& swapChain);

    /// Renders the completed slot's model offscreen, then samples it into the swapchain; call once per successful BeginFrame on the creating device.
    /// Reallocates only that slot's targets and composition set on extent changes, without extra GPU waits.
    /// drawOverlay is borrowed for this call and runs last inside the final color-only pass.
    void Render(GALDevice& device, GALCommandBuffer& commandBuffer, const GALSwapChain& swapChain, float rotationDegrees = 0.0f, const std::function<void(GALCommandBuffer&)>& drawOverlay = {});

    /// Releases pass resources. The creating device must still be alive, and GPU use must already have finished.
    void Shutdown();

private:
    struct FrameResources
    {
        std::unique_ptr<GALBuffer> uniforms;
        std::unique_ptr<GALResourceSet> resources;
        std::unique_ptr<GALTexture> depth;
        std::unique_ptr<GALTexture> color;
        std::unique_ptr<GALResourceSet> composition;
    };
    static void UpdateFrameTargets(GALDevice& device, FrameResources& frame, Extent2D extent, const GALPipelineState& compositionPipeline, const GALSampler& sampler);
    static constexpr VertexBinding k_VertexBindings[] {
        { .binding = 0, .stride = sizeof(MeshVertex), .inputRate = VertexInputRate::PerVertex },
    };
    static constexpr VertexAttribute k_VertexAttributes[] {
        { .location = 0, .binding = 0, .format = Format::R32G32B32Sfloat, .offset = offsetof(MeshVertex, position) },
        { .location = 1, .binding = 0, .format = Format::R32G32B32Sfloat, .offset = offsetof(MeshVertex, color) },
        { .location = 2, .binding = 0, .format = Format::R32G32Sfloat, .offset = offsetof(MeshVertex, uv) },
    };

    std::unique_ptr<GALPipelineState> m_Pipeline;
    std::unique_ptr<GALPipelineState> m_CompositionPipeline;
    std::unique_ptr<GALBuffer> m_VertexBuffer;
    std::unique_ptr<GALBuffer> m_IndexBuffer;
    uint32_t m_IndexCount = 0;
    std::unique_ptr<GALTexture> m_Texture;
    std::unique_ptr<GALSampler> m_Sampler;
    std::unique_ptr<GALSampler> m_CompositionSampler;
    std::vector<FrameResources> m_Frames;
};

}
