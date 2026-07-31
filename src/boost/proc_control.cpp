#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include "boost/proc_control.h"
#include "util/winstr.h"

namespace {
    /* NtSuspendProcess / NtResumeProcess both take a process handle and return
     * an NTSTATUS (>= 0 means success). Resolved once from the already-loaded
     * ntdll. */
    typedef LONG (NTAPI *NtProcFn)(HANDLE);

    NtProcFn g_suspend = nullptr;
    NtProcFn g_resume  = nullptr;
    bool     g_tried   = false;

    void ensureLoaded()
    {
        if (g_tried) return;
        g_tried = true;

        HMODULE nt = GetModuleHandleW(L"ntdll.dll");
        if (!nt) return;
        g_suspend = (NtProcFn)GetProcAddress(nt, "NtSuspendProcess");
        g_resume  = (NtProcFn)GetProcAddress(nt, "NtResumeProcess");
    }

    /* Opens the process with suspend/resume rights and applies fn, reporting
     * why it failed so the caller can log something the user can act on. */
    bool control(unsigned long pid, NtProcFn fn, std::string* err)
    {
        if (!fn) {
            if (err) *err = "ntdll suspend/resume unavailable";
            return false;
        }

        HANDLE h = OpenProcess(PROCESS_SUSPEND_RESUME, FALSE, pid);
        if (!h) {
            if (err) *err = winstr::errorText(GetLastError());
            return false;
        }

        LONG status = fn(h);
        CloseHandle(h);

        if (status < 0) { /* not NT_SUCCESS */
            if (err) {
                char buf[32];
                snprintf(buf, sizeof(buf), "NTSTATUS 0x%08lX", (unsigned long)status);
                *err = buf;
            }
            return false;
        }
        return true;
    }
} /* namespace */

bool suspendProcess(unsigned long pid, std::string* err)
{
    ensureLoaded();
    return control(pid, g_suspend, err);
} /* suspendProcess */

bool resumeProcess(unsigned long pid, std::string* err)
{
    ensureLoaded();
    return control(pid, g_resume, err);
} /* resumeProcess */
