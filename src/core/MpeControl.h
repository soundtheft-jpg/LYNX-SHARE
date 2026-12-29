#pragma once

// MPE Control (round v4, matrix row 63): how a note's recorded MPE expression answers — Live 12.1's MPE Control
// transformation, "ajusta la respuesta a la información MPE de un controlador" (the house dossier). No Live save
// measures it, so the response law is LYNX's [INFERRED]: the pitch lane's cents are scaled by `bendScale`, and each
// unit lane (timbre / pressure) is reshaped point by point as
//     value' = clamp01 (offset + scale * value ^ exponent)
// The neutral settings (bendScale 1; scale 1, offset 0, exponent 1 per lane) are the exact identity. Only the
// curves' breakpoints are transformed — a lane with no points keeps following the note's own value, nothing is
// baked in. Header-only, no JUCE.

#include <algorithm>
#include <cmath>

#include "core/NoteCurves.h"

namespace lynx::mpecontrol
{
struct LaneResponse
{
    float scale = 1.0f;
    float offset = 0.0f;
    float exponent = 1.0f;
    bool neutral() const noexcept { return scale == 1.0f && offset == 0.0f && exponent == 1.0f; }
    bool operator== (const LaneResponse&) const = default;
};

struct Settings
{
    float bendScale = 1.0f; // multiplies the pitch lane's cents (the result clamped to the lane's ±48 st range)
    LaneResponse timbre, pressure;
    bool neutral() const noexcept { return bendScale == 1.0f && timbre.neutral() && pressure.neutral(); }
    bool operator== (const Settings&) const = default;
};

inline float shapePitchCents (float cents, const Settings& s) noexcept
{
    return notecurves::clampValue (NoteCurveLane::pitch, cents * s.bendScale);
}

inline float shapeUnit (float value, const LaneResponse& r) noexcept
{
    const auto v = std::clamp (value, 0.0f, 1.0f);
    const auto shaped = (double) r.offset + (double) r.scale * std::pow ((double) v, std::max (0.0, (double) r.exponent));
    return (float) std::clamp (shaped, 0.0, 1.0);
}

// Transforms the three lanes' breakpoints in place; empty lanes stay empty.
inline void apply (NoteCurves& curves, const Settings& s)
{
    for (auto& p : curves.lane (NoteCurveLane::pitch))
        p.value = shapePitchCents (p.value, s);
    for (auto& p : curves.lane (NoteCurveLane::timbre))
        p.value = shapeUnit (p.value, s.timbre);
    for (auto& p : curves.lane (NoteCurveLane::pressure))
        p.value = shapeUnit (p.value, s.pressure);
}

// The same on a note's curves handle (a note without curves is untouched).
inline void apply (NoteCurvesRef& curves, const Settings& s)
{
    if (curves.has())
        apply (curves.edit(), s);
}
} // namespace lynx::mpecontrol
