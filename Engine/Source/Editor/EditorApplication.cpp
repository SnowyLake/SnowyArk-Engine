#include <Editor/EditorApplication.h>

#include <chrono>

#include <glm/gtc/quaternion.hpp>

#include <Editor/UI/EditorUI.h>
#include <Runtime/Application/Application.h>
#include <Runtime/Core/Log.h>
#include <Runtime/Platform/Window.h>
#include <Runtime/Rendering/MeshRenderer.h>
#include <Runtime/Scripting/ScriptComponent.h>
#include <Runtime/Transform/Transform.h>
#include <Runtime/World/Scene.h>
#include <Runtime/World/World.h>

namespace SnowyArk
{

class EditorApplication::RotateModel : public ScriptComponent
{
private:
    const float k_DegreesPerSecond;

public:
    explicit RotateModel(const float degreesPerSecond)
        : k_DegreesPerSecond(degreesPerSecond)
    {
    }

    void Update(const float deltaTime) override
    {
        auto& transform = GetEntity().GetComponent<Transform>();
        transform.rotation = glm::normalize(transform.rotation * glm::angleAxis(glm::radians(k_DegreesPerSecond * deltaTime), glm::vec3(0.0f, 0.0f, 1.0f)));
        transform.dirty = true;
    }
};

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
    Entity controlled;
    for (int index = 0; index < 3; ++index)
    {
        auto entity = scene.CreateEntity(index == 1 ? "Center room" : (index == 0 ? "Left room" : "Right room"));
        auto& transform = entity.AddComponent<Transform>();
        transform.position = glm::vec3(-0.70710678f, 0.70710678f, 0.0f) * (static_cast<float>(index) - 1.0f) * 1.05f;
        transform.scale = glm::vec3(index == 1 ? 0.55f : 0.45f);
        entity.AddComponent<MeshRenderer>();
        if (index == 1)
        {
            controlled = entity;
        }

        else
        {
            entity.AddScript<RotateModel>(index == 0 ? 30.0f : -45.0f);
        }
    }

    float rotationDegrees = 0.0f;
    auto previousTime = std::chrono::steady_clock::now();
    while (!window.ShouldClose())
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
        ui.DrawModelPanel(rotationDegrees);
        ui.EndFrame();
        auto& transform = controlled.GetComponent<Transform>();
        transform.rotation = glm::angleAxis(glm::radians(rotationDegrees), glm::vec3(0.0f, 0.0f, 1.0f));
        transform.dirty = true;
        application.Tick(deltaTime, [&](GALCommandBuffer& commands) { ui.GetRenderer()->Render(commands); });
    }

    ui.Shutdown();
    application.Shutdown();
    return 0;
}

}
