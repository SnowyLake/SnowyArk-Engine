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
#include <Runtime/Shader/ShaderLibrary.h>

namespace SnowyArk
{

void TestRunner::RunDrawingStateChecks(GALDevice& device, GALSwapChain& swapChain, ShaderLibrary& shaders)
{
    constexpr uint8_t pixels[] { 64, 128, 192, 128 };
    auto linear = device.CreateTexture({ .extent = { 1, 1 }, .format = Format::R8G8B8A8Unorm, .initialData = std::as_bytes(std::span { pixels }) });
    auto srgb = device.CreateTexture({ .extent = { 1, 1 }, .initialData = std::as_bytes(std::span { pixels }) });
    auto target = device.CreateTexture({ .extent = { 32, 32 }, .format = Format::R8G8B8A8Unorm, .usage = TextureUsage::ColorAttachment | TextureUsage::Sampled });
    auto depth = device.CreateTexture({ .extent = { 32, 32 }, .format = device.GetDepthFormat(), .usage = TextureUsage::DepthAttachment });
    auto sampler = device.CreateSampler({ .minFilter = Filter::Nearest, .magFilter = Filter::Nearest });
    constexpr ResourceBinding sampled { .binding = 1, .type = ResourceType::SampledTexture, .stages = ShaderStages::Fragment };
    GraphicsPipelineDesc desc { .shaderSpirv = shaders.GetSpirv("Passes/Composite.spv"), .colorFormat = Format::R8G8B8A8Unorm, .resourceBindings = std::span { &sampled, 1 } };
    desc.cullMode = static_cast<CullMode>(-1);
    RequireThrows([&] { device.CreateGraphicsPipeline(desc); }, "Invalid cull mode is rejected");
    desc.cullMode = CullMode::None;
    desc.depth.compareOp = static_cast<CompareOp>(-1);
    RequireThrows([&] { device.CreateGraphicsPipeline(desc); }, "Invalid depth comparison is rejected even with testing disabled");
    desc.depth.compareOp = CompareOp::Less;

    struct State
    {
        std::unique_ptr<GALPipelineState> pipeline;
        std::unique_ptr<GALResourceSet> resources;
    };
    std::vector<State> states;
    const auto addState = [&](const GALTexture& texture)
    {
        State state;
        state.pipeline = device.CreateGraphicsPipeline(desc);
        const SampledTextureBinding binding { .binding = 1, .texture = &texture, .sampler = sampler.get() };
        state.resources = device.CreateResourceSet(*state.pipeline, {}, std::span { &binding, 1 });
        states.push_back(std::move(state));
    };
    // Two source encodings, each drawn with and without straight-alpha blending.
    for (const auto* texture : { linear.get(), srgb.get() })
    {
        for (const bool blend : { false, true })
        {
            desc.alphaBlendEnabled = blend;
            addState(*texture);
        }
    }
    desc.alphaBlendEnabled = false;
    for (const auto frontFace : { FrontFace::Clockwise, FrontFace::CounterClockwise })
    {
        desc.frontFace = frontFace;
        for (const auto cullMode : { CullMode::None, CullMode::Front, CullMode::Back })
        {
            desc.cullMode = cullMode;
            addState(*linear);
        }
    }
    desc.cullMode = CullMode::None;
    constexpr CompareOp comparisons[] { CompareOp::Never,   CompareOp::Less,     CompareOp::Equal,          CompareOp::LessOrEqual,
                                        CompareOp::Greater, CompareOp::NotEqual, CompareOp::GreaterOrEqual, CompareOp::Always };
    for (const auto comparison : comparisons)
    {
        desc.depth = { .format = depth->GetFormat(), .testEnabled = true, .compareOp = comparison };
        addState(*linear);
    }
    desc.depth = {};
    desc.colorFormat = swapChain.GetColorFormat();
    addState(*linear);

    constexpr ResourceBinding probeLayout[] { { .binding = 0, .type = ResourceType::UniformBuffer, .stages = ShaderStages::Fragment }, sampled };
    auto probe = device.CreateGraphicsPipeline({ .shaderSpirv = shaders.GetSpirv("Passes/ColorProbe.spv"), .colorFormat = swapChain.GetColorFormat(), .resourceBindings = probeLayout });
    constexpr Color background { 0.2f, 0.4f, 0.6f, 0.3f };
    constexpr float alpha = 128.0f / 255.0f;
    constexpr Color decoded[] { { 64.0f / 255.0f, 128.0f / 255.0f, 192.0f / 255.0f, alpha }, { 0.05126946f, 0.2158605f, 0.5271151f, alpha } };
    std::array<std::unique_ptr<GALBuffer>, 4> uniforms;
    std::array<std::unique_ptr<GALResourceSet>, 4> probes;
    for (size_t index = 0; index < probes.size(); ++index)
    {
        auto expected = decoded[index / 2];
        if (index % 2 != 0)
        {
            expected = { expected.r * alpha + background.r * (1 - alpha), expected.g * alpha + background.g * (1 - alpha), expected.b * alpha + background.b * (1 - alpha),
                         alpha + background.a * (1 - alpha) };
        }
        uniforms[index] = device.CreateBuffer({ .usage = BufferUsage::Uniform, .initialData = std::as_bytes(std::span { &expected, 1 }), .size = sizeof(Color) });
        const UniformBufferBinding uniform { .buffer = uniforms[index].get(), .size = sizeof(Color) };
        const SampledTextureBinding binding { .binding = 1, .texture = target.get(), .sampler = sampler.get() };
        probes[index] = device.CreateResourceSet(*probe, std::span { &uniform, 1 }, std::span { &binding, 1 });
    }
    const auto nativeDevice = dynamic_cast<const VulkanTexture&>(*target).GetDevice();
    constexpr uint32_t queryCount = 4 + 6 + 8 * 3;
    auto queries = nativeDevice.createQueryPoolUnique({ .queryType = vk::QueryType::eOcclusion, .queryCount = queryCount });
    GpuCleanupWait cleanup { device };
    bool rendered = false;
    for (uint32_t attempt = 0; attempt < 16 && !rendered; ++attempt)
    {
        auto* commands = device.BeginFrame(swapChain);
        if (commands == nullptr)
        {
            continue;
        }
        const auto native = dynamic_cast<VulkanCommandBuffer&>(*commands).GetHandle();
        native.resetQueryPool(*queries, 0, queryCount);
        uint32_t query = 0;
        const auto queryDraw = [&]
        {
            native.beginQuery(*queries, query, {});
            commands->Draw(3, 1);
            native.endQuery(*queries, query++);
        };
        for (uint32_t index = 0; index < 18; ++index)
        {
            commands->TransitionTexture(*target, TextureState::ColorAttachment);
            RenderingDesc rendering { .color = { .texture = target.get(), .clearValue = background } };
            if (index >= 10)
            {
                commands->TransitionTexture(*depth, TextureState::DepthAttachment);
                rendering.depth = { .texture = depth.get(), .clearValue = 0.5f };
            }
            commands->BeginRendering(rendering);
            commands->SetViewport({ .width = 32, .height = 32 });
            commands->SetScissor({ .width = 32, .height = 32 });
            if (index == 0)
            {
                commands->SetPipeline(*states.back().pipeline);
                commands->SetResourceSet(*states.back().resources);
                RequireThrows([&] { commands->Draw(3, 1); }, "sRGB pipeline cannot draw into a UNorm attachment");
            }
            commands->SetPipeline(*states[index].pipeline);
            commands->SetResourceSet(*states[index].resources);
            if (index < 4)
            {
                commands->Draw(3, 1);
            }
            else if (index < 10)
            {
                queryDraw();
            }
            else
            {
                for (const float value : { 0.25f, 0.5f, 0.75f })
                {
                    commands->SetViewport({ .width = 32, .height = 32, .minDepth = value, .maxDepth = value });
                    queryDraw();
                }
            }
            commands->EndRendering();
            if (index < 4)
            {
                commands->TransitionTexture(*target, TextureState::ShaderRead);
                commands->TransitionToColorTarget();
                commands->BeginRendering({});
                const auto extent = swapChain.GetExtent();
                commands->SetViewport({ .width = static_cast<float>(extent.width), .height = static_cast<float>(extent.height) });
                commands->SetScissor({ .width = extent.width, .height = extent.height });
                RequireThrows([&] { commands->Draw(3, 1); }, "UNorm pipeline cannot draw into the sRGB swapchain");
                commands->SetPipeline(*probe);
                commands->SetResourceSet(*probes[index]);
                queryDraw();
                commands->EndRendering();
            }
        }
        commands->TransitionToPresent();
        device.EndFrame(swapChain);
        rendered = true;
    }
    device.WaitIdle();
    Require(rendered, "Drawing-state probes submit a frame");
    if (rendered)
    {
        std::array<uint64_t, queryCount> visible {};
        Require(nativeDevice.getQueryPoolResults(*queries, 0, queryCount, sizeof(visible), visible.data(), sizeof(uint64_t), vk::QueryResultFlagBits::e64) == vk::Result::eSuccess,
                "Drawing-state queries are available");
        for (uint32_t index = 0; index < 4; ++index)
        {
            Require(visible[index] > 0, "RGBA8 encoding and straight-alpha RGB/alpha match the expected sampled color");
        }
        constexpr bool cullVisible[] { true, false, true, true, true, false };
        for (uint32_t index = 0; index < 6; ++index)
        {
            Require((visible[4 + index] > 0) == cullVisible[index], "Cull mode respects front-face winding");
        }
        constexpr bool depthVisible[][3] { { false, false, false }, { true, false, false }, { false, true, false }, { true, true, false },
                                           { false, false, true },  { true, false, true },  { false, true, true },  { true, true, true } };
        for (uint32_t index = 0; index < 8; ++index)
        {
            for (uint32_t relation = 0; relation < 3; ++relation)
            {
                Require((visible[10 + index * 3 + relation] > 0) == depthVisible[index][relation], "Depth comparison handles less, equal and greater fragments");
            }
        }
        Log::Info("Drawing-state probes completed: linear/sRGB sampling, alpha blending, culling and all depth comparisons.");
    }
}

}
