/* Read-only smoke test for TaskManager: enumerates every scheduled task and
 * prints how the curated classifier rated them. Changes nothing - it never
 * calls disableTask/enableTask. Build:
 *   g++ -std=c++17 -I inc src\tasks\task_manager.cpp tools\tasktest.cpp
 *       -o build\tasktest.exe -lole32 -loleaut32
 */
#include <cstdio>
#include "tasks/task_manager.h"

int main()
{
    TaskManager mgr;
    int         safe = 0, caution = 0, critical = 0, enabled = 0;

    printf("Enumerating scheduled tasks...\n");
    mgr.refresh();

    if (!mgr.available()) {
        printf("FAIL: Task Scheduler unavailable (COM connect failed).\n");
        return 1;
    }

    /* Tally the classes, and list everything the booster would be willing to
     * touch so the curated list can be eyeballed. */
    for (const TaskInfo& t : mgr.list()) {
        if (t.enabled) ++enabled;
        switch (t.klass) {
        case TaskClass::Safe:     ++safe;     break;
        case TaskClass::Caution:  ++caution;  break;
        case TaskClass::Critical: ++critical; break;
        }
    }

    printf("\n%d tasks total (%d enabled): %d safe, %d caution, %d critical\n\n",
           (int)mgr.list().size(), enabled, safe, caution, critical);

    printf("--- SAFE (auto-selectable, disabled during boost) ---\n");
    for (const TaskInfo& t : mgr.list())
        if (t.klass == TaskClass::Safe)
            printf("  [%s] %s\n", t.enabled ? "on " : "off", t.path.c_str());

    printf("\n--- CAUTION (offered, never auto-selected) ---\n");
    for (const TaskInfo& t : mgr.list())
        if (t.klass == TaskClass::Caution)
            printf("  [%s] %s\n", t.enabled ? "on " : "off", t.path.c_str());

    printf("\nRESULT: %s\n", (safe > 0) ? "PASS" : "FAIL (no safe tasks matched)");
    return safe > 0 ? 0 : 1;
} /* main */
