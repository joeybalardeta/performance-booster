#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

class Renderer;

/* Owns the top-level application window, its non-blocking message pump, and
 * the tray icon. Minimising or closing the window hides it to the tray (the
 * app keeps running, e.g. an active boost); Exit lives in the tray menu. */
class Window {
public:
    HRESULT create(HINSTANCE hInst);
    void    setRenderer(Renderer* r) { m_renderer = r; }
    HWND    hwnd() const             { return m_hwnd; }
    bool    isTrayed() const         { return m_trayed; }
    bool    pumpMessages();  /* returns false once the app has quit */

private:
    static LRESULT CALLBACK s_WndProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT wndProc(HWND, UINT, WPARAM, LPARAM);

    void addTrayIcon();
    void removeTrayIcon();
    void hideToTray();
    void restoreFromTray();
    void showTrayMenu();

    HWND      m_hwnd      = nullptr;
    Renderer* m_renderer  = nullptr;
    bool      m_trayed    = false;

    static constexpr wchar_t kClassName[] = L"PerfBoosterWindow";
    static constexpr int     kWidth       = 1200;
    static constexpr int     kHeight      = 780;

    /* Tray icon callback message and menu command ids. */
    static constexpr UINT kTrayMsg     = WM_APP + 1;
    static constexpr UINT kTrayCmdOpen = 1;
    static constexpr UINT kTrayCmdExit = 2;
};
