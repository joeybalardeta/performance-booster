#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <pdh.h>
#include "util/history.h"

class GpuNvml;

/* Samples read-only system performance metrics (CPU, memory, disk, network
 * and NVIDIA GPU) and keeps a short rolling history for the dashboard graphs.
 * Nothing in this class modifies system state. */
class Monitor {
public:
    /* Current values for one moment in time. */
    struct Snapshot {
        float              cpuPct      = 0.f;
        float              diskPct     = 0.f;
        unsigned long long ramUsedMB   = 0;
        unsigned long long ramTotalMB  = 0;
        float              ramPct      = 0.f;
        double             netRxKBs    = 0.0;
        double             netTxKBs    = 0.0;
        bool               gpuOk       = false;
        char               gpuName[96] = "";
        float              gpuPct      = 0.f;
        float              gpuTempC    = 0.f;
        unsigned long long vramUsedMB  = 0;
        unsigned long long vramTotalMB = 0;
        float              vramPct     = 0.f;

        /* CPU clock (average effective core clock) and package temperature
         * from the ACPI thermal zone (0 = unavailable). */
        float              cpuGhz      = 0.f;
        float              cpuTempC    = 0.f;

        /* Static hardware identity for the dashboard cards (read once). */
        char               cpuName[128]  = "";
        char               ramName[96]   = "";
        unsigned           ramSpeedMhz   = 0;
        char               diskName[96]  = "";
        char               diskLetter[4] = "C:";
        unsigned long long diskUsedGB    = 0;
        unsigned long long diskTotalGB   = 0;
    };

    Monitor();
    ~Monitor();

    void init();
    void sample();     /* throttled internally; safe to call every frame */
    void shutdown();

    /* Sets how often sample() actually reads the metrics (dashboard update
     * rate). Lower frequency = less background CPU. */
    void setIntervalMs(unsigned ms) { m_intervalMs = ms ? ms : 1; }

    const Snapshot& current()    const { return m_cur; }
    const History&  cpuHistory() const { return m_cpuHist; }
    const History&  gpuHistory() const { return m_gpuHist; }
    const History&  ramHistory() const { return m_ramHist; }
    const History&  netHistory() const { return m_netHist; }

private:
    void readStaticInfo();   /* CPU name/threads + system disk model (once) */
    void sampleCpuDisk();
    void sampleMemory();
    void sampleNetwork();
    void sampleDiskSpace();

    Snapshot m_cur;
    History  m_cpuHist;
    History  m_gpuHist;
    History  m_ramHist;
    History  m_netHist;

    /* PDH query + rate counters for CPU, disk activity, effective CPU clock
     * and the ACPI thermal zones. */
    PDH_HQUERY   m_query      = nullptr;
    PDH_HCOUNTER m_cpuCtr     = nullptr;
    PDH_HCOUNTER m_diskCtr    = nullptr;
    PDH_HCOUNTER m_cpuPerfCtr = nullptr;
    PDH_HCOUNTER m_thermCtr   = nullptr;
    bool         m_pdhReady   = false;

    /* Base (nominal) CPU clock in MHz - scales % Processor Performance. */
    unsigned long m_cpuBaseMhz = 0;

    /* Previous network byte totals for computing throughput deltas. */
    unsigned long long m_prevRxBytes = 0;
    unsigned long long m_prevTxBytes = 0;
    bool               m_netPrimed   = false;

    GpuNvml* m_gpu = nullptr;

    /* Root path of the system drive (e.g. L"C:\\") for free-space sampling. */
    wchar_t m_sysRoot[8] = L"C:\\";

    /* Sample throttle - wall-clock (ms) of the last sample, and the configurable
     * minimum gap between samples (the dashboard update rate). */
    unsigned long long m_lastSampleMs = 0;
    unsigned           m_intervalMs   = 1000;
};
