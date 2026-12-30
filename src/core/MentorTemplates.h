#pragma once

// SoundMentor Mentor v1 (2026-12-29): the genre templates of the guided arrival — «What are we producing
// today?». The data comes from the house research (TEMPLATES-RESEARCH.md, 2026-12-28: Beatport chart data,
// label listings and producer arrangement deconstructions of 2025 releases), one draft spec per genre.
// Templates are suggestions and starting points, never limits: the structure is drawn in the arrangement
// (one Playlist marker per section), the channels stand ready on their own instrument tracks, the tempo
// is set — and every number can be bent by the producer afterwards.
//
// buildSong mirrors core/TrackOnly.h's linearTemplate(): the same house recipe (Song mode, the default
// mixer, the master limiter, one pattern, one instrument track per channel owning its clips), extended
// with the template's tempo, channels, named returns and section markers. Plain core data and edits:
// no JUCE, no network, no account — the guided arrival works fully offline (the exit clause: the DAW
// and the projects work without a subscription).

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include "core/Song.h"
#include "core/TrackOnly.h"

namespace lynx::mentortemplates
{
struct Section
{
    const char* name; // the Playlist marker's name (the research's arrangement map)
    int bars = 0;     // the section's length in bars; sections are contiguous, in order
};

struct ChannelSpec
{
    const char* name;
    InstrumentKind kind = InstrumentKind::synth;
    float volume = 0.8f;
};

struct Template
{
    const char* id;   // stable key ("peak-time"); never renamed once shipped
    const char* name; // shown in the arrival ("Peak-Time")
    int bpm = 124;
    std::vector<Section> sections;
    std::vector<ChannelSpec> channels;   // instrument channels, in rack order
    std::vector<const char*> returns;    // named returns, placed on free mixer inserts (not channels)
};

struct Genre
{
    const char* id;      // "techno"
    const char* name;    // "Techno"
    const char* tagline; // the arrival card's line
    int bpm = 124;       // the genre's headline tempo (its first template's)
    std::vector<Template> templates;
};

inline int totalBars (const Template& t) noexcept
{
    int bars = 0;
    for (const auto& s : t.sections)
        bars += s.bars;
    return bars;
}

// The first bar (1-based) of section `index`.
inline int startBar (const Template& t, std::size_t index) noexcept
{
    int bar = 1;
    for (std::size_t i = 0; i < index && i < t.sections.size(); ++i)
        bar += t.sections[i].bars;
    return bar;
}

inline const std::vector<Genre>& genres()
{
    using IK = InstrumentKind;
    static const std::vector<Genre> table {
        { "psytrance", "Psytrance", "Rolling bass and long journeys", 142,
          {
              { "full-on", "Full-On", 142,
                { { "INTRO", 32 }, { "BUILD 1", 32 }, { "BREAKDOWN 1", 32 }, { "DROP 1", 64 },
                  { "BREAKDOWN 2", 32 }, { "PEAK", 64 }, { "BUILD-DOWN", 32 }, { "OUTRO", 32 } },
                { { "Kick", IK::kick, 0.9f }, { "Bass Rolling", IK::synth, 0.85f }, { "Bass Sub", IK::synth, 0.8f },
                  { "Clap", IK::clap, 0.8f }, { "Closed Hat", IK::hat, 0.7f }, { "Open Hat", IK::hat, 0.7f },
                  { "Shaker", IK::sampler, 0.65f }, { "Ride", IK::sampler, 0.6f }, { "Perc Loop", IK::sampler, 0.7f },
                  { "Perc FX", IK::sampler, 0.6f }, { "Lead Main", IK::synth, 0.8f }, { "Acid Line", IK::synth, 0.75f },
                  { "Arp Sequence", IK::synth, 0.7f }, { "Pad", IK::synth, 0.65f }, { "Atmosphere", IK::sampler, 0.6f },
                  { "Vocal Sample", IK::sampler, 0.75f }, { "FX Riser", IK::sampler, 0.6f }, { "FX Sweeps", IK::sampler, 0.6f } },
                { "Delay Return", "Reverb Return" } },
              { "progressive-psy", "Progressive Psy", 138,
                { { "INTRO", 32 }, { "BUILD 1", 32 }, { "BREAKDOWN 1", 32 }, { "GROOVE", 64 },
                  { "BREAKDOWN 2", 32 }, { "PEAK", 64 }, { "OUTRO", 32 } },
                { { "Kick", IK::kick, 0.9f }, { "Bass Rolling", IK::synth, 0.85f }, { "Bass Sub", IK::synth, 0.8f },
                  { "Clap", IK::clap, 0.8f }, { "Closed Hat", IK::hat, 0.7f }, { "Open Hat", IK::hat, 0.7f },
                  { "Shaker", IK::sampler, 0.65f }, { "Perc Loop", IK::sampler, 0.7f }, { "Lead Main", IK::synth, 0.8f },
                  { "Arp Sequence", IK::synth, 0.7f }, { "Pad", IK::synth, 0.65f }, { "Atmosphere", IK::sampler, 0.6f },
                  { "Vocal Sample", IK::sampler, 0.75f }, { "FX Riser", IK::sampler, 0.6f } },
                { "Delay Return", "Reverb Return" } },
          } },
        { "techno", "Techno", "Hypnotic, driving, peak-time", 132,
          {
              { "peak-time", "Peak-Time", 132,
                { { "INTRO", 32 }, { "GROOVE BUILD", 32 }, { "DROP 1", 32 }, { "BREAKDOWN", 32 },
                  { "BUILD", 16 }, { "MAIN DROP", 64 }, { "OUTRO", 32 } },
                { { "Kick Main", IK::kick, 0.9f }, { "Kick Sub Layer", IK::kick, 0.7f }, { "Bass", IK::synth, 0.85f },
                  { "Open Hat", IK::hat, 0.7f }, { "Closed Hat", IK::hat, 0.7f }, { "Shaker", IK::sampler, 0.65f },
                  { "Clap", IK::clap, 0.8f }, { "Ride", IK::sampler, 0.6f }, { "Perc Loop 1", IK::sampler, 0.7f },
                  { "Perc Loop 2", IK::sampler, 0.65f }, { "Synth Riff", IK::synth, 0.8f }, { "Acid Line", IK::synth, 0.75f },
                  { "Pad Drone", IK::synth, 0.6f }, { "Vocal Shots", IK::sampler, 0.75f }, { "FX Noise", IK::sampler, 0.6f } },
                { "Rumble", "Delay Throw", "Reverb Return" } },
              { "melodic", "Melodic", 124,
                { { "INTRO", 32 }, { "GROOVE BUILD", 32 }, { "DROP 1", 32 }, { "BREAKDOWN", 64 },
                  { "BUILD", 16 }, { "MAIN DROP", 64 }, { "OUTRO", 32 } },
                { { "Kick Main", IK::kick, 0.9f }, { "Kick Sub Layer", IK::kick, 0.7f }, { "Bass", IK::synth, 0.85f },
                  { "Open Hat", IK::hat, 0.7f }, { "Closed Hat", IK::hat, 0.7f }, { "Shaker", IK::sampler, 0.65f },
                  { "Clap", IK::clap, 0.8f }, { "Ride", IK::sampler, 0.6f }, { "Perc Loop", IK::sampler, 0.7f },
                  { "Synth Riff", IK::synth, 0.8f }, { "Arp", IK::synth, 0.7f }, { "Pad Drone", IK::synth, 0.6f },
                  { "Vocal Lead", IK::sampler, 0.8f }, { "Vocal Shots", IK::sampler, 0.7f }, { "FX Noise", IK::sampler, 0.6f } },
                { "Rumble", "Delay Throw", "Reverb Return" } },
              { "hard", "Hard", 145,
                { { "INTRO", 32 }, { "GROOVE BUILD", 32 }, { "DROP 1", 32 }, { "BREAKDOWN", 16 },
                  { "BUILD", 16 }, { "MAIN DROP", 64 }, { "OUTRO", 32 } },
                { { "Kick Main", IK::kick, 0.9f }, { "Kick Sub Layer", IK::kick, 0.7f }, { "Bass", IK::synth, 0.85f },
                  { "Open Hat", IK::hat, 0.7f }, { "Closed Hat", IK::hat, 0.7f }, { "Shaker", IK::sampler, 0.65f },
                  { "Clap", IK::clap, 0.8f }, { "Ride", IK::sampler, 0.6f }, { "Perc Loop 1", IK::sampler, 0.7f },
                  { "Perc Loop 2", IK::sampler, 0.65f }, { "Synth Riff", IK::synth, 0.8f }, { "Acid Line", IK::synth, 0.75f },
                  { "Vocal Shots", IK::sampler, 0.75f }, { "FX Noise", IK::sampler, 0.6f } },
                { "Rumble", "Reverb Return" } },
          } },
        { "house", "House", "Piano, chords and the vocal hook", 124,
          {
              { "classic", "Classic", 124,
                { { "INTRO", 32 }, { "GROOVE", 32 }, { "BREAKDOWN 1", 16 }, { "BUILD 1", 8 }, { "DROP 1", 32 },
                  { "BREAKDOWN 2", 16 }, { "BUILD 2", 8 }, { "DROP 2", 32 }, { "OUTRO", 16 } },
                { { "Kick", IK::kick, 0.9f }, { "Clap", IK::clap, 0.8f }, { "Snare Layer", IK::snare, 0.7f },
                  { "Closed Hat", IK::hat, 0.7f }, { "Open Hat", IK::hat, 0.7f }, { "Shaker", IK::sampler, 0.65f },
                  { "Perc Loop", IK::sampler, 0.7f }, { "Crash", IK::sampler, 0.6f }, { "Bass", IK::synth, 0.85f },
                  { "Piano Chords", IK::synth, 0.8f }, { "Organ Stab", IK::synth, 0.75f }, { "Pad Strings", IK::synth, 0.65f },
                  { "Lead Pluck", IK::synth, 0.75f }, { "Vocal Lead", IK::sampler, 0.85f }, { "Vocal Chops", IK::sampler, 0.75f },
                  { "FX Riser", IK::sampler, 0.6f } },
                { "Delay Throw", "Reverb Return" } },
              { "tech-house", "Tech House", 126,
                { { "INTRO", 32 }, { "GROOVE", 32 }, { "BREAKDOWN 1", 16 }, { "BUILD 1", 8 }, { "DROP 1", 32 },
                  { "BREAKDOWN 2", 16 }, { "BUILD 2", 8 }, { "DROP 2", 32 }, { "OUTRO", 32 } },
                { { "Kick", IK::kick, 0.9f }, { "Clap", IK::clap, 0.8f }, { "Snare Layer", IK::snare, 0.7f },
                  { "Closed Hat", IK::hat, 0.7f }, { "Open Hat", IK::hat, 0.7f }, { "Shaker", IK::sampler, 0.65f },
                  { "Perc Loop 1", IK::sampler, 0.7f }, { "Perc Loop 2", IK::sampler, 0.65f }, { "Crash", IK::sampler, 0.6f },
                  { "Rolling Bass", IK::synth, 0.85f }, { "Bass Sub", IK::synth, 0.8f }, { "Stab Hook", IK::synth, 0.8f },
                  { "Pad Strings", IK::synth, 0.65f }, { "Vocal Lead", IK::sampler, 0.85f }, { "Vocal Chops", IK::sampler, 0.75f },
                  { "FX Riser", IK::sampler, 0.6f } },
                { "Delay Throw", "Reverb Return" } },
          } },
        { "dubstep", "Dubstep", "Half-time drops and growl bass", 140,
          {
              { "festival", "Festival", 140,
                { { "INTRO", 16 }, { "BUILD 1", 8 }, { "DROP 1", 32 }, { "BREAKDOWN", 16 },
                  { "BUILD 2", 8 }, { "DROP 2 SWITCH-UP", 32 }, { "OUTRO", 16 } },
                { { "Kick Top", IK::kick, 0.9f }, { "Kick Sub", IK::kick, 0.8f }, { "Snare Main", IK::snare, 0.85f },
                  { "Snare Layer", IK::snare, 0.7f }, { "Closed Hat", IK::hat, 0.7f }, { "Open Hat", IK::hat, 0.7f },
                  { "Perc Fills", IK::sampler, 0.65f }, { "Sub Bass", IK::synth, 0.9f }, { "Growl Main", IK::synth, 0.85f },
                  { "Growl Top", IK::synth, 0.75f }, { "Bass Alt", IK::synth, 0.8f }, { "Bass Answer", IK::synth, 0.8f },
                  { "Lead Pluck", IK::synth, 0.75f }, { "Pad Chords", IK::synth, 0.65f }, { "Vocal One-Shots", IK::sampler, 0.8f },
                  { "Vocal Chops", IK::sampler, 0.75f }, { "FX Riser", IK::sampler, 0.6f }, { "FX Impact", IK::sampler, 0.7f },
                  { "FX Downlifter", IK::sampler, 0.6f } },
                { "Reverb Return" } },
              { "uk-club", "UK Club", 140,
                { { "INTRO", 32 }, { "BUILD 1", 16 }, { "DROP 1", 32 }, { "BREAKDOWN", 16 },
                  { "BUILD 2", 8 }, { "DROP 2", 32 }, { "OUTRO", 32 } },
                { { "Kick", IK::kick, 0.9f }, { "Snare", IK::snare, 0.85f }, { "Closed Hat", IK::hat, 0.7f },
                  { "Open Hat", IK::hat, 0.7f }, { "Perc", IK::sampler, 0.65f }, { "Sub Bass", IK::synth, 0.9f },
                  { "Growl Main", IK::synth, 0.85f }, { "Bass Alt", IK::synth, 0.8f }, { "Lead Pluck", IK::synth, 0.75f },
                  { "Pad", IK::synth, 0.65f }, { "Vocal Chops", IK::sampler, 0.75f }, { "FX Riser", IK::sampler, 0.6f },
                  { "FX Impact", IK::sampler, 0.7f } },
                { "Reverb Return" } },
          } },
        { "progressive", "Progressive House", "Slow builds, one long emotional break", 124,
          {
              { "club", "Club", 124,
                { { "INTRO", 32 }, { "GROOVE", 16 }, { "TEASE", 16 }, { "BREAKDOWN", 48 }, { "BUILD", 16 },
                  { "MAIN DROP", 32 }, { "BREATHER", 16 }, { "REPRISE", 16 }, { "OUTRO", 32 } },
                { { "Kick", IK::kick, 0.9f }, { "Sub Bass", IK::synth, 0.85f }, { "Bass Rolling", IK::synth, 0.8f },
                  { "Closed Hat", IK::hat, 0.7f }, { "Open Hat", IK::hat, 0.7f }, { "Shaker", IK::sampler, 0.65f },
                  { "Clap", IK::clap, 0.8f }, { "Perc Loop", IK::sampler, 0.7f }, { "Arp Pluck", IK::synth, 0.75f },
                  { "Pad 1", IK::synth, 0.65f }, { "Pad 2", IK::synth, 0.6f }, { "Chords", IK::synth, 0.75f },
                  { "Lead", IK::synth, 0.8f }, { "Strings Texture", IK::synth, 0.6f }, { "Vocal Texture", IK::sampler, 0.65f },
                  { "FX Sweep", IK::sampler, 0.6f }, { "Reverse Crash", IK::sampler, 0.6f } },
                { "Delay Throw", "Reverb Return" } },
              { "festival", "Festival", 126,
                { { "INTRO", 16 }, { "GROOVE", 16 }, { "VERSE", 16 }, { "BREAKDOWN", 32 }, { "BUILD", 8 },
                  { "DROP", 32 }, { "OUTRO", 16 } },
                { { "Kick", IK::kick, 0.9f }, { "Sub Bass", IK::synth, 0.85f }, { "Bass", IK::synth, 0.8f },
                  { "Closed Hat", IK::hat, 0.7f }, { "Open Hat", IK::hat, 0.7f }, { "Shaker", IK::sampler, 0.65f },
                  { "Clap", IK::clap, 0.8f }, { "Perc Loop", IK::sampler, 0.7f }, { "Arp Pluck", IK::synth, 0.75f },
                  { "Pad", IK::synth, 0.65f }, { "Chords", IK::synth, 0.75f }, { "Lead", IK::synth, 0.8f },
                  { "Vocal Lead", IK::sampler, 0.85f }, { "FX Sweep", IK::sampler, 0.6f } },
                { "Delay Throw", "Reverb Return" } },
          } },
    };
    return table;
}

inline const Genre* findGenre (const std::string& id)
{
    for (const auto& g : genres())
        if (id == g.id)
            return &g;
    return nullptr;
}

inline const Template* findTemplate (const Genre& genre, const std::string& id)
{
    for (const auto& t : genre.templates)
        if (id == t.id)
            return &t;
    return nullptr;
}

// "Start from scratch": the Linear mode's own empty template, exactly as the mode's New path builds it.
inline Song buildScratchSong()
{
    return trackonly::linearTemplate();
}

// The guided arrival's project for one template: tempo set, the template's channels on their own
// instrument tracks (each owning its clips, the Linear rule), the named returns on the free inserts
// after the channels, the master limiter, and one Playlist marker per section at its first bar.
inline Song buildSong (const Genre&, const Template& t)
{
    Song song;
    song.mode = PlayMode::song; // (the arrangement is the home screen in Linear mode)
    song.bpm = (double) t.bpm;
    const int channelCount = (int) t.channels.size();
    song.mixer = Song::defaultMixer (std::max (16, channelCount + (int) t.returns.size()));
    for (const auto& spec : t.channels)
    {
        ChannelDef c;
        c.name = spec.name;
        c.instrument = spec.kind;
        c.volume = spec.volume;
        song.channels.push_back (c);
    }
    for (std::size_t i = 0; i < song.channels.size(); ++i)
        song.channels[i].mixerTrack = (int) i + 1;
    // the named returns on the free inserts after the channels (fed by sends the producer adds, as in FL)
    for (std::size_t r = 0; r < t.returns.size(); ++r)
        song.mixer[(std::size_t) channelCount + 1 + r].name = t.returns[r];
    // the master limiter the default project carries
    EffectSlot limiter;
    limiter.kind = EffectKind::limiter;
    limiter.params = { 11.7f / 12.0f, 0.0f, 0.5f };
    song.mixer[0].effects.push_back (limiter);
    auto& p = song.patterns.emplace_back();
    p.name = "Pattern 1";
    for (int c = 0; c < channelCount; ++c)
        if (const auto track = trackmodes::assignToNewInstrumentTrack (song, c); track >= 0)
            song.playlistTracks[(std::size_t) track].ownClips = true;
    // the structure, drawn in the arrangement: one plain marker per section at its first bar
    const auto barTicks = song.barTicks();
    int bar = 1;
    for (const auto& s : t.sections)
    {
        Marker m;
        m.tick = (std::int64_t) (bar - 1) * barTicks;
        m.name = s.name;
        m.action = Marker::none;
        song.addMarker (m);
        bar += s.bars;
    }
    return song;
}

// Index-based entry for the arrival UI; an out-of-range pick falls back to scratch rather than crashing.
inline Song buildSong (int genreIndex, int templateIndex)
{
    const auto& table = genres();
    if (genreIndex < 0 || genreIndex >= (int) table.size())
        return buildScratchSong();
    const auto& genre = table[(std::size_t) genreIndex];
    if (templateIndex < 0 || templateIndex >= (int) genre.templates.size())
        return buildScratchSong();
    return buildSong (genre, genre.templates[(std::size_t) templateIndex]);
}
} // namespace lynx::mentortemplates
