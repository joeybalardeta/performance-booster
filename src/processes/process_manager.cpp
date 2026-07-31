#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <dwmapi.h>
#include <algorithm>
#include <unordered_set>
#include "processes/process_manager.h"
#include "util/winstr.h"

namespace {
    /* Never-suspend list: core OS, the Windows shell / UI / input stack, GPU and
     * audio drivers, anti-cheat, and protected user apps (Discord, Claude, game
     * launchers). Suspending anything here can freeze the desktop, crash a game,
     * or trip anti-cheat, so these are always Critical. */
    const char* kCritical[] = {
        /* Core OS. */
        "system", "registry", "memory compression", "smss.exe", "csrss.exe",
        "wininit.exe", "winlogon.exe", "services.exe", "lsass.exe", "svchost.exe",
        "fontdrvhost.exe", "conhost.exe", "dllhost.exe", "audiodg.exe",
        "spoolsv.exe", "wudfhost.exe", "backgroundtaskhost.exe", "perfbooster.exe",
        /* Shell / desktop / input - suspending these hangs the UI. */
        "dwm.exe", "explorer.exe", "sihost.exe", "ctfmon.exe", "taskhostw.exe",
        "runtimebroker.exe", "startmenuexperiencehost.exe", "shellexperiencehost.exe",
        "searchhost.exe", "searchapp.exe", "searchindexer.exe", "textinputhost.exe",
        "applicationframehost.exe", "systemsettings.exe", "lockapp.exe",
        "useroobebroker.exe", "widgets.exe", "widgetservice.exe",
        "phoneexperiencehost.exe", "smartscreen.exe",
        /* Security / GPU / audio drivers. */
        "securityhealthservice.exe", "securityhealthsystray.exe",
        "nvcontainer.exe", "nvdisplay.container.exe", "nvidia web helper.exe",
        "nvsphelper64.exe", "rtkauduservice64.exe", "igfxem.exe",
        /* Anti-cheat - suspending can crash the game or trigger a ban. */
        "vgtray.exe", "vgc.exe", "vanguard.exe", "easyanticheat.exe",
        "easyanticheat_eos.exe", "beservice.exe", "battleye.exe",
        /* Protected user apps. */
        "discord.exe", "discordptb.exe", "discordcanary.exe", "claude.exe",
        /* Game launchers - suspending can break the running game or its overlay. */
        "steam.exe", "steamwebhelper.exe", "steamservice.exe",
        "epicgameslauncher.exe", "epicwebhelper.exe", "eogshelper.exe",
        "ealauncher.exe", "eadesktop.exe", "eabackgroundservice.exe", "origin.exe",
        "battle.net.exe", "battle.net helper.exe", "galaxyclient.exe",
        "galaxyclienthelper.exe", "goggalaxy.exe", "upc.exe", "ubisoftconnect.exe",
        "uplay.exe", "riotclientservices.exe", "riotclient.exe", "leagueclient.exe",
        "rockstarlauncher.exe", "playnite.desktopapp.exe"
    };

    /* Curated background apps that are safe to suspend. These form the "Light"
     * intensity tier and cover tray apps that may have no visible window. */
    const char* kSafe[] = {
        "chrome.exe", "firefox.exe", "msedge.exe", "opera.exe", "opera_gx.exe",
        "brave.exe", "vivaldi.exe", "spotify.exe", "slack.exe", "teams.exe",
        "ms-teams.exe", "skype.exe", "zoom.exe", "onedrive.exe", "dropbox.exe",
        "googledrivefs.exe", "adobearm.exe", "acrotray.exe", "obs64.exe",
        "wallpaper32.exe", "wallpaper64.exe", "cefsharp.browsersubprocess.exe"
    };

    bool nameInList(const std::string& n, const char* const* list, size_t count)
    {
        for (size_t i = 0; i < count; ++i)
            if (n == list[i]) return true;
        return false;
    }

    /* Collects PIDs that own a normal, visible, top-level application window -
     * i.e. real user apps as opposed to windowless background helpers. This is
     * the standard "alt-tab window" test: visible, un-owned, not a tool window,
     * not DWM-cloaked, and titled. */
    BOOL CALLBACK collectWindowPids(HWND h, LPARAM lp)
    {
        auto* set = reinterpret_cast<std::unordered_set<unsigned long>*>(lp);

        if (!IsWindowVisible(h))               return TRUE;
        if (GetWindow(h, GW_OWNER) != nullptr) return TRUE;
        if (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;

        int cloaked = 0;
        DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
        if (cloaked)                       return TRUE;
        if (GetWindowTextLengthW(h) == 0)  return TRUE;

        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        if (pid) set->insert(pid);
        return TRUE;
    }
} /* namespace */

/* Enumerates every process, reads its working set and classifies it. The user's
 * current selection is preserved across the refresh (matched by PID). */
void ProcessManager::refresh()
{
    /* Remember prior selection so a periodic refresh never changes it. */
    std::unordered_set<unsigned long> wasSelected;
    for (const ProcInfo& p : m_procs)
        if (p.selected) wasSelected.insert(p.pid);

    /* PIDs that own a real application window (drives the safe/caution split). */
    std::unordered_set<unsigned long> windowPids;
    EnumWindows(collectWindowPids, reinterpret_cast<LPARAM>(&windowPids));

    m_procs.clear();

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;

    PROCESSENTRY32W pe = {};
    pe.dwSize = sizeof(pe);

    if (Process32FirstW(snap, &pe)) {
        do {
            ProcInfo info;
            info.pid  = pe.th32ProcessID;
            info.name = winstr::narrow(pe.szExeFile);

            bool   openable = false;
            HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, info.pid);
            if (h) {
                openable = true;
                PROCESS_MEMORY_COUNTERS pmc = {};
                if (GetProcessMemoryInfo(h, &pmc, sizeof(pmc)))
                    info.workingSetMB = pmc.WorkingSetSize / (1024ull * 1024ull);
                CloseHandle(h);
            }

            std::string nl = winstr::toLower(info.name);
            bool windowed  = windowPids.count(info.pid) != 0;

            info.klass     = classify(nl, info.pid, openable, windowed);
            info.knownSafe = nameInList(nl, kSafe, sizeof(kSafe) / sizeof(kSafe[0]));
            info.selected  = wasSelected.count(info.pid) != 0;
            m_procs.push_back(std::move(info));
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);

    /* Heaviest processes first - that's what the user cares about. */
    std::sort(m_procs.begin(), m_procs.end(),
              [](const ProcInfo& a, const ProcInfo& b) { return a.workingSetMB > b.workingSetMB; });
} /* refresh */

/* Classifies a process by the protected/safe lists plus a window heuristic:
 * an unknown process is only "Safe" (suspendable) if it owns a real window;
 * unknown windowless processes stay "Caution" and are never auto-suspended. */
ProcClass ProcessManager::classify(const std::string& nameLower, unsigned long pid,
                                   bool openable, bool windowed)
{
    if (pid == 0 || pid == 4)          return ProcClass::Critical;
    if (pid == GetCurrentProcessId())  return ProcClass::Critical;
    if (!openable)                     return ProcClass::Critical;

    if (nameInList(nameLower, kCritical, sizeof(kCritical) / sizeof(kCritical[0])))
        return ProcClass::Critical;
    if (nameInList(nameLower, kSafe, sizeof(kSafe) / sizeof(kSafe[0])))
        return ProcClass::Safe;

    /* A normal windowed user app is safe to suspend; everything else (unknown,
     * windowless - typically a background/system helper) stays cautious. */
    return windowed ? ProcClass::Safe : ProcClass::Caution;
} /* classify */

/* Number of processes currently marked for boost. */
int ProcessManager::selectedCount() const
{
    int n = 0;
    for (const ProcInfo& p : m_procs)
        if (p.selected) ++n;
    return n;
}

/* Total working set of the marked processes, in MB. */
unsigned long long ProcessManager::selectedMemoryMB() const
{
    unsigned long long m = 0;
    for (const ProcInfo& p : m_procs)
        if (p.selected) m += p.workingSetMB;
    return m;
}

/* Lower-case names of every running process - a cheap poll for game detection. */
std::unordered_set<std::string> ProcessManager::runningNames()
{
    std::unordered_set<std::string> out;

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return out;

    PROCESSENTRY32W pe = {};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            out.insert(winstr::toLower(winstr::narrow(pe.szExeFile)));
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return out;
} /* runningNames */

/* PID of the first running process with this lower-case exe name (0 if none). */
unsigned long ProcessManager::pidOf(const std::string& exeLower)
{
    unsigned long   pid  = 0;
    HANDLE          snap;
    PROCESSENTRY32W pe   = {};

    snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;

    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (winstr::toLower(winstr::narrow(pe.szExeFile)) == exeLower) {
                pid = pe.th32ProcessID;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return pid;
} /* pidOf */

/* Lower-case exe name of a specific process ("" if it cannot be opened). */
std::string ProcessManager::nameOf(unsigned long pid)
{
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return "";

    wchar_t path[MAX_PATH] = L"";
    DWORD   len            = MAX_PATH;
    std::string out;
    if (QueryFullProcessImageNameW(h, 0, path, &len)) {
        const wchar_t* base = path;
        for (const wchar_t* p = path; *p; ++p)
            if (*p == L'\\') base = p + 1;
        out = winstr::toLower(winstr::narrow(base));
    }
    CloseHandle(h);
    return out;
} /* nameOf */

/* True if the name is on the protected or curated-safe lists - already known
 * to be something other than a game. */
bool ProcessManager::isKnownNonGame(const std::string& nameLower)
{
    if (nameInList(nameLower, kCritical, sizeof(kCritical) / sizeof(kCritical[0]))) return true;
    if (nameInList(nameLower, kSafe, sizeof(kSafe) / sizeof(kSafe[0])))            return true;
    return false;
} /* isKnownNonGame */
