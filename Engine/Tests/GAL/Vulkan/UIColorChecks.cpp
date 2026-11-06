#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

#include <TestRunner.h>
#include <imgui.h>

#include <Editor/UI/EditorUI.h>
#include <Runtime/GAL/GALBuffer.h>
#include <Runtime/GAL/GALCommandBuffer.h>
#include <Runtime/GAL/GALDevice.h>
#include <Runtime/GAL/GALPipelineState.h>
#include <Runtime/GAL/GALResourceSet.h>
#include <Runtime/GAL/GALSampler.h>
#include <Runtime/GAL/GALSwapChain.h>
#include <Runtime/GAL/GALTexture.h>
#include <Runtime/GAL/Vulkan/VulkanCommandBuffer.h>
#include <Runtime/GAL/Vulkan/VulkanTexture.h>
#include <Runtime/Platform/Window.h>
#include <Runtime/Shader/ShaderLibrary.h>

namespace SnowyArk
{

void TestRunner::RunUIColorChecks(Window& window, GALDevice& device, GALSwapChain& swapChain, ShaderLibrary& shaders)
{
    const auto extent = swapChain.GetExtent();
    Require(swapChain.GetColorFormat() == Format::R8G8B8A8Srgb && extent.width >= 12 && extent.height >= 4, "UI color probe requires a drawable sRGB swapchain");
    if (swapChain.GetColorFormat() != Format::R8G8B8A8Srgb || extent.width < 12 || extent.height < 4)
    {
        return;
    }
    EditorUI ui;
    const bool initialized = ui.Initialize(window, device, swapChain);
    Require(initialized, "UI color probe initializes the production renderer");
    if (!initialized)
    {
        return;
    }
    auto target = device.CreateTexture({ .extent = extent, .format = swapChain.GetColorFormat(), .usage = TextureUsage::ColorAttachment | TextureUsage::Sampled });
    auto sampler = device.CreateSampler({ .minFilter = Filter::Nearest, .magFilter = Filter::Nearest });
    auto probe = CreateColorProbePipeline(device, shaders, swapChain.GetColorFormat());
    constexpr std::array<Color, 4> expected {
        Color { .r = 0.216f, .g = 0.216f, .b = 0.216f, .a = 1.0f },
        Color { .r = 0.0048f, .g = 0.0048f, .b = 0.0048f, .a = 1.0f },
        Color { .r = 0.108f, .g = 0.108f, .b = 0.108f, .a = 0.5f },
        Color { .r = 0.5f, .g = 0.5f, .b = 0.5f, .a = 1.0f },
    };
    std::array<std::unique_ptr<GALBuffer>, expected.size()> uniforms;
    std::array<std::unique_ptr<GALResourceSet>, expected.size()> sets;
    for (size_t index = 0; index < expected.size(); ++index)
    {
        uniforms[index] = device.CreateBuffer({ .usage = BufferUsage::Uniform, .initialData = std::as_bytes(std::span { &expected[index], 1 }), .size = sizeof(Color) });
        sets[index] = CreateColorProbeResources(device, *probe, *uniforms[index], *target, *sampler);
    }
    const auto nativeDevice = dynamic_cast<const VulkanTexture&>(*target).GetDevice();
    auto queries = nativeDevice.createQueryPoolUnique({ .queryType = vk::QueryType::eOcclusion, .queryCount = static_cast<uint32_t>(expected.size()) });
    GpuCleanupWait cleanup { device };
    bool rendered = false;
    for (uint32_t attempt = 0; attempt < 16 && !rendered; ++attempt)
    {
        window.PumpEvents();
        auto* const commands = device.BeginFrame(swapChain);
        if (commands == nullptr)
        {
            continue;
        }
        ui.BeginFrame();
        const auto display = ImGui::GetIO().DisplaySize;
        auto* const drawList = ImGui::GetBackgroundDrawList();
        drawList->AddRectFilled({ 0.0f, 0.0f }, { display.x / 3.0f, display.y }, IM_COL32(128, 128, 128, 255));
        drawList->AddRectFilled({ display.x / 3.0f, 0.0f }, { display.x * 2.0f / 3.0f, display.y }, IM_COL32(15, 15, 15, 255));
        drawList->AddRectFilled({ display.x * 2.0f / 3.0f, 0.0f }, { display.x, display.y }, IM_COL32(128, 128, 128, 128));
        ui.EndFrame();

        const auto native = dynamic_cast<VulkanCommandBuffer&>(*commands).GetHandle();
        native.resetQueryPool(*queries, 0, static_cast<uint32_t>(expected.size()));
        commands->TransitionTexture(*target, TextureState::ColorAttachment);
        commands->BeginRendering({ .color = { .texture = target.get(), .clearValue = { .a = 0.0f } } });
        ui.GetRenderer()->Render(*commands);
        commands->EndRendering();
        commands->TransitionTexture(*target, TextureState::ShaderRead);
        commands->TransitionToColorTarget();
        commands->BeginRendering({});
        commands->SetPipeline(*probe);
        commands->SetViewport({ .width = static_cast<float>(extent.width), .height = static_cast<float>(extent.height) });
        for (uint32_t index = 0; index < expected.size(); ++index)
        {
            const uint32_t region = index == 3 ? 0 : index;
            commands->SetResourceSet(*sets[index]);
            commands->SetScissor(
                { .x = static_cast<int32_t>(extent.width * (region * 4 + 1) / 12), .y = static_cast<int32_t>(extent.height / 4), .width = extent.width / 12, .height = extent.height / 2 });
            native.beginQuery(*queries, index, {});
            commands->Draw(3, 1);
            native.endQuery(*queries, index);
        }
        commands->EndRendering();
        commands->TransitionToPresent();
        device.EndFrame(swapChain);
        rendered = true;
    }
    Require(rendered, "UI color probe submits a frame");
    device.WaitIdle();
    if (rendered)
    {
        std::array<uint64_t, expected.size()> visible {};
        const auto result = nativeDevice.getQueryPoolResults(*queries, 0, static_cast<uint32_t>(visible.size()), sizeof(visible), visible.data(), sizeof(uint64_t), vk::QueryResultFlagBits::e64);
        Require(result == vk::Result::eSuccess, "UI color probe queries are available");
        if (result == vk::Result::eSuccess)
        {
            Require(visible[0] > 0, "UI middle gray is decoded to linear RGB before sRGB attachment encoding");
            Require(visible[1] > 0, "UI dark gray is decoded to linear RGB before sRGB attachment encoding");
            Require(visible[2] > 0, "UI alpha remains linear during blending");
            Require(visible[3] == 0, "UI middle gray does not match undecoded RGB");
        }
    }
    ui.Shutdown();
}

}
