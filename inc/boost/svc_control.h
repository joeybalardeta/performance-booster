#pragma once
#include <string>

/* Stops or starts a Windows service by its key name, waiting briefly for the
 * state to settle so the caller sees the real result. Requires Administrator
 * (the app always runs elevated). Stopping is fully reversible: a matching
 * start returns the service to running. Returns false if the service can't be
 * opened or the transition fails or times out; when err is supplied it receives
 * the reason, which the boost engine records in the action log. */
bool stopService(const std::string& name, std::string* err = nullptr);
bool startService(const std::string& name, std::string* err = nullptr);
