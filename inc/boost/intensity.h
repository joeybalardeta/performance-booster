#pragma once

/* Global boost-intensity setting - how aggressively Auto-select marks things
 * for the boost. It only widens the *selection*; the user can still refine each
 * item by hand, and Critical items are never eligible at any level.
 *   Light      - only Safe processes and services.
 *   Balanced   - Safe + Caution processes; Safe services.
 *   Aggressive - Safe + Caution processes and services. */
enum class Intensity { Light, Balanced, Aggressive };

inline const char* intensityName(Intensity i)
{
    switch (i) {
    case Intensity::Light:      return "Light";
    case Intensity::Balanced:   return "Balanced";
    case Intensity::Aggressive: return "Aggressive";
    }
    return "Balanced";
}
