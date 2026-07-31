#pragma once
#include <string>

/* Disables or re-enables a scheduled task by its full path. Requires
 * Administrator (the app always runs elevated). Disabling is fully reversible
 * and only defers the task - Windows reschedules it once it is enabled again.
 * Returns false if the task cannot be opened or the change fails; when err is
 * supplied it receives the reason for the action log. */
bool disableTask(const std::string& path, std::string* err = nullptr);
bool enableTask(const std::string& path, std::string* err = nullptr);
