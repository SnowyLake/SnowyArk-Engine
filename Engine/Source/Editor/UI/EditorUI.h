#pragma once

#include <memory>

#include <Runtime/GAL/GALUIRenderer.h>

struct ImGuiContext;

namespace SnowyArk
{
class GALDevice;
class GALSwapChain;
class Window;

class EditorUI
{
public:
    EditorUI() = default;
    EditorUI(const EditorUI&) = delete;
    EditorUI& operator=(const EditorUI&) = delete;
    ~EditorUI() noexcept;

    /// Owns the application's single ImGui context; window and device must outlive Shutdown.
    /// Returns false if a context already exists. Partial initialization is released before propagating failures.
    [[nodiscard]] bool Initialize(Window& window, GALDevice& device, const GALSwapChain& swapChain);
    void BeginFrame();
    void EndFrame();
    void DrawModelPanel(float& rotationDegrees);

    /// Borrowed until Shutdown; draw once at the end of the final color-only swapchain pass.
    GALUIRenderer* GetRenderer() const;

    /// Waits for GPU use before releasing UI resources; window and device must still be alive.
    void Shutdown() noexcept;

private:
    ImGuiContext* m_Context = nullptr;
    Window* m_Window = nullptr;
    GALDevice* m_Device = nullptr;
    std::unique_ptr<GALUIRenderer> m_Renderer;
};
}
