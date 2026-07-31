/* Performance Booster - the Dashboard tab.
 * Split out of ui.cpp; shared drawing helpers live in ui_common.h.
 */
#include "ui/ui.h"
#include "ui/ui_common.h"
#include "imgui.h"
#include "monitor/monitor.h"
#include <cstdio>
#include <cstring>
#include <cmath>

using namespace uic;

/* Draws the dashboard: four hardware cards (CPU, GPU, RAM, Storage), each a
 * gauge with its identity beneath - sized from font metrics so nothing needs
 * a scrollbar. Boost controls live in the persistent bar above. */
void Ui::drawDashboard(const Monitor& mon)
{
    const Theme& t = *g_t;
    const Monitor::Snapshot& s = mon.current();
    const float dt = ImGui::GetIO().DeltaTime;

    ImGui::SetWindowFontScale(1.35f);
    ImGui::Text("Dashboard");
    ImGui::SetWindowFontScale(1.f);
    ImGui::SameLine();
    ImGui::TextColored(t.muted, "   live system telemetry");
    ImGui::Spacing();

    /* Ease the gauge values for smooth motion. */
    m_dispCpu  = ease(m_dispCpu,  s.cpuPct,  dt);
    m_dispRam  = ease(m_dispRam,  s.ramPct,  dt);
    m_dispGpu  = ease(m_dispGpu,  s.gpuOk ? s.gpuPct : 0.f, dt);
    m_dispDisk = ease(m_dispDisk, s.diskPct, dt);
    m_dispVram = ease(m_dispVram, s.gpuOk ? s.vramPct : 0.f, dt);

    /* Four hardware cards side by side: CPU, GPU (VRAM folded in), RAM and
     * Storage. The card height comes from real font metrics (gauge + title +
     * up to four detail rows), so no font size can make them scroll. */
    const ImGuiStyle& st     = ImGui::GetStyle();
    const float       availW = ImGui::GetContentRegionAvail().x;
    const float       cardW  = (availW - 3.f * st.ItemSpacing.x) / 4.f;
    float             dia    = cardW - 84.f;
    if (dia > 128.f) dia = 128.f;
    if (dia < 96.f)  dia = 96.f;
    const float lineH  = ImGui::GetTextLineHeight();
    const float sparkH = 26.f;
    const float cardH  = st.WindowPadding.y * 2.f + dia + st.ItemSpacing.y +
                         4.f * (lineH + 4.f) + 6.f + sparkH + st.ItemSpacing.y;
    /* Detail-line text, built once per frame. */
    char cpu2[32], gpu2[48], ramName[112], ram1[48], sto2[64];
    snprintf(cpu2, sizeof(cpu2), "%.2f GHz", s.cpuGhz);
    snprintf(gpu2, sizeof(gpu2), "VRAM: %.1fGB / %.1fGB",
             s.vramUsedMB / 1024.0, s.vramTotalMB / 1024.0);
    if (s.ramSpeedMhz)
        snprintf(ramName, sizeof(ramName), "%s  -  %u MHz",
                 s.ramName[0] ? s.ramName : "RAM", s.ramSpeedMhz);
    else
        snprintf(ramName, sizeof(ramName), "%s  -  -- MHz", s.ramName[0] ? s.ramName : "RAM");
    snprintf(ram1, sizeof(ram1), "%.1f / %.1f GB used",
             s.ramUsedMB / 1024.0, s.ramTotalMB / 1024.0);
    snprintf(sto2, sizeof(sto2), "%llu / %llu GB used",
             s.diskUsedGB, s.diskTotalGB);

    /* GPU model without the redundant vendor prefix. */
    const char* gpuName = s.gpuName;
    if (strncmp(gpuName, "NVIDIA ", 7) == 0) gpuName += 7;

    struct Line { const char* text; const ImVec4* color; };
    struct Card {
        const char*   id;
        const char*   title;
        float         pct;
        const History* hist;   /* recent history, or null when none is kept */
        Line          lines[2];
    };
    const Card cards[4] = {
        { "##cardcpu", "CPU", m_dispCpu, &mon.cpuHistory(),
          { { s.cpuName[0] ? s.cpuName : "unknown CPU", &t.muted },
            { cpu2, &t.muted } } },
        { "##cardgpu", "GPU", m_dispGpu, &mon.gpuHistory(),
          { { s.gpuOk ? gpuName : "No NVIDIA GPU (NVML)", &t.muted },
            { s.gpuOk ? gpu2 : nullptr, &t.muted } } },
        { "##cardram", "RAM", m_dispRam, &mon.ramHistory(),
          { { ramName, &t.muted }, { ram1, &t.muted } } },
        { "##cardsto", "Storage", m_dispDisk, nullptr,
          { { s.diskName[0] ? s.diskName : "System disk", &t.muted },
            { sto2, &t.muted } } },
    };

    for (int i = 0; i < 4; ++i) {
        if (i) ImGui::SameLine();
        ImGui::BeginChild(cards[i].id, ImVec2(cardW, cardH),
                          ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar);

        /* The ring colour tracks load, so a machine under pressure is obvious
         * at a glance instead of needing the number read. */
        ImVec4 ringCol = loadColor(cards[i].pct);

        /* Gauge centered at the top of the card. */
        float inner = ImGui::GetContentRegionAvail().x;
        if (inner > dia)
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (inner - dia) * 0.5f);
        gauge(cards[i].pct, ringCol, dia);

        /* Title, then the identity rows, tightly spaced. */
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(st.ItemSpacing.x, 4.f));
        centeredText(cards[i].title, t.text);
        for (const Line& ln : cards[i].lines)
            if (ln.text) centeredText(ln.text, *ln.color);

        /* Recent history under the identity rows. The monitor has kept these
         * ring buffers all along; showing them costs nothing and turns a static
         * dial into something that shows where the load is heading. */
        if (cards[i].hist) {
            ImGui::Spacing();
            float w = ImGui::GetContentRegionAvail().x;
            sparkline(cards[i].hist->values(), History::kSize, cards[i].hist->offset(),
                      100.f, ringCol, ImVec2(w, sparkH));
        }
        ImGui::PopStyleVar();

        ImGui::EndChild();
    }

    /* Network stays as a slim footer line. Fixed-width, unit-switching values
     * so the text doesn't shift as throughput rises and falls. */
    char rx[16], tx[16];
    formatRate(s.netRxKBs, rx, sizeof(rx));
    formatRate(s.netTxKBs, tx, sizeof(tx));
    ImGui::Spacing();
    ImGui::TextColored(t.muted, "Network   down %s     up %s", rx, tx);
} /* drawDashboard */
