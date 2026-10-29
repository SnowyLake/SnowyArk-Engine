#include <cstdint>
#include <span>

#include <TestRunner.h>
#include <glm/mat4x4.hpp>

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
#include <Runtime/Rendering/RenderTransforms.h>
#include <Runtime/Shader/ShaderLibrary.h>

namespace SnowyArk
{

void TestRunner::RunDepthChecks(GALDevice& device, GALSwapChain& swapChain, ShaderLibrary& shaders, const GALTexture& texture, const GALSampler& sampler)
{
    const auto extent = swapChain.GetExtent();
    const auto preferred = device.GetDepthFormat();
    Require(preferred == Format::D32Sfloat || preferred == Format::D16Unorm, "Device selects a depth-only format");
    const Format formats[] { preferred, Format::D16Unorm };
    for (uint32_t formatIndex = 0; formatIndex < (preferred == Format::D16Unorm ? 1u : 2u); ++formatIndex)
    {
        const auto format = formats[formatIndex];
        TextureDesc depthDesc { .extent = extent, .format = format, .usage = TextureUsage::DepthAttachment };
        auto depth = device.CreateTexture(depthDesc);
        auto smallDepth = device.CreateTexture({ .extent = { 1, 1 }, .format = format, .usage = TextureUsage::DepthAttachment });
        Require(depth->GetUsage() == TextureUsage::DepthAttachment && depth->GetFormat() == format, "Depth texture preserves format and usage");
        depthDesc.initialData = std::as_bytes(std::span { &format, 1 });
        RequireThrows([&] { device.CreateTexture(depthDesc); }, "Depth attachments reject initial data");
        depthDesc.initialData = {};
        depthDesc.format = Format::R8G8B8A8Srgb;
        RequireThrows([&] { device.CreateTexture(depthDesc); }, "Depth attachments reject color format");
        depthDesc.format = format;
        depthDesc.usage = TextureUsage::Sampled;
        RequireThrows([&] { device.CreateTexture(depthDesc); }, "Sampled textures reject depth format");
        depthDesc.usage = static_cast<TextureUsage>(-1);
        RequireThrows([&] { device.CreateTexture(depthDesc); }, "Invalid texture usage is rejected");

        constexpr MeshVertex vertices[] {
            { .position = { -0.5f, -0.5f, 0.25f }, .uv = { 0, 1 } }, { .position = { 0.5f, -0.5f, 0.25f }, .uv = { 1, 1 } }, { .position = { 0, 0.5f, 0.25f }, .uv = { 0.5f, 0 } },
            { .position = { -0.5f, -0.5f, 0.75f }, .uv = { 0, 1 } }, { .position = { 0.5f, -0.5f, 0.75f }, .uv = { 1, 1 } }, { .position = { 0, 0.5f, 0.75f }, .uv = { 0.5f, 0 } },
        };
        auto vertexBuffer = device.CreateBuffer({ .usage = BufferUsage::Vertex, .initialData = std::as_bytes(std::span { vertices }) });
        constexpr VertexBinding vertexBinding { .stride = 32 };
        constexpr VertexAttribute attributes[] {
            { .location = 0, .format = Format::R32G32B32Sfloat },
            { .location = 1, .format = Format::R32G32B32Sfloat, .offset = 12 },
            { .location = 2, .format = Format::R32G32Sfloat, .offset = 24 },
        };
        constexpr ResourceBinding layout { .binding = 1, .type = ResourceType::SampledTexture, .stages = ShaderStages::Fragment };
        GraphicsPipelineDesc desc {
            .shaderSpirv = shaders.GetSpirv("Passes/TextureProbe.spv"),
            .colorFormat = swapChain.GetColorFormat(),
            .vertexBindings = std::span { &vertexBinding, 1 },
            .vertexAttributes = attributes,
            .resourceBindings = std::span { &layout, 1 },
            .depth = { .format = format, .testEnabled = true, .writeEnabled = true },
        };
        auto pipeline = device.CreateGraphicsPipeline(desc);
        desc.depth.writeEnabled = false;
        auto readOnly = device.CreateGraphicsPipeline(desc);
        desc.depth.testEnabled = false;
        auto disabled = device.CreateGraphicsPipeline(desc);
        desc.depth.writeEnabled = true;
        RequireThrows([&] { device.CreateGraphicsPipeline(desc); }, "Depth writes require testing");
        desc.depth = { .testEnabled = true };
        RequireThrows([&] { device.CreateGraphicsPipeline(desc); }, "Depth testing requires an attachment format");
        desc.depth = { .format = Format::R8G8B8A8Srgb };
        RequireThrows([&] { device.CreateGraphicsPipeline(desc); }, "Depth pipeline rejects color format");
        desc.depth = {};
        auto colorOnly = device.CreateGraphicsPipeline(desc);
        desc.depth = { .format = preferred == Format::D32Sfloat && format == Format::D16Unorm ? Format::D32Sfloat : Format::D16Unorm };
        auto alternate = device.CreateGraphicsPipeline(desc);
        SampledTextureBinding sampled { .binding = 1, .texture = depth.get(), .sampler = &sampler };
        RequireThrows([&] { device.CreateResourceSet(*pipeline, {}, std::span { &sampled, 1 }); }, "Depth attachments cannot be sampled");
        sampled.texture = &texture;
        auto resources = device.CreateResourceSet(*pipeline, {}, std::span { &sampled, 1 });
        auto readOnlyResources = device.CreateResourceSet(*readOnly, {}, std::span { &sampled, 1 });
        auto disabledResources = device.CreateResourceSet(*disabled, {}, std::span { &sampled, 1 });
        auto colorResources = device.CreateResourceSet(*colorOnly, {}, std::span { &sampled, 1 });
        auto alternateResources = device.CreateResourceSet(*alternate, {}, std::span { &sampled, 1 });
        glm::mat4 translated(1.0f);
        translated[3][0] = 0.25f;
        const RenderTransforms transforms { .model = translated, .view = translated, .projection = translated };
        auto uniform = device.CreateBuffer({ .usage = BufferUsage::Uniform, .initialData = std::as_bytes(std::span { &transforms, 1 }), .size = sizeof(transforms) });
        constexpr ResourceBinding transformLayout[] {
            { .binding = 0, .type = ResourceType::UniformBuffer, .stages = ShaderStages::Vertex },
            layout,
        };
        auto transformDesc = desc;
        transformDesc.shaderSpirv = shaders.GetSpirv("Passes/Triangle.spv");
        transformDesc.resourceBindings = transformLayout;
        transformDesc.depth = { .format = format };
        auto transformPipeline = device.CreateGraphicsPipeline(transformDesc);
        const UniformBufferBinding uniformBinding { .binding = 0, .buffer = uniform.get(), .size = sizeof(transforms) };
        auto transformResources = device.CreateResourceSet(*transformPipeline, std::span { &uniformBinding, 1 }, std::span { &sampled, 1 });
        const auto nativeDevice = dynamic_cast<const VulkanTexture&>(*depth).GetDevice();
        auto queries = nativeDevice.createQueryPoolUnique({ .queryType = vk::QueryType::eOcclusion, .queryCount = 10 });
        GpuCleanupWait cleanup { device };
        uint32_t rendered = 0;
        for (uint32_t attempt = 0; attempt < 16 && rendered < 2; ++attempt)
        {
            auto* commands = device.BeginFrame(swapChain);
            if (commands == nullptr)
            {
                continue;
            }
            const auto native = dynamic_cast<VulkanCommandBuffer&>(*commands).GetHandle();
            native.resetQueryPool(*queries, rendered == 0 ? 0u : 4u, rendered == 0 ? 10u : 4u);
            commands->TransitionToColorTarget();
            commands->BeginRendering({});
            commands->SetPipeline(*pipeline);
            commands->SetResourceSet(*resources);
            RequireThrows([&] { commands->Draw(3, 1); }, "Depth pipeline requires a depth attachment");
            commands->EndRendering();
            commands->TransitionToColorTarget();
            RequireThrows([&] { commands->BeginRendering({ .depth = { .texture = &texture } }); }, "Sampled texture cannot be a depth attachment");
            commands->TransitionTexture(*smallDepth, TextureState::DepthAttachment);
            RequireThrows([&] { commands->BeginRendering({ .depth = { .texture = smallDepth.get() } }); }, "Depth extent must match color target");
            commands->TransitionTexture(*depth, TextureState::DepthAttachment);
            commands->BeginRendering({ .depth = { .texture = depth.get(), .storeOp = AttachmentStoreOp::Store } });
            RequireThrows([&] { commands->BeginRendering({ .depth = { .texture = depth.get() } }); }, "Nested rendering is rejected");
            commands->SetViewport({ .width = static_cast<float>(extent.width), .height = static_cast<float>(extent.height) });
            commands->SetScissor({ .width = extent.width, .height = extent.height });
            commands->SetPipeline(*colorOnly);
            commands->SetResourceSet(*colorResources);
            RequireThrows([&] { commands->Draw(3, 1); }, "Color-only pipeline cannot draw with a depth attachment");
            if (desc.depth.format != format)
            {
                commands->SetPipeline(*alternate);
                commands->SetResourceSet(*alternateResources);
                RequireThrows([&] { commands->Draw(3, 1); }, "Disabled depth testing still requires matching attachment formats");
            }
            const auto draw = [&](const uint32_t query, const GALPipelineState& state, const GALResourceSet& bindings, const bool isFar)
            {
                commands->SetPipeline(state);
                commands->SetResourceSet(bindings);
                commands->SetVertexBuffer(*vertexBuffer, 0, isFar ? 3 * 32 : 0);
                native.beginQuery(*queries, query, {});
                commands->Draw(3, 1);
                native.endQuery(*queries, query);
            };
            if (rendered == 0)
            {
                draw(0, *pipeline, *resources, false);
                draw(1, *pipeline, *resources, true);
                draw(2, *pipeline, *resources, false);
                draw(3, *disabled, *disabledResources, true);
                // Only the correctly translated triangle reaches this region; transposing any MVP matrix misses it.
                commands->SetScissor(
                    { .x = static_cast<int32_t>(extent.width * 98 / 100), .y = static_cast<int32_t>(extent.height * 28 / 100), .width = extent.width / 100, .height = extent.height / 100 });
                draw(8, *transformPipeline, *transformResources, false);
            }
            else
            {
                draw(4, *readOnly, *readOnlyResources, false);
                draw(5, *pipeline, *resources, true);
                draw(6, *pipeline, *resources, false);
                draw(7, *readOnly, *readOnlyResources, true);
            }
            commands->EndRendering();
            if (rendered == 0)
            {
                commands->TransitionToColorTarget();
                commands->TransitionTexture(*depth, TextureState::DepthAttachment);
                commands->BeginRendering({ .color = { .loadOp = AttachmentLoadOp::Load }, .depth = { .texture = depth.get(), .loadOp = AttachmentLoadOp::Load } });
                commands->SetScissor({ .width = extent.width, .height = extent.height });
                draw(9, *pipeline, *resources, true);
                commands->EndRendering();
            }
            RequireThrows([&] { commands->Draw(3, 1); }, "Drawing after rendering ends is rejected");
            RequireThrows([&] { commands->EndRendering(); }, "Ending an inactive pass is rejected");
            commands->TransitionToPresent();
            device.EndFrame(swapChain);
            // This test deliberately reuses one image across slots; production owns one depth image per slot.
            device.WaitIdle();
            ++rendered;
        }
        Require(rendered == 2, "Depth probe submits both passes");
        if (rendered == 2)
        {
            uint64_t visible[10] {};
            const auto result = nativeDevice.getQueryPoolResults(*queries, 0, 10, sizeof(visible), visible, sizeof(uint64_t), vk::QueryResultFlagBits::e64);
            Require(result == vk::Result::eSuccess, "Depth visibility queries are available after completion");
            Require(visible[0] > 0 && visible[1] == 0 && visible[2] == 0, "Less rejects farther and equal-depth geometry");
            Require(visible[3] > 0, "Disabling depth testing makes farther geometry visible");
            Require(visible[4] > 0 && visible[5] > 0 && visible[6] > 0, "Reuse clears depth, read-only testing does not write, and nearer geometry passes");
            Require(visible[7] == 0, "Read-only depth testing still rejects occluded geometry");
            Require(visible[8] > 0, "GLM Uniform matrices reach the expected screen region through the production shader");
            Require(visible[9] == 0, "Store then Load preserves depth occlusion across passes");
            Log::Info("Depth visibility probe passed for {}.", format == Format::D32Sfloat ? "D32Sfloat" : "D16Unorm");
        }
    }
}

}
