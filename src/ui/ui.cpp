/* Performance Booster - UI shell: the root layout, navigation rail, persistent
 * boost bar, and the state shared across tabs (loading, boosting, profiles,
 * game detection). Each tab draws itself in its own ui_*.cpp; the drawing
 * helpers they all share live in ui_common.cpp.
 */
#include "ui/ui.h"
#include "ui/ui_common.h"
#include "monitor/monitor.h"
#include "detect/game_detect.h"
#include "boost/game_priority.h"
#include "imgui.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <cmath>

using namespace uic;

namespace {

    /* Application version, shown at the bottom of the nav rail. */
    const char* kVersion = "v0.1.0";

    /* Nav labels in display order (must match Ui::Tab). */
    const char* kTabs[] = { "Dashboard", "Game", "Processes", "Services",
                            "Tasks", "Tweaks", "Profiles", "Settings" };
} /* namespace */

/* Loads on-disk state once, before the first frame is drawn. */
void Ui::lazyStart()
{
    if (m_started) return;
    m_started = true;
    m_store.load();
    m_intensity    = m_store.defaultIntensity();
    m_updateRateMs = m_store.updateRateMs();
    m_themeIdx     = m_store.themeIndex();
    m_autoDetect   = m_store.autoDetect();
    m_onboarded    = m_store.onboarded();
    if (m_themeIdx < 0 || m_themeIdx >= themeCount()) m_themeIdx = 0;

    /* Undo anything a previous run left applied after an unclean exit. Doing it
     * here, before the first frame, means a crash never leaves the user's apps
     * frozen for longer than it takes to start the app again. */
    m_recovery = restorejournal::recoverOrphaned();
}

/* Tray mode: nothing draws, but game detection stays alive (self-throttled)
 * so an auto-boost still triggers/restores while the window is hidden. */
void Ui::backgroundPoll(const Monitor& mon)
{
    lazyStart();
    pollGameDetection(mon);
}

/* Starts a boost. Every path that boosts goes through here (the confirm modal,
 * and an auto-detected game applying its profile). */
void Ui::startBoost()
{
    m_boost.apply(m_procMgr.list(), m_svcMgr.list(), m_taskMgr.list(),
                  gamedetect::foregroundPid());
}

/* Pushes the palette into the ImGui style only when it actually changes. */
void Ui::applyThemeIfChanged()
{
    if (m_themeIdx != m_appliedThemeIdx) {
        applyThemePalette(themeAt(m_themeIdx));
        m_appliedThemeIdx = m_themeIdx;
    }
}

void Ui::ensureProcLoaded()
{
    if (!m_procLoaded) {
        m_procMgr.refresh();
        m_procLastRefreshMs = GetTickCount64();
        m_procLoaded = true;
    }
}

void Ui::ensureSvcLoaded()
{
    if (!m_svcLoaded) {
        m_svcMgr.refresh();
        m_svcLoaded = true;
    }
}

void Ui::ensureTasksLoaded()
{
    if (!m_taskLoaded) {
        m_taskMgr.refresh();
        m_taskLoaded = true;
    }
}

/* Marks processes and services for boost according to the current intensity.
 * Only Safe items are ever auto-selected - never unknown/Caution ones, which is
 * what previously froze the desktop - and never the foreground app.
 *   Light      - curated safe apps only.
 *   Balanced   - all Safe apps (curated + normal windowed apps).
 *   Aggressive - all Safe apps + Safe services. */
void Ui::autoSelect()
{
    ensureProcLoaded();
    ensureSvcLoaded();

    const bool allSafeApps = (m_intensity != Intensity::Light);
    const bool withServices = (m_intensity == Intensity::Aggressive);
    const unsigned long fg   = gamedetect::foregroundPid();

    for (ProcInfo& p : m_procMgr.list()) {
        bool pick = (p.klass == ProcClass::Safe) && (allSafeApps || p.knownSafe);
        if (p.pid == fg) pick = false;   /* never the app in front (the game) */
        p.selected = pick;
    }

    for (SvcInfo& s : m_svcMgr.list())
        s.selected = withServices && ServiceManager::isRunning(s.state) &&
                     s.klass == SvcClass::Safe;

    /* Scheduled tasks join at Aggressive, and only the curated-safe ones. They
     * are deferred maintenance rather than anything the session needs, but the
     * list is only loaded once the user has looked at the tab - auto-select
     * should not pay for a COM enumeration on every intensity change. */
    if (m_taskLoaded) {
        for (TaskInfo& t : m_taskMgr.list())
            t.selected = withServices && t.enabled && t.klass == TaskClass::Safe;
    }
}

/* Top-level per-frame UI: one full-viewport window split into nav + content. */
void Ui::draw(const Monitor& mon)
{
    lazyStart();
    setTheme(&themeAt(m_themeIdx));   /* every helper below reads the active palette */
    applyThemeIfChanged();
    pollGameDetection(mon);

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);

    constexpr ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove     | ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar;

    ImGui::Begin("##root", nullptr, flags);

    /* Left navigation rail. */
    ImGui::BeginChild("##nav", ImVec2(190, 0), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    drawNav();
    ImGui::EndChild();

    ImGui::SameLine();

    /* Right column: a persistent boost bar above the active tab's content. */
    ImGui::BeginChild("##right", ImVec2(0, 0), false);

    drawBoostBar();

    /* Fade the content in when the tab changes (small animation). */
    const float dt = ImGui::GetIO().DeltaTime;
    if (m_tab != m_shownTab) { m_tabFade = 0.f; m_shownTab = m_tab; }
    m_tabFade = ease(m_tabFade, 1.f, dt, 16.f);

    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * m_tabFade);
    ImGui::BeginChild("##content", ImVec2(0, 0), true);
    drawBanners();
    switch (m_tab) {
    case Tab_Dashboard: drawDashboard(mon); break;
    case Tab_Game:      drawGame(); break;
    case Tab_Processes: drawProcesses(); break;
    case Tab_Services:  drawServices(); break;
    case Tab_Tasks:     drawTasks(); break;
    case Tab_Tweaks:    drawTweaks(); break;
    case Tab_Profiles:  drawProfiles(); break;
    case Tab_Settings:  drawSettings(); break;
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();

    ImGui::EndChild();

    drawOnboarding();
    ImGui::End();
}

/* Draws the dismissable notices above the active tab. Both are things the user
 * needs told once rather than warnings to live with, so each has an X. */
void Ui::drawBanners()
{
    const Theme& t = *g_t;

    /* What startup recovery undid after an unclean exit last time. */
    if (m_recovery.any() && !m_recoveryDismissed) {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, themeAlpha(t.warn, 0.14f));
        ImGui::BeginChild("##recoverbanner", ImVec2(0, 0),
                          ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
        ImGui::TextColored(t.warn, "Recovered from an unclean shutdown");
        wrappedColored(t.text,
            "The last session ended without restoring. %d app(s), %d service(s) and "
            "%d scheduled task(s) were put back the way they were.",
            m_recovery.procs, m_recovery.svcs, m_recovery.tasks);
        if (m_recovery.failed > 0)
            wrappedColored(t.bad, "%d item(s) could not be restored - see the action log in Settings.",
                           m_recovery.failed);
        if (ImGui::Button("Dismiss##recover")) m_recoveryDismissed = true;
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::Spacing();
    }

    /* Anything the last boost could not do. Reporting a smaller number without
     * saying why is how a tool loses the user's trust. */
    const std::vector<BoostFailure>& fails = m_boost.failures();
    if (!fails.empty()) {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, themeAlpha(t.bad, 0.14f));
        ImGui::BeginChild("##failbanner", ImVec2(0, 0),
                          ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
        ImGui::TextColored(t.bad, "%d item(s) could not be changed", (int)fails.size());

        /* List a few by name; the rest are in the log. */
        int shown = 0;
        for (const BoostFailure& f : fails) {
            if (shown++ >= 4) break;
            wrappedColored(t.text, "%s (%s): %s",
                           f.target.c_str(), f.kind.c_str(), f.reason.c_str());
        }
        if ((int)fails.size() > shown)
            wrappedColored(t.muted, "...and %d more, in the action log.",
                           (int)fails.size() - shown);

        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::Spacing();
    }
} /* drawBanners */

/* The first-run introduction. Three short steps: what a boost does, what it
 * will never touch, and how hard to push. It runs once - the safety story is
 * the app's whole differentiator and it is otherwise invisible until someone
 * happens to hover a tooltip. */
void Ui::drawOnboarding()
{
    const Theme& t = *g_t;

    if (m_onboarded) return;

    ImGui::OpenPopup("Welcome");

    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(520, 0), ImGuiCond_Appearing);

    if (!ImGui::BeginPopupModal("Welcome", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;

    ImGui::SetWindowFontScale(1.25f);
    ImGui::TextColored(t.accent, "Performance Booster");
    ImGui::SetWindowFontScale(1.f);
    ImGui::TextColored(t.muted, "Step %d of 3", m_onboardStep + 1);
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    if (m_onboardStep == 0) {
        ImGui::Text("What a boost does");
        ImGui::Spacing();
        wrappedColored(t.muted,
            "Boosting suspends background apps, stops background services and defers "
            "scheduled maintenance, so the game gets the CPU, memory and disk instead. "
            "Nothing is uninstalled or deleted.");
        ImGui::Spacing();
        wrappedColored(t.good,
            "Every change is reversed when you unboost, when the game exits, or when "
            "this app closes - even if it closes unexpectedly.");
    } else if (m_onboardStep == 1) {
        ImGui::Text("What it will never touch");
        ImGui::Spacing();
        wrappedColored(t.muted,
            "Windows itself, the desktop and shell, input, audio, GPU drivers and "
            "anti-cheat are all classified critical and are never suspended or stopped. "
            "So are your launchers, chat apps and the game in front of you.");
        ImGui::Spacing();
        wrappedColored(t.muted,
            "Anything the app does not positively recognise is left alone rather than "
            "guessed at. Every tab shows you exactly what is selected before you boost.");
    } else {
        ImGui::Text("How hard to push");
        ImGui::Spacing();
        wrappedColored(t.muted,
            "Light   -  a short, curated list of known-safe background apps.\n"
            "Balanced -  every ordinary app window you have open.\n"
            "Aggressive -  those, plus safe background services and deferred maintenance.");
        ImGui::Spacing();
        wrappedColored(t.muted, "You can change this any time, and override any individual item.");
        ImGui::Spacing();

        int cur = (int)m_intensity;
        if (segmented(kLevels, 3, &cur, 150.f)) {
            m_intensity = (Intensity)cur;
            m_store.setDefaultIntensity(m_intensity);
        }
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::BeginDisabled(m_onboardStep == 0);
    if (ImGui::Button("Back", ImVec2(110, 0))) --m_onboardStep;
    ImGui::EndDisabled();
    ImGui::SameLine();

    if (m_onboardStep < 2) {
        if (accentButton("Next", ImVec2(110, 0))) ++m_onboardStep;
    } else {
        if (accentButton("Get started", ImVec2(140, 0))) {
            m_onboarded = true;
            m_store.setOnboarded(true);
            m_store.save();
            ImGui::CloseCurrentPopup();
        }
    }

    ImGui::SameLine(ImGui::GetWindowWidth() - 110.f - ImGui::GetStyle().WindowPadding.x);
    if (ImGui::Button("Skip", ImVec2(110, 0))) {
        m_onboarded = true;
        m_store.setOnboarded(true);
        m_store.save();
        ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();
} /* drawOnboarding */

/* Draws the persistent boost bar: status, the intensity dial (picking a level
 * auto-selects its targets), Trim memory, and the combined Boost button -
 * "Boost" confirms and applies, "Boost Active" restores. */
void Ui::drawBoostBar()
{
    const Theme& t  = *g_t;
    const float  dt = ImGui::GetIO().DeltaTime;
    ImGui::BeginChild("##boostbar", ImVec2(0, 74), true, ImGuiWindowFlags_NoScrollbar);

    if (m_pendingBoostConfirm) {
        ImGui::OpenPopup("Confirm boost");
        m_pendingBoostConfirm = false;
    }

    const bool boosted  = m_boost.active();
    const int  selProcs = m_procMgr.selectedCount();
    const int  selSvcs  = m_svcMgr.selectedCount();
    const int  selTasks = m_taskLoaded ? m_taskMgr.selectedCount() : 0;
    const int  selected = selProcs + selSvcs + selTasks;

    ImGui::AlignTextToFramePadding();
    if (boosted) {
        float pulse = 0.5f + 0.5f * sinf((float)ImGui::GetTime() * 3.f);
        ImVec4 dot = t.good; dot.w = 0.55f + 0.45f * pulse;
        ImGui::TextColored(dot, "\xe2\x97\x8f");
        ImGui::SameLine();
        ImGui::TextColored(t.good, "Boosted");
        ImGui::SameLine();
        if (m_boost.disabledTaskCount() > 0)
            ImGui::TextColored(t.muted, "  %d app%s, %d service%s, %d task%s  -  ~%llu MB freed",
                               m_boost.suspendedCount(), m_boost.suspendedCount() == 1 ? "" : "s",
                               m_boost.stoppedServiceCount(), m_boost.stoppedServiceCount() == 1 ? "" : "s",
                               m_boost.disabledTaskCount(), m_boost.disabledTaskCount() == 1 ? "" : "s",
                               m_boost.suspendedMemoryMB());
        else
            ImGui::TextColored(t.muted, "  %d app%s, %d service%s  -  ~%llu MB freed",
                               m_boost.suspendedCount(), m_boost.suspendedCount() == 1 ? "" : "s",
                               m_boost.stoppedServiceCount(), m_boost.stoppedServiceCount() == 1 ? "" : "s",
                               m_boost.suspendedMemoryMB());
    } else {
        ImGui::TextColored(t.muted, "Idle");
        ImGui::SameLine();
        if (selTasks > 0)
            ImGui::TextColored(t.muted, "  %d app%s + %d service%s + %d task%s selected",
                               selProcs, selProcs == 1 ? "" : "s",
                               selSvcs,  selSvcs  == 1 ? "" : "s",
                               selTasks, selTasks == 1 ? "" : "s");
        else
            ImGui::TextColored(t.muted, "  %d app%s + %d service%s selected",
                               selProcs, selProcs == 1 ? "" : "s",
                               selSvcs,  selSvcs  == 1 ? "" : "s");
    }

    /* Right-aligned group: [intensity dial] [Trim memory] [Boost]. */
    const float segW  = 110.f, bw = 136.f, gap = 8.f;
    const float trimW = trimButtonWidth();
    const float rightW = 3 * segW + 4 + gap + trimW + gap + bw;
    ImGui::SameLine(ImGui::GetWindowWidth() - rightW - ImGui::GetStyle().WindowPadding.x);

    int cur = (int)m_intensity;
    if (segmented(kLevels, 3, &cur, segW)) {
        m_intensity = (Intensity)cur;
        m_store.setDefaultIntensity(m_intensity);
        m_store.save();
        autoSelect();   /* picking a level selects its targets */
    }

    ImGui::SameLine(0.f, gap);
    trimButton(&m_trimFlash, dt, trimW);

    /* Combined Boost / Boost Active button. */
    ImGui::SameLine(0.f, gap);
    if (boosted) {
        if (filledButton("Boost Active", t.good, ImVec2(bw, 0)))
            m_boost.restore();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Click to restore everything");
    } else {
        if (accentButton("Boost", ImVec2(bw, 0))) {
            if (selected == 0) autoSelect(); /* one-click path */
            m_pendingBoostConfirm = true;
        }
    }

    /* Confirmation modal (shared by the boost bar and the dashboard hero). */
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Confirm boost", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (selProcs > 0) ImGui::Text("Suspend %d app%s.", selProcs, selProcs == 1 ? "" : "s");
        if (selSvcs  > 0) ImGui::Text("Stop %d service%s.", selSvcs, selSvcs == 1 ? "" : "s");
        if (selTasks > 0) ImGui::Text("Defer %d scheduled task%s.", selTasks, selTasks == 1 ? "" : "s");
        if (selected == 0) ImGui::TextColored(t.muted, "Nothing selected.");
        ImGui::TextColored(t.muted, "Undone on Restore, or when the app closes.");
        ImGui::Spacing();
        ImGui::BeginDisabled(selected == 0);
        if (accentButton("Boost", ImVec2(120, 0))) {
            startBoost();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0)))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    ImGui::EndChild();
}

/* Draws the navigation rail with the tab selector. */
void Ui::drawNav()
{
    ImGui::SetWindowFontScale(1.3f);
    ImGui::TextColored(g_t->accent, "Booster");
    ImGui::SetWindowFontScale(1.f);
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    for (int i = 0; i < Tab_Count; ++i) {
        if (ImGui::Selectable(kTabs[i], m_tab == i, 0, ImVec2(0, 32)))
            m_tab = i;

        /* Live dot on the right of the Game entry, only while one is active. */
        if (i == Tab_Game && !m_activeGame.empty()) {
            ImVec2 mn = ImGui::GetItemRectMin();
            ImVec2 mx = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddCircleFilled(
                ImVec2(mx.x - 12.f, (mn.y + mx.y) * 0.5f), 4.f,
                ImGui::GetColorU32(g_t->good));
        }
    }

    /* Version pinned to the bottom of the rail. */
    float y = ImGui::GetWindowHeight() - ImGui::GetTextLineHeight()
            - ImGui::GetStyle().WindowPadding.y;
    if (y > ImGui::GetCursorPosY())
        ImGui::SetCursorPosY(y);
    ImGui::TextColored(g_t->muted, "%s", kVersion);
}







/* Applies a saved profile: adopt its intensity, select the matching processes
 * (never the trigger game itself) and services, apply its persistent tweaks,
 * and optionally boost immediately (used by game auto-detection). */
void Ui::applyProfile(Profile& p, bool autoBoost)
{
    m_intensity = p.intensity;
    ensureProcLoaded();
    ensureSvcLoaded();

    std::string game = lower(p.gameExe);
    for (ProcInfo& pr : m_procMgr.list())
        pr.selected = contains(p.procNames, lower(pr.name)) &&
                      (game.empty() || lower(pr.name) != game);
    for (SvcInfo& sv : m_svcMgr.list())
        sv.selected = contains(p.svcNames, sv.name) && ServiceManager::isRunning(sv.state);

    if (!m_tweaksLoaded) { m_tweaks.refresh(); m_tweaksLoaded = true; }
    for (const std::string& k : p.tweakKeys) m_tweaks.apply(k);

    if (autoBoost)
        startBoost();
}

/* True if this exe (lower-case) is on the user's "ignore this game" list. */
bool Ui::isGameIgnored(const std::string& exeLower) const
{
    for (const std::string& g : m_store.ignoredGames())
        if (g == exeLower) return true;
    return false;
}

/* Adds the currently-detected game to the ignore list, restores any boost
 * auto-detect applied for it, and clears detection state immediately - the
 * Game tab falls back to its placeholder on the next frame. */
void Ui::ignoreCurrentGame()
{
    if (m_activeGame.empty()) return;
    if (!isGameIgnored(m_activeGame)) {
        m_store.ignoredGames().push_back(m_activeGame);
        m_store.save();
    }
    if (m_gameBoosted) m_boost.restore();
    m_gameBoosted = false;
    m_gamePid     = 0;
    m_activeGame.clear();
}

/* Watches for the running game so the Game tab can appear, in priority order:
 * a named profile's trigger game (exact, and with auto-detect enabled also
 * auto-boosts), then - when nothing matches - name-free heuristic detection
 * (fullscreen presentation or Steam's running-game signal; never auto-boosts,
 * since there's no profile telling us what's safe to suspend for it). Ignored
 * exe names are skipped by both paths. Polls at most every couple of seconds. */
void Ui::pollGameDetection(const Monitor& mon)
{
    unsigned long long now = GetTickCount64();
    if (m_watchLastMs != 0 && now - m_watchLastMs < 2000) return;
    m_watchLastMs = now;

    std::unordered_set<std::string> running = ProcessManager::runningNames();

    /* A game is active: wait for it to exit, then undo its boost. */
    if (!m_activeGame.empty()) {
        if (running.find(m_activeGame) == running.end()) {
            if (m_gameBoosted) m_boost.restore();
            m_gameBoosted = false;
            m_gamePid     = 0;
            m_activeGame.clear();
        } else if (m_gamePid == 0) {
            m_gamePid = ProcessManager::pidOf(m_activeGame);
        }
        return;
    }

    /* No active game: pick up the first profile whose trigger game is running. */
    for (Profile& p : m_store.profiles()) {
        if (p.gameExe.empty()) continue;
        std::string exe = lower(p.gameExe);
        if (isGameIgnored(exe) || !running.count(exe)) continue;

        m_activeGame  = exe;
        m_gamePid     = ProcessManager::pidOf(m_activeGame);
        m_gameInfoMs  = 0; /* refresh the Game-tab cache immediately */

        /* The launch key only affects new launches - if this game has it but
         * was already running without it, bump the live process too. */
        if (m_gamePid && gameIfeoHighPriority(m_activeGame))
            gameSetLivePriorityHigh(m_gamePid);

        if (m_autoDetect) {
            applyProfile(p, true);
            m_gameBoosted = true;
        }
        return;
    }

    /* No profile matched: fall back to heuristic detection. Never auto-boosts. */
    std::string heuristic = gamedetect::foregroundGame(mon);
    if (!heuristic.empty() && !isGameIgnored(heuristic)) {
        m_activeGame = heuristic;
        m_gamePid    = ProcessManager::pidOf(heuristic);
        m_gameInfoMs = 0;
    }
}


