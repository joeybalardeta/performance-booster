#pragma once
#include <string>

/* Per-game CPU priority helpers for the Game tab.
 *
 * Two complementary mechanisms:
 *   - Launch key: Image File Execution Options\<exe>\PerfOptions\CpuPriorityClass
 *     in HKLM. Windows applies it every time the exe starts. Persistent until
 *     removed (like the Tweaks tab, not tied to Boost).
 *   - Live priority: SetPriorityClass on the already-running process, for a
 *     game that launched before the key existed. Lasts for this run only.
 */

/* True when the exe has the high-CPU-priority launch key set. */
bool gameIfeoHighPriority(const std::string& exeName);

/* Sets (on) or removes (off) the high-priority launch key for the exe. */
bool gameSetIfeoHighPriority(const std::string& exeName, bool on);

/* Bumps the running process to the High priority class (this run only). */
bool gameSetLivePriorityHigh(unsigned long pid);

/* The process's current priority class as text ("High", "Normal", ...). */
std::string gameLivePriorityText(unsigned long pid);

/* Working set of the process in MB (0 if it cannot be read). */
unsigned long long gameWorkingSetMB(unsigned long pid);
