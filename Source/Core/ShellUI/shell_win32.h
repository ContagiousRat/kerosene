#pragma once
#include <windows.h>
#include <string>

namespace ui {

enum class BlurMode
{
    None        = 0,
    Transparent = 2,
    Blur        = 3,
    Acrylic     = 4,
};

void ApplyWindowBlur(HWND hwnd, BlurMode mode, unsigned int tint = 0x01000000);

HWND CreateMenuWindow(const wchar_t* class_name, const wchar_t* title,
                      int width, int height, WNDPROC wndproc);

void BeginNativeDrag(HWND hwnd);

std::string AssetPath(const char* relative);

}
