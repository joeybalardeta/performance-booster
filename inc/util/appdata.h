#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include <cstdlib>

/* Location of the app's own data directory (%APPDATA%\PerfBooster), shared by
 * everything that persists state: the config file, the action log and the
 * restore journal. */
namespace appdata {

/* The data directory, falling back to the current folder if APPDATA is unset. */
inline std::string dir()
{
    const char* appdata = std::getenv("APPDATA");
    return appdata ? std::string(appdata) + "\\PerfBooster" : ".";
}

/* Full path of a file in the data directory. */
inline std::string file(const char* name)
{
    return dir() + "\\" + name;
}

/* Creates the data directory; harmless if it already exists. */
inline void ensureDir()
{
    CreateDirectoryA(dir().c_str(), nullptr);
}

} /* namespace appdata */
