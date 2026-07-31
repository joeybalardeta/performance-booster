/* Read-only check of the new game-detection building blocks:
 * ProcessManager::nameOf/isKnownNonGame, and the Steam RunningAppID +
 * SHQueryUserNotificationState signals. Enumerates and reads only. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <cstdio>
#include "processes/process_manager.h"

static int failures = 0;
static void check(bool ok, const char* what) { printf("  %s: %s\n", ok ? "PASS" : "FAIL", what); if (!ok) ++failures; }

int main()
{
    /* nameOf / isKnownNonGame against real, known processes. */
    unsigned long selfPid = GetCurrentProcessId();
    std::string   selfName = ProcessManager::nameOf(selfPid);
    printf("self: pid=%lu name='%s'\n", selfPid, selfName.c_str());
    check(!selfName.empty(), "nameOf resolves this process");

    unsigned long explorerPid = ProcessManager::pidOf("explorer.exe");
    check(explorerPid != 0, "pidOf finds explorer.exe");
    if (explorerPid) {
        std::string n = ProcessManager::nameOf(explorerPid);
        printf("explorer: pid=%lu name='%s'\n", explorerPid, n.c_str());
        check(n == "explorer.exe", "nameOf matches explorer.exe");
        check(ProcessManager::isKnownNonGame(n), "explorer.exe is known-non-game (shell)");
    }
    check(ProcessManager::isKnownNonGame("chrome.exe"), "chrome.exe is known-non-game (curated safe)");
    check(!ProcessManager::isKnownNonGame("some_random_unheardof_game.exe"),
          "an unrecognized name is NOT known-non-game");

    /* Foreground-window signal (whatever has focus right now). */
    HWND fg = GetForegroundWindow();
    DWORD fgPid = 0;
    if (fg) GetWindowThreadProcessId(fg, &fgPid);
    std::string fgName = fgPid ? ProcessManager::nameOf(fgPid) : "";
    printf("foreground: pid=%lu name='%s'\n", fgPid, fgName.c_str());

    /* SHQueryUserNotificationState - just confirm it resolves and returns a
     * documented value; the desktop is not expected to be fullscreen now. */
    QUERY_USER_NOTIFICATION_STATE state;
    HRESULT hr = SHQueryUserNotificationState(&state);
    printf("SHQueryUserNotificationState: hr=0x%08lx state=%d\n", (unsigned long)hr, (int)state);
    check(hr == S_OK, "SHQueryUserNotificationState succeeds");

    /* Steam RunningAppID (0 or absent expected if no game is running). */
    DWORD appId = 0, cb = sizeof(appId);
    LONG r = RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"RunningAppID",
                          RRF_RT_REG_DWORD, nullptr, &appId, &cb);
    printf("Steam RunningAppID: %s (%lu)\n", r == ERROR_SUCCESS ? "present" : "absent", appId);

    printf("\nRESULT: %s\n", failures == 0 ? "PASS" : "FAIL");
    return failures == 0 ? 0 : 1;
} /* main */
