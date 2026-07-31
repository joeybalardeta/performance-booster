/* Performance Booster - the Settings tab.
 * Split out of ui.cpp; shared drawing helpers live in ui_common.h.
 */
#include "ui/ui.h"
#include "ui/ui_common.h"
#include "imgui.h"
#include "util/action_log.h"
#include <cstdio>
#include <cstring>
#include <cmath>

using namespace uic;

/* Draws the Settings tab: appearance (theme), dashboard update rate, default
 * intensity, active-boost controls, and the config path. */
void Ui::drawSettings()
{
    const Theme& t = *g_t;

    ImGui::SetWindowFontScale(1.35f);
    ImGui::Text("Settings");
    ImGui::SetWindowFontScale(1.f);
    ImGui::Spacing();

    /* Appearance: theme picker with palette swatches. */
    ImGui::TextColored(t.muted, "Color theme");
    ImGui::Spacing();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (int i = 0; i < themeCount(); ++i) {
        const Theme& th = themeAt(i);
        ImGui::PushID(i);

        ImVec2 p    = ImGui::GetCursorScreenPos();
        float  avail = ImGui::GetContentRegionAvail().x;
        float  rowH = 36.f;
        bool   clicked = ImGui::InvisibleButton("row", ImVec2(avail, rowH));
        bool   hovered = ImGui::IsItemHovered();
        bool   sel     = (i == m_themeIdx);

        /* Row background + selection outline. */
        ImU32 rowBg = ImGui::GetColorU32(sel ? themeAlpha(t.accent, 0.18f)
                                             : (hovered ? themeMix(t.panel, t.text, 0.06f) : t.panel));
        dl->AddRectFilled(p, ImVec2(p.x + avail, p.y + rowH), rowBg, 6.f);
        if (sel)
            dl->AddRect(p, ImVec2(p.x + avail, p.y + rowH), ImGui::GetColorU32(t.accent), 6.f, 0, 1.5f);

        /* Eight palette swatches. */
        const ImVec4 sw[8] = { th.bg, th.panel, th.text, th.muted, th.accent, th.good, th.warn, th.bad };
        float sx = p.x + 12.f, sy = p.y + rowH * 0.5f - 9.f, ss = 18.f;
        for (int k = 0; k < 8; ++k) {
            ImVec2 a(sx + k * (ss + 3.f), sy);
            dl->AddRectFilled(a, ImVec2(a.x + ss, a.y + ss), ImGui::GetColorU32(sw[k]), 3.f);
            dl->AddRect(a, ImVec2(a.x + ss, a.y + ss), ImGui::GetColorU32(themeMix(t.panel, t.text, 0.2f)), 3.f);
        }

        /* Name to the right of the swatches. */
        float tx = sx + 8 * (ss + 3.f) + 14.f;
        ImVec2 nm = ImGui::CalcTextSize(th.name);
        dl->AddText(ImVec2(tx, p.y + rowH * 0.5f - nm.y * 0.5f), ImGui::GetColorU32(t.text), th.name);

        if (clicked) {
            m_themeIdx = i;
            m_store.setThemeIndex(i);
            m_store.save();
        }
        ImGui::PopID();
        ImGui::Dummy(ImVec2(0, 4));
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    /* Dashboard update rate. */
    ImGui::TextColored(t.muted, "Dashboard update rate");
    ImGui::TextColored(t.muted, "Lower = less background CPU.");
    ImGui::Spacing();
    const unsigned rates[]     = { 2000, 1000, 500, 250 };
    const char* const rlabels[] = { "Low (2s)", "Medium (1s)", "High (0.5s)", "Fast (0.25s)" };
    int ri = 1;
    for (int i = 0; i < 4; ++i) if (rates[i] == m_updateRateMs) ri = i;
    if (segmented(rlabels, 4, &ri, 130.f)) {
        m_updateRateMs = rates[ri];
        m_store.setUpdateRateMs(m_updateRateMs);
        m_store.save();
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    /* Default intensity. */
    ImGui::TextColored(t.muted, "Default intensity");
    ImGui::TextColored(t.muted, "Used when the app starts and for one-click boosts.");
    ImGui::Spacing();
    int cur = (int)m_intensity;
    if (segmented(kLevels, 3, &cur, 118.f)) {
        m_intensity = (Intensity)cur;
        m_store.setDefaultIntensity(m_intensity);
        m_store.save();
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    /* Game auto-detection. */
    ImGui::TextColored(t.muted, "Game auto-detection");
    if (ImGui::Checkbox("Auto-boost when a game launches", &m_autoDetect)) {
        m_store.setAutoDetect(m_autoDetect);
        m_store.save();
    }
    wrappedColored(t.muted,
        "Watches for a profile's game .exe. On launch it applies that profile and boosts; on exit it restores.");
    if (!m_activeGame.empty()) {
        if (m_gameBoosted)
            ImGui::TextColored(t.good, "Active: boosted for %s", m_activeGame.c_str());
        else
            ImGui::TextColored(t.muted, "Detected: %s is running (see the Game tab)", m_activeGame.c_str());
    }
    ImGui::Spacing();

    /* Ignored games: exe names "Ignore this game" (on the Game tab) has
     * excluded from detection - both named-profile and heuristic. */
    std::vector<std::string>& ignored = m_store.ignoredGames();
    ImGui::TextColored(t.muted, "Ignored games");
    if (ignored.empty()) {
        ImGui::TextColored(t.muted, "None - use \"Ignore this game\" on the Game tab.");
    } else {
        int         removeIdx = -1;
        const float unignoreW = 110.f;
        const float gap       = 12.f;
        for (int i = 0; i < (int)ignored.size(); ++i) {
            ImGui::PushID(i);
            ImGui::AlignTextToFramePadding();
            ImGui::PushTextWrapPos(ImGui::GetWindowWidth() - unignoreW - gap - ImGui::GetStyle().WindowPadding.x);
            ImGui::TextUnformatted(ignored[i].c_str());
            ImGui::PopTextWrapPos();
            ImGui::SameLine(ImGui::GetWindowWidth() - unignoreW - ImGui::GetStyle().WindowPadding.x);
            if (ImGui::Button("Un-ignore", ImVec2(unignoreW, 0))) removeIdx = i;
            ImGui::PopID();
        }
        if (removeIdx >= 0) {
            ignored.erase(ignored.begin() + removeIdx);
            m_store.save();
        }
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    /* Active boost + auto-restore reminder. */
    ImGui::TextColored(t.muted, "Active boost");
    if (m_boost.active()) {
        ImGui::Text("%d app%s suspended, %d service%s stopped, %d task%s deferred.",
                    m_boost.suspendedCount(), m_boost.suspendedCount() == 1 ? "" : "s",
                    m_boost.stoppedServiceCount(), m_boost.stoppedServiceCount() == 1 ? "" : "s",
                    m_boost.disabledTaskCount(), m_boost.disabledTaskCount() == 1 ? "" : "s");
        if (ImGui::Button("Restore all now")) m_boost.restore();
    } else {
        ImGui::TextColored(t.muted, "Nothing suspended, stopped or deferred.");
    }
    wrappedColored(t.muted, "Boost changes auto-restore when the app closes; tweaks are persistent.");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    /* Action log: every system change the app has made this session, with its
     * result. This is the receipt for a tool whose whole pitch is that its
     * changes are safe and reversible - and the first place to look when
     * something did not behave as expected. */
    const std::vector<actionlog::Entry>& log = actionlog::entries();
    int failures = actionlog::failureCount();

    ImGui::TextColored(t.muted, "Action log");
    ImGui::SameLine();
    if (failures > 0) ImGui::TextColored(t.bad, "  %d failed", failures);
    else              ImGui::TextColored(t.muted, "  %d entries", (int)log.size());

    if (log.empty()) {
        wrappedColored(t.muted, "Nothing changed yet this session.");
    } else {
        ImGui::SameLine(ImGui::GetWindowWidth() - 110.f - ImGui::GetStyle().WindowPadding.x);
        if (ImGui::Button("Clear##log", ImVec2(100, 0))) actionlog::clear();

        constexpr ImGuiTableFlags lflags =
            ImGuiTableFlags_ScrollY       | ImGuiTableFlags_RowBg |
            ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp;

        if (ImGui::BeginTable("##logtable", 4, lflags, ImVec2(0, 220.f))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Time",   ImGuiTableColumnFlags_WidthFixed, 74.f);
            ImGui::TableSetupColumn("Result", ImGuiTableColumnFlags_WidthFixed, 60.f);
            ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Detail", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableHeadersRow();

            /* Newest first - the interesting entry is almost always the last. */
            for (int i = (int)log.size() - 1; i >= 0; --i) {
                const actionlog::Entry& e = log[(size_t)i];
                ImGui::TableNextRow();
                ImGui::PushID(i);

                ImGui::TableSetColumnIndex(0);
                ImGui::TextColored(t.muted, "%s", e.time.c_str());

                ImGui::TableSetColumnIndex(1);
                ImGui::TextColored(e.ok ? t.good : t.bad, "%s", e.ok ? "ok" : "failed");

                ImGui::TableSetColumnIndex(2);
                ImGui::Text("%s %s", e.action.c_str(), e.target.c_str());

                ImGui::TableSetColumnIndex(3);
                if (!e.detail.empty()) columnWrapped(e.detail.c_str(), &t.muted);

                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        wrappedColored(t.muted, "Also written to %s", actionlog::filePath().c_str());
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextColored(t.muted, "Config file");
    wrappedColored(t.muted, "%s", ProfileStore::configPath().c_str());

    /* Let the intro be seen again - it explains the safety model, which is
     * worth being able to re-read rather than seeing exactly once. */
    ImGui::Spacing();
    if (ImGui::Button("Show the introduction again")) {
        m_onboarded   = false;
        m_onboardStep = 0;
        m_store.setOnboarded(false);
        m_store.save();
    }
}
