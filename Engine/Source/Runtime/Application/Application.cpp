#include <Runtime/Application/Application.h>

#include <functional>
#include <memory>
#include <optional>

#include <Runtime/Core/Log.h>
#include <Runtime/GAL/CleanupWait.h>
#include <Runtime/GAL/GALCommandBuffer.h>
#include <Runtime/GAL/GALDevice.h>
#include <Runtime/GAL/GALSwapChain.h>
#include <Runtime/Platform/Window.h>
#include <Runtime/World/World.h>

namespace SnowyArk
{

Application::Application() = default;

Application::~Application() noexcept
{
    Shutdown();
}

bool Application::Initialize(Window& window)
{
    if (m_Window != nullptr || m_Device != nullptr || m_SwapChain != nullptr)
    {
        return false;
    }

    m_Window = &window;
    m_Device = GALDevice::Create(GraphicsBackend::Vulkan);
    if (m_Device == nullptr)
    {
        Shutdown();
        return false;
    }
    if (!m_Device->Initialize(window.GetNativeHandle(), window.GetInstanceExtensions()))
    {
        Shutdown();
        return false;
    }

    m_SwapChain = m_Device->CreateSwapChain(window);
    if (m_SwapChain == nullptr)
    {
        Shutdown();
        return false;
    }
    if (!m_ShaderLibrary.Load("Passes/Triangle.spv") || !m_ShaderLibrary.Load("Passes/Composite.spv"))
    {
        Shutdown();
        return false;
    }
    if (!m_RenderPipeline.Initialize(*m_Device, m_ShaderLibrary, *m_SwapChain))
    {
        Shutdown();
        return false;
    }

    m_World = std::make_unique<World>();
    Log::Info("Runtime application initialized.");
    return true;
}

void Application::Tick(const float deltaTime, const std::function<void(GALCommandBuffer&)>& drawOverlay, const std::optional<Rect2D> sceneViewport, const std::optional<RenderView> renderView,
                       const RenderPipeline::SceneOutput& sceneOutput)
{
    if (m_World == nullptr || m_ShuttingDown)
    {
        return;
    }
    m_World->Update(deltaTime);
    if (m_Window->GetWidth() == 0 || m_Window->GetHeight() == 0)
    {
        return;
    }
    if (m_Window->ConsumeResized())
    {
        m_SwapChain->Resize(m_Window->GetWidth(), m_Window->GetHeight());
    }

    GALCommandBuffer* const commandBuffer = m_Device->BeginFrame(*m_SwapChain);
    if (commandBuffer == nullptr)
    {
        return;
    }
    m_RenderPipeline.Render(*m_Device, *commandBuffer, *m_SwapChain, m_World->GetScene(), drawOverlay, sceneViewport, renderView, sceneOutput);
    m_Device->EndFrame(*m_SwapChain);
}

void Application::Shutdown() noexcept
{
    if (m_ShuttingDown)
    {
        return;
    }
    m_ShuttingDown = true;
    if (m_Device != nullptr)
    {
        CleanupWait::TryWait([this] { m_Device->WaitIdle(); });
    }
    if (m_World != nullptr)
    {
        m_World->Shutdown();
        m_World.reset();
    }
    m_RenderPipeline.Shutdown();
    m_SwapChain.reset();
    if (m_Device != nullptr)
    {
        m_Device->Shutdown();
        m_Device.reset();
    }
    m_Window = nullptr;
    m_ShuttingDown = false;
}

GALDevice& Application::GetDevice()
{
    if (m_Device == nullptr)
    {
        Log::Fatal("Application device is unavailable before initialization or after shutdown.");
    }
    return *m_Device;
}

GALSwapChain& Application::GetSwapChain()
{
    if (m_SwapChain == nullptr)
    {
        Log::Fatal("Application swapchain is unavailable before initialization or after shutdown.");
    }
    return *m_SwapChain;
}

World& Application::GetWorld()
{
    if (m_World == nullptr)
    {
        Log::Fatal("Application world is unavailable before initialization or after shutdown.");
    }
    return *m_World;
}

}
