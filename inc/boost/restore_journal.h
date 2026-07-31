#pragma once
#include <string>
#include <vector>

/* Crash safety net for the reversible boost.
 *
 * BoostEngine's destructor restores everything on a normal exit, but a killed
 * process (Task Manager, a crash, a power loss) never runs it - which would
 * leave the user's apps frozen and services stopped with no way back except
 * a reboot. So every boost also writes what it changed to a small journal on
 * disk, and the next launch reverses anything still outstanding.
 *
 * The journal is deleted as soon as a boost is restored normally, so finding
 * one at startup means exactly one thing: the last run did not exit cleanly. */
namespace restorejournal {

/* What kind of change a journal entry describes. */
enum class Kind { Process, Service, Task };

/* One thing a boost changed, as recorded on disk. */
struct Item {
    Kind          kind = Kind::Process;
    unsigned long pid  = 0;  /* processes only */
    std::string   name;      /* exe name, service key name, or task path */
};

/* Rewrites the journal to match what the boost currently holds. Called after
 * every change so the file never claims more than is actually in effect. */
void write(const std::vector<Item>& items);

/* Removes the journal - a boost has been fully restored the normal way. */
void clear();

/* What a previous run left behind. */
struct Recovery {
    int procs  = 0;  /* processes resumed */
    int svcs   = 0;  /* services restarted */
    int tasks  = 0;  /* scheduled tasks re-enabled */
    int failed = 0;  /* items that could not be recovered */

    bool any() const { return procs || svcs || tasks || failed; }
};

/* Reverses anything an unclean shutdown left in place, then clears the
 * journal. Safe to call when no journal exists (returns all zeros).
 *
 * PIDs are recycled by Windows, so a recorded process is only resumed when the
 * PID still belongs to a process of the same name - otherwise the entry is
 * skipped rather than risk resuming an unrelated process. */
Recovery recoverOrphaned();

/* Path of the journal file, shown in Settings. */
std::string filePath();

} /* namespace restorejournal */
