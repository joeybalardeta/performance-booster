/* Performance Booster - application entry point.
 * Creates the window, Direct3D 11 renderer, system monitor and UI, then runs
 * the frame loop. Phase 1 is read-only telemetry: nothing here changes any
 * system state.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>      /* timeBeginPeriod - for accurate frame pacing */
#include "app/window.h"
#include "render/renderer.h"
#include "monitor/monitor.h"
#include "ui/ui.h"
#include "imgui_impl_win32.h"

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int)
{
    Window        window;
    Renderer      renderer;
    Monitor       monitor;
    Ui            ui;
    LARGE_INTEGER freq;
    LARGE_INTEGER frameStart;
    LARGE_INTEGER frameEnd;

    /* Match physical pixels so text stays crisp on high-DPI displays. */
    ImGui_ImplWin32_EnableDpiAwareness();

    if (FAILED(window.create(hInst)))
        return 1;
    window.setRenderer(&renderer);

    if (FAILED(renderer.init(window.hwnd())))
        return 1;

    monitor.init();

    /* 1 ms timer resolution so the pacing Sleep below is accurate. */
    timeBeginPeriod(1);
    QueryPerformanceFrequency(&freq);

    /* Main loop: pump messages, sample metrics, draw one frame, then sleep to
     * cap the frame rate. In the tray nothing renders and telemetry stops -
     * the loop parks on the message queue at near-zero CPU/GPU. */
    while (window.pumpMessages()) {
        if (window.isTrayed()) {
            /* Tray mode: no rendering, no telemetry. Wake only for messages
             * (tray clicks), plus a slow tick while game detection has work. */
            ui.backgroundPoll(monitor);
            DWORD waitMs = ui.wantsBackgroundPoll() ? 2000 : INFINITE;
            MsgWaitForMultipleObjects(0, nullptr, FALSE, waitMs, QS_ALLINPUT);
            continue;
        }

        QueryPerformanceCounter(&frameStart);

        monitor.setIntervalMs(ui.updateRateMs());
        monitor.sample();
        if (renderer.beginFrame()) {
            ui.draw(monitor);
            renderer.endFrame();
        }

        /* Pace the frame: ~120 FPS focused, ~60 FPS unfocused. */
        bool   foreground = (GetForegroundWindow() == window.hwnd());
        double targetMs    = foreground ? 1000.0 / 120.0 : 1000.0 / 60.0;
        QueryPerformanceCounter(&frameEnd);
        double elapsedMs = (double)(frameEnd.QuadPart - frameStart.QuadPart) * 1000.0 / (double)freq.QuadPart;
        if (elapsedMs < targetMs)
            Sleep((DWORD)(targetMs - elapsedMs));
    }

    timeEndPeriod(1);
    monitor.shutdown();
    renderer.destroy();
    return 0;
}
