#include <array>
#include <memory>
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
#include <Runtime/Shader/ShaderLibrary.h>

namespace SnowyArk
{

void TestRunner::RunOffscreenChecks(GALDevice& device, GALSwapChain& swapChain, ShaderLibrary& shaders)
{
    constexpr uint8_t green[] { 0, 255, 0, 255 };
    constexpr Color expected[] { { 0, 1, 0, 1 }, { 0.25f, 0.5f, 0.75f, 1 }, { 1, 0, 0, 1 } };
    auto source = device.CreateTexture({ .extent = { 1, 1 }, .usage = TextureUsage::ColorAttachment | TextureUsage::Sampled, .initialData = std::as_bytes(std::span { green }) });
    auto colorOnly = device.CreateTexture({ .extent = { 1, 1 }, .usage = TextureUsage::ColorAttachment });
    auto sampler = device.CreateSampler({ .minFilter = Filter::Nearest, .magFilter = Filter::Nearest, .addressU = SamplerAddressMode::ClampToEdge, .addressV = SamplerAddressMode::ClampToEdge });
    constexpr ResourceBinding sampledLayout { .binding = 1, .type = ResourceType::SampledTexture, .stages = ShaderStages::Fragment };
    auto composite =
        device.CreateGraphicsPipeline({ .shaderSpirv = shaders.GetSpirv("Passes/Composite.spv"), .colorFormat = swapChain.GetColorFormat(), .resourceBindings = std::span { &sampledLayout, 1 } });
    constexpr ResourceBinding probeLayout[] {
        { .binding = 0, .type = ResourceType::UniformBuffer, .stages = ShaderStages::Fragment },
        sampledLayout,
    };
    auto probe = device.CreateGraphicsPipeline({ .shaderSpirv = shaders.GetSpirv("Passes/ColorProbe.spv"), .colorFormat = swapChain.GetColorFormat(), .resourceBindings = probeLayout });
    std::array<std::unique_ptr<GALBuffer>, 3> uniforms;
    for (size_t index = 0; index < uniforms.size(); ++index)
    {
        uniforms[index] = device.CreateBuffer({ .usage = BufferUsage::Uniform, .initialData = std::as_bytes(std::span { &expected[index], 1 }), .size = sizeof(Color) });
    }
    const SampledTextureBinding sourceBinding { .binding = 1, .texture = source.get(), .sampler = sampler.get() };
    auto sourceSet = device.CreateResourceSet(*composite, {}, std::span { &sourceBinding, 1 });
    struct FrameTargets
    {
        std::unique_ptr<GALTexture> first;
        std::unique_ptr<GALTexture> second;
        std::unique_ptr<GALResourceSet> firstSet;
        std::array<std::unique_ptr<GALResourceSet>, 3> probes;
        bool used = false;
    };
    std::vector<FrameTargets> frames(device.GetFrameCount());
    for (auto& frame : frames)
    {
        frame.first = device.CreateTexture({ .extent = { 64, 64 }, .usage = TextureUsage::ColorAttachment | TextureUsage::Sampled });
        frame.second = device.CreateTexture({ .extent = { 32, 32 }, .usage = TextureUsage::ColorAttachment | TextureUsage::Sampled });
        SampledTextureBinding binding { .binding = 1, .texture = frame.first.get(), .sampler = sampler.get() };
        frame.firstSet = device.CreateResourceSet(*composite, {}, std::span { &binding, 1 });
        binding.texture = frame.second.get();
        for (size_t index = 0; index < frame.probes.size(); ++index)
        {
            const UniformBufferBinding uniform { .binding = 0, .buffer = uniforms[index].get(), .size = sizeof(Color) };
            frame.probes[index] = device.CreateResourceSet(*probe, std::span { &uniform, 1 }, std::span { &binding, 1 });
        }
    }
    const auto frameCount = device.GetFrameCount() * 2;
    const auto nativeDevice = dynamic_cast<const VulkanTexture&>(*source).GetDevice();
    auto queries = nativeDevice.createQueryPoolUnique({ .queryType = vk::QueryType::eOcclusion, .queryCount = frameCount * 4 });
    GpuCleanupWait cleanup { device };
    uint32_t rendered = 0;
    for (uint32_t attempt = 0; attempt < frameCount * 8 && rendered < frameCount; ++attempt)
    {
        auto* commands = device.BeginFrame(swapChain);
        if (commands == nullptr)
        {
            continue;
        }
        auto& frame = frames.at(commands->GetFrameIndex());
        const auto native = dynamic_cast<VulkanCommandBuffer&>(*commands).GetHandle();
        native.resetQueryPool(*queries, rendered * 4, 4);
        if (!frame.used)
        {
            RequireThrows([&] { commands->TransitionTexture(*frame.first, TextureState::ShaderRead); }, "Uninitialized color cannot be sampled");
            RequireThrows([&] { commands->TransitionTexture(*colorOnly, TextureState::ShaderRead); }, "Color-only usage cannot be sampled");
            RequireThrows([&] { commands->TransitionTexture(*frame.first, TextureState::DepthAttachment); }, "Color cannot transition to depth");
            RequireThrows([&] { commands->TransitionTexture(*frame.first, TextureState::Present); }, "Owned textures cannot be presented");
            RequireThrows([&] { commands->BeginRendering({ .color = { .texture = frame.first.get() } }); }, "Attachments require an explicit state transition");
        }
        commands->TransitionTexture(*frame.first, TextureState::ColorAttachment);
        if (!frame.used)
        {
            RequireThrows([&] { commands->BeginRendering({ .color = { .texture = frame.first.get(), .loadOp = AttachmentLoadOp::Load } }); }, "Uninitialized color cannot be loaded");
            RequireThrows([&] { commands->BeginRendering({ .color = { .texture = frame.first.get(), .loadOp = static_cast<AttachmentLoadOp>(-1) } }); }, "Unknown load operations are rejected");
        }
        commands->BeginRendering({ .color = { .texture = frame.first.get(), .clearValue = expected[1] } });
        RequireThrows([&] { commands->TransitionTexture(*frame.first, TextureState::ColorAttachment); }, "Transitions inside a pass are rejected");
        commands->EndRendering();
        commands->TransitionTexture(*frame.first, TextureState::ColorAttachment);
        commands->BeginRendering({ .color = { .texture = frame.first.get(), .loadOp = AttachmentLoadOp::Load } });
        commands->SetPipeline(*composite);
        commands->SetResourceSet(*frame.firstSet);
        RequireThrows([&] { commands->Draw(3, 1); }, "Sampling the active color attachment is rejected");
        commands->SetResourceSet(*sourceSet);
        commands->SetViewport({ .width = 64, .height = 64 });
        commands->SetScissor({ .width = 32, .height = 32 });
        commands->Draw(3, 1);
        commands->EndRendering();
        commands->TransitionTexture(*frame.first, TextureState::ShaderRead);

        commands->TransitionTexture(*frame.second, TextureState::ColorAttachment);
        commands->BeginRendering({ .color = { .texture = frame.second.get(), .loadOp = AttachmentLoadOp::DontCare } });
        commands->SetPipeline(*composite);
        commands->SetResourceSet(*frame.firstSet);
        commands->SetViewport({ .width = 32, .height = 32 });
        commands->SetScissor({ .width = 32, .height = 32 });
        commands->Draw(3, 1);
        commands->EndRendering();
        commands->TransitionTexture(*frame.second, TextureState::ShaderRead);

        commands->TransitionToColorTarget();
        commands->BeginRendering({});
        const auto extent = swapChain.GetExtent();
        commands->SetViewport({ .width = static_cast<float>(extent.width), .height = static_cast<float>(extent.height) });
        commands->SetPipeline(*probe);
        for (uint32_t index = 0; index < 4; ++index)
        {
            commands->SetResourceSet(*frame.probes[index == 3 ? 2 : index == 0 ? 0 : 1]);
            commands->SetScissor({ .x = static_cast<int32_t>(extent.width * (index == 1 ? 5 : 1) / 8),
                                   .y = static_cast<int32_t>(extent.height * (index == 2 ? 5 : 1) / 8),
                                   .width = extent.width / 8,
                                   .height = extent.height / 8 });
            native.beginQuery(*queries, rendered * 4 + index, {});
            commands->Draw(3, 1);
            native.endQuery(*queries, rendered * 4 + index);
        }
        commands->EndRendering();
        if (rendered + 1 == frameCount)
        {
            commands->TransitionTexture(*frame.second, TextureState::ColorAttachment);
            commands->BeginRendering({ .color = { .texture = frame.second.get(), .storeOp = AttachmentStoreOp::DontCare } });
            commands->EndRendering();
            RequireThrows([&] { commands->TransitionTexture(*frame.second, TextureState::ShaderRead); }, "Discarded contents cannot be sampled");
            RequireThrows([&] { commands->BeginRendering({ .color = { .texture = frame.second.get(), .loadOp = AttachmentLoadOp::Load } }); }, "Discarded contents cannot be loaded");
        }
        commands->TransitionToPresent();
        device.EndFrame(swapChain);
        frame.used = true;
        ++rendered;
    }
    device.WaitIdle();
    Require(rendered == frameCount, "Offscreen probe reuses every frame slot");
    if (rendered == frameCount)
    {
        std::vector<uint64_t> visible(frameCount * 4);
        const auto result = nativeDevice.getQueryPoolResults(*queries, 0, frameCount * 4, visible.size() * sizeof(uint64_t), visible.data(), sizeof(uint64_t), vk::QueryResultFlagBits::e64);
        Require(result == vk::Result::eSuccess, "Offscreen color queries are available after completion");
        for (uint32_t index = 0; index < frameCount; ++index)
        {
            Require(visible[index * 4] > 0 && visible[index * 4 + 1] > 0 && visible[index * 4 + 2] > 0, "Offscreen sampling preserves drawn color, loaded clear color, orientation and sRGB values");
            Require(visible[index * 4 + 3] == 0, "Wrong expected color discards every fragment");
        }
        Log::Info("Offscreen color probe completed {} frames with attachment reuse and sampled composition.", rendered);
    }
}

}
