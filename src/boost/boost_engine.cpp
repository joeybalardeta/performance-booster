#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "boost/boost_engine.h"
#include "boost/proc_control.h"
#include "boost/svc_control.h"
#include "boost/task_control.h"
#include "util/action_log.h"

/* Auto-restore: never leave processes frozen or services stopped if the app
 * exits while boosted. */
BoostEngine::~BoostEngine()
{
    restore();
} /* ~BoostEngine */

/* Suspends the selected processes and stops the selected services, recording
 * every success and every failure. */
void BoostEngine::apply(const std::vector<ProcInfo>& procs, const std::vector<SvcInfo>& svcs,
                        const std::vector<TaskInfo>& tasks, unsigned long protectPid)
{
    std::string err;

    m_failures.clear();

    for (const ProcInfo& p : procs) {
        if (!p.selected)                    continue;
        if (p.klass == ProcClass::Critical) continue; /* never touch critical */
        if (p.pid == protectPid)            continue; /* never the foreground app */
        if (isSuspended(p.pid))             continue; /* already frozen */

        err.clear();
        if (suspendProcess(p.pid, &err)) {
            m_suspended.push_back({ p.pid, p.name, p.workingSetMB });
            actionlog::record("suspend", p.name, true);
        } else {
            m_failures.push_back({ p.name, err, "app" });
            actionlog::record("suspend", p.name, false, err);
        }
    }

    for (const SvcInfo& s : svcs) {
        if (!s.selected)                         continue;
        if (s.klass == SvcClass::Critical)       continue; /* never touch critical */
        if (!ServiceManager::isRunning(s.state)) continue; /* nothing to stop */
        if (isStopped(s.name))                   continue; /* already stopped */

        err.clear();
        if (stopService(s.name, &err)) {
            m_stopped.push_back({ s.name, s.display });
            actionlog::record("stop service", s.display, true);
        } else {
            m_failures.push_back({ s.display, err, "service" });
            actionlog::record("stop service", s.display, false, err);
        }
    }

    for (const TaskInfo& t : tasks) {
        if (!t.selected)                    continue;
        if (t.klass == TaskClass::Critical) continue; /* never touch critical */
        if (!t.enabled)                     continue; /* already off; leave it */
        if (isTaskDisabled(t.path))         continue; /* already done this boost */

        err.clear();
        if (disableTask(t.path, &err)) {
            m_disabledTasks.push_back({ t.path, t.name });
            actionlog::record("disable task", t.name, true);
        } else {
            m_failures.push_back({ t.name, err, "task" });
            actionlog::record("disable task", t.name, false, err);
        }
    }

    syncJournal();
} /* apply */

/* Resumes every recorded process and restarts every recorded service. Acting
 * on something that has since exited is harmless (the open simply fails), so
 * this is safe to call at any time. */
void BoostEngine::restore()
{
    std::string err;

    for (const SuspendedProc& s : m_suspended) {
        err.clear();
        bool ok = resumeProcess(s.pid, &err);
        /* A process that exited while suspended cannot (and need not) be
         * resumed - that is an expected outcome, not a failure worth alarming
         * the user about, so it is logged as a note. */
        actionlog::record("resume", s.name, ok, ok ? "" : err);
    }
    m_suspended.clear();

    for (const StoppedSvc& s : m_stopped) {
        err.clear();
        bool ok = startService(s.name, &err);
        if (!ok) m_failures.push_back({ s.display, err, "service" });
        actionlog::record("start service", s.display, ok, ok ? "" : err);
    }
    m_stopped.clear();

    for (const DisabledTask& t : m_disabledTasks) {
        err.clear();
        bool ok = enableTask(t.path, &err);
        if (!ok) m_failures.push_back({ t.name, err, "task" });
        actionlog::record("enable task", t.name, ok, ok ? "" : err);
    }
    m_disabledTasks.clear();

    syncJournal();
} /* restore */

/* Mirrors the live record to disk so an unclean exit can be cleaned up at the
 * next launch. Writing an empty record deletes the journal. */
void BoostEngine::syncJournal() const
{
    std::vector<restorejournal::Item> items;

    for (const SuspendedProc& s : m_suspended)
        items.push_back({ restorejournal::Kind::Process, s.pid, s.name });
    for (const StoppedSvc& s : m_stopped)
        items.push_back({ restorejournal::Kind::Service, 0, s.name });
    for (const DisabledTask& t : m_disabledTasks)
        items.push_back({ restorejournal::Kind::Task, 0, t.path });

    restorejournal::write(items);
} /* syncJournal */

unsigned long long BoostEngine::suspendedMemoryMB() const
{
    unsigned long long m = 0;
    for (const SuspendedProc& s : m_suspended)
        m += s.wsMB;
    return m;
} /* suspendedMemoryMB */

bool BoostEngine::isSuspended(unsigned long pid) const
{
    for (const SuspendedProc& s : m_suspended)
        if (s.pid == pid) return true;
    return false;
} /* isSuspended */

bool BoostEngine::isStopped(const std::string& name) const
{
    for (const StoppedSvc& s : m_stopped)
        if (s.name == name) return true;
    return false;
} /* isStopped */

bool BoostEngine::isTaskDisabled(const std::string& path) const
{
    for (const DisabledTask& t : m_disabledTasks)
        if (t.path == path) return true;
    return false;
} /* isTaskDisabled */
