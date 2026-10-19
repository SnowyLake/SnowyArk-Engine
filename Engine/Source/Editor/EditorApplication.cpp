#include <Editor/EditorApplication.h>

#include <Editor/UI/EditorUI.h>
#include <Runtime/Application/Application.h>
#include <Runtime/Core/Log.h>
#include <Runtime/Platform/Window.h>

namespace SnowyArk
{

int EditorApplication::Run()
{
    Window window;
    WindowDesc desc;
    desc.title = "SnowyArk";
    desc.width = 1280;
    desc.height = 720;
    desc.resizable = true;
    if (!window.Create(desc))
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

    float rotationDegrees = 0.0f;
    while (!window.ShouldClose())
    {
        if (window.HasDrawableExtent())
        {
            window.PumpEvents();
        }
        else
        {
            window.WaitEvents();
        }
        application.Tick(
            [&]
            {
                ui.BeginFrame();
                ui.DrawModelPanel(rotationDegrees);
                ui.EndFrame();
                application.SetModelRotationDegrees(rotationDegrees);
            },
            [&](GALCommandBuffer& commands) { ui.GetRenderer()->Render(commands); });
    }

    ui.Shutdown();
    application.Shutdown();
    return 0;
}

}
