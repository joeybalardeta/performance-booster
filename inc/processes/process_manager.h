#pragma once
#include <vector>
#include <string>
#include <unordered_set>

/* How safe a process is to suspend during a boost.
 *   Safe     - a curated background app, or any app that owns a normal window.
 *   Caution  - an unknown, windowless process (often a system/shell helper);
 *              never auto-selected, because suspending these can hang the shell.
 *   Critical - protected: system, shell, input, GPU/anti-cheat, and the apps on
 *              the protected list (never suspended). */
enum class ProcClass { Critical, Caution, Safe };

/* One enumerated process. */
struct ProcInfo {
    unsigned long      pid          = 0;
    std::string        name;                 /* executable name */
    unsigned long long workingSetMB = 0;
    ProcClass          klass        = ProcClass::Caution;
    bool               knownSafe    = false; /* on the curated safe list (Light tier) */
    bool               selected     = false; /* marked for boost */
};

/* Enumerates running processes and classifies how safe each is to suspend
 * during a boost. This class is read-only: it never modifies any process.
 * The suspend/resume engine will be added as a separate, snapshot-backed
 * component. */
class ProcessManager {
public:
    void refresh();  /* re-enumerate all processes */

    const std::vector<ProcInfo>& list() const { return m_procs; }
    std::vector<ProcInfo>&       list()       { return m_procs; } /* selection toggles */

    int                selectedCount()    const;
    unsigned long long selectedMemoryMB() const;

    /* Lightweight snapshot of running executable names (lower-case), used by the
     * game-detection poll without the cost of a full refresh. */
    static std::unordered_set<std::string> runningNames();

    /* PID of the first running process with this lower-case exe name (0 if
     * none) - used to act on a detected game without a full refresh. */
    static unsigned long pidOf(const std::string& exeLower);

    /* Lower-case exe name of a specific process ("" if it cannot be opened). */
    static std::string nameOf(unsigned long pid);

    /* True if the name is on the protected or curated-safe lists - i.e.
     * already known to be something other than a game (system/shell/
     * launcher/protected app, or a common background app like a browser or
     * chat client). Usable without a full refresh. */
    static bool isKnownNonGame(const std::string& nameLower);

private:
    static ProcClass classify(const std::string& nameLower, unsigned long pid,
                              bool openable, bool windowed);

    std::vector<ProcInfo> m_procs;
};
