#pragma once

// SoundMentor v6 (2026-12-29): the Mentor's orb, alive. Mauricio, testing v5 by hand, found the orb was
// "un circulito con un puntito" — a dark disc, a lime ring and a dot, with only the glow's alpha moving.
// His reference is the orb of his own promo video: a living sphere of lime light that breathes, turns and
// throws sparks. This header is that motion as pure math (no JUCE, no timers): the painters in the Lobby
// and the Mentor dock advance a phase and ask here what the orb looks like at that phase — the radius'
// breath, the turning highlight, the orbiting sparks — so the motion is one law everywhere and the tests
// can hold it: the orb must actually MOVE (radius, highlight and sparks all change with the phase), stay
// inside its bounds and cost nothing but a few sines per frame.

#include <array>
#include <cmath>

namespace lynx::orbmotion
{
// One spark of the orb: a point of light orbiting the sphere. Angles and distances are fractions the
// painter scales by the orb's rect (distance 1.0 = the orb's rim).
struct Spark
{
    float angle = 0.0f;    // radians, around the centre
    float distance = 0.0f; // 0..1.15 of the radius
    float size = 0.0f;     // 0..1 of the orb's radius
    float alpha = 0.0f;    // 0..1
};

// Everything a painter needs for one frame of the orb.
struct Look
{
    float breath = 0.0f;         // 0..1: the slow breathing wave (inhale / exhale)
    float radiusScale = 1.0f;    // the sphere's radius against its rest radius (breathes ±5 %)
    float glowAlpha = 0.0f;      // 0..1: the halo's strength (breath + a faster shimmer)
    float highlightAngle = 0.0f; // radians: where the sphere's specular light sits (it turns, slowly)
    float highlightLift = 0.0f;  // -1..1: the highlight also rises and sinks with the breath
    float rimAlpha = 0.0f;       // 0..1: the lime rim light
    float coreAlpha = 0.0f;      // 0..1: the bright heart of the sphere
    std::array<Spark, 6> sparks {};
};

// The orb's look at phase `t` (seconds since the painter started; any real value). Deterministic: the
// same t always gives the same look, so the Lobby, the dock and the tests all see the same orb.
inline Look lookAt (double t)
{
    constexpr double pi = 3.14159265358979323846;
    Look look;
    // the breath: one full inhale-exhale every 3.6 s, eased (a sine of a sine reads organic, not mechanic)
    const double breathWave = std::sin (t * 2.0 * pi / 3.6);
    look.breath = (float) (0.5 + 0.5 * breathWave);
    look.radiusScale = (float) (1.0 + 0.05 * breathWave);
    // the halo breathes with the sphere and shimmers a little faster on top
    look.glowAlpha = (float) (0.55 + 0.30 * look.breath + 0.15 * (0.5 + 0.5 * std::sin (t * 2.0 * pi / 1.7 + 1.3)));
    // the light turns: one slow revolution every 26 s, rising and sinking with the breath
    look.highlightAngle = (float) (t * 2.0 * pi / 26.0);
    look.highlightLift = (float) (0.45 * breathWave);
    look.rimAlpha = (float) (0.65 + 0.35 * look.breath);
    look.coreAlpha = (float) (0.70 + 0.30 * (0.5 + 0.5 * std::sin (t * 2.0 * pi / 2.3 + 0.6)));
    // the sparks: six points of light on their own orbits (different speeds, radii and sizes, two of
    // them counter-rotating), each fading in and out along its orbit so none sits still
    for (int i = 0; i < (int) look.sparks.size(); ++i)
    {
        const double speed = (i % 2 == 0 ? 1.0 : -0.7) * (0.35 + 0.11 * i); // revolutions per ~18-40 s
        const double a = t * 2.0 * pi * speed / 10.0 + i * 1.93;
        auto& s = look.sparks[(std::size_t) i];
        s.angle = (float) a;
        s.distance = (float) (0.72 + 0.30 * (0.5 + 0.5 * std::sin (t * 2.0 * pi / (5.0 + i) + i * 2.1)));
        s.size = (float) (0.030 + 0.016 * (i % 3));
        s.alpha = (float) (0.25 + 0.75 * (0.5 + 0.5 * std::sin (t * 2.0 * pi / (2.9 + 0.7 * i) + i * 1.1)));
    }
    return look;
}
} // namespace lynx::orbmotion
