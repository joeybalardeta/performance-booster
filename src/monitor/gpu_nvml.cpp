#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstring>
#include "monitor/gpu_nvml.h"

/* Minimal subset of the NVML ABI we call. Declared locally so the project
 * builds without the NVML/CUDA headers; layouts match the published NVML
 * interface. */
namespace {
    typedef void* nvmlDevice_t;

    struct nvmlUtilization_t { unsigned int gpu; unsigned int memory; };
    struct nvmlMemory_t      { unsigned long long total; unsigned long long free; unsigned long long used; };

    typedef int (*fn_init_t)();
    typedef int (*fn_shutdown_t)();
    typedef int (*fn_handle_t)(unsigned int, nvmlDevice_t*);
    typedef int (*fn_name_t)(nvmlDevice_t, char*, unsigned int);
    typedef int (*fn_util_t)(nvmlDevice_t, nvmlUtilization_t*);
    typedef int (*fn_temp_t)(nvmlDevice_t, int, unsigned int*);
    typedef int (*fn_mem_t)(nvmlDevice_t, nvmlMemory_t*);

    constexpr int NVML_SUCCESS         = 0;
    constexpr int NVML_TEMPERATURE_GPU = 0;
}

/* Loads nvml.dll, initialises NVML and grabs a handle to GPU 0. */
bool GpuNvml::init()
{
    m_lib = (void*)LoadLibraryW(L"nvml.dll");
    if (!m_lib) /* fall back to the standard install path if not on PATH */
        m_lib = (void*)LoadLibraryW(L"C:\\Program Files\\NVIDIA Corporation\\NVSMI\\nvml.dll");
    if (!m_lib) return false;

    HMODULE lib     = (HMODULE)m_lib;
    m_fnInit        = (void*)GetProcAddress(lib, "nvmlInit_v2");
    m_fnShutdown    = (void*)GetProcAddress(lib, "nvmlShutdown");
    m_fnHandleByIdx = (void*)GetProcAddress(lib, "nvmlDeviceGetHandleByIndex_v2");
    m_fnGetName     = (void*)GetProcAddress(lib, "nvmlDeviceGetName");
    m_fnGetUtil     = (void*)GetProcAddress(lib, "nvmlDeviceGetUtilizationRates");
    m_fnGetTemp     = (void*)GetProcAddress(lib, "nvmlDeviceGetTemperature");
    m_fnGetMem      = (void*)GetProcAddress(lib, "nvmlDeviceGetMemoryInfo");

    /* These three are the minimum needed to be useful. */
    if (!m_fnInit || !m_fnHandleByIdx || !m_fnGetUtil) { shutdown(); return false; }

    if (((fn_init_t)m_fnInit)() != NVML_SUCCESS) { shutdown(); return false; }

    nvmlDevice_t dev = nullptr;
    if (((fn_handle_t)m_fnHandleByIdx)(0, &dev) != NVML_SUCCESS || !dev) {
        if (m_fnShutdown) ((fn_shutdown_t)m_fnShutdown)();
        shutdown();
        return false;
    }
    m_dev = dev;

    if (m_fnGetName)
        ((fn_name_t)m_fnGetName)(m_dev, m_name, sizeof(m_name));
    if (m_name[0] == '\0')
        std::strcpy(m_name, "NVIDIA GPU");
    return true;
}

/* Fills out with the current utilization, temperature and VRAM usage. */
bool GpuNvml::read(GpuReading& out)
{
    if (!m_dev) return false;

    nvmlUtilization_t util = {};
    if (((fn_util_t)m_fnGetUtil)(m_dev, &util) == NVML_SUCCESS)
        out.utilPct = (float)util.gpu;

    if (m_fnGetTemp) {
        unsigned int t = 0;
        if (((fn_temp_t)m_fnGetTemp)(m_dev, NVML_TEMPERATURE_GPU, &t) == NVML_SUCCESS)
            out.tempC = (float)t;
    }

    if (m_fnGetMem) {
        nvmlMemory_t mem = {};
        if (((fn_mem_t)m_fnGetMem)(m_dev, &mem) == NVML_SUCCESS) {
            out.usedMB  = mem.used  / (1024ull * 1024ull);
            out.totalMB = mem.total / (1024ull * 1024ull);
        }
    }
    return true;
}

/* Shuts down NVML and unloads the library. */
void GpuNvml::shutdown()
{
    if (m_dev && m_fnShutdown)
        ((fn_shutdown_t)m_fnShutdown)();
    m_dev = nullptr;
    if (m_lib) { FreeLibrary((HMODULE)m_lib); m_lib = nullptr; }
}
