#include <Runtime/Rendering/RenderPipeline.h>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include <Runtime/Core/Log.h>
#include <Runtime/Core/Path.h>
#include <Runtime/GAL/GALBuffer.h>
#include <Runtime/GAL/GALCommandBuffer.h>
#include <Runtime/GAL/GALDevice.h>
#include <Runtime/GAL/GALPipelineState.h>
#include <Runtime/GAL/GALSampler.h>
#include <Runtime/GAL/GALSwapChain.h>
#include <Runtime/GAL/GALTexture.h>
#include <Runtime/GAL/GraphicsTypes.h>
#include <Runtime/Mesh/MeshData.h>
#include <Runtime/Rendering/MeshRenderer.h>
#include <Runtime/Rendering/RenderTransforms.h>
#include <Runtime/Shader/ShaderLibrary.h>
#include <Runtime/Texture/ImageData.h>
#include <Runtime/Transform/Transform.h>
#include <Runtime/World/Scene.h>

namespace SnowyArk
{

RenderPipeline::RenderPipeline() = default;

RenderPipeline::~RenderPipeline()
{
    Shutdown();
}

bool RenderPipeline::Initialize(GALDevice& device, ShaderLibrary& shaders, const GALSwapChain& swapChain)
{
    if (m_Pipeline != nullptr)
    {
        return false;
    }
    const auto mesh = MeshData::LoadObj(Path::ExecutableDirectory() / "Models/VikingRoom.obj");
    const auto image = ImageData::Load(Path::ExecutableDirectory() / "Textures/VikingRoom.png");
    auto texture = device.CreateTexture({ .extent = { image.width, image.height }, .initialData = image.pixels });
    auto sampler = device.CreateSampler({ .maxAnisotropy = 16.0f });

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

    constexpr ResourceBinding compositionLayout { .binding = 1, .type = ResourceType::SampledTexture, .stages = ShaderStages::Fragment };
    auto compositionPipeline =
        device.CreateGraphicsPipeline({ .shaderSpirv = shaders.GetSpirv("Passes/Composite.spv"), .colorFormat = swapChain.GetColorFormat(), .resourceBindings = std::span { &compositionLayout, 1 } });
    auto compositionSampler = device.CreateSampler({ .addressU = SamplerAddressMode::ClampToEdge, .addressV = SamplerAddressMode::ClampToEdge });

    std::vector<FrameResources> frames;
    frames.reserve(device.GetFrameCount());
    for (uint32_t index = 0; index < device.GetFrameCount(); ++index)
    {
        FrameResources frame;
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

void RenderPipeline::Render(GALDevice& device, GALCommandBuffer& commandBuffer, const GALSwapChain& swapChain, const Scene& scene, const std::function<void(GALCommandBuffer&)>& drawOverlay,
                            const std::optional<Rect2D> sceneViewport)
{
    const Rect2D rect = ClipSceneViewport(sceneViewport, swapChain.GetExtent());
    auto& frame = m_Frames.at(commandBuffer.GetFrameIndex());
    constexpr Color clearColor { .r = 0.08f, .g = 0.08f, .b = 0.10f, .a = 1.0f };
    if (rect.width != 0 && rect.height != 0)
    {
        const Extent2D extent { .width = rect.width, .height = rect.height };
        CollectModels(scene, m_Models);
        UpdateFrameTargets(device, frame, extent, *m_CompositionPipeline, *m_CompositionSampler);
        while (frame.objects.size() < m_Models.size())
        {
            auto uniforms = device.CreateBuffer({ .usage = BufferUsage::Uniform, .size = sizeof(RenderTransforms) });
            const UniformBufferBinding binding { .binding = 0, .buffer = uniforms.get(), .size = sizeof(RenderTransforms) };
            const SampledTextureBinding textureBinding { .binding = 1, .texture = m_Texture.get(), .sampler = m_Sampler.get() };
            auto resources = device.CreateResourceSet(*m_Pipeline, std::span { &binding, 1 }, std::span { &textureBinding, 1 });
            frame.objects.push_back({ .uniforms = std::move(uniforms), .resources = std::move(resources) });
        }
        auto transforms = RenderTransforms::Create(glm::mat4(1.0f), extent);
        for (size_t index = 0; index < m_Models.size(); ++index)
        {
            transforms.SetModel(m_Models[index]);
            frame.objects[index].uniforms->Write(std::as_bytes(std::span { &transforms, 1 }));
        }
        const Viewport viewport { .x = 0.0f, .y = static_cast<float>(extent.height), .width = static_cast<float>(extent.width), .height = -static_cast<float>(extent.height) };
        const Rect2D scissor { .width = extent.width, .height = extent.height };

        commandBuffer.TransitionTexture(*frame.color, TextureState::ColorAttachment);
        commandBuffer.TransitionTexture(*frame.depth, TextureState::DepthAttachment);
        commandBuffer.BeginRendering({ .color = { .texture = frame.color.get(), .clearValue = clearColor }, .depth = { .texture = frame.depth.get() } });
        commandBuffer.SetPipeline(*m_Pipeline);
        commandBuffer.SetVertexBuffer(*m_VertexBuffer);
        commandBuffer.SetIndexBuffer(*m_IndexBuffer, IndexType::UInt32);
        commandBuffer.SetViewport(viewport);
        commandBuffer.SetScissor(scissor);
        for (size_t index = 0; index < m_Models.size(); ++index)
        {
            commandBuffer.SetResourceSet(*frame.objects[index].resources);
            commandBuffer.DrawIndexed(m_IndexCount, 1);
        }
        commandBuffer.EndRendering();
        commandBuffer.TransitionTexture(*frame.color, TextureState::ShaderRead);
    }
    commandBuffer.TransitionToColorTarget();
    commandBuffer.BeginRendering({ .color = { .clearValue = clearColor } });
    if (rect.width != 0 && rect.height != 0)
    {
        commandBuffer.SetPipeline(*m_CompositionPipeline);
        commandBuffer.SetResourceSet(*frame.composition);
        commandBuffer.SetViewport({ .x = static_cast<float>(rect.x), .y = static_cast<float>(rect.y), .width = static_cast<float>(rect.width), .height = static_cast<float>(rect.height) });
        commandBuffer.SetScissor(rect);
        commandBuffer.Draw(3, 1);
    }
    if (drawOverlay)
    {
        drawOverlay(commandBuffer);
    }
    commandBuffer.EndRendering();
    commandBuffer.TransitionToPresent();
}

void RenderPipeline::Shutdown()
{
    m_Models.clear();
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

Rect2D RenderPipeline::ClipSceneViewport(const std::optional<Rect2D> viewport, const Extent2D extent)
{
    if (!viewport)
    {
        return { .width = extent.width, .height = extent.height };
    }
    const int64_t left = std::max<int64_t>(viewport->x, 0);
    const int64_t top = std::max<int64_t>(viewport->y, 0);
    const int64_t right = std::min<int64_t>(static_cast<int64_t>(viewport->x) + viewport->width, extent.width);
    const int64_t bottom = std::min<int64_t>(static_cast<int64_t>(viewport->y) + viewport->height, extent.height);
    if (right <= left || bottom <= top)
    {
        return {};
    }
    return { .x = static_cast<int32_t>(left), .y = static_cast<int32_t>(top), .width = static_cast<uint32_t>(right - left), .height = static_cast<uint32_t>(bottom - top) };
}

void RenderPipeline::CollectModels(const Scene& scene, std::vector<glm::mat4>& models)
{
    models.clear();
    const auto view = scene.GetRegistry().view<const Transform, const MeshRenderer>();
    for (const auto handle : view)
    {
        if (scene.IsActive(handle))
        {
            models.push_back(view.get<const Transform>(handle).localToWorld);
        }
    }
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

}
