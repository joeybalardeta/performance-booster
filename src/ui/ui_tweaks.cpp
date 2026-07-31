/* Performance Booster - the Tweaks tab.
 * Split out of ui.cpp; shared drawing helpers live in ui_common.h.
 */
#include "ui/ui.h"
#include "ui/ui_common.h"
#include "imgui.h"
#include <cstdio>
#include <cstring>
#include <cmath>

using namespace uic;

/* Draws the Tweaks tab: each tracked setting with its current value and, for
 * the ones the app can change, an individual Apply / Revert button. */
void Ui::drawTweaks()
{
    const Theme& t = *g_t;
    if (!m_tweaksLoaded) {
        m_tweaks.refresh();
        m_tweaksLoaded = true;
    }

    const std::vector<TweakItem>& items = m_tweaks.items();

    ImGui::SetWindowFontScale(1.35f);
    ImGui::Text("Tweaks");
    ImGui::SetWindowFontScale(1.f);
    ImGui::SameLine();
    ImGui::TextColored(t.muted, "   %d of %d optimized, %d applied by Booster",
                       m_tweaks.optimalCount(), (int)items.size(), m_tweaks.appliedCount());
    ImGui::Spacing();

    if (ImGui::Button("Refresh")) m_tweaks.refresh();
    ImGui::SameLine();
    ImGui::TextColored(t.muted, "applied individually and stay applied until reverted (not tied to Boost)");
    ImGui::Spacing();

    std::string doApply, doRevert;

    constexpr ImGuiTableFlags tflags =
        ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp;

    if (ImGui::BeginTable("##tweaktable", 5, tflags)) {
        ImGui::TableSetupColumn("Setting",  ImGuiTableColumnFlags_WidthFixed, 210.f);
        ImGui::TableSetupColumn("Current",  ImGuiTableColumnFlags_WidthFixed, 150.f);
        ImGui::TableSetupColumn("Status",   ImGuiTableColumnFlags_WidthFixed, 110.f);
        ImGui::TableSetupColumn("Action",   ImGuiTableColumnFlags_WidthFixed, 110.f);
        ImGui::TableSetupColumn("What applying does", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();

        for (const TweakItem& it : items) {
            ImGui::TableNextRow();
            ImGui::PushID(it.key.c_str());

            ImGui::TableSetColumnIndex(0);
            columnWrapped(it.label.c_str());

            ImGui::TableSetColumnIndex(1);
            ImGui::TextColored(it.optimal ? t.good : t.warn, "%s", it.value.c_str());

            ImGui::TableSetColumnIndex(2);
            if (it.appliedByApp) ImGui::TextColored(t.accent, "applied");
            else if (it.optimal) ImGui::TextColored(t.good,   "optimized");
            else                 ImGui::TextColored(t.warn,   "can improve");

            ImGui::TableSetColumnIndex(3);
            const ImVec2 btn(96, 0);
            if (!it.applyable) {
                ImGui::TextColored(t.muted, "info only");
            } else if (it.appliedByApp) {
                if (ImGui::Button("Revert", btn)) doRevert = it.key;
            } else if (!it.optimal) {
                if (accentButton("Apply", btn)) doApply = it.key;
            } else {
                ImGui::TextColored(t.muted, "optimal");
            }

            ImGui::TableSetColumnIndex(4);
            columnWrapped(it.hint.c_str(), &t.muted);

            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    if (!doApply.empty())  m_tweaks.apply(doApply);
    if (!doRevert.empty()) m_tweaks.revert(doRevert);
}
