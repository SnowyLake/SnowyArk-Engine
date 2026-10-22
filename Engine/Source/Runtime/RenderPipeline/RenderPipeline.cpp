#include <Runtime/RenderPipeline/RenderPipeline.h>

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
    if (m_Pipeline != nullptr || m_CompositionPipeline != nullptr || m_CompositionSampler != nullptr || m_VertexBuffer != nullptr || m_IndexBuffer != nullptr || m_Texture != nullptr ||
        m_Sampler != nullptr || !m_Frames.empty())
    {
        return false;
    }
    const auto mesh = MeshData::LoadObj(Path::ExecutableDirectory() / "Models/VikingRoom.obj");
    const auto image = ImageData::Load(Path::ExecutableDirectory() / "Textures/VikingRoom.png");
    auto texture = device.CreateTexture({ .extent = { image.width, image.height }, .initialData = image.pixels });
    auto sampler = device.CreateSampler({ .maxAnisotropy = 16.0f });
    if (texture == nullptr || sampler == nullptr)
    {
        return false;
    }

    BufferDesc vertexDesc;
    vertexDesc.usage = BufferUsage::Vertex;
    vertexDesc.initialData = std::as_bytes(std::span { mesh.vertices });
    BufferDesc indexDesc;
    indexDesc.usage = BufferUsage::Index;
    indexDesc.initialData = std::as_bytes(std::span { mesh.indices });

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

    constexpr ResourceBinding compositionLayout { .binding = 1, .type = ResourceType::SampledTexture, .stages = ShaderStages::Fragment };
    auto compositionPipeline =
        device.CreateGraphicsPipeline({ .shaderSpirv = shaders.GetSpirv("Passes/Composite.spv"), .colorFormat = swapChain.GetColorFormat(), .resourceBindings = std::span { &compositionLayout, 1 } });
    auto compositionSampler = device.CreateSampler({ .addressU = SamplerAddressMode::ClampToEdge, .addressV = SamplerAddressMode::ClampToEdge });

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
        FrameResources frame { .uniforms = std::move(uniforms), .resources = std::move(resources) };
        UpdateFrameTargets(device, frame, swapChain.GetExtent(), *compositionPipeline, *compositionSampler);
        frames.push_back(std::move(frame));
    }

    m_VertexBuffer = std::move(vertexBuffer);
    m_IndexBuffer = std::move(indexBuffer);
    m_IndexCount = static_cast<uint32_t>(mesh.indices.size());
    m_Texture = std::move(texture);
    m_Sampler = std::move(sampler);
    m_Pipeline = std::move(pipeline);
    m_CompositionPipeline = std::move(compositionPipeline);
    m_CompositionSampler = std::move(compositionSampler);
    m_Frames = std::move(frames);
    Log::Info("Loaded textured OBJ: {} unique vertices, {} UInt32 indices, sampler anisotropy {}.", mesh.vertices.size(), m_IndexCount, m_Sampler->GetDesc().maxAnisotropy);
    return true;
}

void RenderPipeline::Render(GALDevice& device, GALCommandBuffer& commandBuffer, const GALSwapChain& swapChain, const float rotationDegrees, const std::function<void(GALCommandBuffer&)>& drawOverlay)
{
    const Extent2D extent = swapChain.GetExtent();
    const auto transforms = RenderTransforms::Create(rotationDegrees, extent);
    auto& frame = m_Frames.at(commandBuffer.GetFrameIndex());
    UpdateFrameTargets(device, frame, extent, *m_CompositionPipeline, *m_CompositionSampler);
    frame.uniforms->Write(std::as_bytes(std::span { &transforms, 1 }));
    const Viewport viewport { .x = 0.0f, .y = static_cast<float>(extent.height), .width = static_cast<float>(extent.width), .height = -static_cast<float>(extent.height) };
    const Rect2D scissor { .x = 0, .y = 0, .width = extent.width, .height = extent.height };
    constexpr Color clearColor { .r = 0.08f, .g = 0.08f, .b = 0.10f, .a = 1.0f };

    commandBuffer.TransitionTexture(*frame.color, TextureState::ColorAttachment);
    commandBuffer.TransitionTexture(*frame.depth, TextureState::DepthAttachment);
    commandBuffer.BeginRendering({ .color = { .texture = frame.color.get(), .clearValue = clearColor }, .depth = { .texture = frame.depth.get() } });
    commandBuffer.SetPipeline(*m_Pipeline);
    commandBuffer.SetResourceSet(*frame.resources);
    commandBuffer.SetVertexBuffer(*m_VertexBuffer);
    commandBuffer.SetIndexBuffer(*m_IndexBuffer, IndexType::UInt32);
    commandBuffer.SetViewport(viewport);
    commandBuffer.SetScissor(scissor);
    commandBuffer.DrawIndexed(m_IndexCount, 1);
    commandBuffer.EndRendering();

    commandBuffer.TransitionTexture(*frame.color, TextureState::ShaderRead);
    commandBuffer.TransitionToColorTarget();
    commandBuffer.BeginRendering({});
    commandBuffer.SetPipeline(*m_CompositionPipeline);
    commandBuffer.SetResourceSet(*frame.composition);
    commandBuffer.SetViewport({ .width = static_cast<float>(extent.width), .height = static_cast<float>(extent.height) });
    commandBuffer.SetScissor(scissor);
    commandBuffer.Draw(3, 1);
    if (drawOverlay)
    {
        drawOverlay(commandBuffer);
    }
    commandBuffer.EndRendering();
    commandBuffer.TransitionToPresent();
}

void RenderPipeline::UpdateFrameTargets(GALDevice& device, FrameResources& frame, const Extent2D extent, const GALPipelineState& compositionPipeline, const GALSampler& sampler)
{
    if (frame.color != nullptr && frame.color->GetExtent().width == extent.width && frame.color->GetExtent().height == extent.height)
    {
        return;
    }
    auto color = device.CreateTexture({ .extent = extent, .usage = TextureUsage::ColorAttachment | TextureUsage::Sampled });
    auto depth = device.CreateTexture({ .extent = extent, .format = device.GetDepthFormat(), .usage = TextureUsage::DepthAttachment });
    const SampledTextureBinding binding { .binding = 1, .texture = color.get(), .sampler = &sampler };
    auto composition = device.CreateResourceSet(compositionPipeline, {}, std::span { &binding, 1 });
    // This slot has completed; release its old descriptor set before replacing the texture it borrows.
    frame.composition.reset();
    frame.color = std::move(color);
    frame.depth = std::move(depth);
    frame.composition = std::move(composition);
}

void RenderPipeline::Shutdown()
{
    m_Frames.clear();
    m_Pipeline.reset();
    m_CompositionPipeline.reset();
    m_CompositionSampler.reset();
    m_VertexBuffer.reset();
    m_IndexBuffer.reset();
    m_IndexCount = 0;
    m_Texture.reset();
    m_Sampler.reset();
}

}
