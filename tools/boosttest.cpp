/* Console test for the suspend/resume primitive. Launches a child process that
 * continuously writes to a file, then suspends it (output must stop) and
 * resumes it (output must continue) - proving the freeze is real and
 * reversible. Uses a throwaway child we own, so no elevation is needed.
 * Not part of the main application. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include "boost/proc_control.h"

static long long fileSize(HANDLE h)
{
    LARGE_INTEGER li = {};
    GetFileSizeEx(h, &li);
    return li.QuadPart;
}

int main()
{
    /* Temp file the child will flood with output. */
    wchar_t tmpDir[MAX_PATH], tmpFile[MAX_PATH];
    GetTempPathW(MAX_PATH, tmpDir);
    GetTempFileNameW(tmpDir, L"pbt", 0, tmpFile);

    SECURITY_ATTRIBUTES sa = {};
    sa.nLength        = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE hFile = CreateFileW(tmpFile, GENERIC_READ | GENERIC_WRITE,
                               FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) { printf("temp file failed\n"); return 1; }

    /* A fast, CPU-bound writer: cmd echoing in a tight loop, redirected here. */
    STARTUPINFOW si = {};
    si.cb         = sizeof(si);
    si.dwFlags    = STARTF_USESTDHANDLES;
    si.hStdOutput = hFile;
    si.hStdError  = hFile;

    PROCESS_INFORMATION pi = {};
    wchar_t cmd[] = L"cmd.exe /c \"for /L %i in (1,1,100000000) do @echo x\"";
    if (!CreateProcessW(nullptr, cmd, nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                        nullptr, nullptr, &si, &pi)) {
        printf("CreateProcess failed: %lu\n", GetLastError());
        CloseHandle(hFile);
        return 1;
    }
    printf("launched child pid %lu (writing output)\n", pi.dwProcessId);

    Sleep(1200);
    long long before = fileSize(hFile);

    bool sOk = suspendProcess(pi.dwProcessId);
    Sleep(1200);
    long long during = fileSize(hFile);

    bool rOk = resumeProcess(pi.dwProcessId);
    Sleep(1200);
    long long after = fileSize(hFile);

    long long grewSuspended = during - before;
    long long grewResumed   = after  - during;

    printf("suspend call: %s    resume call: %s\n", sOk ? "ok" : "FAIL", rOk ? "ok" : "FAIL");
    printf("output bytes:  before=%lld   during-suspend=%lld   after-resume=%lld\n",
           before, during, after);
    printf("growth while suspended: %lld bytes\n", grewSuspended);
    printf("growth after resume:    %lld bytes\n", grewResumed);

    bool pass = sOk && rOk && grewResumed > 1000 && grewSuspended < grewResumed / 4;
    printf("RESULT: %s\n", pass ? "PASS - suspend froze output, resume restored it"
                                : "CHECK - unexpected growth pattern");

    TerminateProcess(pi.hProcess, 0);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(hFile);
    DeleteFileW(tmpFile);
    return 0;
}
