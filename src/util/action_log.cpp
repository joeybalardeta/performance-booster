#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <fstream>
#include <cstdio>
#include "util/action_log.h"
#include "util/appdata.h"

namespace {
    /* Upper bound on entries held in memory. Old entries scroll off; the file
     * on disk keeps the full history. */
    const size_t kMaxEntries = 500;

    std::vector<actionlog::Entry> g_entries;
    int                           g_failures = 0;

    /* Local wall-clock time as "HH:MM:SS". */
    std::string nowText()
    {
        SYSTEMTIME st;
        char       buf[16];

        GetLocalTime(&st);
        snprintf(buf, sizeof(buf), "%02u:%02u:%02u", st.wHour, st.wMinute, st.wSecond);
        return buf;
    }

    /* Appends one line to the on-disk log. Best effort: a log that cannot be
     * written must never break the change it is recording. */
    void appendToFile(const actionlog::Entry& e)
    {
        appdata::ensureDir();

        std::ofstream out(actionlog::filePath(), std::ios::app);
        if (!out) return;

        SYSTEMTIME st;
        char       date[16];
        GetLocalTime(&st);
        snprintf(date, sizeof(date), "%04u-%02u-%02u", st.wYear, st.wMonth, st.wDay);

        out << date << ' ' << e.time << "  " << (e.ok ? "OK   " : "FAIL ")
            << e.action << "  " << e.target;
        if (!e.detail.empty()) out << "  (" << e.detail << ')';
        out << '\n';
    }
} /* namespace */

/* Records one change in memory and on disk. */
void actionlog::record(const std::string& action, const std::string& target, bool ok,
                       const std::string& detail)
{
    Entry e;

    e.time   = nowText();
    e.action = action;
    e.target = target;
    e.ok     = ok;
    e.detail = detail;

    if (!ok) ++g_failures;

    /* Drop the oldest entry when the ring is full, keeping the failure count
     * consistent with what is still held. */
    if (g_entries.size() >= kMaxEntries) {
        if (!g_entries.front().ok) --g_failures;
        g_entries.erase(g_entries.begin());
    }
    g_entries.push_back(e);

    appendToFile(e);
} /* record */

const std::vector<actionlog::Entry>& actionlog::entries()
{
    return g_entries;
} /* entries */

int actionlog::failureCount()
{
    return g_failures;
} /* failureCount */

void actionlog::clear()
{
    g_entries.clear();
    g_failures = 0;
} /* clear */

std::string actionlog::filePath()
{
    return appdata::file("actions.log");
} /* filePath */
