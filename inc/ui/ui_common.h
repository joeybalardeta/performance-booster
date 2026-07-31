#pragma once
#include "ui/theme.h"
#include "processes/process_manager.h"
#include "services/service_manager.h"
#include "tasks/task_manager.h"
#include "imgui.h"
#include <string>
#include <vector>

/* Drawing helpers shared by every tab.
 *
 * These were file-local to ui.cpp while the whole UI lived in one file. They
 * are gathered here so each tab can be its own translation unit without any of
 * them duplicating a button style or a gauge. Nothing here holds tab state -
 * that all still lives on Ui. */
namespace uic {

/* The palette in force this frame. Ui::draw points this at the active theme
 * before drawing anything, so no helper or tab hard-codes a colour. */
extern const Theme* g_t;
void setTheme(const Theme* t);

/* Intensity labels, shared by the boost bar and the Settings tab. */
extern const char* const kLevels[3];

/* Frame-rate independent exponential ease of cur toward target. */
float ease(float cur, float target, float dt, float speed = 12.f);

bool        contains(const std::vector<std::string>& v, const std::string& s);
std::string lower(std::string s);

/* Theme-derived colours. */
ImVec4 darkOf(const Theme& t);       /* the direction hover/pressed shades move */
ImVec4 contrastText(const ImVec4& fill); /* black or white, whichever reads */
void   applyThemePalette(const Theme& t);

/* Coloured safe/caution/critical badges. */
void classBadge(ProcClass k);
void svcBadge(SvcClass k);
void taskBadge(TaskClass k);

/* Buttons. accentButton is the primary action; filledButton takes any palette
 * colour. Both darken on hover rather than whitening, so they behave on light
 * themes as well as dark ones. */
bool accentButton(const char* label, const ImVec2& size);
bool filledButton(const char* label, const ImVec4& fill, const ImVec2& size);

/* The Trim memory button and the width it needs for its longest label. The
 * caller owns the flash timer, so the boost bar and the Game tab can each show
 * their own confirmation. */
float trimButtonWidth();
void  trimButton(float* flashTimer, float dt, float width);

/* A segmented control (the intensity dial). Returns true when the selection
 * changed. */
bool segmented(const char* const* labels, int n, int* cur, float btnW);

/* A circular progress ring with the percentage in the middle. */
void gauge(float pct, const ImVec4& color, float diameter);

/* A sparkline of recent history drawn into the given width/height at the
 * current cursor, using the ring buffer's wrap offset. */
void sparkline(const float* values, int count, int offset, float maxValue,
               const ImVec4& color, const ImVec2& size);

/* Threshold colour for a load percentage: good below warnAt, warn below badAt,
 * bad above. Keeps the gauges readable at a glance. */
ImVec4 loadColor(float pct, float warnAt = 70.f, float badAt = 90.f);

/* Text helpers. */
void formatRate(double kbps, char* buf, size_t n);
void centeredText(const char* txt, const ImVec4& col);
void wrappedColored(const ImVec4& col, const char* fmt, ...);
void columnWrapped(const char* txt, const ImVec4* col = nullptr);

} /* namespace uic */
