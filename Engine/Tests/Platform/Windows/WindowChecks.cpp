#include <TestRunner.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <Runtime/Platform/Window.h>

namespace SnowyArk
{

void TestRunner::ResizeTestWindow(Window& window, const uint32_t width, const uint32_t height)
{
    Require(SetWindowPos(static_cast<HWND>(window.GetNativeHandle().hwnd), nullptr, 0, 0, static_cast<int>(width), static_cast<int>(height), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE) != 0,
            "GPU test window resizes");
}

}
