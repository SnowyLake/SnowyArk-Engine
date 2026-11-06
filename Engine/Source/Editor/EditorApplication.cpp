#include <Editor/EditorApplication.h>

#include <chrono>

#include <glm/vec3.hpp>

#include <Editor/UI/EditorUI.h>
#include <Editor/UI/SceneEditor.h>
#include <Runtime/Application/Application.h>
#include <Runtime/Core/Log.h>
#include <Runtime/Core/Path.h>
#include <Runtime/Platform/Window.h>
#include <Runtime/Rendering/MeshRenderer.h>
#include <Runtime/Transform/Transform.h>
#include <Runtime/World/Scene.h>
#include <Runtime/World/World.h>

namespace SnowyArk
{

int EditorApplication::Run()
{
    Window window;
    if (!window.Create({}))
    {
        return 1;
    }

    Application application;
    if (!application.Initialize(window))
    {
        Log::Error("Failed to initialize the runtime application.");
        return 1;
    }

    EditorUI ui;
    if (!ui.Initialize(window, application.GetDevice(), application.GetSwapChain()))
    {
        Log::Error("Failed to initialize the editor UI.");
        return 1;
    }

    auto& scene = application.GetWorld().GetScene();
    SceneEditor sceneEditor;
    sceneEditor.LoadLayout(Path::ExecutableDirectory() / "Saved" / "EditorLayout.ini");
    for (int index = 0; index < 3; ++index)
    {
        auto entity = scene.CreateEntity(index == 1 ? "Center room" : (index == 0 ? "Left room" : "Right room"));
        auto& transform = entity.AddComponent<Transform>();
        transform.position = glm::vec3(-0.70710678f, 0.70710678f, 0.0f) * (static_cast<float>(index) - 1.0f) * 1.05f;
        transform.scale = glm::vec3(index == 1 ? 0.55f : 0.45f);
        entity.AddComponent<MeshRenderer>();
    }

    Log::Info("Editor ready.");
    auto previousTime = std::chrono::steady_clock::now();
    while (!window.ShouldClose() && !sceneEditor.IsCloseRequested())
    {
        const bool wasDrawable = window.HasDrawableExtent();
        if (wasDrawable)
        {
            window.PumpEvents();
        }
        else
        {
            window.WaitEvents();
        }
        const auto now = std::chrono::steady_clock::now();
        const float deltaTime = wasDrawable && window.HasDrawableExtent() ? std::chrono::duration<float>(now - previousTime).count() : 0.0f;
        previousTime = now;
        ui.BeginFrame();
        const auto sceneRect = sceneEditor.Draw(scene, ui.GetSceneTexture());
        ui.EndFrame();
        application.Tick(
            deltaTime, [&](GALCommandBuffer& commands) { ui.GetRenderer()->Render(commands); }, sceneRect, sceneEditor.GetRenderView(),
            [&](const GALTexture& texture, const uint32_t slot) { ui.UpdateSceneTexture(texture, slot); });
    }

    sceneEditor.ClearSelection();
    sceneEditor.SaveLayout();
    ui.Shutdown();
    application.Shutdown();
    return 0;
}

}
