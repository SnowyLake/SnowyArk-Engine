#include <Editor/UI/EditorUI.h>

#include <imgui.h>

#include <Runtime/GAL/CleanupWait.h>
#include <Runtime/GAL/GALDevice.h>
#include <Runtime/Platform/WindowUI.h>

namespace SnowyArk
{
EditorUI::~EditorUI() noexcept
{
    Shutdown();
}

bool EditorUI::Initialize(Window& window, GALDevice& device, const GALSwapChain& swapChain)
{
    if (m_Context != nullptr || ImGui::GetCurrentContext() != nullptr)
    {
        return false;
    }
    IMGUI_CHECKVERSION();
    m_Context = ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;
    ImGui::StyleColorsDark();
    try
    {
        if (!WindowUI::Initialize(window))
        {
            Shutdown();
            return false;
        }
        m_Window = &window;
        m_Device = &device;
        m_Renderer = GALUIRenderer::Create(device, swapChain);
    }
    catch (...)
    {
        Shutdown();
        throw;
    }
    return true;
}

void EditorUI::BeginFrame()
{
    m_Renderer->NewFrame();
    WindowUI::NewFrame();
    ImGui::NewFrame();
}

void EditorUI::EndFrame()
{
    ImGui::Render();
}

GALUIRenderer* EditorUI::GetRenderer() const
{
    return m_Renderer.get();
}

void EditorUI::Shutdown() noexcept
{
    if (m_Context == nullptr)
    {
        return;
    }
    ImGui::SetCurrentContext(m_Context);
    if (m_Device != nullptr)
    {
        CleanupWait::TryWait([this] { m_Device->WaitIdle(); });
    }
    m_Renderer.reset();
    if (m_Window != nullptr)
    {
        WindowUI::Shutdown();
        m_Window = nullptr;
    }
    ImGui::DestroyContext(m_Context);
    m_Context = nullptr;
    m_Device = nullptr;
}
}
