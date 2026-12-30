#pragma once

// SoundMentor v6 (2026-12-29): the Photoshoot room's grades — press-photo looks applied ON this
// machine to the artist's own photo. The flow is local and real: bring a photo, pick a grade, see
// it, export it. A grade is a set of plain image adjustments (brightness, contrast, saturation,
// warmth, vignette, grain) the room applies pixel by pixel with JUCE's image tools — no service, no
// upload, the photo never leaves the machine. (The generated multi-angle press shoot of the promo
// films is a different, cloud-side craft; this room never pretends to be it.) This header is the
// grade table and the export naming, unit-tested.

#include <string>
#include <vector>

namespace lynx::photoshoot
{
struct Grade
{
    const char* id;
    const char* name;   // in words, for the room's chooser
    const char* line;   // what the look is, in words
    float brightness = 0.0f; // -1..1 (added)
    float contrast = 1.0f;   // 0.5..1.5 (multiplied around mid-grey)
    float saturation = 1.0f; // 0..2
    float warmth = 0.0f;     // -1..1 (red/blue balance)
    float vignette = 0.0f;   // 0..1 (corner darkening)
    float grain = 0.0f;      // 0..1 (deterministic noise, seeded per photo)
};

// The room's looks. Ids are stable (an export names its grade by id).
inline const std::vector<Grade>& grades()
{
    static const std::vector<Grade> table {
        { "original", "Original", "The photo as it came in", 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f },
        { "stage-smoke", "Stage Smoke", "Dark, moody, the club at 3 AM", -0.06f, 1.18f, 0.82f, -0.10f, 0.55f, 0.20f },
        { "neon-night", "Neon Night", "Punchy colour, night-life glow", 0.03f, 1.12f, 1.45f, -0.05f, 0.30f, 0.08f },
        { "clean-press", "Clean Press", "Bright and honest, for press kits", 0.07f, 1.05f, 1.05f, 0.03f, 0.10f, 0.0f },
        { "golden-hour", "Golden Hour", "Warm light, soft contrast", 0.04f, 0.96f, 1.15f, 0.35f, 0.25f, 0.05f },
        { "mono-chrome", "Mono Chrome", "Black and white, hard contrast", -0.02f, 1.28f, 0.0f, 0.0f, 0.40f, 0.25f },
    };
    return table;
}

inline const Grade* findGrade (const std::string& id)
{
    for (const auto& g : grades())
        if (id == g.id)
            return &g;
    return nullptr;
}

// The export's file name for a graded photo: the photo's own stem, the grade, ".png"
// ("artist.jpg" + Stage Smoke -> "artist_stage-smoke.png").
inline std::string exportName (const std::string& sourcePath, const std::string& gradeId)
{
    auto name = sourcePath;
    const auto slash = name.find_last_of ("/\\");
    if (slash != std::string::npos)
        name = name.substr (slash + 1);
    const auto dot = name.find_last_of ('.');
    if (dot != std::string::npos)
        name = name.substr (0, dot);
    if (name.empty())
        name = "photo";
    return name + "_" + gradeId + ".png";
}
} // namespace lynx::photoshoot
