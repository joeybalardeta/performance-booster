#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include "detect/game_detect.h"
#include "monitor/monitor.h"
#include "processes/process_manager.h"

namespace {
    /* Below this whole-GPU utilisation, a maximised window is just a maximised
     * window rather than something rendering a game. */
    const float kGpuBusyPct = 25.f;

    /* True when window h fills its entire monitor with no border - "borderless
     * fullscreen", the common presentation mode that the exclusive-fullscreen
     * check below does not catch. A couple of pixels of slack absorbs DPI and
     * border rounding. */
    bool isBorderlessFullscreen(HWND h)
    {
        if (!h) return false;
        RECT wr;
        if (!GetWindowRect(h, &wr)) return false;

        HMONITOR mon = MonitorFromWindow(h, MONITOR_DEFAULTTONULL);
        if (!mon) return false;
        MONITORINFO mi = {};
        mi.cbSize = sizeof(mi);
        if (!GetMonitorInfoW(mon, &mi)) return false;

        auto close = [](long a, long b) { long d = a - b; return (d < 0 ? -d : d) <= 2; };
        return close(wr.left, mi.rcMonitor.left)   && close(wr.top,    mi.rcMonitor.top) &&
               close(wr.right, mi.rcMonitor.right) && close(wr.bottom, mi.rcMonitor.bottom);
    }
} /* namespace */

/* PID that owns the foreground window. */
unsigned long gamedetect::foregroundPid()
{
    DWORD pid = 0;
    HWND  h   = GetForegroundWindow();

    if (h) GetWindowThreadProcessId(h, &pid);
    return pid;
} /* foregroundPid */

/* True while an exclusive-fullscreen Direct3D app owns the foreground - the
 * classic game presentation mode. Windows itself tracks this (it is what
 * suppresses notifications during fullscreen games), so it is a reliable,
 * name-free signal with no extra polling cost. */
bool gamedetect::exclusiveFullscreenActive()
{
    QUERY_USER_NOTIFICATION_STATE state;

    return SHQueryUserNotificationState(&state) == S_OK &&
           state == QUNS_RUNNING_D3D_FULL_SCREEN;
} /* exclusiveFullscreenActive */

/* True while Steam reports a game running (HKCU Software\Valve\Steam\
 * RunningAppID != 0). Tells us THAT a Steam game is active, not which process -
 * combined with the foreground process below. */
bool gamedetect::steamGameRunning()
{
    DWORD v  = 0;
    DWORD cb = sizeof(v);

    return RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"RunningAppID",
                        RRF_RT_REG_DWORD, nullptr, &v, &cb) == ERROR_SUCCESS && v != 0;
} /* steamGameRunning */

/* Best-effort detection of the foreground app as a game. */
std::string gamedetect::foregroundGame(const Monitor& mon)
{
    HWND        fg    = GetForegroundWindow();
    DWORD       fgPid = 0;
    std::string name;
    bool        borderlessUnderLoad;

    if (!fg) return "";
    GetWindowThreadProcessId(fg, &fgPid);
    if (!fgPid) return "";

    /* Anything already known to be a system, shell, launcher or everyday
     * background app is not a game, whatever it is doing on screen. */
    name = ProcessManager::nameOf(fgPid);
    if (name.empty() || ProcessManager::isKnownNonGame(name)) return "";

    borderlessUnderLoad = isBorderlessFullscreen(fg) &&
                          mon.current().gpuOk && mon.current().gpuPct > kGpuBusyPct;

    if (exclusiveFullscreenActive() || borderlessUnderLoad || steamGameRunning())
        return name;
    return "";
} /* foregroundGame */
