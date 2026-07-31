/* Read-only test of process classification - the fix for the desktop-freeze.
 * It enumerates the real process list and checks that shell/system/protected
 * processes are NOT classified Safe (i.e. never auto-suspended), and prints the
 * Safe set so it can be eyeballed. Enumeration only - suspends nothing. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <string>
#include "processes/process_manager.h"
#include "util/winstr.h"

static int failures = 0;

/* Fails if any running process with one of these names is classified Safe. */
static void mustNotBeSafe(const ProcessManager& pm, const char* name)
{
    for (const ProcInfo& p : pm.list()) {
        if (winstr::toLower(p.name) == name && p.klass == ProcClass::Safe) {
            printf("  FAIL: %s is Safe (would be auto-suspended!)\n", name);
            ++failures;
            return;
        }
    }
}

int main()
{
    ProcessManager pm;
    pm.refresh();

    int nCrit = 0, nCaut = 0, nSafe = 0;
    for (const ProcInfo& p : pm.list()) {
        if      (p.klass == ProcClass::Critical) ++nCrit;
        else if (p.klass == ProcClass::Caution)  ++nCaut;
        else                                     ++nSafe;
    }
    printf("processes: %d total  -  %d critical, %d caution, %d safe\n",
           (int)pm.list().size(), nCrit, nCaut, nSafe);

    /* The processes whose suspension froze the desktop must be protected. */
    const char* mustProtect[] = {
        "explorer.exe", "dwm.exe", "sihost.exe", "ctfmon.exe",
        "startmenuexperiencehost.exe", "shellexperiencehost.exe",
        "searchhost.exe", "searchapp.exe", "textinputhost.exe",
        "runtimebroker.exe", "applicationframehost.exe",
        "svchost.exe", "csrss.exe", "lsass.exe",
        /* Protected user apps requested by the user. */
        "discord.exe", "claude.exe", "steam.exe", "steamwebhelper.exe",
    };
    for (const char* n : mustProtect) mustNotBeSafe(pm, n);

    /* Show what WOULD be auto-suspendable, for eyeballing. */
    printf("\nSafe (auto-suspendable) apps:\n");
    for (const ProcInfo& p : pm.list())
        if (p.klass == ProcClass::Safe)
            printf("  %-34s %s\n", p.name.c_str(), p.knownSafe ? "[curated]" : "[windowed]");

    printf("\nRESULT: %s\n", failures == 0
           ? "PASS - shell/system/protected processes are never auto-suspended"
           : "FAIL - a protected process was classified Safe");
    return failures == 0 ? 0 : 1;
}
