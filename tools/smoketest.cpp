/* Console smoke-test for the read-only modules. Prints live values so the
 * data-gathering logic can be verified without launching the GUI. Build with
 * tools\build_smoketest.bat. Not part of the main application. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include "monitor/monitor.h"
#include "processes/process_manager.h"
#include "services/service_manager.h"
#include "tweaks/tweaks_state.h"

static const char* procClassText(ProcClass k)
{
    return k == ProcClass::Safe ? "safe" : k == ProcClass::Caution ? "caution" : "critical";
}

int main()
{
    /* Monitor: two samples with a gap so the PDH rate counters are valid. */
    printf("== Monitor ==\n");
    Monitor mon;
    mon.init();
    mon.sample();
    Sleep(500);
    mon.sample();
    const Monitor::Snapshot& s = mon.current();
    printf("CPU %.0f%%   RAM %llu/%llu MB (%.0f%%)   Disk %.0f%%   Net down %.0f / up %.0f KB/s\n",
           s.cpuPct, s.ramUsedMB, s.ramTotalMB, s.ramPct, s.diskPct, s.netRxKBs, s.netTxKBs);
    if (s.gpuOk)
        printf("GPU %s: %.0f%%  %.0f C  VRAM %llu/%llu MB (%.0f%%)\n",
               s.gpuName, s.gpuPct, s.gpuTempC, s.vramUsedMB, s.vramTotalMB, s.vramPct);
    else
        printf("GPU: not detected via NVML\n");
    mon.shutdown();

    /* Processes: top 10 by working set. */
    printf("\n== Processes (top 10 by memory) ==\n");
    ProcessManager pm;
    pm.refresh();
    int shown = 0;
    for (const ProcInfo& p : pm.list()) {
        if (shown++ >= 10) break;
        printf("%6lu  %-30s %6llu MB  %s\n", p.pid, p.name.c_str(), p.workingSetMB, procClassText(p.klass));
    }
    printf("total processes: %d\n", (int)pm.list().size());

    /* Services: counts + a few classified safe ones. */
    printf("\n== Services ==\n");
    ServiceManager sm;
    sm.refresh();
    int running = 0;
    for (const SvcInfo& x : sm.list())
        if (ServiceManager::isRunning(x.state)) ++running;
    printf("total %d, running %d\n", (int)sm.list().size(), running);
    int c = 0;
    for (const SvcInfo& x : sm.list()) {
        if (x.klass != SvcClass::Safe) continue;
        printf("  safe: %-22s %-8s %-10s\n", x.name.c_str(),
               ServiceManager::stateText(x.state), ServiceManager::startText(x.startType));
        if (++c >= 8) break;
    }

    /* Tweaks: current state of each tracked setting. */
    printf("\n== Tweaks (current state) ==\n");
    TweaksState tw;
    tw.refresh();
    for (const TweakItem& it : tw.items())
        printf("  %-26s %-18s %s\n", it.label.c_str(), it.value.c_str(),
               it.optimal ? "[optimized]" : "[can improve]");

    printf("\nsmoke-test complete.\n");
    return 0;
}
