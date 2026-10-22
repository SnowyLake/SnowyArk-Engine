#include <array>
#include <memory>
#include <utility>
#include <vector>

#include <TestRunner.h>

#include <Runtime/Core/Log.h>
#include <Runtime/GAL/GALBuffer.h>
#include <Runtime/GAL/GALDevice.h>
#include <Runtime/GAL/GALPipelineState.h>
#include <Runtime/GAL/GALResourceSet.h>
#include <Runtime/GAL/GALSampler.h>
#include <Runtime/GAL/GALSwapChain.h>
#include <Runtime/GAL/Vulkan/VulkanCommandBuffer.h>
#include <Runtime/GAL/Vulkan/VulkanTexture.h>
#include <Runtime/Mesh/MeshData.h>
#include <Runtime/RenderPipeline/RenderTransforms.h>
#include <Runtime/Shader/ShaderLibrary.h>

namespace SnowyArk
{

void TestRunner::RunResourceReplacementChecks(GALDevice& device, GALSwapChain& swapChain, ShaderLibrary& shaders)
{
    constexpr MeshVertex vertices[] { { .position = { -0.4f, -0.6f, 0.5f } }, { .position = { 0.4f, -0.6f, 0.5f } }, { .position = { 0, 0.6f, 0.5f } } };
    constexpr uint16_t indices[] { 0, 1, 2 };
    auto vertexBuffer = device.CreateBuffer({ .usage = BufferUsage::Vertex, .initialData = std::as_bytes(std::span { vertices }) });
    auto indexBuffer = device.CreateBuffer({ .usage = BufferUsage::Index, .initialData = std::as_bytes(std::span { indices }) });
    constexpr VertexBinding vertexBinding { .stride = sizeof(MeshVertex) };
    constexpr VertexAttribute attributes[] { { .location = 0, .format = Format::R32G32B32Sfloat },
                                             { .location = 1, .format = Format::R32G32B32Sfloat, .offset = 12 },
                                             { .location = 2, .format = Format::R32G32Sfloat, .offset = 24 } };
    constexpr ResourceBinding layout[] { { .binding = 0, .type = ResourceType::UniformBuffer, .stages = ShaderStages::Vertex },
                                         { .binding = 1, .type = ResourceType::SampledTexture, .stages = ShaderStages::Fragment } };
    auto pipeline = device.CreateGraphicsPipeline({ .shaderSpirv = shaders.GetSpirv("Passes/Triangle.spv"),
                                                    .colorFormat = Format::R8G8B8A8Unorm,
                                                    .vertexBindings = std::span { &vertexBinding, 1 },
                                                    .vertexAttributes = attributes,
                                                    .resourceBindings = layout });
    constexpr ResourceBinding probeLayout[] { { .binding = 0, .type = ResourceType::UniformBuffer, .stages = ShaderStages::Fragment }, layout[1] };
    auto probe = device.CreateGraphicsPipeline({ .shaderSpirv = shaders.GetSpirv("Passes/ColorProbe.spv"), .colorFormat = swapChain.GetColorFormat(), .resourceBindings = probeLayout });
    auto probeSampler = device.CreateSampler({ .minFilter = Filter::Nearest, .magFilter = Filter::Nearest });
    std::array<std::unique_ptr<GALTexture>, 2> textures;
    std::unique_ptr<GALSampler> sampler;
    struct ObjectBindings
    {
        std::unique_ptr<GALBuffer> uniform;
        std::unique_ptr<GALResourceSet> resources;
    };
    struct Frame
    {
        std::unique_ptr<GALTexture> color;
        std::array<ObjectBindings, 2> objects;
        std::array<std::unique_ptr<GALBuffer>, 4> expected;
        std::array<std::unique_ptr<GALResourceSet>, 4> probes;
        uint32_t visits = 0;
    };
    std::vector<Frame> frames(device.GetFrameCount());
    for (auto& frame : frames)
    {
        frame.color = device.CreateTexture({ .extent = { 64, 64 }, .format = Format::R8G8B8A8Unorm, .usage = TextureUsage::ColorAttachment | TextureUsage::Sampled });
        const SampledTextureBinding texture { .binding = 1, .texture = frame.color.get(), .sampler = probeSampler.get() };
        for (size_t index = 0; index < frame.probes.size(); ++index)
        {
            frame.expected[index] = device.CreateBuffer({ .usage = BufferUsage::Uniform, .size = sizeof(Color) });
            const UniformBufferBinding uniform { .buffer = frame.expected[index].get(), .size = sizeof(Color) };
            frame.probes[index] = device.CreateResourceSet(*probe, std::span { &uniform, 1 }, std::span { &texture, 1 });
        }
    }
    constexpr uint8_t pixels[3][2][4] { { { 255, 0, 0, 255 }, { 0, 255, 0, 255 } }, { { 0, 0, 255, 255 }, { 255, 255, 0, 255 } }, { { 64, 128, 192, 255 }, { 192, 64, 128, 255 } } };
    const uint32_t framesPerEpoch = device.GetFrameCount() * 2;
    const uint32_t queryCount = framesPerEpoch * 3 * 4;
    const auto nativeDevice = dynamic_cast<const VulkanTexture&>(*frames.front().color).GetDevice();
    auto queries = nativeDevice.createQueryPoolUnique({ .queryType = vk::QueryType::eOcclusion, .queryCount = queryCount });
    GpuCleanupWait cleanup { device };
    for (uint32_t epoch = 0; epoch < 3; ++epoch)
    {
        // Shared resources may be referenced by every slot. Drain submitted work before starting new recording.
        device.WaitIdle();
        std::array<std::unique_ptr<GALTexture>, 2> nextTextures;
        auto nextSampler = device.CreateSampler({ .minFilter = epoch == 1 ? Filter::Linear : Filter::Nearest, .magFilter = epoch == 1 ? Filter::Linear : Filter::Nearest });
        std::vector<std::array<ObjectBindings, 2>> nextObjects(frames.size());
        for (size_t object = 0; object < nextTextures.size(); ++object)
        {
            nextTextures[object] = device.CreateTexture({ .extent = { 1, 1 }, .format = Format::R8G8B8A8Unorm, .initialData = std::as_bytes(std::span { pixels[epoch][object] }) });
            const SampledTextureBinding texture { .binding = 1, .texture = nextTextures[object].get(), .sampler = nextSampler.get() };
            for (auto& objects : nextObjects)
            {
                objects[object].uniform = device.CreateBuffer({ .usage = BufferUsage::Uniform, .size = sizeof(RenderTransforms) });
                const UniformBufferBinding uniform { .buffer = objects[object].uniform.get(), .size = sizeof(RenderTransforms) };
                objects[object].resources = device.CreateResourceSet(*pipeline, std::span { &uniform, 1 }, std::span { &texture, 1 });
            }
        }
        // Prepare the entire replacement before publishing it; retire sets before any borrowed buffer/texture/sampler.
        for (size_t slot = 0; slot < frames.size(); ++slot)
        {
            auto& frame = frames[slot];
            frame.visits = 0;
            for (size_t object = 0; object < frame.objects.size(); ++object)
            {
                frame.objects[object].resources.reset();
                frame.objects[object].uniform = std::move(nextObjects[slot][object].uniform);
                frame.objects[object].resources = std::move(nextObjects[slot][object].resources);
            }
        }
        textures = std::move(nextTextures);
        sampler = std::move(nextSampler);

        uint32_t rendered = 0;
        for (uint32_t attempt = 0; attempt < framesPerEpoch * 8 && rendered < framesPerEpoch; ++attempt)
        {
            auto* commands = device.BeginFrame(swapChain);
            if (commands == nullptr)
            {
                continue;
            }
            auto& frame = frames.at(commands->GetFrameIndex());
            const bool reverse = (frame.visits + epoch) % 2 != 0;
            for (uint32_t object = 0; object < 2; ++object)
            {
                RenderTransforms transform { .model = glm::mat4(1.0f), .view = glm::mat4(1.0f), .projection = glm::mat4(1.0f) };
                transform.model[3][0] = (object == 0) != reverse ? -0.5f : 0.5f;
                frame.objects[object].uniform->Write(std::as_bytes(std::span { &transform, 1 }), 0);
            }
            Color expected[4] { {}, {}, { 0, 0, 0, 1 }, { 0, 0, 1, 1 } };
            for (uint32_t object = 0; object < 2; ++object)
            {
                const auto& pixel = pixels[epoch][object];
                expected[object] = { pixel[0] / 255.0f, pixel[1] / 255.0f, pixel[2] / 255.0f, 1 };
            }
            if (epoch != 0)
            {
                const auto& old = pixels[epoch - 1][0];
                expected[3] = { old[0] / 255.0f, old[1] / 255.0f, old[2] / 255.0f, 1 };
            }
            for (uint32_t index = 0; index < 4; ++index)
            {
                frame.expected[index]->Write(std::as_bytes(std::span { &expected[index], 1 }), 0);
            }
            const uint32_t firstQuery = (epoch * framesPerEpoch + rendered) * 4;
            const auto native = dynamic_cast<VulkanCommandBuffer&>(*commands).GetHandle();
            native.resetQueryPool(*queries, firstQuery, 4);
            commands->TransitionTexture(*frame.color, TextureState::ColorAttachment);
            commands->BeginRendering({ .color = { .texture = frame.color.get() } });
            commands->SetViewport({ .width = 64, .height = 64 });
            commands->SetScissor({ .width = 64, .height = 64 });
            commands->SetPipeline(*pipeline);
            commands->SetVertexBuffer(*vertexBuffer, 0, 0);
            commands->SetIndexBuffer(*indexBuffer, IndexType::UInt16, 0);
            for (const auto& object : frame.objects)
            {
                commands->SetResourceSet(*object.resources);
                commands->DrawIndexed(3, 1);
            }
            commands->EndRendering();
            commands->TransitionTexture(*frame.color, TextureState::ShaderRead);
            commands->TransitionToColorTarget();
            commands->BeginRendering({});
            const auto extent = swapChain.GetExtent();
            commands->SetViewport({ .width = static_cast<float>(extent.width), .height = static_cast<float>(extent.height) });
            commands->SetPipeline(*probe);
            for (uint32_t index = 0; index < 4; ++index)
            {
                const bool left = (index != 1) != reverse;
                const uint32_t center = index == 2 ? extent.width / 2 : extent.width * (left ? 1 : 3) / 4;
                commands->SetScissor(
                    { .x = static_cast<int32_t>(center - extent.width / 64), .y = static_cast<int32_t>(extent.height * 7 / 16), .width = extent.width / 32, .height = extent.height / 32 });
                commands->SetResourceSet(*frame.probes[index]);
                native.beginQuery(*queries, firstQuery + index, {});
                commands->Draw(3, 1);
                native.endQuery(*queries, firstQuery + index);
            }
            commands->EndRendering();
            commands->TransitionToPresent();
            device.EndFrame(swapChain);
            ++frame.visits;
            ++rendered;
        }
        Require(rendered == framesPerEpoch, "Multi-object drawing submits before and after resource replacement");
        for (const auto& frame : frames)
        {
            Require(frame.visits == 2, "Every frame slot reuses its independently writable object resources");
        }
    }
    device.WaitIdle();
    std::vector<uint64_t> visible(queryCount);
    Require(nativeDevice.getQueryPoolResults(*queries, 0, queryCount, visible.size() * sizeof(uint64_t), visible.data(), sizeof(uint64_t), vk::QueryResultFlagBits::e64) == vk::Result::eSuccess,
            "Resource-replacement color queries are available");
    for (uint32_t query = 0; query < queryCount; query += 4)
    {
        Require(visible[query] > 0 && visible[query + 1] > 0 && visible[query + 2] > 0, "Shared geometry preserves each object's transform/texture and the background");
        Require(visible[query + 3] == 0, "Wrong or retired texture color no longer appears in the object's region");
    }
    Log::Info("Multi-object color probes completed three resource generations across every frame slot.");
}

}
