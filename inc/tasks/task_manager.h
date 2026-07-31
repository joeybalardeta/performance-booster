#pragma once
#include <vector>
#include <string>

/* How safe a scheduled task is to disable during a boost. Unlike processes and
 * services - where an unknown item is merely Caution - anything not explicitly
 * on the curated list here is Critical. Scheduled tasks run rarely and the app
 * has no way to tell a harmless maintenance job from one the machine depends
 * on, so the safe default is to leave it completely alone. */
enum class TaskClass { Critical, Caution, Safe };

/* One registered scheduled task. */
struct TaskInfo {
    std::string path;              /* full path, e.g. "\\Microsoft\\Windows\\Defrag\\ScheduledDefrag" */
    std::string name;              /* leaf name */
    bool        enabled  = false;  /* currently enabled? */
    TaskClass   klass    = TaskClass::Critical;
    bool        selected = false;  /* marked for boost */
};

/* Enumerates Windows scheduled tasks and classifies how safe each is to disable
 * while a game runs. Read-only: this class never changes a task. The disable /
 * re-enable engine lives in boost/task_control.h, and the boost engine records
 * what it changed so restore is exact.
 *
 * These matter because a background Windows Update scan, a disk defrag or a
 * Defender full scan firing mid-match costs far more frame time than any
 * process the booster can suspend. */
class TaskManager {
public:
    void refresh();

    const std::vector<TaskInfo>& list() const { return m_tasks; }
    std::vector<TaskInfo>&       list()       { return m_tasks; }

    int selectedCount() const;

    /* True when the Task Scheduler service could not be reached at all (COM
     * failure) - the UI says so rather than showing a misleading empty list. */
    bool available() const { return m_available; }

    static const char* classText(TaskClass k);

private:
    std::vector<TaskInfo> m_tasks;
    bool                  m_available = false;
};
