#pragma once

// SoundMentor Mentor v1 (2026-12-29): the local guide — the Mentor's pointing hand inside the Studio.
// The golden rule (POLICIA-MALO-QA, gate G5): the Mentor POINTS, never executes. This engine only ever
// answers one question — "what should glow next?" — from a plain snapshot of the project. It holds no
// Song, touches no parameter, cuts no clip: accepting a hint changes nothing by itself; every change
// is made by the producer's own hand. «La IA te ayuda a ser un mejor productor, no produce por ti.»
//
// Fully local and deterministic: the same snapshot always yields the same hint, with no network, no
// account and no subscription (the exit clause). The live conversation — voice, vision, the Mentor
// talking back — is the SoundMentor cloud's layer (core/MentorCloud.h); it is not faked here.

namespace lynx::mentorguide
{
enum class Mode
{
    mentor,   // the guide points at the next step
    solo,     // the guide is silent: nothing ever glows
    analysis, // track analysis: the summary lives on the SoundMentor cloud (not connected in this build)
};

enum class Hint
{
    none,      // nothing to point at right now
    addTrack,  // no instrument channels yet → the Playlist / add-track control
    addClip,   // channels but no arrangement clips → the Playlist
    writeNotes,// clips but no notes anywhere → the Piano roll
    pressPlay, // notes exist and the transport is stopped → Play
    openMixer, // it is playing → the Mixer
    analysis,  // analysis mode: the (cloud) analysis entry
};

// A plain snapshot of the project, taken by the caller (the app reads its engine; the tests build one).
struct Snapshot
{
    int channels = 0; // instrument channels in the project
    int clips = 0;    // clips in the arrangement
    int notes = 0;    // notes across the project's patterns
    bool playing = false;
};

// The next thing to point at. The order is the producer's first hour: an instrument, a clip to hold the
// music, notes in the clip, a listen, then the balance. Solo never points; Analysis always answers
// the analysis entry (whose summary itself is the cloud's, honestly labelled in the UI).
inline Hint nextHint (Mode mode, const Snapshot& s) noexcept
{
    if (mode == Mode::solo)
        return Hint::none;
    if (mode == Mode::analysis)
        return Hint::analysis;
    if (s.channels <= 0)
        return Hint::addTrack;
    if (s.clips <= 0)
        return Hint::addClip;
    if (s.notes <= 0)
        return Hint::writeNotes;
    if (! s.playing)
        return Hint::pressPlay;
    return Hint::openMixer;
}

// The Mentor's current line for a hint (English; the UI translates it like every other string).
inline const char* lineFor (Hint hint) noexcept
{
    switch (hint)
    {
        case Hint::addTrack:   return "No instruments yet — add your first track and we build from there.";
        case Hint::addClip:    return "Now give that track a clip in the arrangement.";
        case Hint::writeNotes: return "The clip is empty — open it and write some notes.";
        case Hint::pressPlay:  return "Ready when you are — press play and listen.";
        case Hint::openMixer:  return "It is playing. Open the mixer and balance what you hear.";
        case Hint::analysis:   return "Track analysis runs on the SoundMentor cloud.";
        case Hint::none:       return "I am here when you need me.";
    }
    return "I am here when you need me.";
}

// The mode's name for the dock's label ("THE MENTOR · MENTOR" reads odd; the dock shows the mode word).
inline const char* modeName (Mode mode) noexcept
{
    switch (mode)
    {
        case Mode::mentor:   return "MENTOR";
        case Mode::solo:     return "SOLO";
        case Mode::analysis: return "TRACK ANALYSIS";
    }
    return "MENTOR";
}
} // namespace lynx::mentorguide
