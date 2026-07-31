#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include "profiles/profile_store.h"

namespace {
    /* Trims trailing CR/LF/space so hand-edited files parse cleanly. */
    std::string rtrim(std::string s)
    {
        while (!s.empty() && (s.back() == '\r' || s.back() == '\n' ||
                              s.back() == ' '  || s.back() == '\t'))
            s.pop_back();
        return s;
    }

    /* Newlines would corrupt the one-value-per-line format; strip them. */
    std::string sanitize(std::string s)
    {
        for (char& c : s) if (c == '\r' || c == '\n') c = ' ';
        return s;
    }
} /* namespace */

/* Returns the config file path, defaulting to the exe folder if APPDATA is
 * somehow unset. */
std::string ProfileStore::configPath()
{
    const char* appdata = std::getenv("APPDATA");
    std::string dir = appdata ? std::string(appdata) + "\\PerfBooster" : ".";
    return dir + "\\config.txt";
} /* configPath */

/* Reads profiles and the default intensity; a missing file just leaves the
 * store empty. */
void ProfileStore::load()
{
    m_profiles.clear();
    m_ignoredGames.clear();

    std::ifstream in(configPath());
    if (!in) return;

    Profile* cur = nullptr; /* the profile currently being filled */
    std::string line;

    while (std::getline(in, line)) {
        line = rtrim(line);
        if (line.empty() || line[0] == '#') continue;

        if (line == "[profile]") {
            m_profiles.push_back(Profile{});
            cur = &m_profiles.back();
            continue;
        }

        /* Split "key=value" on the first '=' so values may contain '='. */
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq);
        std::string val = line.substr(eq + 1);

        if (!cur) {
            /* Top-level settings (before any [profile]). */
            if      (key == "intensity")  m_defaultIntensity = (Intensity)std::atoi(val.c_str());
            else if (key == "updaterate") m_updateRateMs     = (unsigned)std::atoi(val.c_str());
            else if (key == "theme")      m_themeIndex       = std::atoi(val.c_str());
            else if (key == "autodetect") m_autoDetect       = std::atoi(val.c_str()) != 0;
            else if (key == "onboarded")  m_onboarded        = std::atoi(val.c_str()) != 0;
            else if (key == "ignoregame") m_ignoredGames.push_back(val);
            continue;
        }

        if      (key == "name")      cur->name = val;
        else if (key == "intensity") cur->intensity = (Intensity)std::atoi(val.c_str());
        else if (key == "proc")      cur->procNames.push_back(val);
        else if (key == "svc")       cur->svcNames.push_back(val);
        else if (key == "tweak")     cur->tweakKeys.push_back(val);
        else if (key == "game")      cur->gameExe = val;
    }
} /* load */

/* Writes the whole store, creating the containing directory if needed. */
void ProfileStore::save() const
{
    /* Ensure %APPDATA%\PerfBooster exists (harmless if it already does). */
    const char* appdata = std::getenv("APPDATA");
    if (appdata)
        CreateDirectoryA((std::string(appdata) + "\\PerfBooster").c_str(), nullptr);

    std::ofstream out(configPath(), std::ios::trunc);
    if (!out) return;

    out << "# PerfBooster config\n";
    out << "intensity="  << (int)m_defaultIntensity << "\n";
    out << "updaterate=" << m_updateRateMs << "\n";
    out << "theme="      << m_themeIndex << "\n";
    out << "autodetect=" << (m_autoDetect ? 1 : 0) << "\n";
    out << "onboarded="  << (m_onboarded ? 1 : 0) << "\n";
    for (const std::string& g : m_ignoredGames) out << "ignoregame=" << sanitize(g) << "\n";
    out << "\n";

    for (const Profile& p : m_profiles) {
        out << "[profile]\n";
        out << "name="      << sanitize(p.name) << "\n";
        out << "intensity=" << (int)p.intensity << "\n";
        if (!p.gameExe.empty()) out << "game=" << sanitize(p.gameExe) << "\n";
        for (const std::string& s : p.procNames)  out << "proc="  << sanitize(s) << "\n";
        for (const std::string& s : p.svcNames)   out << "svc="   << sanitize(s) << "\n";
        for (const std::string& s : p.tweakKeys)  out << "tweak=" << sanitize(s) << "\n";
        out << "\n";
    }
} /* save */
