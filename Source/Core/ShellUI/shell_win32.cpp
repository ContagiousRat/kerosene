#include "shell_win32.h"
#include "imgui.h"
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")

namespace ui {

namespace {
    struct ACCENTPOLICY { int nAccentState; int nFlags; int nColor; int nAnimationId; };
    struct WINCOMPATTRDATA { int nAttribute; PVOID pData; ULONG ulDataSize; };
    constexpr int WCA_ACCENT_POLICY = 19;
}

void ApplyWindowBlur(HWND hwnd, BlurMode mode, unsigned int tint)
{
    const HMODULE user32 = ::GetModuleHandleW(L"user32.dll");
    if (!user32)
        return;

    using pSetWindowCompositionAttribute = BOOL(WINAPI*)(HWND, WINCOMPATTRDATA*);
    const auto SetWindowCompositionAttribute =
        reinterpret_cast<pSetWindowCompositionAttribute>(
            ::GetProcAddress(user32, "SetWindowCompositionAttribute"));
    if (!SetWindowCompositionAttribute)
        return;

    ACCENTPOLICY policy{ static_cast<int>(mode), 2,
                         (mode == BlurMode::Acrylic) ? static_cast<int>(tint) : 0, 0 };
    WINCOMPATTRDATA data{ WCA_ACCENT_POLICY, &policy, sizeof(policy) };
    SetWindowCompositionAttribute(hwnd, &data);
}

HWND CreateMenuWindow(const wchar_t* class_name, const wchar_t* title,
                      int width, int height, WNDPROC wndproc)
{
    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_CLASSDC;
    wc.lpfnWndProc   = wndproc;
    wc.hInstance     = ::GetModuleHandleW(nullptr);
    wc.hCursor       = ::LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = class_name;
    ::RegisterClassExW(&wc);

    const int x = (::GetSystemMetrics(SM_CXSCREEN) - width) / 2;
    const int y = (::GetSystemMetrics(SM_CYSCREEN) - height) / 2;

    HWND hwnd = ::CreateWindowExW(0, class_name, title, WS_POPUP,
                                  x, y, width, height,
                                  nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd)
        return nullptr;

    ::SetWindowLongPtrW(hwnd, GWL_EXSTYLE,
                        ::GetWindowLongPtrW(hwnd, GWL_EXSTYLE) | WS_EX_LAYERED);
    ::SetLayeredWindowAttributes(hwnd, RGB(0, 0, 0), 255, LWA_ALPHA);

    MARGINS margins{ -1, -1, -1, -1 };
    ::DwmExtendFrameIntoClientArea(hwnd, &margins);

    return hwnd;
}

void BeginNativeDrag(HWND hwnd)
{
    ::ReleaseCapture();
    ::SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
    ImGui::GetIO().AddMouseButtonEvent(0, false);
}

std::string AssetPath(const char* relative)
{
    char module[MAX_PATH]{};
    const DWORD len = ::GetModuleFileNameA(nullptr, module, MAX_PATH);
    std::string dir(module, len);
    const size_t slash = dir.find_last_of("\\/");
    if (slash != std::string::npos)
        dir.resize(slash + 1);
    return dir + relative;
}

}
