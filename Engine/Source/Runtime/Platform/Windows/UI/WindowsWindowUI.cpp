#include <GLFW/glfw3.h>
#include <imgui_impl_glfw.h>

#include <Runtime/Platform/Window.h>
#include <Runtime/Platform/WindowUI.h>

namespace SnowyArk
{
bool WindowUI::Initialize(Window& window)
{
    return window.m_GlfwWindow != nullptr && ImGui_ImplGlfw_InitForVulkan(static_cast<GLFWwindow*>(window.m_GlfwWindow), true);
}

void WindowUI::NewFrame()
{
    ImGui_ImplGlfw_NewFrame();
}

void WindowUI::Shutdown() noexcept
{
    ImGui_ImplGlfw_Shutdown();
}
}
