/* Console test for ProfileStore save/load. Redirects APPDATA to a temp folder
 * so the real user config is never touched, writes a profile with tricky values
 * (a name containing '=' and spaces, multiple targets, a non-default intensity),
 * reloads from a fresh store, and checks every field survived the round-trip.
 * Not part of the app. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "profiles/profile_store.h"

static int failures = 0;
static void check(const char* what, bool ok)
{
    printf("  %-40s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++failures;
}

int main()
{
    /* Isolate the config in a throwaway APPDATA so we touch no real settings. */
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    std::wstring dir = std::wstring(tmp) + L"pbprof_test";
    CreateDirectoryW(dir.c_str(), nullptr);
    _wputenv_s(L"APPDATA", dir.c_str());

    /* Write a profile with values that stress the parser. */
    {
        ProfileStore store;
        store.setDefaultIntensity(Intensity::Aggressive);
        Profile p;
        p.name      = "Ranked = Focus mode";   /* '=' and spaces in the name */
        p.intensity = Intensity::Light;
        p.procNames = { "chrome.exe", "discord.exe" };
        p.svcNames  = { "spooler" };
        p.tweakKeys = { "gamedvr", "power" };
        store.profiles().push_back(p);
        store.ignoredGames().push_back("notagame.exe");
        store.ignoredGames().push_back("launcher_helper.exe");
        store.save();
    }

    /* Reload into a fresh store and verify everything came back intact. */
    ProfileStore store;
    store.load();

    check("default intensity persisted", store.defaultIntensity() == Intensity::Aggressive);
    check("one profile loaded", store.profiles().size() == 1);

    if (!store.profiles().empty()) {
        const Profile& p = store.profiles()[0];
        check("name with '=' preserved", p.name == "Ranked = Focus mode");
        check("profile intensity preserved", p.intensity == Intensity::Light);
        check("proc names preserved",
              p.procNames.size() == 2 && p.procNames[0] == "chrome.exe" && p.procNames[1] == "discord.exe");
        check("svc names preserved", p.svcNames.size() == 1 && p.svcNames[0] == "spooler");
        check("tweak keys preserved",
              p.tweakKeys.size() == 2 && p.tweakKeys[0] == "gamedvr" && p.tweakKeys[1] == "power");
    }

    check("ignored games preserved",
          store.ignoredGames().size() == 2 &&
          store.ignoredGames()[0] == "notagame.exe" && store.ignoredGames()[1] == "launcher_helper.exe");

    /* Clean up the throwaway config. */
    DeleteFileA(ProfileStore::configPath().c_str());
    RemoveDirectoryW((dir + L"\\PerfBooster").c_str());
    RemoveDirectoryW(dir.c_str());

    printf("RESULT: %s\n", failures == 0 ? "PASS - profiles round-trip exactly" : "FAIL");
    return failures == 0 ? 0 : 1;
}
