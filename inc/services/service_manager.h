#pragma once
#include <vector>
#include <string>

/* How safe a service is to stop during a boost. */
enum class SvcClass { Critical, Caution, Safe };

/* One enumerated Windows service. state/startType hold the raw Win32 values
 * (translated for display by stateText/startText). */
struct SvcInfo {
    std::string   name;              /* service key name */
    std::string   display;           /* friendly display name */
    unsigned long state     = 0;     /* SERVICE_RUNNING, SERVICE_STOPPED, ... */
    unsigned long startType = 0;     /* SERVICE_AUTO_START, _DEMAND_START, ... */
    SvcClass      klass     = SvcClass::Caution;
    bool          selected  = false; /* marked for boost (preview only) */
};

/* Enumerates Windows services and classifies how safe each is to stop during a
 * boost. Read-only: this class never starts or stops a service. The stop/start
 * engine will be a separate, snapshot-backed component. */
class ServiceManager {
public:
    void refresh();

    const std::vector<SvcInfo>& list() const { return m_svcs; }
    std::vector<SvcInfo>&       list()       { return m_svcs; }
    int  selectedCount() const;

    static const char* stateText(unsigned long state);
    static const char* startText(unsigned long startType);
    static bool        isRunning(unsigned long state);

private:
    static SvcClass classify(const std::string& nameLower, unsigned long startType);

    std::vector<SvcInfo> m_svcs;
};
