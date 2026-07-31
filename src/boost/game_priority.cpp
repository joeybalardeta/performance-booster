#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include "boost/game_priority.h"
#include "util/winstr.h"

namespace {
    /* CpuPriorityClass values used by the IFEO PerfOptions launch key:
     * 1 = Idle, 2 = Normal, 3 = High, 5 = Below normal, 6 = Above normal. */
    const DWORD    kCpuPriorityHigh = 3;
    const wchar_t* kCpuPriorityName = L"CpuPriorityClass";

    /* The IFEO PerfOptions subkey for an exe name (HKLM). */
    std::wstring perfOptionsKey(const std::string& exeName)
    {
        return L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\"
               L"Image File Execution Options\\" +
               winstr::widen(exeName) + L"\\PerfOptions";
    }
} /* namespace */

/* True when the exe has the high-CPU-priority launch key set. */
bool gameIfeoHighPriority(const std::string& exeName)
{
    DWORD v  = 0;
    DWORD cb = sizeof(v);

    if (exeName.empty()) return false;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, perfOptionsKey(exeName).c_str(),
                     kCpuPriorityName, RRF_RT_REG_DWORD, nullptr, &v, &cb) != ERROR_SUCCESS)
        return false;
    return v == kCpuPriorityHigh;
} /* gameIfeoHighPriority */

/* Sets (on) or removes (off) the high-priority launch key for the exe. */
bool gameSetIfeoHighPriority(const std::string& exeName, bool on)
{
    std::wstring key;
    LONG         r;

    if (exeName.empty()) return false;
    key = perfOptionsKey(exeName);

    if (on) {
        /* RegSetKeyValue creates the missing subkeys on the way down. */
        r = RegSetKeyValueW(HKEY_LOCAL_MACHINE, key.c_str(), kCpuPriorityName,
                            REG_DWORD, &kCpuPriorityHigh, sizeof(kCpuPriorityHigh));
        return r == ERROR_SUCCESS;
    }

    /* Remove the value; "already gone" counts as success. */
    r = RegDeleteKeyValueW(HKEY_LOCAL_MACHINE, key.c_str(), kCpuPriorityName);
    if (r != ERROR_SUCCESS && r != ERROR_FILE_NOT_FOUND && r != ERROR_PATH_NOT_FOUND)
        return false;

    /* Tidy up the PerfOptions key if it is now empty (fails harmlessly if not). */
    RegDeleteKeyW(HKEY_LOCAL_MACHINE, key.c_str());
    return true;
} /* gameSetIfeoHighPriority */

/* Bumps the running process to the High priority class (this run only). */
bool gameSetLivePriorityHigh(unsigned long pid)
{
    HANDLE h;
    BOOL   ok;

    if (pid == 0) return false;
    h = OpenProcess(PROCESS_SET_INFORMATION, FALSE, pid);
    if (!h) return false;
    ok = SetPriorityClass(h, HIGH_PRIORITY_CLASS);
    CloseHandle(h);
    return ok != FALSE;
} /* gameSetLivePriorityHigh */

/* The process's current priority class as text ("High", "Normal", ...). */
std::string gameLivePriorityText(unsigned long pid)
{
    HANDLE h;
    DWORD  cls;

    if (pid == 0) return "unknown";
    h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return "unknown";
    cls = GetPriorityClass(h);
    CloseHandle(h);

    switch (cls) {
    case IDLE_PRIORITY_CLASS:         return "Idle";
    case BELOW_NORMAL_PRIORITY_CLASS: return "Below normal";
    case NORMAL_PRIORITY_CLASS:       return "Normal";
    case ABOVE_NORMAL_PRIORITY_CLASS: return "Above normal";
    case HIGH_PRIORITY_CLASS:         return "High";
    case REALTIME_PRIORITY_CLASS:     return "Realtime";
    }
    return "unknown";
} /* gameLivePriorityText */

/* Working set of the process in MB (0 if it cannot be read). */
unsigned long long gameWorkingSetMB(unsigned long pid)
{
    HANDLE                   h;
    PROCESS_MEMORY_COUNTERS  pmc = {};
    unsigned long long       mb  = 0;

    if (pid == 0) return 0;
    h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return 0;
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(h, &pmc, sizeof(pmc)))
        mb = pmc.WorkingSetSize / (1024ull * 1024ull);
    CloseHandle(h);
    return mb;
} /* gameWorkingSetMB */
