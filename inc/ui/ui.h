#pragma once
#include "processes/process_manager.h"
#include "services/service_manager.h"
#include "tasks/task_manager.h"
#include "tweaks/tweaks_state.h"
#include "boost/boost_engine.h"
#include "boost/intensity.h"
#include "profiles/profile_store.h"
#include "ui/theme.h"

class Monitor;

/* Draws the full application UI each frame: a left navigation rail, a persistent
 * boost bar, and the active content panel. */
class Ui {
public:
    void draw(const Monitor& mon);

    /* Current dashboard update rate in ms (read by the main loop each frame). */
    unsigned updateRateMs() const { return m_updateRateMs; }

    /* Tray mode: keeps game detection alive (self-throttled) with no UI. */
    void backgroundPoll(const Monitor& mon);

    /* True while the tray loop should tick instead of sleeping indefinitely:
     * auto-detect is on, or a detected game needs its exit noticed. */
    bool wantsBackgroundPoll() const { return m_autoDetect || !m_activeGame.empty(); }

private:
    enum Tab {
        Tab_Dashboard, Tab_Game,     Tab_Processes, Tab_Services,
        Tab_Tasks,     Tab_Tweaks,   Tab_Profiles,  Tab_Settings,
        Tab_Count
    };

    void drawNav();
    void drawBoostBar();
    void drawDashboard(const Monitor& mon);
    void drawGame();
    void drawProcesses();
    void drawServices();
    void drawTasks();
    void drawTweaks();
    void drawProfiles();
    void drawSettings();

    /* Dismissable notices drawn above the active tab: what startup recovery
     * undid, and anything the last boost failed to do. */
    void drawBanners();

    /* The three-step first-run introduction. Draws nothing once dismissed. */
    void drawOnboarding();

    /* Marks processes/services for boost according to the current intensity. */
    void autoSelect();

    /* Single entry point for starting a boost: captures the before-metrics for
     * the boost report, then applies. */
    void startBoost();

    /* Applies a saved profile's selection + tweaks (and optionally boosts). */
    void applyProfile(Profile& p, bool autoBoost);

    /* Watches for a game launching/exiting and auto-applies its profile.
     * Named profiles take priority; when none match, falls back to
     * name-free heuristic detection (fullscreen/Steam - see ui.cpp). */
    void pollGameDetection(const Monitor& mon);

    /* True if this exe (lower-case) is on the user's "ignore this game" list. */
    bool isGameIgnored(const std::string& exeLower) const;

    /* Adds the currently-detected game to the ignore list, restores any boost
     * auto-detect applied for it, and clears detection state immediately. */
    void ignoreCurrentGame();

    /* Loads state that lives on disk (profiles, default intensity). Once. */
    void lazyStart();

    /* Pushes the selected palette into the ImGui style when it changes. */
    void applyThemeIfChanged();

    /* Ensures the process / service lists have been enumerated at least once. */
    void ensureProcLoaded();
    void ensureSvcLoaded();
    void ensureTasksLoaded();

    int  m_tab      = Tab_Dashboard;
    bool m_started  = false;

    /* Process explorer state. */
    ProcessManager     m_procMgr;
    unsigned long long m_procLastRefreshMs = 0;
    bool               m_procLoaded        = false;
    char               m_procFilter[64]    = "";
    bool               m_procSelectedOnly  = false;

    /* Service explorer state. */
    ServiceManager     m_svcMgr;
    bool               m_svcLoaded       = false;
    char               m_svcFilter[64]   = "";
    bool               m_svcSelectedOnly = false;

    /* Scheduled-task explorer state. Enumeration goes through COM and is the
     * slowest of the three, so it is loaded only when first viewed. */
    TaskManager        m_taskMgr;
    bool               m_taskLoaded       = false;
    char               m_taskFilter[64]   = "";
    bool               m_taskSelectedOnly = false;

    /* Tweaks (persistent settings). */
    TweaksState        m_tweaks;
    bool               m_tweaksLoaded = false;

    /* Reversible boost engine (process suspend + service stop). */
    BoostEngine        m_boost;

    /* What startup recovery undid from an unclean previous exit. Non-zero
     * counts raise a dismissable banner so the user knows it happened. */
    restorejournal::Recovery m_recovery;
    bool                     m_recoveryDismissed = false;

    /* Global customisation + saved profiles. */
    Intensity          m_intensity = Intensity::Balanced;
    ProfileStore       m_store;
    char               m_newProfileName[64] = "";
    char               m_newProfileGame[64] = "";

    /* Game detection: always watches for a profile's game .exe so the Game tab
     * can appear. With auto-detect enabled, launch also applies the game's
     * profile and boosts, and exit restores. */
    bool               m_autoDetect    = false;
    std::string        m_activeGame;              /* lower-case exe of the running game */
    unsigned long      m_gamePid       = 0;       /* its PID (0 if not found) */
    bool               m_gameBoosted   = false;   /* did auto-detect boost for it? */
    unsigned long long m_watchLastMs   = 0;       /* throttle for the detection poll */

    /* Game-tab info cache, refreshed about once a second. */
    unsigned long long m_gameInfoMs    = 0;
    unsigned long long m_gameRamMB     = 0;
    std::string        m_gamePrio;                /* live priority class as text */
    bool               m_gameIfeoHigh  = false;   /* launch key currently set? */

    /* Appearance + dashboard update rate (persisted via m_store). */
    int                m_themeIdx        = 0;
    int                m_appliedThemeIdx = -1;   /* last palette pushed to ImGui */
    unsigned           m_updateRateMs    = 1000;

    /* Set by the Boost buttons; the boost bar opens the confirm modal in its own
     * ID scope so both the bar and the dashboard hero reach the same popup. */
    bool               m_pendingBoostConfirm = false;

    /* Trim-memory button feedback: counts down from click, holding green then
     * fading (see trimButton() in ui.cpp). */
    float              m_trimFlash     = 0.f;

    /* Animation state (eased per frame with the frame delta). */
    float m_dispCpu = 0.f, m_dispRam = 0.f, m_dispGpu = 0.f;
    float m_dispDisk = 0.f, m_dispVram = 0.f;
    int   m_shownTab = -1;   /* last tab drawn, to trigger a fade on change */
    float m_tabFade  = 1.f;  /* 0..1 content fade-in */

    /* First-run introduction: which step is showing, and whether the user has
     * been through it (persisted, so it appears exactly once). */
    bool m_onboarded    = false;
    int  m_onboardStep  = 0;
};
