#include <Editor/UI/EditorUI.h>

#include <imgui.h>

#include <Runtime/Core/CleanupWait.h>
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
        if (m_Renderer == nullptr)
        {
            Shutdown();
            return false;
        }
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

void EditorUI::DrawModelPanel(float& rotationDegrees)
{
    ImGui::SetNextWindowPos(ImVec2(20.0f, 20.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(320.0f, 110.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Model"))
    {
        ImGui::TextUnformatted("Viking room");
        ImGui::SliderFloat("Z rotation", &rotationDegrees, 0.0f, 360.0f, "%.1f deg", ImGuiSliderFlags_AlwaysClamp);
    }
    ImGui::End();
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
