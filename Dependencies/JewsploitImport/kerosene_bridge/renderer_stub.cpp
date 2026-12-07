#include "renderer/Renderer.h"
#include "Core/Graphics/Graphics.h"

#include <Windows.h>

namespace Cheat {

bool Renderer::Initialize(HINSTANCE instance)
{
    (void)instance;
    return true;
}

void Renderer::Shutdown() {}

void Renderer::MainLoop() {}

void Renderer::SetClickThrough(bool click_through)
{
    (void)click_through;
}

void Renderer::SetTextInputFocus(bool want_text)
{
    (void)want_text;
}

bool Renderer::CreateDevice()
{
    return true;
}

void Renderer::CleanupDevice() {}

void Renderer::CreateRenderTarget() {}

void Renderer::CleanupRenderTarget() {}

LRESULT WINAPI Renderer::WndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    (void)msg;
    (void)wparam;
    (void)lparam;
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

HWND Renderer::FindGameWindow()
{
    return FindWindowA(nullptr, "Roblox");
}

void Renderer::SyncToGameWindow() {}

void Renderer::ResizeSwapchain(int w, int h)
{
    (void)w;
    (void)h;
}

HWND Renderer::GetHwnd()
{
    if (Graphic && Graphic->Detail && Graphic->Detail->Window)
        return Graphic->Detail->Window;
    return m_Hwnd;
}

bool Renderer::IsGameActive()
{
    const HWND fg = GetForegroundWindow();
    const HWND game = FindGameWindow();
    if (game && (fg == game || IsChild(game, fg)))
        return true;
    if (Graphic && Graphic->Detail && fg == Graphic->Detail->Window)
        return true;
    return m_GameActive;
}

} // namespace Cheat
