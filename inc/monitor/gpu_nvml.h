#pragma once

/* One sampled reading from the GPU. */
struct GpuReading {
    float              utilPct = 0.f;
    float              tempC   = 0.f;
    unsigned long long usedMB  = 0;
    unsigned long long totalMB = 0;
};

/* Thin dynamic loader for NVIDIA's NVML (nvml.dll, shipped with the driver).
 * Loaded at runtime so the app builds without the CUDA SDK and degrades
 * gracefully on machines without an NVIDIA GPU. Read-only. */
class GpuNvml {
public:
    bool        init();          /* false if NVML or an NVIDIA GPU is unavailable */
    void        shutdown();
    bool        read(GpuReading& out);
    const char* name() const { return m_name; }

private:
    void* m_lib      = nullptr;  /* HMODULE for nvml.dll */
    void* m_dev      = nullptr;  /* nvmlDevice_t handle for GPU 0 */
    char  m_name[96] = "";

    /* Resolved NVML entry points (stored type-erased to keep this header
     * free of windows.h and the NVML types). */
    void* m_fnInit        = nullptr;
    void* m_fnShutdown    = nullptr;
    void* m_fnHandleByIdx = nullptr;
    void* m_fnGetName     = nullptr;
    void* m_fnGetUtil     = nullptr;
    void* m_fnGetTemp     = nullptr;
    void* m_fnGetMem      = nullptr;
};
