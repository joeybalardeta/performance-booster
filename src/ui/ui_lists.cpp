/* Performance Booster - the Processes and Services tabs.
 * Split out of ui.cpp; shared drawing helpers live in ui_common.h.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "ui/ui.h"
#include "ui/ui_common.h"
#include "imgui.h"
#include <cstdio>
#include <cstring>
#include <cmath>

using namespace uic;

/* Draws the process explorer: a classified, searchable table with boost
 * selection. Processes are suspended only via Boost (with confirmation). */
void Ui::drawProcesses()
{
    const Theme& t = *g_t;

    unsigned long long now = GetTickCount64();
    ensureProcLoaded();
    if (now - m_procLastRefreshMs > 2000) {
        m_procMgr.refresh();
        m_procLastRefreshMs = now;
    }

    std::vector<ProcInfo>& procs = m_procMgr.list();

    ImGui::SetWindowFontScale(1.35f);
    ImGui::Text("Processes");
    ImGui::SetWindowFontScale(1.f);
    ImGui::SameLine();
    ImGui::TextColored(t.muted, "   %d running", (int)procs.size());
    ImGui::Spacing();

    if (ImGui::Button("Refresh")) { m_procMgr.refresh(); m_procLastRefreshMs = now; }
    ImGui::SameLine();
    if (ImGui::Button("Select safe"))
        for (ProcInfo& p : procs) p.selected = (p.klass == ProcClass::Safe);
    ImGui::SameLine();
    if (ImGui::Button("Clear"))
        for (ProcInfo& p : procs) p.selected = false;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(240);
    ImGui::InputTextWithHint("##filter", "filter by name", m_procFilter, sizeof(m_procFilter));
    ImGui::SameLine();
    ImGui::Checkbox("Selected only", &m_procSelectedOnly);

    if (m_boost.active())
        ImGui::TextColored(t.muted,
            "Selected %d  -  ~%llu MB reclaimable  -  %d currently suspended (Boost / Restore above)",
            m_procMgr.selectedCount(), m_procMgr.selectedMemoryMB(), m_boost.suspendedCount());
    else
        ImGui::TextColored(t.muted,
            "Selected %d  -  ~%llu MB reclaimable  -  use Boost above to suspend them",
            m_procMgr.selectedCount(), m_procMgr.selectedMemoryMB());
    ImGui::Spacing();

    std::string filt = lower(m_procFilter);

    constexpr ImGuiTableFlags tflags =
        ImGuiTableFlags_ScrollY      | ImGuiTableFlags_RowBg |
        ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp;

    if (ImGui::BeginTable("##proctable", 5, tflags, ImVec2(0, ImGui::GetContentRegionAvail().y))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Boost",   ImGuiTableColumnFlags_WidthFixed,   58.f);
        ImGui::TableSetupColumn("Process", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("PID",     ImGuiTableColumnFlags_WidthFixed,   70.f);
        ImGui::TableSetupColumn("Memory",  ImGuiTableColumnFlags_WidthFixed,  100.f);
        ImGui::TableSetupColumn("Class",   ImGuiTableColumnFlags_WidthFixed,   90.f);
        ImGui::TableHeadersRow();

        for (ProcInfo& p : procs) {
            if (m_procSelectedOnly && !p.selected) continue;
            if (!filt.empty() && lower(p.name).find(filt) == std::string::npos) continue;

            ImGui::TableNextRow();
            ImGui::PushID((int)p.pid);

            ImGui::TableSetColumnIndex(0);
            if (p.klass == ProcClass::Critical) {
                bool off = false;
                ImGui::BeginDisabled();
                ImGui::Checkbox("##sel", &off);
                ImGui::EndDisabled();
            } else {
                ImGui::Checkbox("##sel", &p.selected);
            }

            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(p.name.c_str());
            if (m_boost.isSuspended(p.pid)) {
                ImGui::SameLine();
                ImGui::TextColored(t.warn, "  suspended");
            }

            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%lu", p.pid);

            ImGui::TableSetColumnIndex(3);
            ImGui::Text("%llu MB", p.workingSetMB);

            ImGui::TableSetColumnIndex(4);
            classBadge(p.klass);

            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}

/* Draws the service explorer: a classified, searchable table with boost
 * selection. Services are stopped only via Boost and restart on Restore/exit. */
void Ui::drawServices()
{
    const Theme& t = *g_t;
    ensureSvcLoaded();

    std::vector<SvcInfo>& svcs = m_svcMgr.list();

    int running = 0;
    for (const SvcInfo& s : svcs)
        if (ServiceManager::isRunning(s.state)) ++running;

    ImGui::SetWindowFontScale(1.35f);
    ImGui::Text("Services");
    ImGui::SetWindowFontScale(1.f);
    ImGui::SameLine();
    ImGui::TextColored(t.muted, "   %d total, %d running", (int)svcs.size(), running);
    ImGui::Spacing();

    if (ImGui::Button("Refresh")) { m_svcMgr.refresh(); }
    ImGui::SameLine();
    if (ImGui::Button("Select safe (running)"))
        for (SvcInfo& s : svcs)
            s.selected = (s.klass == SvcClass::Safe && ServiceManager::isRunning(s.state));
    ImGui::SameLine();
    if (ImGui::Button("Clear"))
        for (SvcInfo& s : svcs) s.selected = false;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(240);
    ImGui::InputTextWithHint("##svcfilter", "filter by name", m_svcFilter, sizeof(m_svcFilter));
    ImGui::SameLine();
    ImGui::Checkbox("Selected only", &m_svcSelectedOnly);

    if (m_boost.active())
        ImGui::TextColored(t.muted,
            "Selected %d to stop  -  %d currently stopped (Boost / Restore above)",
            m_svcMgr.selectedCount(), m_boost.stoppedServiceCount());
    else
        ImGui::TextColored(t.muted,
            "Selected %d services  -  use Boost above to stop them (restored on Restore or exit)",
            m_svcMgr.selectedCount());
    ImGui::Spacing();

    std::string filt = lower(m_svcFilter);

    constexpr ImGuiTableFlags tflags =
        ImGuiTableFlags_ScrollY      | ImGuiTableFlags_RowBg |
        ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp;

    if (ImGui::BeginTable("##svctable", 6, tflags, ImVec2(0, ImGui::GetContentRegionAvail().y))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Boost",   ImGuiTableColumnFlags_WidthFixed,  58.f);
        ImGui::TableSetupColumn("Service", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Name",    ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("State",   ImGuiTableColumnFlags_WidthFixed,  80.f);
        ImGui::TableSetupColumn("Start",   ImGuiTableColumnFlags_WidthFixed,  90.f);
        ImGui::TableSetupColumn("Class",   ImGuiTableColumnFlags_WidthFixed,  80.f);
        ImGui::TableHeadersRow();

        for (SvcInfo& s : svcs) {
            if (m_svcSelectedOnly && !s.selected) continue;
            if (!filt.empty() && lower(s.display + " " + s.name).find(filt) == std::string::npos) continue;

            bool running_row = ServiceManager::isRunning(s.state);
            bool selectable   = running_row && s.klass != SvcClass::Critical;

            ImGui::TableNextRow();
            ImGui::PushID(s.name.c_str());

            ImGui::TableSetColumnIndex(0);
            if (selectable) {
                ImGui::Checkbox("##sel", &s.selected);
            } else {
                bool off = false;
                ImGui::BeginDisabled();
                ImGui::Checkbox("##sel", &off);
                ImGui::EndDisabled();
            }

            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(s.display.c_str());
            if (m_boost.isStopped(s.name)) {
                ImGui::SameLine();
                ImGui::TextColored(t.warn, "  stopped");
            }

            ImGui::TableSetColumnIndex(2);
            ImGui::TextColored(t.muted, "%s", s.name.c_str());

            ImGui::TableSetColumnIndex(3);
            ImGui::TextColored(running_row ? t.good : t.muted, "%s", ServiceManager::stateText(s.state));

            ImGui::TableSetColumnIndex(4);
            ImGui::TextUnformatted(ServiceManager::startText(s.startType));

            ImGui::TableSetColumnIndex(5);
            svcBadge(s.klass);

            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}

/* Draws the scheduled-task explorer. These are the background jobs - update
 * scans, defrag, telemetry, Defender sweeps - that pick the worst possible
 * moment to run, because "the machine looks idle" and "the user is in a match"
 * are indistinguishable to the scheduler. Disabling one during a boost only
 * defers it; Restore re-enables it and Windows reschedules. */
void Ui::drawTasks()
{
    const Theme& t = *g_t;
    ensureTasksLoaded();

    std::vector<TaskInfo>& tasks = m_taskMgr.list();

    ImGui::SetWindowFontScale(1.35f);
    ImGui::Text("Scheduled tasks");
    ImGui::SetWindowFontScale(1.f);
    ImGui::SameLine();

    if (!m_taskMgr.available()) {
        ImGui::TextColored(t.bad, "   Task Scheduler unavailable");
        ImGui::Spacing();
        wrappedColored(t.muted,
            "The Task Scheduler service could not be reached, so no tasks can be listed "
            "or deferred. Everything else in the app is unaffected.");
        return;
    }

    int eligible = 0;
    for (const TaskInfo& tk : tasks)
        if (tk.klass != TaskClass::Critical) ++eligible;

    ImGui::TextColored(t.muted, "   %d registered, %d eligible", (int)tasks.size(), eligible);
    ImGui::Spacing();

    if (ImGui::Button("Refresh")) m_taskMgr.refresh();
    ImGui::SameLine();
    if (ImGui::Button("Select safe"))
        for (TaskInfo& tk : tasks)
            tk.selected = (tk.klass == TaskClass::Safe && tk.enabled);
    ImGui::SameLine();
    if (ImGui::Button("Clear"))
        for (TaskInfo& tk : tasks) tk.selected = false;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(240);
    ImGui::InputTextWithHint("##taskfilter", "filter by name", m_taskFilter, sizeof(m_taskFilter));
    ImGui::SameLine();
    ImGui::Checkbox("Selected only", &m_taskSelectedOnly);

    if (m_boost.active())
        ImGui::TextColored(t.muted,
            "Selected %d to defer  -  %d currently disabled (Boost / Restore above)",
            m_taskMgr.selectedCount(), m_boost.disabledTaskCount());
    else
        ImGui::TextColored(t.muted,
            "Selected %d tasks  -  use Boost above to defer them (re-enabled on Restore or exit)",
            m_taskMgr.selectedCount());
    ImGui::Spacing();

    std::string filt = lower(m_taskFilter);

    constexpr ImGuiTableFlags tflags =
        ImGuiTableFlags_ScrollY       | ImGuiTableFlags_RowBg |
        ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp;

    if (ImGui::BeginTable("##tasktable", 5, tflags, ImVec2(0, ImGui::GetContentRegionAvail().y))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Boost",  ImGuiTableColumnFlags_WidthFixed,  58.f);
        ImGui::TableSetupColumn("Task",   ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Folder", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("State",  ImGuiTableColumnFlags_WidthFixed,  80.f);
        ImGui::TableSetupColumn("Class",  ImGuiTableColumnFlags_WidthFixed,  80.f);
        ImGui::TableHeadersRow();

        for (TaskInfo& tk : tasks) {
            if (m_taskSelectedOnly && !tk.selected) continue;
            if (!filt.empty() && lower(tk.path).find(filt) == std::string::npos) continue;

            /* Only an enabled, non-critical task is worth deferring. */
            bool selectable = tk.enabled && tk.klass != TaskClass::Critical;

            ImGui::TableNextRow();
            ImGui::PushID(tk.path.c_str());

            ImGui::TableSetColumnIndex(0);
            if (selectable) {
                ImGui::Checkbox("##sel", &tk.selected);
            } else {
                bool off = false;
                ImGui::BeginDisabled();
                ImGui::Checkbox("##sel", &off);
                ImGui::EndDisabled();
            }

            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(tk.name.c_str());
            if (m_boost.isTaskDisabled(tk.path)) {
                ImGui::SameLine();
                ImGui::TextColored(t.warn, "  deferred");
            }

            /* Folder only - the leaf name is already in the previous column. */
            ImGui::TableSetColumnIndex(2);
            size_t cut = tk.path.rfind('\\');
            ImGui::TextColored(t.muted, "%s",
                               cut == std::string::npos ? tk.path.c_str()
                                                        : tk.path.substr(0, cut).c_str());

            ImGui::TableSetColumnIndex(3);
            ImGui::TextColored(tk.enabled ? t.good : t.muted, "%s", tk.enabled ? "enabled" : "disabled");

            ImGui::TableSetColumnIndex(4);
            taskBadge(tk.klass);

            ImGui::PopID();
        }
        ImGui::EndTable();
    }
} /* drawTasks */
