#pragma once
#include <string>

/* Suspends or resumes an entire process (all of its threads) by PID, via
 * ntdll's NtSuspendProcess / NtResumeProcess. Suspending is fully reversible:
 * a matching resume returns the process to running. Returns false if the
 * process can't be opened or the call fails; when err is supplied it receives
 * the reason, which the boost engine records in the action log. */
bool suspendProcess(unsigned long pid, std::string* err = nullptr);
bool resumeProcess(unsigned long pid, std::string* err = nullptr);
