/* Verifies the Game-tab priority helpers without touching any real game or the
 * registry: live-priority get/set runs against THIS harness process only, and
 * the IFEO launch-key check is read-only (a name that cannot exist). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include "boost/game_priority.h"
#include "processes/process_manager.h"

static int failures = 0;

/* Records one named pass/fail check. */
static void check(bool ok, const char* what)
{
    printf("  %s: %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

int main()
{
    unsigned long self = GetCurrentProcessId();

    /* Live priority: read, raise to High, read back, then restore Normal. */
    std::string before = gameLivePriorityText(self);
    printf("self pid %lu, priority before: %s\n", self, before.c_str());
    check(before == "Normal" || before == "Above normal", "own priority readable");

    check(gameSetLivePriorityHigh(self), "raise own process to High");
    check(gameLivePriorityText(self) == "High", "read back High");

    SetPriorityClass(GetCurrentProcess(), NORMAL_PRIORITY_CLASS); /* restore */
    check(gameLivePriorityText(self) == "Normal", "restored to Normal");

    /* Working set of our own process must be non-zero. */
    unsigned long long mb = gameWorkingSetMB(self);
    printf("own working set: %llu MB\n", mb);
    check(mb > 0, "working set readable");

    /* IFEO launch key: read-only checks. A name that cannot exist reads Off;
     * an invalid pid yields safe fallbacks. */
    check(!gameIfeoHighPriority("pb-selftest-nonexistent-game.exe"),
          "absent launch key reads Off");
    check(gameLivePriorityText(0) == "unknown", "pid 0 priority is 'unknown'");
    check(gameWorkingSetMB(0) == 0, "pid 0 working set is 0");
    check(!gameSetLivePriorityHigh(0), "pid 0 set-priority fails safely");

    /* pidOf: find ourselves and a process that surely runs; miss cleanly. */
    char exe[MAX_PATH] = "";
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    const char* base = exe;
    for (const char* p = exe; *p; ++p)
        if (*p == '\\' || *p == '/') base = p + 1;
    std::string me(base);
    for (char& c : me) c = (char)tolower((unsigned char)c);

    unsigned long found = ProcessManager::pidOf(me);
    printf("pidOf(%s) = %lu\n", me.c_str(), found);
    check(found == self, "pidOf finds this process");
    check(ProcessManager::pidOf("explorer.exe") != 0, "pidOf finds explorer.exe");
    check(ProcessManager::pidOf("pb-selftest-nonexistent-game.exe") == 0,
          "pidOf misses cleanly");

    printf("\nRESULT: %s\n", failures == 0 ? "PASS" : "FAIL");
    return failures == 0 ? 0 : 1;
} /* main */
