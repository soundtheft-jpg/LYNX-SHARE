#pragma once

// SoundMentor v6 (2026-12-29): The Filter's local analysis. The Filter's promise is a match: the
// artist's finished track against the labels that fit it (labels free forever, the artist pays —
// the match is the product). The live matching against real labels is the SoundMentor cloud's layer
// and does not exist yet; what CAN be done honestly on this machine, and is done here, is the local
// half: read the project's own numbers (tempo, length, structure, how much is actually in it) and
// score them against LOCAL STYLE PROFILES — the shapes of releases that kinds of labels sign, kept
// as data in this header. The report names its profiles as profiles, never as real labels, and every
// score carries its reasons in plain words, so the producer sees what to fix before the track ever
// leaves the machine. No network, no account, no invented label connections.

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace lynx::filtermatch
{
// The project's own numbers, read by the room from the Song (the analysis reads; it never edits).
struct ProjectStats
{
    double bpm = 0.0;
    int bars = 0;         // the arrangement's length
    int tracks = 0;       // channels in the project
    int clips = 0;        // clips in the arrangement
    int notes = 0;        // MIDI notes across the patterns in use
    int sections = 0;     // arrangement markers / sections
    bool hasVocal = false; // a channel named like a vocal (the Booth's takes included)
};

// A shape of release a kind of label signs. Local data, in words: NOT a real label.
struct Profile
{
    const char* id;
    const char* name;      // the profile's name (a style profile, never a real label's name)
    const char* style;     // the sound it signs, in words
    double bpmLo = 0.0, bpmHi = 0.0;
    int minBars = 0;       // releases shorter than this read as demos to this profile
    int idealSections = 0; // the structure's sweet spot (intro/build/drop/...)
};

inline const std::vector<Profile>& profiles()
{
    static const std::vector<Profile> table {
        { "peak-techno", "Peak-time techno profile", "Driving techno for big rooms", 128.0, 138.0, 160, 6 },
        { "melodic-house", "Melodic house & techno profile", "Melodic, emotional, long arcs", 118.0, 126.0, 192, 7 },
        { "tech-house", "Tech house profile", "Groove-first club house", 122.0, 130.0, 128, 5 },
        { "deep-house", "Deep / minimal house profile", "Deep, warm, stripped back", 118.0, 124.0, 192, 5 },
        { "psytrance", "Psytrance profile", "Fast, rolling, full-on energy", 138.0, 148.0, 224, 7 },
        { "dubstep", "Festival dubstep profile", "Heavy drops, short and loud", 138.0, 152.0, 96, 5 },
        { "progressive", "Progressive house profile", "Big melodies, festival arcs", 122.0, 130.0, 160, 6 },
    };
    return table;
}

struct Fit
{
    const Profile* profile = nullptr;
    int score = 0; // 0..100
    std::vector<std::string> reasons; // every part of the score, in plain words
};

// "132" for 132.0, "124.5" for 124.5 — the report's numbers read like a producer wrote them.
inline std::string trimNumber (double v)
{
    const auto rounded = std::lround (v);
    if (std::abs (v - (double) rounded) < 0.05)
        return std::to_string (rounded);
    auto s = std::to_string (std::lround (v * 10.0) / 10.0);
    return s.substr (0, s.find ('.') + 2);
}

// Score one project against one profile. Deterministic; the reasons always add up to the score's
// story (tempo up to 40, length up to 25, structure up to 20, substance up to 15).
inline Fit scoreAgainst (const ProjectStats& p, const Profile& profile)
{
    Fit fit;
    fit.profile = &profile;
    int score = 0;

    // tempo (40): inside the range is the whole 40; outside it fades over 6 BPM
    if (p.bpm >= profile.bpmLo && p.bpm <= profile.bpmHi)
    {
        score += 40;
        fit.reasons.push_back ("Tempo fits: " + trimNumber (p.bpm) + " BPM sits inside this profile's "
                               + trimNumber (profile.bpmLo) + "–" + trimNumber (profile.bpmHi) + " range.");
    }
    else
    {
        const double outside = p.bpm < profile.bpmLo ? profile.bpmLo - p.bpm : p.bpm - profile.bpmHi;
        const int tempoScore = (int) std::lround (40.0 * std::max (0.0, 1.0 - outside / 6.0));
        score += tempoScore;
        fit.reasons.push_back ("Tempo is " + trimNumber (p.bpm) + " BPM; this profile signs "
                               + trimNumber (profile.bpmLo) + "–" + trimNumber (profile.bpmHi)
                               + (tempoScore > 0 ? " — close, worth a nudge." : " — a different world."));
    }

    // length (25): at or past the profile's floor is full; shorter fades linearly
    if (p.bars >= profile.minBars)
    {
        score += 25;
        fit.reasons.push_back ("Length fits: " + std::to_string (p.bars) + " bars is a full release here.");
    }
    else
    {
        const int lengthScore = profile.minBars > 0 ? (int) std::lround (25.0 * p.bars / profile.minBars) : 0;
        score += lengthScore;
        fit.reasons.push_back ("Length: " + std::to_string (p.bars) + " bars reads as a demo to this profile; "
                               + std::to_string (profile.minBars) + "+ bars is a release.");
    }

    // structure (20): the section count against the profile's sweet spot
    {
        const int distance = std::abs (p.sections - profile.idealSections);
        const int structureScore = std::max (0, 20 - 5 * distance);
        score += structureScore;
        fit.reasons.push_back (distance == 0
            ? "Structure fits: " + std::to_string (p.sections) + " sections is this profile's shape."
            : "Structure: " + std::to_string (p.sections) + " sections; this profile's releases usually run "
                  + std::to_string (profile.idealSections) + ".");
    }

    // substance (15): is there actually a track in it — clips and notes, not an empty grid
    {
        const int substance = (p.clips >= 8 ? 8 : p.clips) + (p.notes >= 64 ? 7 : (int) std::lround (7.0 * p.notes / 64.0));
        score += substance;
        fit.reasons.push_back (substance >= 12
            ? "The arrangement is full: " + std::to_string (p.clips) + " clips, " + std::to_string (p.notes) + " notes."
            : "The arrangement is still thin: " + std::to_string (p.clips) + " clips, " + std::to_string (p.notes)
                  + " notes — finish the track before matching it.");
    }

    fit.score = std::min (100, score);
    return fit;
}

// The whole report: every profile, best first.
inline std::vector<Fit> analyse (const ProjectStats& p)
{
    std::vector<Fit> out;
    for (const auto& profile : profiles())
        out.push_back (scoreAgainst (p, profile));
    std::sort (out.begin(), out.end(), [] (const Fit& a, const Fit& b) { return a.score > b.score; });
    return out;
}
} // namespace lynx::filtermatch
