#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <winioctl.h>
#include <wbemidl.h>
#include <pdhmsg.h>     /* PDH_MORE_DATA for the thermal-zone counter array */
#include <vector>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <string>
#include "monitor/monitor.h"
#include "monitor/gpu_nvml.h"

/* Cleans the raw CPU brand string so it fits a dashboard card: drops trademark
 * marks, frequency suffixes and filler tokens (e.g. "AMD Ryzen 7 7800X3D
 * 8-Core Processor" becomes "AMD Ryzen 7 7800X3D"). */
static std::string cleanCpuName(const std::string& raw)
{
    std::string out;
    size_t      i = 0;

    while (i < raw.size()) {
        /* Take the next space-separated token. */
        while (i < raw.size() && raw[i] == ' ') ++i;
        size_t j = raw.find(' ', i);
        if (j == std::string::npos) j = raw.size();
        std::string tok = raw.substr(i, j - i);
        i = j;
        if (tok.empty()) continue;

        /* Everything from "@" on is the frequency suffix - stop there. */
        if (tok == "@") break;

        /* Strip trademark marks embedded in a token ("Intel(R)" -> "Intel"). */
        for (const char* m : { "(R)", "(TM)", "(r)", "(tm)" }) {
            size_t p;
            while ((p = tok.find(m)) != std::string::npos)
                tok.erase(p, strlen(m));
        }

        /* Drop filler tokens that only pad the name out. */
        if (tok.empty() || tok == "CPU" || tok == "Processor") continue;
        if (tok.find("-Core") != std::string::npos) continue;

        if (!out.empty()) out += ' ';
        out += tok;
    }
    return out.empty() ? raw : out;
} /* cleanCpuName */

/* Reads the disk model name behind the given volume (e.g. L"\\\\.\\C:") via a
 * storage property query. Returns an empty string on failure. */
static std::string diskModelOf(const wchar_t* volume)
{
    HANDLE                 h;
    STORAGE_PROPERTY_QUERY q   = {};
    BYTE                   buf[1024] = {};
    DWORD                  br  = 0;
    std::string            out;

    /* Zero access is enough for a metadata-only property query. */
    h = CreateFileW(volume, 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
                    nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return out;

    q.PropertyId = StorageDeviceProperty;
    q.QueryType  = PropertyStandardQuery;
    if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof(q),
                        buf, sizeof(buf), &br, nullptr)) {
        const auto* d = reinterpret_cast<const STORAGE_DEVICE_DESCRIPTOR*>(buf);

        /* Vendor + product, trimmed of the padding some firmware adds. */
        auto append = [&](DWORD off) {
            if (!off || off >= sizeof(buf)) return;
            std::string s(reinterpret_cast<const char*>(buf) + off);
            while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
            size_t b = s.find_first_not_of(" \t");
            if (b == std::string::npos) return;
            if (!out.empty()) out += ' ';
            out += s.substr(b);
        };
        append(d->VendorIdOffset);
        append(d->ProductIdOffset);
    }
    CloseHandle(h);
    return out;
} /* diskModelOf */

/* Drops "noisy" space-separated tokens from a hardware name string: SKU-style
 * codes longer than 12 characters, or shortish tokens (>= 8 characters) that
 * are more than half digits - e.g. turns "G.SKILL F5-6000J3636F16G" into
 * "G.SKILL" by dropping the raw part number. */
static std::string cullNoisyWords(const std::string& raw)
{
    std::string out;
    size_t      i = 0;

    while (i < raw.size()) {
        while (i < raw.size() && raw[i] == ' ') ++i;
        size_t j = raw.find(' ', i);
        if (j == std::string::npos) j = raw.size();
        std::string tok = raw.substr(i, j - i);
        i = j;
        if (tok.empty()) continue;

        int digits = 0;
        for (char c : tok)
            if (isdigit((unsigned char)c)) ++digits;

        bool tooLong    = tok.size() > 12;
        bool numericish = tok.size() >= 8 && digits * 2 > (int)tok.size();
        if (tooLong || numericish) continue;

        if (!out.empty()) out += ' ';
        out += tok;
    }
    return out;
} /* cullNoisyWords */

/* Trims WMI's fixed-length space padding off a std::string, in place. */
static void trimSpaces(std::string& s)
{
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
    size_t b = s.find_first_not_of(" \t");
    s = (b == std::string::npos) ? "" : s.substr(b);
} /* trimSpaces */

/* Reads a BSTR property as a narrow std::string ("" if absent/not a string). */
static std::string wmiGetString(IWbemClassObject* obj, const wchar_t* prop)
{
    VARIANT     v;
    std::string out;

    VariantInit(&v);
    if (obj->Get(prop, 0, &v, nullptr, nullptr) == S_OK && v.vt == VT_BSTR && v.bstrVal) {
        int len = WideCharToMultiByte(CP_UTF8, 0, v.bstrVal, -1, nullptr, 0, nullptr, nullptr);
        if (len > 1) {
            out.resize(len - 1);
            WideCharToMultiByte(CP_UTF8, 0, v.bstrVal, -1, &out[0], len, nullptr, nullptr);
        }
    }
    VariantClear(&v);
    return out;
} /* wmiGetString */

/* Reads the highest configured DDR speed (MT/s, marketed as MHz) and the
 * first module's manufacturer/part number via WMI. Zero/empty on failure.
 * Called once. */
static void wmiRamInfo(unsigned& speedMhz, std::string& name)
{
    unsigned              best  = 0;
    HRESULT               hrIni;
    IWbemLocator*         loc   = nullptr;
    IWbemServices*        svc   = nullptr;
    IEnumWbemClassObject* en    = nullptr;

    speedMhz = 0;
    name.clear();

    /* COM may already be initialised in another mode; that is still usable,
     * but only balance with CoUninitialize when this call initialised it. */
    hrIni = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    CoInitializeSecurity(nullptr, -1, nullptr, nullptr,
                         RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IMPERSONATE,
                         nullptr, EOAC_NONE, nullptr); /* ignore "already set" */

    if (CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER,
                         IID_IWbemLocator, (void**)&loc) == S_OK) {
        BSTR ns = SysAllocString(L"ROOT\\CIMV2");
        if (loc->ConnectServer(ns, nullptr, nullptr, nullptr, 0,
                               nullptr, nullptr, &svc) == S_OK) {
            CoSetProxyBlanket(svc, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr,
                              RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE,
                              nullptr, EOAC_NONE);

            BSTR lang  = SysAllocString(L"WQL");
            BSTR query = SysAllocString(
                L"SELECT ConfiguredClockSpeed, Speed, Manufacturer, PartNumber FROM Win32_PhysicalMemory");
            if (svc->ExecQuery(lang, query,
                               WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
                               nullptr, &en) == S_OK) {
                IWbemClassObject* obj = nullptr;
                ULONG             got = 0;
                while (en->Next(WBEM_INFINITE, 1, &obj, &got) == S_OK && got) {
                    /* Prefer the configured (running) speed per stick. */
                    VARIANT v;
                    VariantInit(&v);
                    if (obj->Get(L"ConfiguredClockSpeed", 0, &v, nullptr, nullptr) != S_OK ||
                        v.vt != VT_I4 || v.lVal <= 0) {
                        VariantClear(&v);
                        obj->Get(L"Speed", 0, &v, nullptr, nullptr);
                    }
                    if (v.vt == VT_I4 && (unsigned)v.lVal > best)
                        best = (unsigned)v.lVal;
                    VariantClear(&v);

                    /* Name (once): manufacturer + part number, from the first
                     * module that reports one. Assumes a symmetric kit. */
                    if (name.empty()) {
                        std::string manu = wmiGetString(obj, L"Manufacturer");
                        std::string part = wmiGetString(obj, L"PartNumber");
                        trimSpaces(manu);
                        trimSpaces(part);
                        if (!manu.empty() && manu != "Unknown") name = manu;
                        if (!part.empty()) name += (name.empty() ? "" : " ") + part;
                    }

                    obj->Release();
                }
                en->Release();
            }
            SysFreeString(lang);
            SysFreeString(query);
            svc->Release();
        }
        SysFreeString(ns);
        loc->Release();
    }

    if (SUCCEEDED(hrIni)) CoUninitialize();
    speedMhz = best;
    name     = cullNoisyWords(name);
} /* wmiRamInfo */

/* Elapsed seconds between the last two samples, used for network throughput. */
static double g_dtSec = 0.25;

Monitor::Monitor()  { m_gpu = new GpuNvml(); }
Monitor::~Monitor() { delete m_gpu; }

/* Opens the PDH query, primes the rate counters and initialises the GPU. */
void Monitor::init()
{
    /* English counter paths so this works regardless of the system locale. */
    if (PdhOpenQueryW(nullptr, 0, &m_query) == ERROR_SUCCESS) {
        PdhAddEnglishCounterW(m_query, L"\\Processor(_Total)\\% Processor Time", 0, &m_cpuCtr);
        PdhAddEnglishCounterW(m_query, L"\\PhysicalDisk(_Total)\\% Disk Time",   0, &m_diskCtr);
        PdhAddEnglishCounterW(m_query, L"\\Processor Information(_Total)\\% Processor Performance",
                              0, &m_cpuPerfCtr);
        PdhAddEnglishCounterW(m_query, L"\\Thermal Zone Information(*)\\Temperature",
                              0, &m_thermCtr);
        PdhCollectQueryData(m_query); /* first collect primes the rate counters */
        m_pdhReady = true;
    }

    m_cur.gpuOk = m_gpu->init();
    if (m_cur.gpuOk)
        snprintf(m_cur.gpuName, sizeof(m_cur.gpuName), "%s", m_gpu->name());

    readStaticInfo();
    sampleDiskSpace(); /* prime capacity before the first throttled sample */
}

/* Reads the static hardware identity shown on the dashboard cards: the CPU
 * brand string and thread count, and the system disk's model name. */
void Monitor::readStaticInfo()
{
    wchar_t     winDir[MAX_PATH] = L"";
    wchar_t     nameW[128]       = L"";
    DWORD       cb;
    char        nameA[128];
    std::string model;

    /* CPU brand string from the registry, cleaned of filler tokens. */
    cb = sizeof(nameW);
    if (RegGetValueW(HKEY_LOCAL_MACHINE,
                     L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                     L"ProcessorNameString", RRF_RT_REG_SZ, nullptr,
                     nameW, &cb) == ERROR_SUCCESS) {
        WideCharToMultiByte(CP_UTF8, 0, nameW, -1, nameA, sizeof(nameA), nullptr, nullptr);
        snprintf(m_cur.cpuName, sizeof(m_cur.cpuName), "%s", cleanCpuName(nameA).c_str());
    }

    /* Base clock in MHz - scales the % Processor Performance counter into the
     * effective core-average clock shown on the CPU card. */
    cb = sizeof(DWORD);
    DWORD baseMhz = 0;
    if (RegGetValueW(HKEY_LOCAL_MACHINE,
                     L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                     L"~MHz", RRF_RT_REG_DWORD, nullptr,
                     &baseMhz, &cb) == ERROR_SUCCESS)
        m_cpuBaseMhz = baseMhz;

    /* Memory stick speed + name (one-time WMI query). */
    unsigned    ramMhz = 0;
    std::string ramName;
    wmiRamInfo(ramMhz, ramName);
    m_cur.ramSpeedMhz = ramMhz;
    snprintf(m_cur.ramName, sizeof(m_cur.ramName), "%s", ramName.c_str());

    /* System drive letter (usually C:) and the disk model behind it. */
    if (GetSystemWindowsDirectoryW(winDir, MAX_PATH) >= 2 && winDir[1] == L':') {
        m_sysRoot[0] = winDir[0];
        m_cur.diskLetter[0] = (char)winDir[0];
        m_cur.diskLetter[1] = ':';
        m_cur.diskLetter[2] = '\0';
    }
    wchar_t volume[8] = { L'\\', L'\\', L'.', L'\\', m_sysRoot[0], L':', 0 };
    model = diskModelOf(volume);
    snprintf(m_cur.diskName, sizeof(m_cur.diskName), "%s",
             model.empty() ? "System disk" : model.c_str());
} /* readStaticInfo */

/* Samples every metric, throttled to a readable graph cadence. */
void Monitor::sample()
{
    unsigned long long now = GetTickCount64();
    if (m_lastSampleMs != 0 && now - m_lastSampleMs < m_intervalMs)
        return;
    g_dtSec        = m_lastSampleMs ? (double)(now - m_lastSampleMs) / 1000.0
                                    : m_intervalMs / 1000.0;
    m_lastSampleMs = now;

    sampleCpuDisk();
    sampleMemory();
    sampleNetwork();
    sampleDiskSpace();

    /* GPU (NVIDIA only; stays at zero if unavailable). */
    if (m_cur.gpuOk) {
        GpuReading g;
        if (m_gpu->read(g)) {
            m_cur.gpuPct      = g.utilPct;
            m_cur.gpuTempC    = g.tempC;
            m_cur.vramUsedMB  = g.usedMB;
            m_cur.vramTotalMB = g.totalMB;
            m_cur.vramPct     = g.totalMB ? (float)g.usedMB / (float)g.totalMB * 100.f : 0.f;
        }
    }

    /* Push into the rolling graph histories. */
    m_cpuHist.push(m_cur.cpuPct);
    m_gpuHist.push(m_cur.gpuPct);
    m_ramHist.push(m_cur.ramPct);
    m_netHist.push((float)(m_cur.netRxKBs + m_cur.netTxKBs));
}

/* Reads CPU load, disk activity, the effective CPU clock and the CPU package
 * temperature from the PDH query. */
void Monitor::sampleCpuDisk()
{
    if (!m_pdhReady) return;
    if (PdhCollectQueryData(m_query) != ERROR_SUCCESS) return;

    PDH_FMT_COUNTERVALUE v;
    if (m_cpuCtr && PdhGetFormattedCounterValue(m_cpuCtr, PDH_FMT_DOUBLE, nullptr, &v) == ERROR_SUCCESS)
        m_cur.cpuPct = (float)v.doubleValue;

    if (m_diskCtr && PdhGetFormattedCounterValue(m_diskCtr, PDH_FMT_DOUBLE, nullptr, &v) == ERROR_SUCCESS) {
        float d = (float)v.doubleValue;
        m_cur.diskPct = d > 100.f ? 100.f : d; /* % Disk Time can exceed 100 */
    }

    /* Effective core-average clock: base MHz x % Processor Performance (which
     * exceeds 100 under boost). */
    if (m_cpuPerfCtr && m_cpuBaseMhz &&
        PdhGetFormattedCounterValue(m_cpuPerfCtr, PDH_FMT_DOUBLE, nullptr, &v) == ERROR_SUCCESS)
        m_cur.cpuGhz = (float)(m_cpuBaseMhz * v.doubleValue / 100.0 / 1000.0);

    /* CPU temperature: hottest ACPI thermal zone (reported in Kelvin). Some
     * boards expose none - the card then shows it as unavailable. */
    if (m_thermCtr) {
        DWORD bytes = 0, count = 0;
        if (PdhGetFormattedCounterArrayW(m_thermCtr, PDH_FMT_DOUBLE, &bytes, &count,
                                         nullptr) == (PDH_STATUS)PDH_MORE_DATA && bytes) {
            std::vector<unsigned char> buf(bytes);
            auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buf.data());
            if (PdhGetFormattedCounterArrayW(m_thermCtr, PDH_FMT_DOUBLE, &bytes, &count,
                                             items) == ERROR_SUCCESS) {
                double maxK = 0.0;
                for (DWORD i = 0; i < count; ++i)
                    if (items[i].FmtValue.doubleValue > maxK)
                        maxK = items[i].FmtValue.doubleValue;
                m_cur.cpuTempC = maxK > 0.0 ? (float)(maxK - 273.15) : 0.f;
            }
        }
    }
}

/* Reads physical memory usage. */
void Monitor::sampleMemory()
{
    MEMORYSTATUSEX ms = {};
    ms.dwLength = sizeof(ms);
    if (!GlobalMemoryStatusEx(&ms)) return;
    m_cur.ramTotalMB = ms.ullTotalPhys / (1024ull * 1024ull);
    m_cur.ramUsedMB  = (ms.ullTotalPhys - ms.ullAvailPhys) / (1024ull * 1024ull);
    m_cur.ramPct     = (float)ms.dwMemoryLoad;
}

/* Sums octet counters across active interfaces and derives KB/s throughput. */
void Monitor::sampleNetwork()
{
    MIB_IF_TABLE2* table = nullptr;
    if (GetIfTable2(&table) != NO_ERROR || !table) return;

    unsigned long long rx = 0, tx = 0;
    for (ULONG i = 0; i < table->NumEntries; ++i) {
        const MIB_IF_ROW2& row = table->Table[i];
        if (row.Type == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        if (row.OperStatus != IfOperStatusUp)      continue;
        rx += row.InOctets;
        tx += row.OutOctets;
    }
    FreeMibTable(table);

    if (m_netPrimed && g_dtSec > 0.0) {
        double drx = (double)(rx - m_prevRxBytes);
        double dtx = (double)(tx - m_prevTxBytes);
        m_cur.netRxKBs = drx > 0 ? drx / 1024.0 / g_dtSec : 0.0;
        m_cur.netTxKBs = dtx > 0 ? dtx / 1024.0 / g_dtSec : 0.0;
    }
    m_prevRxBytes = rx;
    m_prevTxBytes = tx;
    m_netPrimed   = true;
}

/* Reads used/total space of the system drive for the Storage card. */
void Monitor::sampleDiskSpace()
{
    ULARGE_INTEGER freeB;
    ULARGE_INTEGER totalB;

    if (!GetDiskFreeSpaceExW(m_sysRoot, nullptr, &totalB, &freeB)) return;
    m_cur.diskTotalGB = totalB.QuadPart / (1024ull * 1024ull * 1024ull);
    m_cur.diskUsedGB  = (totalB.QuadPart - freeB.QuadPart) / (1024ull * 1024ull * 1024ull);
} /* sampleDiskSpace */

/* Releases the GPU handle and PDH query. */
void Monitor::shutdown()
{
    if (m_gpu) m_gpu->shutdown();
    if (m_query) { PdhCloseQuery(m_query); m_query = nullptr; }
    m_pdhReady = false;
}
