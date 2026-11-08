#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string_view>

#include <TestRunner.h>
#include <glm/gtc/quaternion.hpp>
#include <imgui.h>

#include <Editor/UI/EditorUI.h>
#include <Editor/UI/SceneEditor.h>
#include <Runtime/Application/Application.h>
#include <Runtime/Core/Time.h>
#include <Runtime/GAL/GALCommandBuffer.h>
#include <Runtime/GAL/GALDevice.h>
#include <Runtime/GAL/GALSwapChain.h>
#include <Runtime/GAL/GALTexture.h>
#include <Runtime/Platform/Window.h>
#include <Runtime/Rendering/MeshRenderer.h>
#include <Runtime/Rendering/RenderPipeline.h>
#include <Runtime/Scripting/ScriptComponent.h>
#include <Runtime/Transform/Transform.h>
#include <Runtime/World/Scene.h>
#include <Runtime/World/World.h>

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
    SceneEditor sceneEditor;
    World sceneWorld;
    auto& scene = sceneWorld.GetScene();
    auto model = scene.CreateEntity("UI model");

    model.AddComponent<MeshRenderer>();
    sceneEditor.Select(model);
    for (uint32_t attempt = 0; attempt < 40 && rendered < 12; ++attempt)
    {
        window.PumpEvents();
        auto* const commands = device.BeginFrame(swapChain);
        if (commands == nullptr)
        {
            continue;
        }
        ui.BeginFrame();
        Rect2D sceneRect;
        if (rendered % 3 != 1)
        {
            sceneRect = sceneEditor.Draw(scene, ui.GetSceneTexture());
        }
        ui.EndFrame();
        if (rendered % 3 != 1)
        {
            Require(ImGui::GetDrawData()->TotalVtxCount > 0, "Scene editor produces UI geometry");
        }
        RequireThrows([&] { ui.GetRenderer()->Render(*commands); }, "ImGui rejects drawing outside an active rendering pass");
        if (rendered == 0)
        {
            commands->TransitionTexture(*linearTarget, TextureState::ColorAttachment);
            commands->BeginRendering({ .color = { .texture = linearTarget.get() } });
            RequireThrows([&] { ui.GetRenderer()->Render(*commands); }, "ImGui rejects a color attachment that differs from its pipeline format");
            commands->EndRendering();
        }
        Time::Advance(0.0f);
        sceneWorld.Update();
        renderPipeline.Render(
            device, *commands, swapChain, scene,
            [&](GALCommandBuffer& overlayCommands)
            {
                ui.GetRenderer()->Render(overlayCommands);
                RequireThrows([&] { overlayCommands.Draw(3, 1); }, "UI invalidates cached GAL bindings inside the active pass");
            },
            sceneRect, sceneEditor.GetRenderView(), [&](const GALTexture& texture, const uint32_t slot) { ui.UpdateSceneTexture(texture, slot); });
        device.EndFrame(swapChain);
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
    class MoveModel : public ScriptComponent
    {
    private:
        Application& m_Application;
        float& m_Elapsed;
        bool& m_Destroyed;

    public:
        MoveModel(Application& application, float& elapsed, bool& destroyed)
            : m_Application(application), m_Elapsed(elapsed), m_Destroyed(destroyed)
        {
        }

        void Update() override
        {
            m_Elapsed += Time::GetDeltaTime();
            auto& transform = GetEntity().GetComponent<Transform>();
            auto position = transform.GetLocalPosition();
            position.x = m_Elapsed;
            transform.SetLocalPosition(position);
        }

        void OnDestroy() override
        {
            TestRunner::Require(!m_Destroyed, "Application shutdown delivers OnDestroy exactly once");
            m_Application.Shutdown();
            m_Application.GetDevice();
            TestRunner::Require(GetEntity().HasComponent<Transform>(), "Recursive application shutdown does not destroy active cleanup callbacks or their dependencies");
            m_Destroyed = true;
        }
    };

    float elapsed = 0.0f;
    bool destroyed = false;
    Application application;
    const bool initialized = application.Initialize(window);
    Require(initialized, "Runtime application initializes without an editor UI");
    if (!initialized)
    {
        return;
    }
    Require(ImGui::GetCurrentContext() == nullptr, "Runtime initialization does not create an ImGui context");
    Require(!application.Initialize(window), "Repeated runtime initialization preserves the device");
    auto& scene = application.GetWorld().GetScene();
    auto model = scene.CreateEntity("Moving model");

    model.AddComponent<MeshRenderer>();
    model.AddScript<MoveModel>(application, elapsed, destroyed);
    auto peer = scene.CreateEntity("Peer model");
    peer.GetTransform().SetLocalPosition({ -1.0f, 0.0f, 0.0f });
    peer.AddComponent<MeshRenderer>();
    Time::Advance(0.25f);
    application.Tick();
    Require(elapsed == 0.25f && model.GetComponent<Transform>().GetLocalToWorld()[3][0] == 0.25f, "Application advances scripts before rendering their transforms");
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
        SceneEditor sceneEditor;
        sceneEditor.Select(model);
        Rect2D sceneRect;
        const auto prepare = [&]
        {
            ui.BeginFrame();
            float rotationDegrees = static_cast<float>(prepared) * 90.0f;
            sceneRect = sceneEditor.Draw(scene, ui.GetSceneTexture());
            auto& transform = model.GetComponent<Transform>();
            transform.SetLocalRotation(glm::angleAxis(glm::radians(rotationDegrees), glm::vec3(0.0f, 0.0f, 1.0f)));
            ui.EndFrame();
            ++prepared;
        };
        const auto overlay = [&](GALCommandBuffer& commands)
        {
            ui.GetRenderer()->Render(commands);
            Require(std::abs(model.GetComponent<Transform>().GetLocalToWorld()[0][0] - std::cos(glm::radians(static_cast<float>(prepared - 1) * 90.0f))) < 0.0001f,
                    "Drawing reads the matrix after UI changes");
            ++drawn;
        };
        application.GetSwapChain().Resize(0, 0);
        prepare();
        Time::Advance(0.5f);
        application.Tick(overlay, sceneRect, sceneEditor.GetRenderView(), [&](const GALTexture& texture, const uint32_t slot) { ui.UpdateSceneTexture(texture, slot); });
        Require(prepared == 1 && drawn == 0 && elapsed == 0.75f && model.GetComponent<Transform>().GetLocalToWorld()[3][0] == 0.75f,
                "Skipped acquisition still runs input and Scene simulation, but does not render UI");
        application.GetSwapChain().Resize(window.GetWidth(), window.GetHeight());
        for (uint32_t attempt = 0; attempt < 16 && drawn < 4; ++attempt)
        {
            window.PumpEvents();
            prepare();
            Time::Advance(0.125f);
            application.Tick(overlay, sceneRect, sceneEditor.GetRenderView(), [&](const GALTexture& texture, const uint32_t slot) { ui.UpdateSceneTexture(texture, slot); });
        }
        Require(drawn == 4 && prepared >= drawn + 1 && elapsed == 0.75f + static_cast<float>(prepared - 1) * 0.125f, "Simulation advances on every Tick across skipped frames and ring reuse");
        for (uint32_t attempt = 0; attempt < 16; ++attempt)
        {
            Time::Advance(0.0f);
            application.Tick([](GALCommandBuffer&) { throw std::runtime_error("Frame hook failure probe"); });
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
    Require(destroyed, "Runtime shutdown completes Scene lifecycle before releasing the device");
    RequireThrows([&] { application.GetDevice(); }, "Device borrow is rejected after runtime shutdown");
    RequireThrows([&] { application.GetSwapChain(); }, "Swapchain borrow is rejected after runtime shutdown");
    RequireThrows([&] { application.GetWorld(); }, "Scene borrow is rejected after runtime shutdown");
    Require(application.Initialize(window), "Application reinitializes after scene and rendering shutdown");
    Require(application.GetWorld().GetScene().GetRegistry().storage<entt::entity>().free_list() == 0, "Reinitialization owns a new empty Scene");
    Time::Advance(0.0f);
    application.Tick();
    application.Shutdown();
}
}
