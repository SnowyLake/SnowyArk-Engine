#pragma once

#include <functional>
#include <memory>

#include <Runtime/GAL/GALDevice.h>
#include <Runtime/GAL/GALSwapChain.h>
#include <Runtime/RenderPipeline/RenderPipeline.h>
#include <Runtime/Shader/ShaderLibrary.h>

namespace SnowyArk
{

class Window;
class GALCommandBuffer;

class Application
{
public:
    Application();
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    /// Releases runtime resources. Cleanup waits that fail are logged and do not escape the destructor.
    ~Application() noexcept;

    /// Creates the device, swapchain, shaders and textured model pipeline. `window` must remain alive until Shutdown or destruction.
    /// Returns false without changing existing objects if a window, device, or swapchain is already held. Other failures call Shutdown; unrecoverable GPU errors throw.
    [[nodiscard]] bool Initialize(Window& window);

    /// Advances one runtime frame. Does not wait for window events.
    /// Skips rendering when the window is not drawable or BeginFrame returns null. May wait on an in-flight GPU fence or block in acquire.
    /// Both hooks run synchronously only after successful acquisition and are not retained.
    /// drawOverlay runs last inside the final color-only swapchain pass; its command buffer must not escape this call.
    /// A hook exception requires Shutdown before another Tick, because the acquired frame will not be submitted.
    void Tick(const std::function<void()>& beforeRender = {}, const std::function<void(GALCommandBuffer&)>& drawOverlay = {});

    /// Borrowed while initialized, until Shutdown or destruction. Extensions must release GPU resources before this device is shut down.
    GALDevice& GetDevice();
    /// Borrowed while initialized, until Shutdown or destruction; image-specific state still expires on recreation.
    GALSwapChain& GetSwapChain();

    void SetModelRotationDegrees(float rotationDegrees);

    /// Releases runtime GPU and subsystem resources without throwing. A failed GPU wait is logged and remaining objects are still released.
    void Shutdown() noexcept;

private:
    Window* m_Window = nullptr;
    std::unique_ptr<GALDevice> m_Device;
    std::unique_ptr<GALSwapChain> m_SwapChain;
    ShaderLibrary m_ShaderLibrary;
    RenderPipeline m_RenderPipeline;
    float m_ModelRotationDegrees = 0.0f;
};

}
