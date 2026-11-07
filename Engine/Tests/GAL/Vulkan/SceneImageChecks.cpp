#include <cstdint>
#include <optional>
#include <vector>

#include <TestRunner.h>
#include <imgui.h>

#include <Editor/UI/EditorUI.h>
#include <Runtime/Core/Time.h>
#include <Runtime/GAL/GALCommandBuffer.h>
#include <Runtime/GAL/GALDevice.h>
#include <Runtime/GAL/GALSwapChain.h>
#include <Runtime/GAL/GALTexture.h>
#include <Runtime/Platform/Window.h>
#include <Runtime/Rendering/RenderPipeline.h>
#include <Runtime/World/World.h>

namespace SnowyArk
{
void TestRunner::RunSceneImageChecks(Window& window, GALDevice& device, GALSwapChain& swapChain, RenderPipeline& renderPipeline)
{
    EditorUI ui;
    if (!ui.Initialize(window, device, swapChain))
    {
        Require(false, "Scene image UI initializes");
        return;
    }
    GpuCleanupWait cleanup { device };
    World world;
    std::vector<ImTextureID> descriptors(device.GetFrameCount(), ImTextureID_Invalid);
    std::vector<uint32_t> visits(device.GetFrameCount());
    const uint32_t total = device.GetFrameCount() * 4;
    uint32_t rendered = 0;
    for (uint32_t attempt = 0; attempt < total * 8 && rendered < total; ++attempt)
    {
        window.PumpEvents();
        auto* const commands = device.BeginFrame(swapChain);
        if (commands == nullptr)
        {
            continue;
        }
        const auto slot = commands->GetFrameIndex();
        const uint32_t width = visits[slot] % 2 == 0 ? 160 : 180;
        const Rect2D requested { .x = -80, .y = -40, .width = width, .height = 100 };
        ui.BeginFrame();
        auto* const drawList = ImGui::GetForegroundDrawList();
        drawList->AddImage(ui.GetSceneTexture()->GetTexRef(), { 0, 0 }, { 160, 100 });
        drawList->AddRectFilled({ 40, 20 }, { 120, 80 }, IM_COL32(255, 0, 0, 255));
        ui.EndFrame();
        bool outputCalled = false;
        Time::Advance(0.0f);
        world.Update();
        renderPipeline.Render(
            device, *commands, swapChain, world.GetScene(), [&](GALCommandBuffer& overlay) { ui.GetRenderer()->Render(overlay); }, requested, std::nullopt,
            [&](const GALTexture& texture, const uint32_t outputSlot)
            {
                outputCalled = true;
                Require(renderPipeline.m_Frames[slot].composition == nullptr, "Resized Scene output does not allocate an unused composition binding");
                Require(outputSlot == slot && texture.GetExtent().width == width && texture.GetExtent().height == requested.height,
                        "Scene output preserves its full requested extent in the completed slot");
                ui.UpdateSceneTexture(texture, outputSlot);
                const auto id = ui.GetSceneTexture()->GetTexID();
                Require(id != ImTextureID_Invalid, "Scene output supplies a valid UI descriptor");
                if (descriptors[slot] != ImTextureID_Invalid)
                {
                    Require(descriptors[slot] == id, "Scene descriptor is reused after frame-slot target resize");
                }
                descriptors[slot] = id;
                bool deferredImage = false;
                const auto* const data = ImGui::GetDrawData();
                for (int list = 0; list < data->CmdListsCount; ++list)
                {
                    for (const auto& command : data->CmdLists[list]->CmdBuffer)
                    {
                        if (command.TexRef._TexData == ui.GetSceneTexture() && command.GetTexID() == id)
                        {
                            deferredImage = true;
                        }
                    }
                }
                Require(deferredImage, "Scene image resolves the current slot descriptor after UI generation");
            });
        Require(outputCalled, "Scene output callback runs before UI rendering");
        device.EndFrame(swapChain);
        ++visits[slot];
        ++rendered;
    }
    Require(rendered == total, "Scene images submit across repeated frame slots");
    for (const auto count : visits)
    {
        Require(count == 4, "Scene image checks resize each completed frame slot repeatedly");
    }
    std::vector<const GALResourceSet*> compositions(device.GetFrameCount());
    uint32_t composed = 0;
    const uint32_t compositionFrames = device.GetFrameCount() * 2;
    for (uint32_t attempt = 0; attempt < compositionFrames * 8 && composed < compositionFrames; ++attempt)
    {
        window.PumpEvents();
        auto* const commands = device.BeginFrame(swapChain);
        if (commands == nullptr)
            continue;
        const auto slot = commands->GetFrameIndex();
        const auto* color = renderPipeline.m_Frames[slot].color.get();
        const auto extent = color->GetExtent();
        renderPipeline.Render(device, *commands, swapChain, world.GetScene(), {}, Rect2D { .width = extent.width, .height = extent.height });
        const auto* composition = renderPipeline.m_Frames[slot].composition.get();
        Require(renderPipeline.m_Frames[slot].color.get() == color && composition != nullptr, "Switching to direct composition creates its binding without resizing the scene target");
        if (compositions[slot] != nullptr)
            Require(compositions[slot] == composition, "Direct composition reuses its frame-slot binding");
        compositions[slot] = composition;
        device.EndFrame(swapChain);
        ++composed;
    }
    Require(composed == compositionFrames, "Direct composition resumes across all completed slots");
    device.WaitIdle();
    ui.Shutdown();
}
}
