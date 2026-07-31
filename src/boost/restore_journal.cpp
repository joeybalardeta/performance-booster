#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <fstream>
#include <cstdlib>
#include "boost/restore_journal.h"
#include "boost/proc_control.h"
#include "boost/svc_control.h"
#include "boost/task_control.h"
#include "processes/process_manager.h"
#include "util/action_log.h"
#include "util/appdata.h"

namespace {
    /* Trims trailing CR/LF so the file parses the same way the config does. */
    std::string rtrim(std::string s)
    {
        while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' '))
            s.pop_back();
        return s;
    }

    /* Reads the journal into a list. A missing file yields an empty list. */
    std::vector<restorejournal::Item> read()
    {
        std::vector<restorejournal::Item> items;
        std::ifstream in(restorejournal::filePath());
        std::string   line;

        if (!in) return items;

        /* Lines are "proc=<pid>,<name>", "svc=<name>" or "task=<path>". */
        while (std::getline(in, line)) {
            line = rtrim(line);
            if (line.empty() || line[0] == '#') continue;

            auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string key = line.substr(0, eq);
            std::string val = line.substr(eq + 1);

            restorejournal::Item it;
            if (key == "proc") {
                auto comma = val.find(',');
                if (comma == std::string::npos) continue;
                it.kind = restorejournal::Kind::Process;
                it.pid  = (unsigned long)std::strtoul(val.substr(0, comma).c_str(), nullptr, 10);
                it.name = val.substr(comma + 1);
            } else if (key == "svc") {
                it.kind = restorejournal::Kind::Service;
                it.name = val;
            } else if (key == "task") {
                it.kind = restorejournal::Kind::Task;
                it.name = val;
            } else {
                continue;
            }
            items.push_back(it);
        }
        return items;
    }
} /* namespace */

/* Rewrites the journal to exactly match the live boost record. */
void restorejournal::write(const std::vector<Item>& items)
{
    /* Nothing outstanding means no journal at all - so a leftover file always
     * means an unclean exit. */
    if (items.empty()) { clear(); return; }

    appdata::ensureDir();

    std::ofstream out(filePath(), std::ios::trunc);
    if (!out) return;

    out << "# PerfBooster pending restore - delete only if you know why\n";
    for (const Item& it : items) {
        switch (it.kind) {
        case Kind::Service: out << "svc="  << it.name << '\n';                  break;
        case Kind::Task:    out << "task=" << it.name << '\n';                  break;
        case Kind::Process: out << "proc=" << it.pid << ',' << it.name << '\n'; break;
        }
    }

    /* Flush now: the whole point is surviving a kill that could come at any
     * moment, so the data must be on disk before this returns. */
    out.flush();
} /* write */

void restorejournal::clear()
{
    DeleteFileA(filePath().c_str());
} /* clear */

/* Reverses whatever a killed instance left applied. */
restorejournal::Recovery restorejournal::recoverOrphaned()
{
    Recovery                        rec;
    std::vector<restorejournal::Item> items = read();

    if (items.empty()) return rec;

    actionlog::record("recover", "pending restore journal", true,
                      std::to_string(items.size()) + " item(s) from an unclean exit");

    for (const Item& it : items) {
        if (it.kind == Kind::Service) {
            /* Restarting an already-running service is a no-op success, so a
             * service the user restarted themselves costs nothing here. */
            bool ok = startService(it.name);
            actionlog::record("recover-start", it.name, ok);
            if (ok) ++rec.svcs; else ++rec.failed;
            continue;
        }

        if (it.kind == Kind::Task) {
            /* Re-enabling an already-enabled task is a no-op success. */
            bool ok = enableTask(it.name);
            actionlog::record("recover-enable", it.name, ok);
            if (ok) ++rec.tasks; else ++rec.failed;
            continue;
        }

        /* Only touch the PID if it still hosts the same executable - Windows
         * recycles PIDs, and resuming a stranger would be worse than leaving
         * a process that has already exited alone. */
        std::string liveName = ProcessManager::nameOf(it.pid);
        if (liveName.empty() || liveName != it.name) {
            actionlog::record("recover-resume", it.name, true, "process already gone; skipped");
            continue;
        }

        bool ok = resumeProcess(it.pid);
        actionlog::record("recover-resume", it.name, ok);
        if (ok) ++rec.procs; else ++rec.failed;
    }

    clear();
    return rec;
} /* recoverOrphaned */

std::string restorejournal::filePath()
{
    return appdata::file("pending_restore.txt");
} /* filePath */
