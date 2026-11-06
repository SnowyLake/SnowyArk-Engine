#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include <glm/mat4x4.hpp>

#include <Runtime/GAL/GALBuffer.h>
#include <Runtime/GAL/GALPipelineState.h>
#include <Runtime/GAL/GALResourceSet.h>
#include <Runtime/GAL/GALSampler.h>
#include <Runtime/GAL/GALTexture.h>
#include <Runtime/GAL/GraphicsTypes.h>
#include <Runtime/Mesh/MeshData.h>
#include <Runtime/Rendering/RenderView.h>

namespace SnowyArk
{

class GALCommandBuffer;
class GALDevice;
class ShaderLibrary;
class GALSwapChain;
class Scene;

class RenderPipeline
{
    friend class TestRunner;

public:
    using SceneOutput = std::function<void(const GALTexture&, uint32_t)>;

private:
    struct ObjectResources
    {
        std::unique_ptr<GALBuffer> uniforms;
        std::unique_ptr<GALResourceSet> resources;
    };
    struct FrameResources
    {
        std::vector<ObjectResources> objects;
        std::unique_ptr<GALTexture> depth;
        std::unique_ptr<GALTexture> color;
        std::unique_ptr<GALResourceSet> composition;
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
    std::unique_ptr<GALPipelineState> m_CompositionPipeline;
    std::unique_ptr<GALBuffer> m_VertexBuffer;
    std::unique_ptr<GALBuffer> m_IndexBuffer;
    uint32_t m_IndexCount = 0;
    std::unique_ptr<GALTexture> m_Texture;
    std::unique_ptr<GALSampler> m_Sampler;
    std::unique_ptr<GALSampler> m_CompositionSampler;
    std::vector<FrameResources> m_Frames;
    std::vector<glm::mat4> m_Models;

public:
    RenderPipeline();
    RenderPipeline(const RenderPipeline&) = delete;
    RenderPipeline& operator=(const RenderPipeline&) = delete;
    ~RenderPipeline();

    /// Loads shared rendering resources; frame-slot targets and composition bindings are created when first used.
    /// Returns false without replacing live resources when already initialized. Call Shutdown after GPU completion before reinitializing.
    [[nodiscard]] bool Initialize(GALDevice& device, ShaderLibrary& shaders, const GALSwapChain& swapChain);

    /// Renders active MeshRenderer + Transform entities after World::Update, then composites the completed slot into the swapchain.
    /// Call once per successful BeginFrame on the creating device; no Entity or component references are retained.
    /// Grows per-object bindings and replaces resized targets only in the completed slot, without extra GPU waits.
    /// Without sceneOutput, sceneViewport is clipped to the swapchain; with it, only width and height select the offscreen extent.
    /// An empty rectangle skips scene drawing; nullopt uses the swapchain extent.
    /// sceneOutput runs after the color transitions to ShaderRead, in the completed slot; its texture is borrowed until that slot is rebuilt or shutdown.
    /// The callback must not cache the texture across frames or swapchain recreation.
    /// drawOverlay is borrowed for this call and runs last inside the final color-only pass.
    void Render(GALDevice& device, GALCommandBuffer& commandBuffer, const GALSwapChain& swapChain, const Scene& scene, const std::function<void(GALCommandBuffer&)>& drawOverlay = {},
                std::optional<Rect2D> sceneViewport = std::nullopt, std::optional<RenderView> renderView = std::nullopt, const SceneOutput& sceneOutput = {});

    /// Releases pass resources. The creating device must still be alive, and GPU use must already have finished.
    void Shutdown();

private:
    static Rect2D ClipSceneViewport(std::optional<Rect2D> viewport, Extent2D extent);
    static void CollectModels(const Scene& scene, std::vector<glm::mat4>& models);
};

}
