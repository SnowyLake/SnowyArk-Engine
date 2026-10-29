#include <cstdint>
#include <filesystem>

#include <TestRunner.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <Runtime/Core/Path.h>
#include <Runtime/Platform/Window.h>

namespace SnowyArk
{

void TestRunner::ResizeTestWindow(Window& window, const uint32_t width, const uint32_t height)
{
    Require(SetWindowPos(static_cast<HWND>(window.GetNativeHandle().hwnd), nullptr, 0, 0, static_cast<int>(width), static_cast<int>(height), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE) != 0,
            "GPU test window resizes");
}

void TestRunner::CheckValidationLayerModule()
{
#ifndef NDEBUG
    const HMODULE module = GetModuleHandleW(L"VkLayer_khronos_validation.dll");
    wchar_t path[MAX_PATH] {};
    const DWORD length = module != nullptr ? GetModuleFileNameW(module, path, MAX_PATH) : 0;
    Require(length > 0 && length < MAX_PATH, "Develop loads the validation layer DLL");
    if (length > 0 && length < MAX_PATH)
    {
        Require(std::filesystem::equivalent(path, Path::ExecutableDirectory() / "VulkanLayers/VkLayer_khronos_validation.dll"), "Develop loads the project-local validation layer");
    }
#endif
}

}
