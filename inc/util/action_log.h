#pragma once
#include <string>
#include <vector>

/* Audit trail of every system change the app makes.
 *
 * The app's whole premise is that each change is safe and reversible, so each
 * one is recorded here with its result - including the failures, which used to
 * be dropped silently. The log is both the user-visible receipt (Settings tab)
 * and the first place to look when something behaves unexpectedly.
 *
 * Entries are kept in a bounded in-memory ring for display and appended to
 * %APPDATA%\PerfBooster\actions.log so a session that ends badly still leaves
 * a trace. */
namespace actionlog {

/* One recorded change. */
struct Entry {
    std::string time;    /* local "HH:MM:SS" */
    std::string action;  /* what was attempted, e.g. "suspend" */
    std::string target;  /* what it was attempted on, e.g. "chrome.exe" */
    bool        ok = false;
    std::string detail;  /* failure reason, or extra context on success */
};

/* Records one change. detail should carry the reason when ok is false. */
void record(const std::string& action, const std::string& target, bool ok,
            const std::string& detail = "");

/* Most recent entries first is *not* the storage order - entries() returns them
 * oldest-first; the UI walks it backwards. */
const std::vector<Entry>& entries();

/* Number of failed entries currently held (drives the Settings tab badge). */
int failureCount();

void clear();

/* Path of the on-disk log, shown in Settings. */
std::string filePath();

} /* namespace actionlog */
