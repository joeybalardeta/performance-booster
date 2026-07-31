#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include "app/window.h"
#include "render/renderer.h"
#include "imgui.h"
#include "imgui_impl_win32.h"

/* Declared in imgui_impl_win32.h behind a #if 0 to avoid pulling in windows.h. */
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

/* Registers the window class and creates a standard resizable window centered
 * on the primary monitor, plus the persistent tray icon. */
HRESULT Window::create(HINSTANCE hInst)
{
    WNDCLASSEXW wc   = {};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = s_WndProc;
    wc.hInstance     = hInst;
    wc.lpszClassName = kClassName;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon         = LoadIconW(nullptr, IDI_APPLICATION);
    RegisterClassExW(&wc);

    const int x = (GetSystemMetrics(SM_CXSCREEN) - kWidth)  / 2;
    const int y = (GetSystemMetrics(SM_CYSCREEN) - kHeight) / 2;

    m_hwnd = CreateWindowExW(
        0, kClassName, L"Performance Booster",
        WS_OVERLAPPEDWINDOW,
        x, y, kWidth, kHeight,
        nullptr, nullptr, hInst, this);

    if (!m_hwnd)
        return HRESULT_FROM_WIN32(GetLastError());

    ShowWindow(m_hwnd, SW_SHOW);
    UpdateWindow(m_hwnd);
    addTrayIcon();
    return S_OK;
}

/* Drains all pending messages without blocking so the render loop keeps
 * running. Returns false when a quit message has been received. */
bool Window::pumpMessages()
{
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT)
            return false;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return true;
}

/* Adds the persistent notification-area icon. */
void Window::addTrayIcon()
{
    NOTIFYICONDATAW nid  = {};
    nid.cbSize           = sizeof(nid);
    nid.hWnd             = m_hwnd;
    nid.uID              = 1;
    nid.uFlags           = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = kTrayMsg;
    nid.hIcon            = LoadIconW(nullptr, IDI_APPLICATION);
    lstrcpynW(nid.szTip, L"Performance Booster", ARRAYSIZE(nid.szTip));
    Shell_NotifyIconW(NIM_ADD, &nid);
} /* addTrayIcon */

/* Removes the notification-area icon (on real exit). */
void Window::removeTrayIcon()
{
    NOTIFYICONDATAW nid = {};
    nid.cbSize          = sizeof(nid);
    nid.hWnd            = m_hwnd;
    nid.uID             = 1;
    Shell_NotifyIconW(NIM_DELETE, &nid);
} /* removeTrayIcon */

/* Hides the window to the tray; the app (and any active boost) keeps running
 * while the main loop idles at near-zero CPU/GPU. */
void Window::hideToTray()
{
    ShowWindow(m_hwnd, SW_HIDE);
    m_trayed = true;
} /* hideToTray */

/* Brings the window back from the tray. */
void Window::restoreFromTray()
{
    m_trayed = false;
    ShowWindow(m_hwnd, SW_SHOW);
    if (IsIconic(m_hwnd))
        ShowWindow(m_hwnd, SW_RESTORE);
    SetForegroundWindow(m_hwnd);
} /* restoreFromTray */

/* Right-click tray menu: Open / Exit. */
void Window::showTrayMenu()
{
    POINT pt;
    HMENU menu;
    UINT  cmd;

    GetCursorPos(&pt);
    menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, kTrayCmdOpen, L"Open Performance Booster");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kTrayCmdExit, L"Exit");

    /* Required so the menu closes when clicking elsewhere. */
    SetForegroundWindow(m_hwnd);
    cmd = (UINT)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                               pt.x, pt.y, 0, m_hwnd, nullptr);
    DestroyMenu(menu);

    if (cmd == kTrayCmdOpen) restoreFromTray();
    if (cmd == kTrayCmdExit) DestroyWindow(m_hwnd);
} /* showTrayMenu */

/* Routes messages to the owning Window instance stored in GWLP_USERDATA. */
LRESULT CALLBACK Window::s_WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    Window* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = static_cast<Window*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->m_hwnd = hwnd;
    } else {
        self = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->wndProc(hwnd, msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* Per-instance message handling: forwards input to ImGui, resizes the swap
 * chain, clamps the minimum window size, and handles the tray icon. */
LRESULT Window::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (ImGui::GetCurrentContext() && ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp))
        return true;

    switch (msg)
    {
    case WM_SIZE:
        /* Minimise goes to the tray instead of the taskbar. */
        if (wp == SIZE_MINIMIZED) {
            hideToTray();
            return 0;
        }
        if (m_renderer)
            m_renderer->resize(LOWORD(lp), HIWORD(lp));
        return 0;

    case WM_CLOSE:
        /* Closing hides to the tray so an active boost keeps running; Exit is
         * in the tray menu. */
        hideToTray();
        return 0;

    case WM_GETMINMAXINFO:
    {
        /* The smallest size at which the dashboard fits without scrollbars:
         * the boost bar's controls set the width, the card row the height. */
        auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
        mmi->ptMinTrackSize.x = 1040;
        mmi->ptMinTrackSize.y = 660;
        return 0;
    }

    case kTrayMsg:
        if (lp == WM_LBUTTONUP || lp == WM_LBUTTONDBLCLK)
            restoreFromTray();
        else if (lp == WM_RBUTTONUP)
            showTrayMenu();
        return 0;

    case WM_DESTROY:
        removeTrayIcon();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
