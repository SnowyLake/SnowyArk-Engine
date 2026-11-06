#include <Editor/UI/EditorUI.h>

#include <imgui.h>

// ImGuizmo requires ImGui types to be declared first.
#include <ImGuizmo.h>

#include <Runtime/GAL/CleanupWait.h>
#include <Runtime/GAL/GALDevice.h>
#include <Runtime/Platform/WindowUI.h>

namespace SnowyArk
{
EditorUI::EditorUI() = default;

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
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_DockingEnable;
    io.ConfigWindowsMoveFromTitleBarOnly = true;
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
        m_SceneTexture = std::make_unique<ImTextureData>();
        m_SceneTexture->SetStatus(ImTextureStatus_OK);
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
    ImGuizmo::SetImGuiContext(m_Context);
    ImGuizmo::BeginFrame();
}

void EditorUI::EndFrame()
{
    ImGui::Render();
}

GALUIRenderer* EditorUI::GetRenderer() const
{
    return m_Renderer.get();
}

ImTextureData* EditorUI::GetSceneTexture() const
{
    return m_SceneTexture.get();
}

void EditorUI::UpdateSceneTexture(const GALTexture& texture, const uint32_t frameIndex)
{
    m_SceneTexture->SetTexID(m_Renderer->UpdateSceneTexture(texture, frameIndex));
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
    m_SceneTexture.reset();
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
