#include <Editor/EditorApplication.h>

#include <glm/vec3.hpp>

#include <Editor/UI/EditorUI.h>
#include <Editor/UI/SceneEditor.h>
#include <Runtime/Application/Application.h>
#include <Runtime/Core/Log.h>
#include <Runtime/Core/Path.h>
#include <Runtime/Core/Time.h>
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
    auto parent = scene.CreateEntity("Parent room");
    parent.GetTransform().SetLocalScale(glm::vec3(0.55f));
    parent.AddComponent<MeshRenderer>();
    for (int index = 0; index < 2; ++index)
    {
        auto entity = scene.CreateEntity(index == 0 ? "Left child" : "Right child");
        auto& transform = entity.GetTransform();
        transform.SetLocalPosition(glm::vec3(-0.70710678f, 0.70710678f, 0.0f) * (index == 0 ? -1.05f : 1.05f));
        transform.SetLocalScale(glm::vec3(0.45f));
        if (!transform.SetParent(parent))
        {
            Log::Fatal("Failed to parent the sample room.");
        }
        entity.AddComponent<MeshRenderer>();
    }

    Log::Info("Editor ready.");
    Time::Update(true);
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
        Time::Update(!wasDrawable || !window.HasDrawableExtent());
        ui.BeginFrame();
        const auto sceneRect = sceneEditor.Draw(scene, ui.GetSceneTexture());
        ui.EndFrame();
        application.Tick([&](GALCommandBuffer& commands) { ui.GetRenderer()->Render(commands); }, sceneRect, sceneEditor.GetRenderView(),
                         [&](const GALTexture& texture, const uint32_t slot) { ui.UpdateSceneTexture(texture, slot); });
    }

    sceneEditor.ClearSelection();
    sceneEditor.SaveLayout();
    ui.Shutdown();
    application.Shutdown();
    return 0;
}

}
