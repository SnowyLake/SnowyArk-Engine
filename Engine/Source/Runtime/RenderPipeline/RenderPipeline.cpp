#include <Runtime/RenderPipeline/RenderPipeline.h>

#include <cstddef>
#include <span>
#include <utility>

#include <Runtime/Core/Log.h>
#include <Runtime/Core/Path.h>
#include <Runtime/GAL/GALBuffer.h>
#include <Runtime/GAL/GALCommandBuffer.h>
#include <Runtime/GAL/GALDevice.h>
#include <Runtime/GAL/GALPipelineState.h>
#include <Runtime/GAL/GALSwapChain.h>
#include <Runtime/GAL/GraphicsTypes.h>
#include <Runtime/Image/ImageData.h>
#include <Runtime/RenderPipeline/RenderTransforms.h>
#include <Runtime/Shader/ShaderLibrary.h>

namespace SnowyArk
{

RenderPipeline::RenderPipeline() = default;

RenderPipeline::~RenderPipeline()
{
    Shutdown();
}

bool RenderPipeline::Initialize(GALDevice& device, ShaderLibrary& shaders, const GALSwapChain& swapChain)
{
    if (m_Pipeline != nullptr || m_VertexBuffer != nullptr || m_IndexBuffer != nullptr || m_Texture != nullptr || m_Sampler != nullptr || !m_Frames.empty())
    {
        return false;
    }
    static_assert(sizeof(Vertex) == 32);
    static_assert(offsetof(Vertex, position) == 0);
    static_assert(offsetof(Vertex, color) == 12);
    static_assert(offsetof(Vertex, uv) == 24);

    const auto image = ImageData::Load(Path::ExecutableDirectory() / "Textures/Checker.png");
    auto texture = device.CreateTexture({ .extent = { image.width, image.height }, .initialData = image.pixels });
    auto sampler = device.CreateSampler({ .maxAnisotropy = 16.0f });
    if (texture == nullptr || sampler == nullptr)
    {
        return false;
    }

    BufferDesc vertexDesc;
    vertexDesc.usage = BufferUsage::Vertex;
    vertexDesc.initialData = std::as_bytes(std::span { k_Vertices });
    BufferDesc indexDesc;
    indexDesc.usage = BufferUsage::Index;
    indexDesc.initialData = std::as_bytes(std::span { k_Indices });

    std::unique_ptr<GALBuffer> vertexBuffer = device.CreateBuffer(vertexDesc);
    std::unique_ptr<GALBuffer> indexBuffer = device.CreateBuffer(indexDesc);
    if (vertexBuffer == nullptr || indexBuffer == nullptr)
    {
        return false;
    }

    GraphicsPipelineDesc desc;
    desc.shaderSpirv = shaders.GetSpirv("Passes/Triangle.spv");
    desc.vertexEntryName = "MainVertex";
    desc.fragmentEntryName = "MainFragment";
    desc.colorFormat = swapChain.GetColorFormat();
    desc.vertexBindings = k_VertexBindings;
    desc.vertexAttributes = k_VertexAttributes;
    constexpr ResourceBinding resourceBindings[] {
        { .binding = 0, .type = ResourceType::UniformBuffer, .stages = ShaderStages::Vertex },
        { .binding = 1, .type = ResourceType::SampledTexture, .stages = ShaderStages::Fragment },
    };
    desc.resourceBindings = resourceBindings;
    desc.frontFace = FrontFace::CounterClockwise;
    desc.depth = { .format = device.GetDepthFormat(), .testEnabled = true, .writeEnabled = true };
    std::unique_ptr<GALPipelineState> pipeline = device.CreateGraphicsPipeline(desc);
    if (pipeline == nullptr)
    {
        return false;
    }

    std::vector<FrameResources> frames;
    frames.reserve(device.GetFrameCount());
    for (uint32_t index = 0; index < device.GetFrameCount(); ++index)
    {
        auto uniforms = device.CreateBuffer({ .usage = BufferUsage::Uniform, .size = sizeof(RenderTransforms) });
        if (uniforms == nullptr)
        {
            return false;
        }
        const UniformBufferBinding binding { .binding = 0, .buffer = uniforms.get(), .size = sizeof(RenderTransforms) };
        const SampledTextureBinding textureBinding { .binding = 1, .texture = texture.get(), .sampler = sampler.get() };
        auto resources = device.CreateResourceSet(*pipeline, std::span { &binding, 1 }, std::span { &textureBinding, 1 });
        if (resources == nullptr)
        {
            return false;
        }
        auto depth = device.CreateTexture({ .extent = swapChain.GetExtent(), .format = desc.depth.format, .usage = TextureUsage::DepthAttachment });
        frames.push_back({ .uniforms = std::move(uniforms), .resources = std::move(resources), .depth = std::move(depth) });
    }

    m_VertexBuffer = std::move(vertexBuffer);
    m_IndexBuffer = std::move(indexBuffer);
    m_Texture = std::move(texture);
    m_Sampler = std::move(sampler);
    m_Pipeline = std::move(pipeline);
    m_Frames = std::move(frames);
    m_StartTime = std::chrono::steady_clock::now();
    Log::Info("Created overlapping textured quads with per-frame depth and uniforms, sampler anisotropy {}.", m_Sampler->GetDesc().maxAnisotropy);
    return true;
}

void RenderPipeline::Render(GALDevice& device, GALCommandBuffer& commandBuffer, const GALSwapChain& swapChain)
{
    const Extent2D extent = swapChain.GetExtent();
    const float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - m_StartTime).count();
    const auto transforms = RenderTransforms::Create(elapsed, extent);
    auto& frame = m_Frames.at(commandBuffer.GetFrameIndex());
    if (frame.depth->GetExtent().width != extent.width || frame.depth->GetExtent().height != extent.height)
    {
        // BeginFrame has waited for this slot, so replacing its depth image cannot invalidate pending GPU work.
        frame.depth = device.CreateTexture({ .extent = extent, .format = frame.depth->GetFormat(), .usage = TextureUsage::DepthAttachment });
    }
    frame.uniforms->Write(std::as_bytes(std::span { &transforms, 1 }));
    const Viewport viewport { .x = 0.0f, .y = static_cast<float>(extent.height), .width = static_cast<float>(extent.width), .height = -static_cast<float>(extent.height) };
    const Rect2D scissor { .x = 0, .y = 0, .width = extent.width, .height = extent.height };
    constexpr Color clearColor { .r = 0.08f, .g = 0.08f, .b = 0.10f, .a = 1.0f };
    constexpr uint32_t indexCount = sizeof(k_Indices) / sizeof(uint16_t);

    commandBuffer.TransitionToColorTarget();
    commandBuffer.BeginRendering(clearColor, frame.depth.get());
    commandBuffer.SetPipeline(*m_Pipeline);
    commandBuffer.SetResourceSet(*frame.resources);
    commandBuffer.SetVertexBuffer(*m_VertexBuffer);
    commandBuffer.SetIndexBuffer(*m_IndexBuffer, IndexType::UInt16);
    commandBuffer.SetViewport(viewport);
    commandBuffer.SetScissor(scissor);
    commandBuffer.DrawIndexed(indexCount, 1);
    commandBuffer.EndRendering();
    commandBuffer.TransitionToPresent();
}

void RenderPipeline::Shutdown()
{
    m_Frames.clear();
    m_Pipeline.reset();
    m_VertexBuffer.reset();
    m_IndexBuffer.reset();
    m_Texture.reset();
    m_Sampler.reset();
}

}
