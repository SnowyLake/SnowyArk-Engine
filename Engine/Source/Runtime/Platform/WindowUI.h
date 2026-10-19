#pragma once

namespace SnowyArk
{
class Window;

/// Optional ImGui platform adapter provided by SnowyArkEditorUI.
class WindowUI
{
public:
    /// Borrows the window until Shutdown and chains its callbacks into the current ImGui context.
    [[nodiscard]] static bool Initialize(Window& window);
    static void NewFrame();
    static void Shutdown() noexcept;
};
}
