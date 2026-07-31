#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <taskschd.h>
#include <comdef.h>
#include "tasks/task_manager.h"
#include "util/winstr.h"

namespace {
    /* Defined here rather than linked from taskschd.lib, which MinGW does not
     * ship a GUID library for. */
    const CLSID kClsidTaskScheduler =
        { 0x0f87369f, 0xa4e5, 0x4cfc, { 0xbd,0x3e,0x73,0xe6,0x15,0x45,0x72,0xdd } };
    const IID   kIidTaskService =
        { 0x2faba4c7, 0x4da9, 0x4013, { 0x96,0x97,0x20,0xcc,0x3f,0xd4,0x0f,0x85 } };

    /* Tasks that are safe to hold off while a game runs: scheduled maintenance,
     * telemetry and update scans. Every one of these is a job whose whole
     * purpose is to run when the machine is idle - which a gaming session is
     * emphatically not - and disabling one only defers it.
     *
     * Matched as a case-insensitive prefix of the full task path, so naming a
     * folder covers everything inside it. */
    const char* const kSafeTaskPrefixes[] = {
        "\\microsoft\\windows\\updateorchestrator\\",
        "\\microsoft\\windows\\windowsupdate\\",
        "\\microsoft\\windows\\deliveryoptimization\\",
        "\\microsoft\\windows\\defrag\\",
        "\\microsoft\\windows\\diskcleanup\\",
        "\\microsoft\\windows\\diskdiagnostic\\",
        "\\microsoft\\windows\\diskfootprint\\",
        "\\microsoft\\windows\\application experience\\",
        "\\microsoft\\windows\\customer experience improvement program\\",
        "\\microsoft\\windows\\maintenance\\",
        "\\microsoft\\windows\\memorydiagnostic\\",
        "\\microsoft\\windows\\windows error reporting\\",
        "\\microsoft\\windows\\feedback\\",
        "\\microsoft\\windows\\autochk\\",
        "\\microsoft\\windows\\pi\\",
        "\\microsoft\\windows\\rempl\\",
        "\\microsoft\\windows\\servicing\\",
        "\\microsoft\\windows\\windows defender\\windows defender cache maintenance",
        "\\microsoft\\windows\\windows defender\\windows defender cleanup",
        "\\microsoft\\windows\\windows defender\\windows defender scheduled scan",
        "\\microsoft\\windows\\windows defender\\windows defender verification",
    };

    /* Third-party updater tasks - GoogleUpdate, MicrosoftEdgeUpdate, Adobe,
     * Brave and friends. These live outside \Microsoft\Windows and exist only
     * to check for downloads, so they are safe to defer. Matched on substrings
     * of the leaf name. */
    const char* const kUpdaterFragments[] = {
        "update", "upgrade", "refreshtask", "reporting", "crashhandler",
    };

    /* Case-insensitive "does path start with prefix". */
    bool startsWith(const std::string& s, const char* prefix)
    {
        size_t n = strlen(prefix);
        return s.size() >= n && s.compare(0, n, prefix) == 0;
    }

    /* Curated classification: only tasks on the safe list, or clearly-
     * identifiable third-party updaters, may ever be disabled. Everything else
     * is Critical - the app leaves anything it does not recognise alone. */
    TaskClass classify(const std::string& pathLower)
    {
        for (const char* p : kSafeTaskPrefixes)
            if (startsWith(pathLower, p)) return TaskClass::Safe;

        /* Third-party updaters: outside the Windows tree, and named like a
         * checker rather than a system job. Caution rather than Safe - these
         * belong to apps the user installed, so they are offered in the list
         * but never auto-selected. */
        if (!startsWith(pathLower, "\\microsoft\\")) {
            for (const char* f : kUpdaterFragments)
                if (pathLower.find(f) != std::string::npos) return TaskClass::Caution;
        }

        return TaskClass::Critical;
    }

    /* Reads every task in a folder and its subfolders into out. Recursion depth
     * is bounded by the folder tree Windows actually creates (a few levels). */
    void collectFolder(ITaskFolder* folder, std::vector<TaskInfo>& out)
    {
        IRegisteredTaskCollection* tasks = nullptr;

        /* TASK_ENUM_HIDDEN (1) so hidden maintenance tasks are visible too -
         * they are exactly the ones that fire mid-game. */
        if (folder->GetTasks(TASK_ENUM_HIDDEN, &tasks) == S_OK && tasks) {
            LONG count = 0;
            tasks->get_Count(&count);

            for (LONG i = 1; i <= count; ++i) { /* the collection is 1-based */
                IRegisteredTask* task = nullptr;
                VARIANT          idx;
                VariantInit(&idx);
                idx.vt   = VT_I4;
                idx.lVal = i;

                if (tasks->get_Item(idx, &task) == S_OK && task) {
                    BSTR          path    = nullptr;
                    BSTR          name    = nullptr;
                    VARIANT_BOOL  enabled = VARIANT_FALSE;

                    task->get_Path(&path);
                    task->get_Name(&name);
                    task->get_Enabled(&enabled);

                    if (path) {
                        TaskInfo ti;
                        ti.path    = winstr::narrow(path);
                        ti.name    = name ? winstr::narrow(name) : ti.path;
                        ti.enabled = (enabled != VARIANT_FALSE);
                        ti.klass   = classify(winstr::toLower(ti.path));
                        out.push_back(ti);
                    }

                    if (path) SysFreeString(path);
                    if (name) SysFreeString(name);
                    task->Release();
                }
                VariantClear(&idx);
            }
            tasks->Release();
        }

        /* Recurse into subfolders. */
        ITaskFolderCollection* subs = nullptr;
        if (folder->GetFolders(0, &subs) == S_OK && subs) {
            LONG count = 0;
            subs->get_Count(&count);

            for (LONG i = 1; i <= count; ++i) {
                ITaskFolder* sub = nullptr;
                VARIANT      idx;
                VariantInit(&idx);
                idx.vt   = VT_I4;
                idx.lVal = i;

                if (subs->get_Item(idx, &sub) == S_OK && sub) {
                    collectFolder(sub, out);
                    sub->Release();
                }
                VariantClear(&idx);
            }
            subs->Release();
        }
    }
} /* namespace */

/* Enumerates every registered task, newest state each call. */
void TaskManager::refresh()
{
    HRESULT       hrIni;
    ITaskService* svc  = nullptr;
    ITaskFolder*  root = nullptr;

    m_tasks.clear();
    m_available = false;

    /* COM may already be initialised in another mode; that is still usable,
     * but only balance with CoUninitialize when this call initialised it. */
    hrIni = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    if (CoCreateInstance(kClsidTaskScheduler, nullptr, CLSCTX_INPROC_SERVER,
                         kIidTaskService, (void**)&svc) == S_OK && svc) {
        VARIANT empty;
        VariantInit(&empty);

        if (svc->Connect(empty, empty, empty, empty) == S_OK) {
            BSTR rootPath = SysAllocString(L"\\");
            if (svc->GetFolder(rootPath, &root) == S_OK && root) {
                collectFolder(root, m_tasks);
                m_available = true;
                root->Release();
            }
            SysFreeString(rootPath);
        }
        svc->Release();
    }

    if (SUCCEEDED(hrIni)) CoUninitialize();
} /* refresh */

int TaskManager::selectedCount() const
{
    int n = 0;
    for (const TaskInfo& t : m_tasks)
        if (t.selected) ++n;
    return n;
} /* selectedCount */

const char* TaskManager::classText(TaskClass k)
{
    switch (k) {
    case TaskClass::Safe:     return "safe";
    case TaskClass::Caution:  return "caution";
    case TaskClass::Critical: return "critical";
    }
    return "critical";
} /* classText */
