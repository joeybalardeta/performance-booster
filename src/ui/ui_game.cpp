/* Performance Booster - the Game tab.
 * Split out of ui.cpp; shared drawing helpers live in ui_common.h.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "ui/ui.h"
#include "ui/ui_common.h"
#include "imgui.h"
#include "boost/game_priority.h"
#include "boost/mem_control.h"
#include <cstdio>
#include <cstring>
#include <cmath>

using namespace uic;

/* Draws the Game tab: always present, showing a placeholder until a game is
 * detected (via a named profile or name-free heuristic - see
 * pollGameDetection), then live info plus per-game tweaks: high CPU priority
 * at every launch (registry) and for the current run (live process). */
void Ui::drawGame()
{
    const Theme& t = *g_t;

    ImGui::SetWindowFontScale(1.35f);
    ImGui::Text("Game");
    ImGui::SetWindowFontScale(1.f);

    if (m_activeGame.empty()) {
        ImGui::Spacing();
        ImGui::BeginChild("##gameempty", ImVec2(0, 0),
                          ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
        ImGui::TextColored(t.muted, "Open a game to see options!");
        ImGui::EndChild();
        return;
    }

    /* Refresh the cached game info about once a second. */
    unsigned long long now = GetTickCount64();
    if (m_gameInfoMs == 0 || now - m_gameInfoMs > 1000) {
        m_gameInfoMs = now;
        if (m_gamePid == 0) m_gamePid = ProcessManager::pidOf(m_activeGame);
        m_gameRamMB    = gameWorkingSetMB(m_gamePid);
        m_gamePrio     = gameLivePriorityText(m_gamePid);
        m_gameIfeoHigh = gameIfeoHighPriority(m_activeGame);
    }

    /* The profile that named this game (for the boost shortcut), if any -
     * heuristic-detected games have none. */
    Profile* prof = nullptr;
    for (Profile& p : m_store.profiles())
        if (lower(p.gameExe) == m_activeGame) { prof = &p; break; }

    char detectedBy[112];
    if (prof) snprintf(detectedBy, sizeof(detectedBy), "via profile - %s", prof->name.c_str());
    else      snprintf(detectedBy, sizeof(detectedBy), "detected automatically");

    ImGui::SameLine();
    ImGui::TextColored(t.muted, "   %s", detectedBy);

    /* Small, unobtrusive "ignore this game" option, right-aligned. */
    const float ignoreW = 130.f;
    ImGui::SameLine(ImGui::GetWindowWidth() - ignoreW - ImGui::GetStyle().WindowPadding.x);
    if (ImGui::Button("Ignore this game", ImVec2(ignoreW, 0)))
        ignoreCurrentGame();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Never detect %s again (see Settings to undo)", m_activeGame.c_str());
    ImGui::Spacing();

    /* ignoreCurrentGame() may have just cleared the active game (button was
     * clicked this frame) - bail before touching now-stale state below. */
    if (m_activeGame.empty()) return;

    /* Status card: what is running and how the booster is treating it. */
    ImGui::BeginChild("##gamestatus", ImVec2(0, 0),
                      ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
    ImGui::TextColored(t.good, "\xe2\x97\x8f");
    ImGui::SameLine();
    ImGui::Text("%s", m_activeGame.c_str());
    ImGui::SameLine();
    if (m_gamePid)
        ImGui::TextColored(t.muted, "  PID %lu  -  ~%llu MB  -  priority: %s",
                           m_gamePid, m_gameRamMB, m_gamePrio.c_str());
    else
        ImGui::TextColored(t.muted, "  process not found yet");
    ImGui::Spacing();

    if (m_gameBoosted)
        ImGui::TextColored(t.good, "Auto-boosted for this game - restores when it exits.");
    else if (m_boost.active())
        ImGui::TextColored(t.good, "Boost active (%d apps, %d services).",
                           m_boost.suspendedCount(), m_boost.stoppedServiceCount());
    else
        ImGui::TextColored(t.muted, "Not boosted.");
    ImGui::Spacing();

    if (!m_boost.active()) {
        if (accentButton("Boost for this game", ImVec2(200, 0))) {
            if (prof) applyProfile(*prof, false);
            else      autoSelect();
            m_pendingBoostConfirm = true;
        }
        ImGui::SameLine();
    }
    trimButton(&m_trimFlash, ImGui::GetIO().DeltaTime, trimButtonWidth());
    ImGui::EndChild();
    ImGui::Spacing();

    /* Per-game tweaks card: high CPU priority, at launch and right now. */
    ImGui::BeginChild("##gametweaks", ImVec2(0, 0),
                      ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
    ImGui::Text("High CPU priority");
    wrappedColored(t.muted,
        "Windows gives the game more CPU time than normal-priority background work.");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    /* At every launch: the persistent registry key (like the Tweaks tab). */
    ImGui::AlignTextToFramePadding();
    ImGui::Text("At every launch");
    ImGui::SameLine(220.f);
    ImGui::TextColored(m_gameIfeoHigh ? t.good : t.muted,
                       m_gameIfeoHigh ? "On" : "Off");
    ImGui::SameLine(300.f);
    if (m_gameIfeoHigh) {
        if (ImGui::Button("Remove##ifeo", ImVec2(120, 0))) {
            gameSetIfeoHighPriority(m_activeGame, false);
            m_gameInfoMs = 0;
        }
    } else {
        if (accentButton("Apply##ifeo", ImVec2(120, 0))) {
            if (gameSetIfeoHighPriority(m_activeGame, true) && m_gamePid)
                gameSetLivePriorityHigh(m_gamePid); /* cover the current run too */
            m_gameInfoMs = 0;
        }
    }
    wrappedColored(t.muted,
        "Registry launch key (HKLM, Image File Execution Options). Applies every time "
        "%s starts and stays until removed. Applying also bumps the current run.",
        m_activeGame.c_str());
    ImGui::Spacing();

    /* Right now: the live process (covers a game launched before the key). */
    ImGui::AlignTextToFramePadding();
    ImGui::Text("This run");
    ImGui::SameLine(220.f);
    ImGui::TextColored(m_gamePrio == "High" ? t.good : t.muted, "%s", m_gamePrio.c_str());
    ImGui::SameLine(300.f);
    ImGui::BeginDisabled(m_gamePid == 0 || m_gamePrio == "High");
    if (ImGui::Button("Set high now", ImVec2(120, 0))) {
        gameSetLivePriorityHigh(m_gamePid);
        m_gameInfoMs = 0;
    }
    ImGui::EndDisabled();
    wrappedColored(t.muted,
        "Raises the running process only - lasts until the game exits.");
    ImGui::EndChild();
}
