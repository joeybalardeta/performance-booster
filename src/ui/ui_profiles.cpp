/* Performance Booster - the Profiles tab.
 * Split out of ui.cpp; shared drawing helpers live in ui_common.h.
 */
#include "ui/ui.h"
#include "ui/ui_common.h"
#include "imgui.h"
#include <cstdio>
#include <cstring>
#include <cmath>

using namespace uic;

/* Draws the Profiles tab: save the current selection + applied tweaks as a
 * named profile, and apply or delete saved ones. */
void Ui::drawProfiles()
{
    const Theme& t = *g_t;

    ImGui::SetWindowFontScale(1.35f);
    ImGui::Text("Profiles");
    ImGui::SetWindowFontScale(1.f);
    ImGui::SameLine();
    ImGui::TextColored(t.muted, "   saved boost setups, matched by name");
    ImGui::Spacing();

    ImGui::SetNextItemWidth(220);
    ImGui::InputTextWithHint("##pname", "new profile name", m_newProfileName, sizeof(m_newProfileName));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(200);
    ImGui::InputTextWithHint("##pgame", "game .exe (optional)", m_newProfileGame, sizeof(m_newProfileGame));
    ImGui::SameLine();
    bool canSave = m_newProfileName[0] != '\0';
    ImGui::BeginDisabled(!canSave);
    if (ImGui::Button("Save current")) {
        Profile p;
        p.name      = m_newProfileName;
        p.intensity = m_intensity;
        p.gameExe   = lower(m_newProfileGame);
        for (const ProcInfo& pr : m_procMgr.list())
            if (pr.selected) p.procNames.push_back(lower(pr.name));
        for (const SvcInfo& sv : m_svcMgr.list())
            if (sv.selected) p.svcNames.push_back(sv.name);
        for (const TweakItem& it : m_tweaks.items())
            if (it.appliedByApp) p.tweakKeys.push_back(it.key);
        m_store.profiles().push_back(std::move(p));
        m_store.save();
        m_newProfileName[0] = '\0';
        m_newProfileGame[0] = '\0';
    }
    ImGui::EndDisabled();
    ImGui::Spacing();
    wrappedColored(t.muted, "Captures the current selection, intensity, and applied tweaks. Set a game .exe to auto-apply on launch (needs auto-detection on in Settings).");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    std::vector<Profile>& profs = m_store.profiles();
    if (profs.empty()) {
        ImGui::TextColored(t.muted, "No profiles yet. Select items, then Save current above.");
        return;
    }

    int deleteIdx = -1;
    for (int i = 0; i < (int)profs.size(); ++i) {
        Profile& p = profs[i];
        bool active = m_gameBoosted && !m_activeGame.empty() && m_activeGame == lower(p.gameExe);
        ImGui::PushID(i);
        ImGui::BeginChild("##prof", ImVec2(0, 82), true);

        ImGui::TextUnformatted(p.name.c_str());
        if (active) {
            ImGui::SameLine();
            ImGui::TextColored(g_t->good, "  boosted (game running)");
        }
        wrappedColored(t.muted, "%s  -  %d app%s, %d service%s, %d tweak%s%s%s",
                           intensityName(p.intensity),
                           (int)p.procNames.size(), p.procNames.size() == 1 ? "" : "s",
                           (int)p.svcNames.size(),  p.svcNames.size()  == 1 ? "" : "s",
                           (int)p.tweakKeys.size(), p.tweakKeys.size() == 1 ? "" : "s",
                           p.gameExe.empty() ? "" : "   game: ", p.gameExe.c_str());

        if (accentButton("Apply", ImVec2(100, 0))) {
            applyProfile(p, false);
            m_tab = Tab_Dashboard; /* selection ready to Boost */
        }
        ImGui::SameLine();
        if (ImGui::Button("Delete", ImVec2(100, 0))) deleteIdx = i;

        ImGui::EndChild();
        ImGui::PopID();
    }

    if (deleteIdx >= 0) {
        profs.erase(profs.begin() + deleteIdx);
        m_store.save();
    }
}
