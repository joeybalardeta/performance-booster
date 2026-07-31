#pragma once
#include <vector>
#include <string>
#include "processes/process_manager.h"
#include "services/service_manager.h"
#include "tasks/task_manager.h"
#include "boost/restore_journal.h"

/* A process the current boost has suspended, recorded so it can be resumed. */
struct SuspendedProc {
    unsigned long      pid  = 0;
    std::string        name;
    unsigned long long wsMB = 0;
};

/* A service the current boost has stopped, recorded so it can be restarted. */
struct StoppedSvc {
    std::string name;      /* service key name (used to restart) */
    std::string display;   /* friendly name (for status text) */
};

/* A scheduled task the current boost has disabled, recorded so it can be
 * re-enabled. */
struct DisabledTask {
    std::string path;      /* full task path (used to re-enable) */
    std::string name;      /* leaf name (for status text) */
};

/* Something the boost tried and could not do. Kept for the current boost so the
 * UI can say "stopped 5 of 6 (SysMain: access denied)" instead of quietly
 * reporting a smaller number than the user asked for. */
struct BoostFailure {
    std::string target;    /* exe, service display name or task name */
    std::string reason;
    std::string kind;      /* "app", "service" or "task", for the message */
};

/* Orchestrates a reversible boost. It records exactly what it changed so that
 * Restore is precise, and auto-restores on destruction so nothing is left
 * frozen or stopped if the app closes while boosted. Every change is written to
 * the action log, and to an on-disk journal so that even a killed process can
 * be cleaned up at next launch (see restore_journal.h).
 *
 * This engine covers the *temporary* boost actions - suspending processes and
 * stopping services - which are undone when the boost ends. Persistent settings
 * (power plan, registry tweaks) are handled separately by TweaksState, because
 * those are meant to stay applied until explicitly reverted. */
class BoostEngine {
public:
    ~BoostEngine();

    /* Starts (or extends) a boost: suspends every selected, non-critical
     * process and stops every selected, running, non-critical service.
     * protectPid is never suspended (used to shield the foreground app / game).
     * Both halves run as one operation because that is how the UI presents it -
     * a single Boost button with a single reversal. */
    void apply(const std::vector<ProcInfo>& procs, const std::vector<SvcInfo>& svcs,
               const std::vector<TaskInfo>& tasks, unsigned long protectPid);

    /* Resumes / restarts / re-enables everything this boost changed and clears
     * the record. */
    void restore();

    bool active() const
    {
        return !m_suspended.empty() || !m_stopped.empty() || !m_disabledTasks.empty();
    }

    /* Process side. */
    int  suspendedCount() const { return (int)m_suspended.size(); }
    unsigned long long suspendedMemoryMB() const;
    bool isSuspended(unsigned long pid) const;

    /* Service side. */
    int  stoppedServiceCount() const { return (int)m_stopped.size(); }
    bool isStopped(const std::string& name) const;

    /* Scheduled-task side. */
    int  disabledTaskCount() const { return (int)m_disabledTasks.size(); }
    bool isTaskDisabled(const std::string& path) const;

    /* Failures from the most recent apply (empty when everything worked). */
    const std::vector<BoostFailure>& failures() const { return m_failures; }

private:
    /* Mirrors the live record into the on-disk journal after every change. */
    void syncJournal() const;

    std::vector<SuspendedProc> m_suspended;
    std::vector<StoppedSvc>    m_stopped;
    std::vector<DisabledTask>  m_disabledTasks;
    std::vector<BoostFailure>  m_failures;
};
