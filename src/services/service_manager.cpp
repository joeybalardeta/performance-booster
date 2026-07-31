#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winsvc.h>
#include <algorithm>
#include <unordered_set>
#include "services/service_manager.h"
#include "util/winstr.h"

namespace {
    /* Essential services that should never be stopped (conservative default). */
    const char* kCriticalSvc[] = {
        "rpcss", "dcomlaunch", "rpceptmapper", "plugplay", "power", "lsm",
        "brokerinfrastructure", "systemeventsbroker", "coremessagingregistrar",
        "dhcp", "dnscache", "nsi", "eventlog", "mpssvc", "windefend", "wscsvc",
        "cryptsvc", "gpsvc", "profsvc", "schedule", "themes", "audiosrv",
        "audioendpointbuilder", "samss", "keyiso", "usermanager", "wlansvc",
        "netprofm", "nlasvc", "wdiservicehost", "trustedinstaller"
    };

    /* Commonly non-essential services that are usually safe to stop for gaming. */
    const char* kSafeSvc[] = {
        "diagtrack", "dmwappushservice", "wsearch", "spooler", "fax",
        "retaildemo", "mapsbroker", "remoteregistry", "wmpnetworksvc",
        "pcasvc", "printnotify", "wisvc", "dusmsvc"
    };

    /* Reads a service's configured start type via the SCM. */
    unsigned long queryStartType(SC_HANDLE scm, const wchar_t* name)
    {
        SC_HANDLE svc = OpenServiceW(scm, name, SERVICE_QUERY_CONFIG);
        if (!svc) return SERVICE_DEMAND_START; /* unknown - treat as manual */

        DWORD needed = 0;
        QueryServiceConfigW(svc, nullptr, 0, &needed); /* size probe */

        std::vector<BYTE> buf(needed ? needed : sizeof(QUERY_SERVICE_CONFIGW));
        unsigned long start = SERVICE_DEMAND_START;
        if (QueryServiceConfigW(svc, (QUERY_SERVICE_CONFIGW*)buf.data(), (DWORD)buf.size(), &needed))
            start = ((QUERY_SERVICE_CONFIGW*)buf.data())->dwStartType;

        CloseServiceHandle(svc);
        return start;
    }
} /* namespace */

/* Enumerates all Win32 services and classifies each one. The current selection
 * is preserved across the refresh (matched by service key name). */
void ServiceManager::refresh()
{
    /* Remember which services were selected before we rebuild the list. */
    std::unordered_set<std::string> wasSelected;
    for (const SvcInfo& s : m_svcs)
        if (s.selected) wasSelected.insert(s.name);

    m_svcs.clear();

    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ENUMERATE_SERVICE);
    if (!scm) return;

    /* Grow the buffer until the whole service list fits. */
    std::vector<BYTE> buf(1);
    DWORD resume = 0;
    for (;;) {
        DWORD needed = 0, count = 0;
        BOOL ok = EnumServicesStatusExW(
            scm, SC_ENUM_PROCESS_INFO, SERVICE_WIN32, SERVICE_STATE_ALL,
            buf.data(), (DWORD)buf.size(), &needed, &count, &resume, nullptr);

        auto* arr = reinterpret_cast<ENUM_SERVICE_STATUS_PROCESSW*>(buf.data());
        for (DWORD i = 0; i < count; ++i) {
            SvcInfo s;
            s.name      = winstr::narrow(arr[i].lpServiceName);
            s.display   = winstr::narrow(arr[i].lpDisplayName);
            s.state     = arr[i].ServiceStatusProcess.dwCurrentState;
            s.startType = queryStartType(scm, arr[i].lpServiceName);
            s.klass     = classify(winstr::toLower(s.name), s.startType);
            s.selected  = wasSelected.count(s.name) != 0;
            m_svcs.push_back(std::move(s));
        }

        if (ok) break;
        if (GetLastError() == ERROR_MORE_DATA) { buf.resize(buf.size() + needed); continue; }
        break;
    }
    CloseServiceHandle(scm);

    /* Running services first, then alphabetical by display name. */
    std::sort(m_svcs.begin(), m_svcs.end(), [](const SvcInfo& a, const SvcInfo& b) {
        bool ra = isRunning(a.state), rb = isRunning(b.state);
        if (ra != rb) return ra;
        return winstr::toLower(a.display) < winstr::toLower(b.display);
    });
}

/* Classifies a service by curated name lists plus start-type heuristics. */
SvcClass ServiceManager::classify(const std::string& nameLower, unsigned long startType)
{
    /* Boot/system-start services underpin the OS - never eligible. */
    if (startType == SERVICE_BOOT_START || startType == SERVICE_SYSTEM_START)
        return SvcClass::Critical;

    for (const char* c : kCriticalSvc)
        if (nameLower == c) return SvcClass::Critical;
    for (const char* s : kSafeSvc)
        if (nameLower == s) return SvcClass::Safe;

    return SvcClass::Caution;
}

/* Count of services currently marked for boost. */
int ServiceManager::selectedCount() const
{
    int n = 0;
    for (const SvcInfo& s : m_svcs)
        if (s.selected) ++n;
    return n;
}

const char* ServiceManager::stateText(unsigned long state)
{
    switch (state) {
    case SERVICE_RUNNING:       return "Running";
    case SERVICE_STOPPED:       return "Stopped";
    case SERVICE_START_PENDING: return "Starting";
    case SERVICE_STOP_PENDING:  return "Stopping";
    case SERVICE_PAUSED:        return "Paused";
    default:                    return "-";
    }
}

const char* ServiceManager::startText(unsigned long startType)
{
    switch (startType) {
    case SERVICE_AUTO_START:   return "Automatic";
    case SERVICE_DEMAND_START: return "Manual";
    case SERVICE_DISABLED:     return "Disabled";
    case SERVICE_BOOT_START:
    case SERVICE_SYSTEM_START:  return "Boot";
    default:                    return "-";
    }
}

bool ServiceManager::isRunning(unsigned long state)
{
    return state == SERVICE_RUNNING || state == SERVICE_START_PENDING;
}
