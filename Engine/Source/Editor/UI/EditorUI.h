#pragma once

#include <cstdint>
#include <memory>

#include <Runtime/GAL/GALUIRenderer.h>

struct ImGuiContext;
struct ImTextureData;

namespace SnowyArk
{
class GALDevice;
class GALSwapChain;
class GALTexture;
class Window;

class EditorUI
{
private:
    ImGuiContext* m_Context = nullptr;
    Window* m_Window = nullptr;
    GALDevice* m_Device = nullptr;
    std::unique_ptr<GALUIRenderer> m_Renderer;
    std::unique_ptr<ImTextureData> m_SceneTexture;

public:
    EditorUI();
    EditorUI(const EditorUI&) = delete;
    EditorUI& operator=(const EditorUI&) = delete;
    ~EditorUI() noexcept;

    /// Owns the application's single ImGui context; window and device must outlive Shutdown.
    /// Returns false if a context already exists. Partial initialization is released before propagating failures.
    [[nodiscard]] bool Initialize(Window& window, GALDevice& device, const GALSwapChain& swapChain);
    void BeginFrame();
    void EndFrame();

    /// Borrowed until Shutdown; draw once at the end of the final color-only swapchain pass.
    GALUIRenderer* GetRenderer() const;

    /// Stable until Shutdown; its texture ID is updated for each completed frame slot.
    ImTextureData* GetSceneTexture() const;
    void UpdateSceneTexture(const GALTexture& texture, uint32_t frameIndex);

    /// Waits for GPU use before releasing UI resources; window and device must still be alive.
    void Shutdown() noexcept;
};
}
