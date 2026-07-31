/* Console test for the memory-reclaim primitive. Allocates and touches a large
 * buffer so this process's working set grows, then calls EmptyWorkingSet on
 * itself (the same call trimMemory() makes on other processes) and shows the
 * working set collapse. Proves the reclaim is real. Not part of the app. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <cstdio>
#include <cstring>

static unsigned long long workingSetMB()
{
    PROCESS_MEMORY_COUNTERS pmc = {};
    GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc));
    return pmc.WorkingSetSize / (1024ull * 1024ull);
}

int main()
{
    const size_t bytes = 200ull * 1024 * 1024; /* 200 MB */

    /* Touch every page so it is resident in the working set. */
    char* buf = (char*)VirtualAlloc(nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!buf) { printf("alloc failed\n"); return 1; }
    memset(buf, 1, bytes);

    unsigned long long before = workingSetMB();

    /* The same primitive trimMemory() uses per process. */
    EmptyWorkingSet(GetCurrentProcess());

    unsigned long long after = workingSetMB();

    printf("working set:  before=%llu MB   after EmptyWorkingSet=%llu MB\n", before, after);
    bool pass = after < before / 2;
    printf("RESULT: %s\n", pass ? "PASS - working set collapsed after trim"
                                : "CHECK - working set did not drop as expected");

    VirtualFree(buf, 0, MEM_RELEASE);
    return pass ? 0 : 1;
}
