#pragma once
#include <vector>
#include <string>
#include "boost/intensity.h"

/* A saved, named boost profile. Targets are stored by name (not PID/handle) so
 * a profile still works across reboots and app restarts: process executable
 * names and service key names are matched at apply time. tweakKeys lists the
 * persistent settings the profile turns on. */
struct Profile {
    std::string              name;
    Intensity                intensity = Intensity::Balanced;
    std::vector<std::string> procNames;   /* lower-case exe names to select */
    std::vector<std::string> svcNames;    /* service key names to select */
    std::vector<std::string> tweakKeys;   /* tweak keys to apply */
    std::string              gameExe;      /* lower-case exe that auto-triggers this profile */
};

/* Loads and saves the profile list (and the default intensity) to a small
 * line-based config file under %APPDATA%\PerfBooster. The format is a
 * deliberately simple key=value / [profile] text file - robust to hand-editing
 * and free of parser edge cases. */
class ProfileStore {
public:
    void load();
    void save() const;

    std::vector<Profile>&       profiles()       { return m_profiles; }
    const std::vector<Profile>& profiles() const { return m_profiles; }

    Intensity defaultIntensity() const  { return m_defaultIntensity; }
    void setDefaultIntensity(Intensity i) { m_defaultIntensity = i; }

    unsigned updateRateMs() const { return m_updateRateMs; }
    void setUpdateRateMs(unsigned ms) { m_updateRateMs = ms; }

    int  themeIndex() const { return m_themeIndex; }
    void setThemeIndex(int i) { m_themeIndex = i; }

    bool autoDetect() const { return m_autoDetect; }
    void setAutoDetect(bool b) { m_autoDetect = b; }

    /* Whether the first-run introduction has been shown. */
    bool onboarded() const { return m_onboarded; }
    void setOnboarded(bool b) { m_onboarded = b; }

    /* Exe names (lower-case) game detection should never pick up again, set
     * from the Game tab's "Ignore this game" option. */
    std::vector<std::string>&       ignoredGames()       { return m_ignoredGames; }
    const std::vector<std::string>& ignoredGames() const { return m_ignoredGames; }

    /* %APPDATA%\PerfBooster\config.txt (the directory is created on save). */
    static std::string configPath();

private:
    std::vector<Profile>     m_profiles;
    Intensity                m_defaultIntensity = Intensity::Balanced;
    unsigned                 m_updateRateMs     = 1000; /* dashboard update rate */
    int                      m_themeIndex       = 0;    /* index into theme presets */
    bool                     m_autoDetect       = false;/* auto-boost when a game launches */
    bool                     m_onboarded        = false;/* first-run intro already seen */
    std::vector<std::string> m_ignoredGames;             /* exe names to never detect */
};
