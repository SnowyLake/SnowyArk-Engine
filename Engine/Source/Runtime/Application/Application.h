#pragma once

#include <functional>
#include <memory>
#include <optional>

#include <Runtime/GAL/GALDevice.h>
#include <Runtime/GAL/GALSwapChain.h>
#include <Runtime/GAL/GraphicsTypes.h>
#include <Runtime/Rendering/RenderPipeline.h>
#include <Runtime/Shader/ShaderLibrary.h>

namespace SnowyArk
{

class Window;
class GALCommandBuffer;
class World;

class Application
{
private:
    Window* m_Window = nullptr;
    std::unique_ptr<GALDevice> m_Device;
    std::unique_ptr<GALSwapChain> m_SwapChain;
    ShaderLibrary m_ShaderLibrary;
    RenderPipeline m_RenderPipeline;
    std::unique_ptr<World> m_World;
    bool m_ShuttingDown = false;

public:
    Application();
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    /// Releases runtime resources. Cleanup waits that fail are logged and do not escape the destructor.
    ~Application() noexcept;

    /// Creates a World with one empty Scene, device, swapchain, shaders and model pipeline. `window` must remain alive until Shutdown or destruction.
    /// Returns false without changing existing objects if a window, device, or swapchain is already held. Other failures call Shutdown; unrecoverable GPU errors throw.
    [[nodiscard]] bool Initialize(Window& window);

    /// Advances the World before acquiring a render frame. Apply input and editor changes before Tick; deltaTime must be finite and nonnegative.
    /// A nondrawable window or skipped acquire only skips rendering; the caller owns event handling and simulation pause policy.
    /// The overlay runs synchronously and is not retained. Acquisition may wait on a GPU fence or image availability.
    /// drawOverlay runs last inside the final color-only swapchain pass; its command buffer must not escape this call.
    /// sceneViewport is in framebuffer pixels. With sceneOutput, its width and height select the offscreen extent; otherwise it is clipped to the swapchain.
    /// An empty rectangle skips scene drawing. sceneOutput borrows the texture as described by RenderPipeline::Render.
    /// An exception requires Shutdown before another Tick; an acquired frame has no rollback path.
    void Tick(float deltaTime, const std::function<void(GALCommandBuffer&)>& drawOverlay = {}, std::optional<Rect2D> sceneViewport = std::nullopt, std::optional<RenderView> renderView = std::nullopt,
              const RenderPipeline::SceneOutput& sceneOutput = {});

    /// Releases runtime GPU and subsystem resources without throwing. A failed GPU wait is logged and remaining objects are still released.
    /// Call after extensions release device borrows, outside Tick hooks and running World updates. Recursive shutdown calls are ignored.
    void Shutdown() noexcept;

    /// Borrowed while initialized, until Shutdown or destruction. Extensions must release GPU resources before this device is shut down.
    GALDevice& GetDevice();

    /// Borrowed while initialized, until Shutdown or destruction; image-specific state still expires on recreation.
    GALSwapChain& GetSwapChain();

    /// Borrowed until Shutdown or destruction. Reinitialization creates a new World and Scene; old Entity handles must not be reused.
    World& GetWorld();
};

}
