#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include "boost/mem_control.h"

namespace {
    /* NtSetSystemInformation, resolved from ntdll at call time. */
    typedef LONG (NTAPI *NtSetSysInfoFn)(int, PVOID, ULONG);

    /* Undocumented-but-stable constants for purging the standby list. */
    constexpr int  kSystemMemoryListInformation = 0x50; /* 80 */
    constexpr int  kMemoryPurgeStandbyList      = 4;

    /* Available physical RAM in bytes right now. */
    unsigned long long availPhys()
    {
        MEMORYSTATUSEX m = {};
        m.dwLength = sizeof(m);
        GlobalMemoryStatusEx(&m);
        return m.ullAvailPhys;
    }

    /* Trims the working set of every process we can open, except this process
     * and the two pseudo-processes (0 = Idle, 4 = System). */
    void trimWorkingSets()
    {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) return;

        DWORD self = GetCurrentProcessId();
        PROCESSENTRY32W pe = {};
        pe.dwSize = sizeof(pe);

        if (Process32FirstW(snap, &pe)) {
            do {
                DWORD pid = pe.th32ProcessID;
                if (pid == 0 || pid == 4 || pid == self) continue;

                HANDLE h = OpenProcess(PROCESS_SET_QUOTA | PROCESS_QUERY_LIMITED_INFORMATION,
                                       FALSE, pid);
                if (h) {
                    EmptyWorkingSet(h);
                    CloseHandle(h);
                }
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }

    /* Enables a named privilege on this process's token (needed to purge the
     * standby list). Best-effort: returns false if it can't be enabled. */
    bool enablePrivilege(const wchar_t* name)
    {
        HANDLE token = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES, &token))
            return false;

        TOKEN_PRIVILEGES tp = {};
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        bool ok = LookupPrivilegeValueW(nullptr, name, &tp.Privileges[0].Luid) &&
                  AdjustTokenPrivileges(token, FALSE, &tp, 0, nullptr, nullptr) &&
                  GetLastError() == ERROR_SUCCESS;

        CloseHandle(token);
        return ok;
    }

    /* Purges the system standby (cached) memory list. No-op without admin. */
    void purgeStandbyList()
    {
        HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        if (!ntdll) return;

        auto fn = (NtSetSysInfoFn)GetProcAddress(ntdll, "NtSetSystemInformation");
        if (!fn) return;

        enablePrivilege(L"SeProfileSingleProcessPrivilege");

        int command = kMemoryPurgeStandbyList;
        fn(kSystemMemoryListInformation, &command, sizeof(command));
    }
} /* namespace */

/* Reclaims memory and reports the MB of physical RAM freed. */
unsigned long long trimMemory()
{
    unsigned long long before = availPhys();

    trimWorkingSets();
    purgeStandbyList();

    unsigned long long after = availPhys();

    /* Report only real gains; timing jitter can make "after" momentarily lower. */
    if (after <= before) return 0;
    return (after - before) / (1024ull * 1024ull);
} /* trimMemory */
