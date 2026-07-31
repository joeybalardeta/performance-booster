/* Read-only check of the dashboard-card hardware identity: CPU name (cleaned),
 * effective clock, temperature, RAM speed, system disk model and capacity.
 * Prints for eyeballing and fails only on clearly-broken values. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstring>
#include "monitor/monitor.h"

int main()
{
    Monitor mon;
    mon.init();
    mon.sample();
    Sleep(1200);       /* rate counters need a second collect to format */
    mon.sample();
    const Monitor::Snapshot& s = mon.current();

    printf("CPU:     '%s'  (%.2f GHz, %.0f C)\n", s.cpuName, s.cpuGhz, s.cpuTempC);
    printf("RAM:     '%s'  (%u MHz)\n", s.ramName, s.ramSpeedMhz);
    printf("Disk:    '%s'  (%s  %llu / %llu GB used)\n",
           s.diskName, s.diskLetter, s.diskUsedGB, s.diskTotalGB);
    printf("GPU:     '%s'  (ok=%d)\n", s.gpuName, s.gpuOk);

    int failures = 0;
    if (s.cpuName[0] == '\0')                       { puts("FAIL: empty CPU name");   ++failures; }
    if (strstr(s.cpuName, "-Core"))                 { puts("FAIL: uncleaned CPU name"); ++failures; }
    if (s.cpuGhz < 0.5f || s.cpuGhz > 8.f)          { puts("FAIL: implausible clock"); ++failures; }
    if (s.ramSpeedMhz == 0)                         { puts("WARN: RAM speed unavailable (shown as --)"); }
    if (s.cpuTempC <= 0.f)                          { puts("WARN: CPU temp unavailable (shown as --)"); }
    if (s.diskTotalGB == 0)                         { puts("FAIL: zero disk size");   ++failures; }
    if (s.diskUsedGB > s.diskTotalGB)               { puts("FAIL: used > total");     ++failures; }

    mon.shutdown();
    printf("\nRESULT: %s\n", failures == 0 ? "PASS" : "FAIL");
    return failures == 0 ? 0 : 1;
} /* main */
