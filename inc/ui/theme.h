#pragma once
#include "imgui.h"

/* A theme is a small, fully explicit colour palette. Every colour in the UI is
 * one of these roles - nothing is hard-coded anywhere else - so swapping the
 * palette restyles the whole application. Interactive shades (button hover,
 * borders, table stripes) are mixed from these roles at apply time, so they too
 * follow the palette rather than living in hidden constants.
 *
 * Eight roles: two surfaces (bg, panel), two text weights (text, muted), one
 * brand accent, and three status colours (good, warn, bad). */
struct Theme {
    const char* name;
    ImVec4 bg;      /* app background            */
    ImVec4 panel;   /* cards, headers, popups     */
    ImVec4 text;    /* primary text               */
    ImVec4 muted;   /* secondary text, captions   */
    ImVec4 accent;  /* primary action, selection  */
    ImVec4 good;    /* safe / optimized / success */
    ImVec4 warn;    /* caution                    */
    ImVec4 bad;     /* critical / danger          */
};

/* Linear blend of two colours (t = 0 -> a, t = 1 -> b). Used to derive
 * interactive shades from the palette so they track light and dark themes. */
inline ImVec4 themeMix(const ImVec4& a, const ImVec4& b, float t)
{
    return ImVec4(a.x + (b.x - a.x) * t,
                  a.y + (b.y - a.y) * t,
                  a.z + (b.z - a.z) * t,
                  a.w + (b.w - a.w) * t);
}

/* Same colour with a different alpha. */
inline ImVec4 themeAlpha(const ImVec4& c, float a)
{
    return ImVec4(c.x, c.y, c.z, a);
}

/* The built-in palettes, in menu order. */
inline const Theme* themePresets(int& countOut)
{
    static const Theme kThemes[] = {
        { "Midnight",
          ImVec4(0.070f,0.070f,0.085f,1.f), ImVec4(0.105f,0.107f,0.128f,1.f),
          ImVec4(0.900f,0.910f,0.940f,1.f), ImVec4(0.560f,0.585f,0.650f,1.f),
          ImVec4(0.300f,0.600f,0.980f,1.f), ImVec4(0.450f,0.800f,0.500f,1.f),
          ImVec4(0.950f,0.750f,0.300f,1.f), ImVec4(0.900f,0.400f,0.400f,1.f) },

        { "Nord",
          ImVec4(0.180f,0.204f,0.251f,1.f), ImVec4(0.231f,0.259f,0.322f,1.f),
          ImVec4(0.925f,0.937f,0.957f,1.f), ImVec4(0.520f,0.565f,0.650f,1.f),
          ImVec4(0.533f,0.753f,0.816f,1.f), ImVec4(0.639f,0.745f,0.549f,1.f),
          ImVec4(0.922f,0.796f,0.545f,1.f), ImVec4(0.749f,0.380f,0.416f,1.f) },

        { "Dracula",
          ImVec4(0.157f,0.165f,0.212f,1.f), ImVec4(0.204f,0.216f,0.275f,1.f),
          ImVec4(0.973f,0.973f,0.949f,1.f), ImVec4(0.480f,0.540f,0.720f,1.f),
          ImVec4(0.741f,0.576f,0.976f,1.f), ImVec4(0.314f,0.980f,0.482f,1.f),
          ImVec4(0.945f,0.980f,0.549f,1.f), ImVec4(1.000f,0.333f,0.333f,1.f) },

        { "Graphite",
          ImVec4(0.090f,0.090f,0.100f,1.f), ImVec4(0.140f,0.142f,0.156f,1.f),
          ImVec4(0.880f,0.890f,0.900f,1.f), ImVec4(0.500f,0.520f,0.560f,1.f),
          ImVec4(0.200f,0.800f,0.700f,1.f), ImVec4(0.400f,0.820f,0.550f,1.f),
          ImVec4(0.920f,0.700f,0.300f,1.f), ImVec4(0.880f,0.420f,0.420f,1.f) },

        { "Daylight",
          ImVec4(0.937f,0.945f,0.965f,1.f), ImVec4(1.000f,1.000f,1.000f,1.f),
          ImVec4(0.120f,0.130f,0.160f,1.f), ImVec4(0.430f,0.460f,0.530f,1.f),
          ImVec4(0.150f,0.420f,0.900f,1.f), ImVec4(0.160f,0.620f,0.360f,1.f),
          ImVec4(0.780f,0.550f,0.050f,1.f), ImVec4(0.800f,0.250f,0.270f,1.f) },
    };
    countOut = (int)(sizeof(kThemes) / sizeof(kThemes[0]));
    return kThemes;
}

inline int themeCount()
{
    int n = 0; themePresets(n); return n;
}

/* Returns preset idx, clamped into range. */
inline const Theme& themeAt(int idx)
{
    int n = 0;
    const Theme* t = themePresets(n);
    if (idx < 0) idx = 0;
    if (idx >= n) idx = n - 1;
    return t[idx];
}
