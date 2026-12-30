#pragma once

// SoundMentor v7 (2026-12-30): the live Mentor's protocol core — the pure half of the conversation.
// The transport (the SoundMentor server minting an OpenAI Realtime client secret, the WebSocket
// through engine/LiveLink, the microphone and speakers) lives in ui/MentorLiveSession; this header
// is the wire shapes and the one law that matters, as data:
//
//   THE MENTOR POINTS, NEVER EXECUTES (gate G5, unchanged).
//   The only tool the live Mentor is given is point_at, whose targets are the guide's own hints.
//   A function call from the cloud lands here, becomes a mentorguide::Hint, and the dock lights
//   the control — the producer's hand still does every edit. There is no tool that changes the
//   project, and this layer could not execute one if it tried: it returns hints, nothing else.
//
// Wire facts (verified live against OpenAI, 2026-12-30; report in the build notes): GA Realtime,
// no beta header; audio is PCM at 24 kHz both ways ({"type":"audio/pcm","rate":24000}); the client
// secret is ephemeral (about 10 minutes) and minted per connection by the SoundMentor server —
// the member's own key never exists in the app. Plain data, no JUCE: unit-tested.

#include <cstdint>
#include <string>
#include <vector>

#include "core/MentorGuide.h"
#include "core/SoundMentorCloud.h" // jsonString / jsonEscape

namespace lynx::mentorlive
{
// The point_at tool's target words — the contract the server's Mentor instructions and the app
// both speak. Each maps onto the local guide's hint of the same meaning; anything else (a target
// this build does not know) maps to none: an unknown point is dropped, never guessed.
inline mentorguide::Hint hintForPointTarget (const std::string& target) noexcept
{
    if (target == "add_track")   return mentorguide::Hint::addTrack;
    if (target == "add_clip")    return mentorguide::Hint::addClip;
    if (target == "write_notes") return mentorguide::Hint::writeNotes;
    if (target == "press_play")  return mentorguide::Hint::pressPlay;
    if (target == "open_mixer")  return mentorguide::Hint::openMixer;
    return mentorguide::Hint::none;
}

inline const char* pointTargetName (mentorguide::Hint hint) noexcept
{
    switch (hint)
    {
        case mentorguide::Hint::addTrack:   return "add_track";
        case mentorguide::Hint::addClip:    return "add_clip";
        case mentorguide::Hint::writeNotes: return "write_notes";
        case mentorguide::Hint::pressPlay:  return "press_play";
        case mentorguide::Hint::openMixer:  return "open_mixer";
        default:                            return "";
    }
}

// The session.update the app sends right after the socket opens: it adds the one tool (the
// server minted the session with the Mentor's instructions and voice; tools ride with the
// client because pointing only makes sense against THIS app's controls). Server VAD stays on:
// the producer talks, the Mentor answers — a conversation, not a push-to-talk.
inline std::string sessionUpdateJson()
{
    return "{\"type\":\"session.update\",\"session\":{\"type\":\"realtime\","
           "\"tool_choice\":\"auto\",\"tools\":[{"
           "\"type\":\"function\",\"name\":\"point_at\","
           "\"description\":\"Point at the control the producer should use next. This only "
           "highlights the control on screen; it never presses it or changes the project.\","
           "\"parameters\":{\"type\":\"object\",\"properties\":{\"target\":{"
           "\"type\":\"string\",\"enum\":[\"add_track\",\"add_clip\",\"write_notes\","
           "\"press_play\",\"open_mixer\"]}},\"required\":[\"target\"]}}]}}";
}

// The project context the app hands the Mentor: at the start of the session and again whenever
// it changes. Sent as a conversation item (a user-role text item the instructions tell the
// Mentor to treat as silent context, never to read aloud).
struct ProjectContext
{
    std::string projectTitle;
    double tempo = 0.0; // BPM, 0 = unknown
    int channels = 0;
    int clips = 0;
    int notes = 0;
    bool playing = false;
    std::string selectedChannel; // "" = none selected
};

inline std::string contextText (const ProjectContext& c)
{
    std::string out = "[context] Project: ";
    out += c.projectTitle.empty() ? "Untitled" : c.projectTitle;
    out += ". Tempo: ";
    out += c.tempo > 0.0 ? std::to_string ((int) (c.tempo + 0.5)) + " BPM" : "unknown";
    out += ". Instrument channels: " + std::to_string (c.channels)
         + ". Arrangement clips: " + std::to_string (c.clips)
         + ". Notes written: " + std::to_string (c.notes)
         + (c.playing ? ". The track is playing." : ". The transport is stopped.");
    if (! c.selectedChannel.empty())
        out += " Selected channel: " + c.selectedChannel + ".";
    return out;
}

inline std::string contextItemJson (const ProjectContext& c)
{
    return "{\"type\":\"conversation.item.create\",\"item\":{\"type\":\"message\","
           "\"role\":\"user\",\"content\":[{\"type\":\"input_text\",\"text\":"
         + smcloud::jsonString (contextText (c)) + "}]}}";
}

// The function_call_output that closes a point_at call: the app confirms the highlight happened
// (or that the target is not on screen) — information for the Mentor, never an action taken.
inline std::string functionOutputJson (const std::string& callId, bool pointed)
{
    return "{\"type\":\"conversation.item.create\",\"item\":{\"type\":\"function_call_output\","
           "\"call_id\":" + smcloud::jsonString (callId) + ",\"output\":"
         + smcloud::jsonString (pointed ? "{\"pointed\":true}" : "{\"pointed\":false}") + "}}";
}

// --- PCM at the session's rate (24 kHz mono PCM16 on the wire) --------------------------------
// The device side runs at the machine's rate; these convert and resample linearly. Deliberately
// simple: the Mentor's voice and the producer's voice, not a mastering chain.

inline std::vector<std::int16_t> floatsToPcm16 (const float* samples, std::size_t count)
{
    std::vector<std::int16_t> out (count);
    for (std::size_t i = 0; i < count; ++i)
    {
        const float v = samples[i] < -1.0f ? -1.0f : samples[i] > 1.0f ? 1.0f : samples[i];
        out[i] = (std::int16_t) (v * 32767.0f);
    }
    return out;
}

inline void pcm16ToFloats (const std::int16_t* samples, std::size_t count, float* out)
{
    for (std::size_t i = 0; i < count; ++i)
        out[i] = (float) samples[i] / 32768.0f;
}

// Linear-interpolating resample of one mono stream (inRate -> outRate). Keeps no state between
// calls: callers feed it whole chunks; a fractional click at a chunk seam is acceptable here.
inline std::vector<float> resampleMono (const float* in, std::size_t inCount, double inRate, double outRate)
{
    if (inCount == 0 || inRate <= 0.0 || outRate <= 0.0)
        return {};
    if (inRate == outRate)
        return std::vector<float> (in, in + inCount);
    const auto outCount = (std::size_t) ((double) inCount * outRate / inRate);
    std::vector<float> out (outCount);
    const double step = inRate / outRate;
    for (std::size_t i = 0; i < outCount; ++i)
    {
        const double pos = (double) i * step;
        const auto base = (std::size_t) pos;
        const double frac = pos - (double) base;
        const float a = in[base];
        const float b = in[base + 1 < inCount ? base + 1 : base];
        out[i] = (float) (a + (b - a) * frac);
    }
    return out;
}
} // namespace lynx::mentorlive
