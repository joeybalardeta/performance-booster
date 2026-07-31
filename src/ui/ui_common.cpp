/* Performance Booster - drawing helpers shared by every UI tab.
 * Split out of ui.cpp when the UI grew past one file; see ui_common.h.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "ui/ui_common.h"
#include "boost/mem_control.h"
#include "imgui.h"
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cctype>
#include <cmath>
#include <cfloat>

namespace uic {

namespace {
    const float kPi = 3.14159265358979f;

    /* Trim-memory button feedback timing: full green for kTrimHoldSec, then the
     * fill eases back to normal over kTrimFadeSec. */
    const float kTrimHoldSec = 2.0f;
    const float kTrimFadeSec = 0.4f;
} /* namespace */

const char* const kLevels[3] = { "Light", "Balanced", "Aggressive" };

/* The palette in force this frame. Ui::draw points this at the active theme
 * before anything draws, so no helper or tab hard-codes a colour. */
const Theme* g_t = &themeAt(0);

void setTheme(const Theme* t)
{
    if (t) g_t = t;
} /* setTheme */

/* Frame-rate independent exponential ease of cur toward target. */
float ease(float cur, float target, float dt, float speed)
{
    if (dt <= 0.f) return target;
    return cur + (target - cur) * (1.f - expf(-speed * dt));
} /* ease */

bool contains(const std::vector<std::string>& v, const std::string& s)
{
    for (const std::string& x : v)
        if (x == s) return true;
    return false;
} /* contains */

std::string lower(std::string s)
{
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
} /* lower */

/* The darker of the palette's bg/text roles - the direction hover/pressed
 * shades move, so interaction darkens on both dark and light themes. */
ImVec4 darkOf(const Theme& t)
{
    float lumBg   = 0.299f * t.bg.x   + 0.587f * t.bg.y   + 0.114f * t.bg.z;
    float lumText = 0.299f * t.text.x + 0.587f * t.text.y + 0.114f * t.text.z;

    return lumBg < lumText ? t.bg : t.text;
} /* darkOf */

/* Black or white, whichever reads better on the given fill. */
ImVec4 contrastText(const ImVec4& fill)
{
    float lum = 0.299f * fill.x + 0.587f * fill.y + 0.114f * fill.z;

    return lum > 0.60f ? ImVec4(0.05f, 0.05f, 0.06f, 1.f)
                       : ImVec4(0.98f, 0.98f, 1.00f, 1.f);
} /* contrastText */

/* Maps the whole ImGui style to a palette. Interactive shades are mixed from
 * the palette roles so they track both light and dark themes. */
void applyThemePalette(const Theme& t)
{
    const ImVec4 dark = darkOf(t);
    ImVec4*      c    = ImGui::GetStyle().Colors;

    c[ImGuiCol_Text]                 = t.text;
    c[ImGuiCol_TextDisabled]         = t.muted;
    c[ImGuiCol_WindowBg]             = t.bg;
    c[ImGuiCol_ChildBg]              = t.panel;
    c[ImGuiCol_PopupBg]              = t.panel;
    c[ImGuiCol_Border]               = themeMix(t.panel, t.text, 0.16f);
    c[ImGuiCol_BorderShadow]         = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg]              = themeMix(t.panel, t.text, 0.06f);
    c[ImGuiCol_FrameBgHovered]       = themeMix(c[ImGuiCol_FrameBg], dark, 0.22f);
    c[ImGuiCol_FrameBgActive]        = themeMix(c[ImGuiCol_FrameBg], dark, 0.38f);
    c[ImGuiCol_TitleBg]              = t.bg;
    c[ImGuiCol_TitleBgActive]        = t.bg;
    c[ImGuiCol_ScrollbarBg]          = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab]        = themeMix(t.panel, t.text, 0.18f);
    c[ImGuiCol_ScrollbarGrabHovered] = themeMix(t.panel, t.text, 0.28f);
    c[ImGuiCol_ScrollbarGrabActive]  = themeMix(t.panel, t.text, 0.36f);
    c[ImGuiCol_CheckMark]            = t.accent;
    c[ImGuiCol_SliderGrab]           = t.accent;
    c[ImGuiCol_SliderGrabActive]     = t.accent;
    c[ImGuiCol_Button]               = themeMix(t.panel, t.text, 0.08f);
    c[ImGuiCol_ButtonHovered]        = themeMix(c[ImGuiCol_Button], dark, 0.25f);
    c[ImGuiCol_ButtonActive]         = themeMix(c[ImGuiCol_Button], dark, 0.45f);
    c[ImGuiCol_Header]               = themeAlpha(t.accent, 0.40f);
    c[ImGuiCol_HeaderHovered]        = themeAlpha(t.accent, 0.60f);
    c[ImGuiCol_HeaderActive]         = themeAlpha(t.accent, 0.80f);
    c[ImGuiCol_Separator]            = themeMix(t.panel, t.text, 0.16f);
    c[ImGuiCol_SeparatorHovered]     = themeAlpha(t.accent, 0.60f);
    c[ImGuiCol_SeparatorActive]      = t.accent;
    c[ImGuiCol_PlotLines]            = t.accent;
    c[ImGuiCol_PlotLinesHovered]     = t.accent;
    c[ImGuiCol_PlotHistogram]        = t.accent;
    c[ImGuiCol_PlotHistogramHovered] = t.accent;
    c[ImGuiCol_TableHeaderBg]        = themeMix(t.panel, t.bg, 0.5f);
    c[ImGuiCol_TableBorderStrong]    = themeMix(t.panel, t.text, 0.18f);
    c[ImGuiCol_TableBorderLight]     = themeMix(t.panel, t.text, 0.10f);
    c[ImGuiCol_TableRowBg]           = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableRowBgAlt]        = themeAlpha(t.text, 0.035f);
    c[ImGuiCol_NavHighlight]         = t.accent;
} /* applyThemePalette */

/* Coloured safe/caution/critical badge for a process. */
void classBadge(ProcClass k)
{
    switch (k) {
    case ProcClass::Safe:     ImGui::TextColored(g_t->good, "safe");     break;
    case ProcClass::Caution:  ImGui::TextColored(g_t->warn, "caution");  break;
    case ProcClass::Critical: ImGui::TextColored(g_t->bad,  "critical"); break;
    }
} /* classBadge */

/* Coloured safe/caution/critical badge for a service. */
void svcBadge(SvcClass k)
{
    switch (k) {
    case SvcClass::Safe:     ImGui::TextColored(g_t->good, "safe");     break;
    case SvcClass::Caution:  ImGui::TextColored(g_t->warn, "caution");  break;
    case SvcClass::Critical: ImGui::TextColored(g_t->bad,  "critical"); break;
    }
} /* svcBadge */

/* Coloured safe/caution/critical badge for a scheduled task. */
void taskBadge(TaskClass k)
{
    switch (k) {
    case TaskClass::Safe:     ImGui::TextColored(g_t->good, "safe");     break;
    case TaskClass::Caution:  ImGui::TextColored(g_t->warn, "caution");  break;
    case TaskClass::Critical: ImGui::TextColored(g_t->bad,  "critical"); break;
    }
} /* taskBadge */

/* A filled accent button for the primary action, with contrasting label.
 * Hover darkens the fill (never whitens). */
bool accentButton(const char* label, const ImVec2& size)
{
    const Theme& t    = *g_t;
    const ImVec4 dark = darkOf(t);
    bool         clicked;

    ImGui::PushStyleColor(ImGuiCol_Button,        t.accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, themeMix(t.accent, dark, 0.18f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  themeMix(t.accent, dark, 0.34f));
    ImGui::PushStyleColor(ImGuiCol_Text,          contrastText(t.accent));
    clicked = ImGui::Button(label, size);
    ImGui::PopStyleColor(4);
    return clicked;
} /* accentButton */

/* A filled button in an arbitrary palette colour (e.g. the good/green "Boost
 * Active" state), with darkening hover and contrasting label. */
bool filledButton(const char* label, const ImVec4& fill, const ImVec2& size)
{
    const Theme& t    = *g_t;
    const ImVec4 dark = darkOf(t);
    bool         clicked;

    ImGui::PushStyleColor(ImGuiCol_Button,        fill);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, themeMix(fill, dark, 0.18f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  themeMix(fill, dark, 0.34f));
    ImGui::PushStyleColor(ImGuiCol_Text,          contrastText(fill));
    clicked = ImGui::Button(label, size);
    ImGui::PopStyleColor(4);
    return clicked;
} /* filledButton */

/* The width the Trim memory button needs to fit its longer label ("Trimmed
 * Memory") without clipping - callers use this both to size the button and to
 * lay out anything next to it, so the label is always properly centered (a
 * too-narrow button pushes centered text off its left edge and clips it, which
 * looks left-aligned instead). */
float trimButtonWidth()
{
    ImVec2 sz = ImGui::CalcTextSize("Trimmed Memory");

    return sz.x + ImGui::GetStyle().FramePadding.x * 2.f + 16.f;
} /* trimButtonWidth */

/* The Trim memory button. A click reclaims RAM and shows "Trimmed Memory" in
 * green for a couple of seconds, then fades back to the normal button - no MB
 * figure, just the confirmation. Shared by the boost bar and the Game tab,
 * driven by the caller's own flash timer. */
void trimButton(float* flashTimer, float dt, float width)
{
    bool  holding;
    float fade;
    bool  clicked;

    *flashTimer = *flashTimer > dt ? *flashTimer - dt : 0.f;

    holding = *flashTimer > kTrimFadeSec;
    fade    = holding ? 1.f : (*flashTimer / kTrimFadeSec);

    if (fade > 0.001f) {
        const Theme& t    = *g_t;
        ImVec4       base = themeMix(t.panel, t.text, 0.08f);
        ImVec4       fill = themeMix(base, t.good, fade);
        clicked = filledButton(holding ? "Trimmed Memory" : "Trim memory", fill, ImVec2(width, 0));
    } else {
        clicked = ImGui::Button("Trim memory", ImVec2(width, 0));
    }

    if (clicked) {
        trimMemory();
        *flashTimer = kTrimHoldSec + kTrimFadeSec;
    }
} /* trimButton */

/* A segmented control (the intensity dial). Active = accent; hovering darkens
 * the segment (never whitens). */
bool segmented(const char* const* labels, int n, int* cur, float btnW)
{
    const Theme& t       = *g_t;
    const ImVec4 dark    = darkOf(t);
    bool         changed = false;

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2, 0));
    for (int i = 0; i < n; ++i) {
        if (i) ImGui::SameLine();

        bool active = (*cur == i);
        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Button,        t.accent);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, themeMix(t.accent, dark, 0.15f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,  themeMix(t.accent, dark, 0.28f));
            ImGui::PushStyleColor(ImGuiCol_Text,          contrastText(t.accent));
        } else {
            ImVec4 base = themeMix(t.panel, t.text, 0.07f);
            ImGui::PushStyleColor(ImGuiCol_Button,        base);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, themeMix(base, dark, 0.25f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,  themeMix(base, dark, 0.42f));
            ImGui::PushStyleColor(ImGuiCol_Text,          t.muted);
        }

        if (ImGui::Button(labels[i], ImVec2(btnW, 0))) { *cur = i; changed = true; }
        ImGui::PopStyleColor(4);
    }
    ImGui::PopStyleVar();
    return changed;
} /* segmented */

/* A circular progress ring with the percentage in the middle. The caller places
 * it and draws any caption; the cursor advances past the ring. */
void gauge(float pct, const ImVec4& color, float diameter)
{
    const Theme& t   = *g_t;
    ImDrawList*  dl  = ImGui::GetWindowDrawList();
    ImVec2       p   = ImGui::GetCursorScreenPos();
    float        r   = diameter * 0.5f;
    ImVec2       ctr = ImVec2(p.x + r, p.y + r);
    float        th  = diameter * 0.11f;
    float        rr  = r - th * 0.5f - 1.f;
    char         v[16];

    /* Track ring, then the value arc from the top, clockwise. */
    dl->AddCircle(ctr, rr, ImGui::GetColorU32(themeMix(t.panel, t.text, 0.13f)), 96, th);

    float frac = pct < 0.f ? 0.f : (pct > 100.f ? 1.f : pct / 100.f);
    if (frac > 0.001f) {
        float a0 = -kPi * 0.5f;
        dl->PathArcTo(ctr, rr, a0, a0 + frac * 2.f * kPi, 96);
        dl->PathStroke(ImGui::GetColorU32(color), 0, th);
    }

    /* Percentage centered inside the ring, in the large bold face. */
    snprintf(v, sizeof(v), "%.0f%%", pct < 0.f ? 0.f : pct);

    ImGuiIO& io  = ImGui::GetIO();
    ImFont*  big = io.Fonts->Fonts.Size > 1 ? io.Fonts->Fonts[1] : nullptr;
    ImU32    col = ImGui::GetColorU32(t.text);
    if (big) {
        float  sz = big->LegacySize;
        ImVec2 ts = big->CalcTextSizeA(sz, FLT_MAX, 0.f, v);
        dl->AddText(big, sz, ImVec2(ctr.x - ts.x * 0.5f, ctr.y - ts.y * 0.5f), col, v);
    } else {
        ImVec2 ts = ImGui::CalcTextSize(v);
        dl->AddText(ImVec2(ctr.x - ts.x * 0.5f, ctr.y - ts.y * 0.5f), col, v);
    }

    ImGui::Dummy(ImVec2(diameter, diameter));
} /* gauge */

/* A filled sparkline of the recent history ring buffer. Drawn by hand rather
 * than with PlotLines so it can be filled, themed and left axis-free - at this
 * size the shape is the whole message, and chrome would only crowd it. */
void sparkline(const float* values, int count, int offset, float maxValue,
               const ImVec4& color, const ImVec2& size)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2      p  = ImGui::GetCursorScreenPos();

    if (!values || count < 2 || size.x <= 0.f || size.y <= 0.f) {
        ImGui::Dummy(size);
        return;
    }
    if (maxValue <= 0.f) maxValue = 1.f;

    /* Walk the ring from its oldest sample so the line reads left to right in
     * chronological order. */
    ImVec4 fill = color;
    fill.w     *= 0.22f;

    float  stepX = size.x / (float)(count - 1);
    ImVec2 prev;

    for (int i = 0; i < count; ++i) {
        float v = values[(offset + i) % count];
        if (v < 0.f)        v = 0.f;
        if (v > maxValue)   v = maxValue;

        ImVec2 pt(p.x + stepX * (float)i,
                  p.y + size.y - (v / maxValue) * size.y);

        if (i > 0) {
            /* Fill the area under the segment, then stroke the segment itself. */
            dl->AddQuadFilled(prev, pt,
                              ImVec2(pt.x,   p.y + size.y),
                              ImVec2(prev.x, p.y + size.y),
                              ImGui::GetColorU32(fill));
            dl->AddLine(prev, pt, ImGui::GetColorU32(color), 1.6f);
        }
        prev = pt;
    }

    ImGui::Dummy(size);
} /* sparkline */

/* Threshold colour for a load percentage. */
ImVec4 loadColor(float pct, float warnAt, float badAt)
{
    const Theme& t = *g_t;

    if (pct >= badAt)  return t.bad;
    if (pct >= warnAt) return t.warn;
    return t.accent;
} /* loadColor */

/* Formats a throughput reading (in KB/s) as a fixed-width string, switching to
 * MB/s past 1024 KB/s - the value field is a constant width so the text doesn't
 * shift as throughput rises and falls. */
void formatRate(double kbps, char* buf, size_t n)
{
    if (kbps >= 1024.0) snprintf(buf, n, "%7.2f MB/s", kbps / 1024.0);
    else                snprintf(buf, n, "%7.2f KB/s", kbps);
} /* formatRate */

/* One text line centered in the current child; wraps (left-aligned) when it is
 * too wide to fit on a single line. */
void centeredText(const char* txt, const ImVec4& col)
{
    float  avail = ImGui::GetContentRegionAvail().x;
    ImVec2 sz    = ImGui::CalcTextSize(txt);

    if (sz.x <= avail) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail - sz.x) * 0.5f);
        ImGui::TextColored(col, "%s", txt);
    } else {
        ImGui::PushStyleColor(ImGuiCol_Text, col);
        ImGui::TextWrapped("%s", txt);
        ImGui::PopStyleColor();
    }
} /* centeredText */

/* A left-aligned, colored line that wraps inside the current window's content
 * width - long explanatory sentences flow to a second line instead of silently
 * clipping past the edge of their card. */
void wrappedColored(const ImVec4& col, const char* fmt, ...)
{
    char    buf[512];
    va_list args;

    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    ImGui::PushStyleColor(ImGuiCol_Text, col);
    ImGui::TextWrapped("%s", buf);
    ImGui::PopStyleColor();
} /* wrappedColored */

/* Text wrapped to the current table column's width, so a long cell value (e.g.
 * a full-sentence hint) stays inside its column instead of clipping at the
 * column edge. Pass col for a tinted line, nullptr for default text. */
void columnWrapped(const char* txt, const ImVec4* col)
{
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetColumnWidth());
    if (col) ImGui::PushStyleColor(ImGuiCol_Text, *col);
    ImGui::TextUnformatted(txt);
    if (col) ImGui::PopStyleColor();
    ImGui::PopTextWrapPos();
} /* columnWrapped */

} /* namespace uic */
