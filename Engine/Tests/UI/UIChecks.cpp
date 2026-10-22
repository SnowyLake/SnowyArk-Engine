#include <stdexcept>
#include <string_view>

#include <TestRunner.h>
#include <imgui.h>

#include <Editor/UI/EditorUI.h>
#include <Runtime/Application/Application.h>
#include <Runtime/GAL/GALCommandBuffer.h>
#include <Runtime/GAL/GALDevice.h>
#include <Runtime/GAL/GALSwapChain.h>
#include <Runtime/GAL/GALTexture.h>
#include <Runtime/Platform/Window.h>
#include <Runtime/RenderPipeline/RenderPipeline.h>

namespace SnowyArk
{
void TestRunner::RunUIChecks(Window& window, GALDevice& device, GALSwapChain& swapChain, RenderPipeline& renderPipeline)
{
    auto linearTarget = device.CreateTexture({ .extent = { 1, 1 }, .format = Format::R8G8B8A8Unorm, .usage = TextureUsage::ColorAttachment });
    EditorUI ui;
    const bool initialized = ui.Initialize(window, device, swapChain);
    Require(initialized, "ImGui initializes its context and GLFW/Vulkan backends");
    if (!initialized)
    {
        return;
    }
    Require(!ui.Initialize(window, device, swapChain), "Repeated ImGui initialization preserves the live context");
    uint32_t rendered = 0;
    float rotationDegrees = 0.0f;
    for (uint32_t attempt = 0; attempt < 40 && rendered < 12; ++attempt)
    {
        window.PumpEvents();
        auto* const commands = device.BeginFrame(swapChain);
        if (commands == nullptr)
        {
            continue;
        }
        ui.BeginFrame();
        if (rendered % 3 != 1)
        {
            ui.DrawModelPanel(rotationDegrees);
        }
        ui.EndFrame();
        if (rendered % 3 != 1)
        {
            Require(ImGui::GetDrawData()->TotalVtxCount > 0, "Model panel produces UI geometry");
        }
        RequireThrows([&] { ui.GetRenderer()->Render(*commands); }, "ImGui rejects drawing outside an active rendering pass");
        if (rendered == 0)
        {
            commands->TransitionTexture(*linearTarget, TextureState::ColorAttachment);
            commands->BeginRendering({ .color = { .texture = linearTarget.get() } });
            RequireThrows([&] { ui.GetRenderer()->Render(*commands); }, "ImGui rejects a color attachment that differs from its pipeline format");
            commands->EndRendering();
        }
        renderPipeline.Render(device, *commands, swapChain, rotationDegrees,
                              [&](GALCommandBuffer& overlayCommands)
                              {
                                  ui.GetRenderer()->Render(overlayCommands);
                                  RequireThrows([&] { overlayCommands.Draw(3, 1); }, "UI invalidates cached GAL bindings inside the active pass");
                              });
        device.EndFrame(swapChain);
        rotationDegrees += 30.0f;
        ++rendered;
        if (rendered == 5)
        {
            swapChain.Resize(0, 0);
            Require(device.BeginFrame(swapChain) == nullptr, "ImGui survives a skipped zero-extent frame");
            ResizeTestWindow(window, 640, 480);
            window.PumpEvents();
            swapChain.Resize(window.GetWidth(), window.GetHeight());
        }
    }
    Require(rendered == 12, "ImGui submits through empty UI frames, ring reuse and swapchain resize");
    device.WaitIdle();
    ui.Shutdown();
    ui.Shutdown();
    Require(ImGui::GetCurrentContext() == nullptr, "ImGui shutdown releases the context and is repeatable");
    Require(ui.Initialize(window, device, swapChain), "ImGui reinitializes after shutdown and restores GLFW callbacks");
    ui.Shutdown();
}

void TestRunner::RunApplicationUIChecks(Window& window)
{
    Application application;
    const bool initialized = application.Initialize(window);
    Require(initialized, "Runtime application initializes without an editor UI");
    if (!initialized)
    {
        return;
    }
    Require(ImGui::GetCurrentContext() == nullptr, "Runtime initialization does not create an ImGui context");
    Require(!application.Initialize(window), "Repeated runtime initialization preserves the device");
    application.Tick();
    Require(ImGui::GetCurrentContext() == nullptr, "Runtime renders without an editor UI");
    bool callbackThrew = false;
    try
    {
        EditorUI ui;
        const bool uiInitialized = ui.Initialize(window, application.GetDevice(), application.GetSwapChain());
        Require(uiInitialized, "Editor attaches UI to an initialized runtime");
        if (!uiInitialized)
        {
            return;
        }
        uint32_t prepared = 0;
        uint32_t drawn = 0;
        const auto prepare = [&]
        {
            ui.BeginFrame();
            float rotationDegrees = static_cast<float>(prepared) * 90.0f;
            ui.DrawModelPanel(rotationDegrees);
            application.SetModelRotationDegrees(rotationDegrees);
            ui.EndFrame();
            ++prepared;
        };
        const auto overlay = [&](GALCommandBuffer& commands)
        {
            ui.GetRenderer()->Render(commands);
            ++drawn;
        };
        application.GetSwapChain().Resize(0, 0);
        application.Tick(prepare, overlay);
        Require(prepared == 0 && drawn == 0, "Skipped acquisition invokes neither editor hook");
        application.GetSwapChain().Resize(window.GetWidth(), window.GetHeight());
        for (uint32_t attempt = 0; attempt < 16 && drawn < 4; ++attempt)
        {
            window.PumpEvents();
            application.Tick(prepare, overlay);
        }
        Require(drawn == 4 && prepared == drawn, "Editor hooks run together across runtime frame slots");
        for (uint32_t attempt = 0; attempt < 16; ++attempt)
        {
            application.Tick([] { throw std::runtime_error("Frame hook failure probe"); });
        }
    }
    catch (const std::runtime_error& exception)
    {
        if (std::string_view(exception.what()) != "Frame hook failure probe")
        {
            throw;
        }
        callbackThrew = true;
    }
    Require(callbackThrew, "Frame hook exceptions propagate across the editor UI lifetime");
    Require(ImGui::GetCurrentContext() == nullptr, "Editor UI unwinds and drains GPU use before runtime destruction");
    application.Shutdown();
    RequireThrows([&] { application.GetDevice(); }, "Device borrow is rejected after runtime shutdown");
    RequireThrows([&] { application.GetSwapChain(); }, "Swapchain borrow is rejected after runtime shutdown");
}
}
