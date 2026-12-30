#pragma once

// SoundMentor v6 (2026-12-29): the Artwork Lab's engine — a cover generated ON this machine, from
// the project's own title, artist and genre. No image service, no network: the cover is a
// deterministic piece of generative art (the same idea as the Visualizer's local code/shaders: the
// machine draws it, the cost is zero) — a palette per genre from the house colours, and a layout of
// rings, beams and bars laid out by a seeded generator, so a cover is reproducible (same title +
// seed = same cover) and every seed is a new variation. The room (ui/Rooms) renders this spec with
// JUCE's painter and exports the PNG; this header is the spec and the layout law, unit-tested.

#include <cstdint>
#include <string>
#include <vector>

namespace lynx::artworklab
{
// Colours as 0xAARRGGBB (the painter's own format).
struct Palette
{
    std::uint32_t background = 0xff0f1216; // the house deep neumorphic black
    std::uint32_t accent = 0xffccff00;     // the house lime
    std::uint32_t second = 0xffffffff;
    std::uint32_t text = 0xffffffff;
};

// One genre's palette (index = core/MentorTemplates.h's genre order: psytrance, techno, house,
// dubstep, progressive; an index outside the table gets the house palette).
inline Palette paletteFor (int genreIndex)
{
    switch (genreIndex)
    {
        case 0: return { 0xff0b0f16, 0xffccff00, 0xff7a5cff, 0xffffffff }; // psytrance: lime over violet
        case 1: return { 0xff0f1216, 0xffccff00, 0xff3dd6ff, 0xffffffff }; // techno: lime over ice
        case 2: return { 0xff12100c, 0xffffb02e, 0xffccff00, 0xffffffff }; // house: warm gold, lime spark
        case 3: return { 0xff100f14, 0xffccff00, 0xffff3d5e, 0xffffffff }; // dubstep: lime over heat
        case 4: return { 0xff0d1218, 0xff3dd6ff, 0xffccff00, 0xffffffff }; // progressive: ice, lime spark
        default: return {};
    }
}

struct CoverSpec
{
    std::string title;
    std::string artist;
    int genreIndex = 1;
    std::uint32_t seed = 1;
    int sizePx = 1024; // square covers; the room exports at this size
};

// One drawn element of the layout, in fractions of the canvas (0..1), so any export size draws the
// same cover. kind: 0 = ring (the orb's echo), 1 = beam (a diagonal light bar), 2 = bar (an
// equaliser column), 3 = horizon glow (a wide soft band at the base).
struct Shape
{
    int kind = 0;
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    int colourRole = 1; // 1 = accent, 2 = second
    float alpha = 0.5f;
};

// splitmix64: the layout's only randomness, fully determined by the seed.
inline std::uint64_t nextRandom (std::uint64_t& state)
{
    std::uint64_t z = (state += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}

inline float unit (std::uint64_t& state) // 0..1
{
    return (float) ((nextRandom (state) >> 40) & 0xffffff) / (float) 0x1000000;
}

// The cover's layout for a spec: a ring composition around an off-centre heart, beams cutting the
// dark, a row of bars at the base and the horizon glow. Same spec = same layout, always.
inline std::vector<Shape> layout (const CoverSpec& spec)
{
    std::uint64_t state = 0x2545f4914f6cdd1dull ^ ((std::uint64_t) spec.seed * 0x9e3779b97f4a7c15ull)
                        ^ (std::uint64_t) (spec.genreIndex + 7) * 0xbf58476d1ce4e5b9ull;
    for (const auto c : spec.title)
        state = state * 1315423911u + (std::uint64_t) (unsigned char) c;
    std::vector<Shape> out;
    const float cx = 0.34f + 0.32f * unit (state), cy = 0.30f + 0.24f * unit (state);
    for (int i = 0; i < 3; ++i) // the rings
    {
        Shape s;
        s.kind = 0;
        const float r = 0.13f + 0.11f * i + 0.03f * unit (state);
        s.x = cx - r; s.y = cy - r; s.w = 2.0f * r; s.h = 2.0f * r;
        s.colourRole = i == 1 ? 2 : 1;
        s.alpha = 0.85f - 0.22f * i;
        out.push_back (s);
    }
    const int beams = 2 + (int) (unit (state) * 2.0f);
    for (int i = 0; i < beams; ++i) // the beams
    {
        Shape s;
        s.kind = 1;
        s.x = unit (state) * 0.9f; s.y = -0.1f;
        s.w = 0.03f + 0.05f * unit (state); s.h = 1.2f;
        s.colourRole = i % 2 == 0 ? 1 : 2;
        s.alpha = 0.16f + 0.20f * unit (state);
        out.push_back (s);
    }
    const int bars = 9;
    for (int i = 0; i < bars; ++i) // the bars at the base
    {
        Shape s;
        s.kind = 2;
        s.x = 0.08f + i * (0.84f / bars);
        s.w = 0.84f / bars * 0.55f;
        s.h = 0.05f + 0.20f * unit (state);
        s.y = 0.97f - s.h;
        s.colourRole = i % 3 == 0 ? 2 : 1;
        s.alpha = 0.75f;
        out.push_back (s);
    }
    Shape glow; // the horizon
    glow.kind = 3;
    glow.x = 0.0f; glow.y = 0.86f; glow.w = 1.0f; glow.h = 0.14f;
    glow.colourRole = 1;
    glow.alpha = 0.30f;
    out.push_back (glow);
    return out;
}
} // namespace lynx::artworklab
