#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <powrprof.h>
#include <cstring>
#include "tweaks/tweaks_state.h"
#include "util/action_log.h"
#include "util/winstr.h"

namespace {
    /* Canonical scheme GUIDs. Applying the power tweak switches to High
     * performance; detection also accepts Ultimate and name matches (Windows
     * gives duplicated plans non-canonical GUIDs). */
    const GUID kHighPerfGuid = { 0x8c5e7fda, 0xe8bf, 0x4a96, { 0x9a,0x85,0xa6,0xe2,0x3a,0x8c,0x63,0x5c } };
    const GUID kUltimateGuid = { 0xe9a42b02, 0xd5df, 0x448d, { 0xaa,0x00,0x03,0xf1,0x47,0x49,0xeb,0x61 } };

    /* Power scheme sub-GUIDs for the core-parking tweak: the "Processor power
     * management" subgroup, and its "Processor performance core parking min
     * cores" setting (percentage of cores kept unparked). */
    const GUID kSubProcessor       = { 0x54533251, 0x82be, 0x4824, { 0x96,0xc1,0x47,0xb6,0x0b,0x74,0x0d,0x00 } };
    const GUID kCoreParkingMinGuid = { 0x0cc5b647, 0xc1df, 0x4637, { 0x89,0x1a,0xde,0xc3,0x5c,0x31,0x85,0x83 } };

    /* Registry path of the per-adapter TCP parameters used by the Nagle tweak. */
    const wchar_t* kNicInterfacesKey = L"SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters\\Interfaces";

    /* The MMCSS "Games" task profile. Windows' multimedia class scheduler reads
     * this whenever a process registers itself as a game, and it decides how
     * much CPU and GPU priority that process is granted. */
    const wchar_t* kMmcssGamesKey =
        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile\\Tasks\\Games";

    /* The values the tweak writes, and what each should be for gaming.
     * "Scheduling Category" and "SFIO Priority" are REG_SZ; the rest DWORD. */
    struct MmcssValue { const wchar_t* name; bool isString; DWORD dword; const wchar_t* str; };
    const MmcssValue kMmcssValues[] = {
        { L"GPU Priority",        false, 8, nullptr },
        { L"Priority",            false, 6, nullptr },
        { L"Scheduling Category", true,  0, L"High" },
        { L"SFIO Priority",       true,  0, L"High" },
    };
    const int kMmcssCount = (int)(sizeof(kMmcssValues) / sizeof(kMmcssValues[0]));

    /* Reads a REG_DWORD; returns false if the value is missing. */
    bool regReadDword(HKEY root, const wchar_t* subkey, const wchar_t* name, DWORD& out)
    {
        DWORD data = 0, cb = sizeof(data);
        LONG r = RegGetValueW(root, subkey, name, RRF_RT_REG_DWORD, nullptr, &data, &cb);
        if (r == ERROR_SUCCESS) { out = data; return true; }
        return false;
    }

    /* Writes a REG_DWORD, creating the subkey if it does not yet exist. */
    bool regWriteDword(HKEY root, const wchar_t* subkey, const wchar_t* name, DWORD value)
    {
        HKEY h = nullptr;
        if (RegCreateKeyExW(root, subkey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &h, nullptr) != ERROR_SUCCESS)
            return false;
        LONG r = RegSetValueExW(h, name, 0, REG_DWORD, (const BYTE*)&value, sizeof(value));
        RegCloseKey(h);
        return r == ERROR_SUCCESS;
    }

    /* Deletes a value (used to restore a value that was absent before). Treats
     * "already gone" as success. */
    bool regDeleteValue(HKEY root, const wchar_t* subkey, const wchar_t* name)
    {
        HKEY h = nullptr;
        if (RegOpenKeyExW(root, subkey, 0, KEY_SET_VALUE, &h) != ERROR_SUCCESS)
            return true; /* subkey gone => value gone */
        LONG r = RegDeleteValueW(h, name);
        RegCloseKey(h);
        return r == ERROR_SUCCESS || r == ERROR_FILE_NOT_FOUND;
    }

    /* Reads a REG_SZ; returns false if the value is missing. */
    bool regReadString(HKEY root, const wchar_t* subkey, const wchar_t* name, std::string& out)
    {
        wchar_t buf[256];
        DWORD   cb = sizeof(buf);

        if (RegGetValueW(root, subkey, name, RRF_RT_REG_SZ, nullptr, buf, &cb) != ERROR_SUCCESS)
            return false;
        out = winstr::narrow(buf);
        return true;
    }

    /* Writes a REG_SZ, creating the subkey if it does not yet exist. */
    bool regWriteString(HKEY root, const wchar_t* subkey, const wchar_t* name, const wchar_t* value)
    {
        HKEY h = nullptr;
        if (RegCreateKeyExW(root, subkey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &h, nullptr) != ERROR_SUCCESS)
            return false;
        DWORD cb = (DWORD)((wcslen(value) + 1) * sizeof(wchar_t));
        LONG  r  = RegSetValueExW(h, name, 0, REG_SZ, (const BYTE*)value, cb);
        RegCloseKey(h);
        return r == ERROR_SUCCESS;
    }

    /* How many of the MMCSS Games values already hold their gaming-optimal
     * setting, for the tweak's status line. */
    int mmcssOptimalCount()
    {
        int n = 0;

        for (int i = 0; i < kMmcssCount; ++i) {
            const MmcssValue& mv = kMmcssValues[i];
            if (mv.isString) {
                std::string s;
                if (regReadString(HKEY_LOCAL_MACHINE, kMmcssGamesKey, mv.name, s) &&
                    winstr::toLower(s) == winstr::toLower(winstr::narrow(mv.str)))
                    ++n;
            } else {
                DWORD v = 0;
                if (regReadDword(HKEY_LOCAL_MACHINE, kMmcssGamesKey, mv.name, v) && v == mv.dword)
                    ++n;
            }
        }
        return n;
    }

    /* Where each applyable registry tweak lives, and the value that is optimal
     * for gaming. Returns false for keys that are not registry-backed. */
    struct RegDesc { HKEY root; const wchar_t* subkey; const wchar_t* name; DWORD optimalValue; };
    bool regDescFor(const std::string& key, RegDesc& out)
    {
        if (key == "gamedvr")
            { out = { HKEY_CURRENT_USER, L"System\\GameConfigStore", L"GameDVR_Enabled", 0 }; return true; }
        if (key == "appcapture")
            { out = { HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\GameDVR", L"AppCaptureEnabled", 0 }; return true; }
        if (key == "toast")
            { out = { HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\PushNotifications", L"ToastEnabled", 0 }; return true; }
        if (key == "transparency")
            { out = { HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"EnableTransparency", 0 }; return true; }
        if (key == "sysresponsiveness")
            { out = { HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia", L"SystemResponsiveness", 5 }; return true; }
        if (key == "powerthrottling")
            { out = { HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Power\\PowerThrottling", L"PowerThrottlingOff", 1 }; return true; }
        return false;
    }

    /* Counts how many network adapters already have both Nagle-disabling
     * values set (of how many exist), for the Nagle tweak's status line. */
    int nagleAppliedCount(int& total)
    {
        HKEY base;
        int  applied = 0;
        total = 0;

        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kNicInterfacesKey, 0, KEY_READ, &base) != ERROR_SUCCESS)
            return 0;

        wchar_t name[256];
        for (DWORD idx = 0; ; ++idx) {
            DWORD cb = 256;
            LONG  r  = RegEnumKeyExW(base, idx, name, &cb, nullptr, nullptr, nullptr, nullptr);
            if (r == ERROR_NO_MORE_ITEMS) break;
            if (r != ERROR_SUCCESS) break;
            ++total;

            std::wstring sub = std::wstring(kNicInterfacesKey) + L"\\" + name;
            DWORD ack = 0, noDelay = 0;
            bool hasAck = regReadDword(HKEY_LOCAL_MACHINE, sub.c_str(), L"TcpAckFrequency", ack);
            bool hasND  = regReadDword(HKEY_LOCAL_MACHINE, sub.c_str(), L"TCPNoDelay", noDelay);
            if (hasAck && ack == 1 && hasND && noDelay == 1) ++applied;
        }
        RegCloseKey(base);
        return applied;
    }

    /* Returns the active power scheme's friendly name; sets highPerf when the
     * scheme is High performance or Ultimate performance. */
    std::string activePowerPlan(bool& highPerf)
    {
        highPerf = false;

        GUID* active = nullptr;
        if (PowerGetActiveScheme(nullptr, &active) != ERROR_SUCCESS || !active)
            return "unknown";

        DWORD cb = 0;
        PowerReadFriendlyName(nullptr, active, nullptr, nullptr, nullptr, &cb); /* size probe */
        std::vector<UCHAR> buf(cb ? cb : 256);

        std::string name = "unknown";
        if (PowerReadFriendlyName(nullptr, active, nullptr, nullptr, buf.data(), &cb) == ERROR_SUCCESS)
            name = winstr::narrow(reinterpret_cast<wchar_t*>(buf.data()));

        std::string lname = winstr::toLower(name);
        highPerf = IsEqualGUID(*active, kHighPerfGuid) ||
                   IsEqualGUID(*active, kUltimateGuid) ||
                   lname.find("ultimate")  != std::string::npos ||
                   lname.find("high perf") != std::string::npos;

        LocalFree(active);
        return name;
    }
} /* namespace */

/* Reads the current value of every tracked setting, tagging each with whether
 * the app can change it and whether the app has already changed it. */
void TweaksState::refresh()
{
    m_items.clear();
    DWORD v = 0;

    /* Small helper so each item records its applied-by-app state consistently. */
    auto add = [&](const char* key, const std::string& label, const std::string& value,
                   bool optimal, bool applyable, const std::string& hint) {
        m_items.push_back({ key, label, value, optimal, applyable, isApplied(key), hint });
    };

    /* Active power plan. */
    bool highPerf = false;
    std::string plan = activePowerPlan(highPerf);
    add("power", "Power plan", plan, highPerf, true,
        "Switches to the High performance power plan.");

    /* Game recording (GameDVR). Absent key defaults to enabled. */
    bool gameDvr = regReadDword(HKEY_CURRENT_USER, L"System\\GameConfigStore",
                                L"GameDVR_Enabled", v) ? (v != 0) : true;
    add("gamedvr", "Game recording (GameDVR)", gameDvr ? "On" : "Off", !gameDvr, true,
        "Turns Game recording (GameDVR) off.");

    /* Background app capture. Absent key defaults to disabled. */
    bool appCapture = regReadDword(HKEY_CURRENT_USER,
                                   L"Software\\Microsoft\\Windows\\CurrentVersion\\GameDVR",
                                   L"AppCaptureEnabled", v) ? (v != 0) : false;
    add("appcapture", "Background capture", appCapture ? "On" : "Off", !appCapture, true,
        "Disables background capture.");

    /* Toast notifications. Absent key defaults to enabled. */
    bool toast = regReadDword(HKEY_CURRENT_USER,
                              L"Software\\Microsoft\\Windows\\CurrentVersion\\PushNotifications",
                              L"ToastEnabled", v) ? (v != 0) : true;
    add("toast", "Toast notifications", toast ? "On" : "Off", !toast, true,
        "Suppresses toast notifications while applied.");

    /* Transparency effects. Absent key defaults to enabled. */
    bool trans = regReadDword(HKEY_CURRENT_USER,
                              L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                              L"EnableTransparency", v) ? (v != 0) : true;
    add("transparency", "Transparency effects", trans ? "On" : "Off", !trans, true,
        "Disables window transparency.");

    /* Visual effects preference. Info-only: a real switch also rewrites many
     * companion values, so we surface it rather than half-apply it. */
    std::string vfxText = "Auto";
    bool vfxOptimal = false;
    if (regReadDword(HKEY_CURRENT_USER,
                     L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\VisualEffects",
                     L"VisualFXSetting", v)) {
        switch (v) {
        case 1:  vfxText = "Best appearance";  break;
        case 2:  vfxText = "Best performance";  vfxOptimal = true; break;
        case 3:  vfxText = "Custom";           break;
        default: vfxText = "Auto";             break;
        }
    }
    add("visualfx", "Visual effects", vfxText, vfxOptimal, false,
        "Set to 'Best performance' in System Properties > Performance.");

    /* Hardware-accelerated GPU scheduling (HAGS). Info-only: takes effect only
     * after a reboot, so we do not flip it live. 2 = on. */
    bool hags = regReadDword(HKEY_LOCAL_MACHINE,
                             L"SYSTEM\\CurrentControlSet\\Control\\GraphicsDrivers",
                             L"HwSchMode", v) ? (v == 2) : false;
    add("hags", "GPU scheduling (HAGS)", hags ? "On" : "Off", hags, false,
        "Toggle in Settings > Display > Graphics; needs a reboot.");

    /* MMCSS background-task CPU reservation. Absent defaults to Windows'
     * built-in 20%. */
    bool respPresent = regReadDword(HKEY_LOCAL_MACHINE,
                                    L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia",
                                    L"SystemResponsiveness", v);
    unsigned respPct = respPresent ? v : 20;
    char respBuf[16];
    snprintf(respBuf, sizeof(respBuf), "%u%%", respPct);
    add("sysresponsiveness", "Background task CPU reservation", respBuf, respPct <= 5, true,
        "Lowers Windows' CPU reservation for background tasks from 20% to 5%, giving the game more.");

    /* Power throttling (EcoQoS). Absent means Windows' default (on). */
    bool ptPresent = regReadDword(HKEY_LOCAL_MACHINE,
                                  L"SYSTEM\\CurrentControlSet\\Control\\Power\\PowerThrottling",
                                  L"PowerThrottlingOff", v);
    bool throttlingOff = ptPresent && v != 0;
    add("powerthrottling", "Power throttling (EcoQoS)", throttlingOff ? "Off" : "On", throttlingOff, true,
        "Stops Windows from power-throttling background/game processes to save energy.");

    /* CPU core parking, read from the active power plan. */
    GUID*    scheme    = nullptr;
    unsigned parkPct   = 100;
    bool     parkKnown = false;
    if (PowerGetActiveScheme(nullptr, &scheme) == ERROR_SUCCESS && scheme) {
        DWORD idx = 0;
        if (PowerReadACValueIndex(nullptr, scheme, &kSubProcessor, &kCoreParkingMinGuid, &idx) == ERROR_SUCCESS) {
            parkPct   = idx;
            parkKnown = true;
        }
        LocalFree(scheme);
    }
    char parkBuf[16];
    if (parkKnown) snprintf(parkBuf, sizeof(parkBuf), "%u%%", parkPct);
    else           snprintf(parkBuf, sizeof(parkBuf), "unknown");
    add("coreparking", "CPU core parking (min cores)", parkBuf, parkKnown && parkPct >= 100, parkKnown,
        "Keeps all CPU cores unparked so none have to wake from a low-power state mid-frame.");

    /* MMCSS Games task profile - how much CPU/GPU priority Windows grants a
     * process that registers itself as a game. */
    int mmcssOn = mmcssOptimalCount();
    char mmcssBuf[32];
    snprintf(mmcssBuf, sizeof(mmcssBuf), "%d / %d tuned", mmcssOn, kMmcssCount);
    add("mmcssgames", "Game scheduling priority (MMCSS)", mmcssBuf, mmcssOn == kMmcssCount, true,
        "Raises the CPU and GPU priority Windows gives processes that register as games.");

    /* Nagle's algorithm, across every network adapter. */
    int nicTotal = 0;
    int nicOn    = nagleAppliedCount(nicTotal);
    char nicBuf[32];
    if (nicTotal == 0) snprintf(nicBuf, sizeof(nicBuf), "no adapters");
    else                snprintf(nicBuf, sizeof(nicBuf), "%d / %d adapters", nicOn, nicTotal);
    add("nagle", "Disable Nagle's algorithm", nicBuf, nicTotal > 0 && nicOn == nicTotal, nicTotal > 0,
        "Sends small network packets immediately instead of batching them - lower input lag online.");
}

/* Applies one setting and records the attempt in the audit log. */
bool TweaksState::apply(const std::string& key)
{
    bool ok = applyOne(key);
    actionlog::record("apply tweak", labelFor(key), ok);
    return ok;
} /* apply */

/* Reverts one setting and records the attempt in the audit log. */
bool TweaksState::revert(const std::string& key)
{
    bool ok = revertOne(key);
    actionlog::record("revert tweak", labelFor(key), ok);
    return ok;
} /* revert */

/* The display label for a key, so the log reads in the user's terms rather
 * than in internal key names. Falls back to the key itself. */
std::string TweaksState::labelFor(const std::string& key) const
{
    for (const TweakItem& it : m_items)
        if (it.key == key) return it.label;
    return key;
} /* labelFor */

/* Applies the optimal value for one setting, recording the previous value so a
 * later revert restores it exactly. */
bool TweaksState::applyOne(const std::string& key)
{
    if (isApplied(key)) return true; /* already applied by the app */

    /* Power plan: remember the current scheme, then switch to High performance. */
    if (key == "power") {
        AppliedTweak a;
        a.key     = key;
        a.isPower = true;

        GUID* cur = nullptr;
        if (PowerGetActiveScheme(nullptr, &cur) != ERROR_SUCCESS || !cur)
            return false;
        memcpy(a.prevScheme, cur, sizeof(a.prevScheme));
        LocalFree(cur);

        if (PowerSetActiveScheme(nullptr, &kHighPerfGuid) != ERROR_SUCCESS)
            return false;

        m_applied.push_back(a);
        refresh();
        return true;
    }

    /* Core parking: remember the active scheme's previous AC/DC min-cores
     * values, then pin both to 100% (no parking) on that scheme. */
    if (key == "coreparking") {
        GUID* cur = nullptr;
        if (PowerGetActiveScheme(nullptr, &cur) != ERROR_SUCCESS || !cur)
            return false;

        AppliedTweak a;
        a.key           = key;
        a.isCoreParking = true;
        memcpy(a.prevScheme, cur, sizeof(a.prevScheme));

        DWORD prevAc = 100, prevDc = 100;
        PowerReadACValueIndex(nullptr, cur, &kSubProcessor, &kCoreParkingMinGuid, &prevAc);
        PowerReadDCValueIndex(nullptr, cur, &kSubProcessor, &kCoreParkingMinGuid, &prevDc);
        a.prevParkAc = prevAc;
        a.prevParkDc = prevDc;

        bool ok = PowerWriteACValueIndex(nullptr, cur, &kSubProcessor, &kCoreParkingMinGuid, 100) == ERROR_SUCCESS;
        ok      = PowerWriteDCValueIndex(nullptr, cur, &kSubProcessor, &kCoreParkingMinGuid, 100) == ERROR_SUCCESS && ok;
        if (ok) PowerSetActiveScheme(nullptr, cur); /* commit the change */
        LocalFree(cur);

        if (!ok) return false;
        m_applied.push_back(a);
        refresh();
        return true;
    }

    /* MMCSS Games: remember every value under the task key (including the ones
     * that were absent), then write the gaming-optimal set. */
    if (key == "mmcssgames") {
        AppliedTweak a;
        a.key        = key;
        a.isMultiReg = true;

        for (int i = 0; i < kMmcssCount; ++i) {
            const MmcssValue& mv = kMmcssValues[i];

            RegPrevValue pv;
            pv.name     = winstr::narrow(mv.name);
            pv.isString = mv.isString;
            if (mv.isString) {
                pv.had = regReadString(HKEY_LOCAL_MACHINE, kMmcssGamesKey, mv.name, pv.str);
            } else {
                DWORD v = 0;
                pv.had   = regReadDword(HKEY_LOCAL_MACHINE, kMmcssGamesKey, mv.name, v);
                pv.dword = v;
            }
            a.regPrev.push_back(pv);

            if (mv.isString) regWriteString(HKEY_LOCAL_MACHINE, kMmcssGamesKey, mv.name, mv.str);
            else             regWriteDword(HKEY_LOCAL_MACHINE, kMmcssGamesKey, mv.name, mv.dword);
        }

        m_applied.push_back(a);
        refresh();
        return true;
    }

    /* Nagle: remember each adapter's previous values, then disable batching
     * on every one (inert on adapters that are not in use). */
    if (key == "nagle") {
        HKEY base;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kNicInterfacesKey, 0, KEY_READ, &base) != ERROR_SUCCESS)
            return false;

        AppliedTweak a;
        a.key   = key;
        a.isNic = true;

        wchar_t name[256];
        for (DWORD idx = 0; ; ++idx) {
            DWORD cb = 256;
            LONG  r  = RegEnumKeyExW(base, idx, name, &cb, nullptr, nullptr, nullptr, nullptr);
            if (r == ERROR_NO_MORE_ITEMS) break;
            if (r != ERROR_SUCCESS) break;

            std::wstring sub = std::wstring(kNicInterfacesKey) + L"\\" + name;

            NicPrevValue nv;
            nv.subkey = winstr::narrow(name);
            DWORD ack = 0, noDelay = 0;
            nv.hadAck     = regReadDword(HKEY_LOCAL_MACHINE, sub.c_str(), L"TcpAckFrequency", ack);
            nv.ack        = ack;
            nv.hadNoDelay = regReadDword(HKEY_LOCAL_MACHINE, sub.c_str(), L"TCPNoDelay", noDelay);
            nv.noDelay    = noDelay;

            regWriteDword(HKEY_LOCAL_MACHINE, sub.c_str(), L"TcpAckFrequency", 1);
            regWriteDword(HKEY_LOCAL_MACHINE, sub.c_str(), L"TCPNoDelay", 1);

            a.nicPrev.push_back(nv);
        }
        RegCloseKey(base);

        m_applied.push_back(a);
        refresh();
        return true;
    }

    /* Registry tweak: remember whether/what it was, then write the optimal value. */
    RegDesc d;
    if (!regDescFor(key, d)) return false;

    AppliedTweak a;
    a.key = key;

    DWORD prev = 0;
    a.hadPrev   = regReadDword(d.root, d.subkey, d.name, prev);
    a.prevValue = prev;

    if (!regWriteDword(d.root, d.subkey, d.name, d.optimalValue))
        return false;

    m_applied.push_back(a);
    refresh();
    return true;
} /* applyOne */

/* Reverts one setting to the exact value recorded when it was applied. */
bool TweaksState::revertOne(const std::string& key)
{
    for (size_t i = 0; i < m_applied.size(); ++i) {
        if (m_applied[i].key != key) continue;

        AppliedTweak a  = m_applied[i];
        bool         ok = false;

        if (a.isPower) {
            GUID g;
            memcpy(&g, a.prevScheme, sizeof(g));
            ok = (PowerSetActiveScheme(nullptr, &g) == ERROR_SUCCESS);
        } else if (a.isCoreParking) {
            GUID g;
            memcpy(&g, a.prevScheme, sizeof(g));
            ok = PowerWriteACValueIndex(nullptr, &g, &kSubProcessor, &kCoreParkingMinGuid, a.prevParkAc) == ERROR_SUCCESS;
            ok = PowerWriteDCValueIndex(nullptr, &g, &kSubProcessor, &kCoreParkingMinGuid, a.prevParkDc) == ERROR_SUCCESS && ok;
            if (ok) PowerSetActiveScheme(nullptr, &g);
        } else if (a.isMultiReg) {
            /* Restore each value to exactly what it was - deleting the ones
             * that did not exist before the tweak created them. */
            ok = true;
            for (const RegPrevValue& pv : a.regPrev) {
                std::wstring wname = winstr::widen(pv.name);
                bool one;
                if (!pv.had)
                    one = regDeleteValue(HKEY_LOCAL_MACHINE, kMmcssGamesKey, wname.c_str());
                else if (pv.isString)
                    one = regWriteString(HKEY_LOCAL_MACHINE, kMmcssGamesKey, wname.c_str(),
                                         winstr::widen(pv.str).c_str());
                else
                    one = regWriteDword(HKEY_LOCAL_MACHINE, kMmcssGamesKey, wname.c_str(), pv.dword);
                ok = ok && one;
            }
        } else if (a.isNic) {
            ok = true;
            for (const NicPrevValue& nv : a.nicPrev) {
                std::wstring sub = std::wstring(kNicInterfacesKey) + L"\\" + winstr::widen(nv.subkey);
                bool okAck = nv.hadAck     ? regWriteDword(HKEY_LOCAL_MACHINE, sub.c_str(), L"TcpAckFrequency", nv.ack)
                                           : regDeleteValue(HKEY_LOCAL_MACHINE, sub.c_str(), L"TcpAckFrequency");
                bool okNd  = nv.hadNoDelay ? regWriteDword(HKEY_LOCAL_MACHINE, sub.c_str(), L"TCPNoDelay", nv.noDelay)
                                           : regDeleteValue(HKEY_LOCAL_MACHINE, sub.c_str(), L"TCPNoDelay");
                ok = ok && okAck && okNd;
            }
        } else {
            RegDesc d;
            if (regDescFor(key, d))
                ok = a.hadPrev ? regWriteDword(d.root, d.subkey, d.name, a.prevValue)
                               : regDeleteValue(d.root, d.subkey, d.name);
        }

        if (ok) {
            m_applied.erase(m_applied.begin() + i);
            refresh();
        }
        return ok;
    }
    return false;
} /* revertOne */

bool TweaksState::isApplied(const std::string& key) const
{
    for (const AppliedTweak& a : m_applied)
        if (a.key == key) return true;
    return false;
} /* isApplied */

/* Count of settings already in a gaming-optimal state. */
int TweaksState::optimalCount() const
{
    int n = 0;
    for (const TweakItem& it : m_items)
        if (it.optimal) ++n;
    return n;
} /* optimalCount */

/* Count of settings the app has applied this session. */
int TweaksState::appliedCount() const
{
    return (int)m_applied.size();
} /* appliedCount */
