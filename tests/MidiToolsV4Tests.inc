// Round v4: the MPE MIDI transformations Glissando and LFO (core/MidiTools.h, matrix rows 45/46) and MPE Control
// (core/MpeControl.h, row 63). No Live save measures these tools, so the expected values are the laws documented
// in the headers ([MAN] definitions, [INFERRED] parameters), not Live's output.

#include "core/MidiTools.h"
#include "core/MpeControl.h"

namespace mtv4
{
inline lynx::Note note (std::int64_t start, int key, std::int64_t length, int channel = 0)
{
    lynx::Note n;
    n.start = start;
    n.length = length;
    n.key = key;
    n.channel = channel;
    return n;
}

inline float pitchAt (const lynx::Note& n, double tick)
{
    return n.curves->valueAt (lynx::NoteCurveLane::pitch, tick, n.finePitch);
}
inline float laneAt (const lynx::Note& n, lynx::NoteCurveLane lane, double tick, float fallback)
{
    return n.curves->valueAt (lane, tick, fallback);
}
inline bool near (double a, double b, double tolerance)
{
    return std::abs (a - b) <= tolerance;
}
} // namespace mtv4

TEST (mtv4_glissando_three_note_line)
{
    using namespace mtv4;
    // C - E - G, one beat each, linear glide over the first half of each note
    lynx::miditools::GlissandoOptions o;
    o.portion = 0.5f;
    o.curve = lynx::miditools::GlissandoOptions::linear;
    const auto out = lynx::miditools::glissando ({ note (0, 60, lynx::ppq), note (lynx::ppq, 64, lynx::ppq), note (2 * lynx::ppq, 67, lynx::ppq) }, o, lynx::ppq / 4);
    CHECK (out.size() == 3);
    CHECK (! out[0].curves.has()); // the first note has no predecessor: intact
    // the second note starts a minor third (the previous key) above itself: (60 - 64) * 100 = -400 cents, settling to 0
    CHECK (near (pitchAt (out[1], 0), -400.0, 0.01));
    CHECK (near (pitchAt (out[1], 240), -200.0, 0.01)); // halfway through the glide (linear)
    CHECK (near (pitchAt (out[1], 480), 0.0, 0.01));    // the glide ends at half the note
    CHECK (near (pitchAt (out[1], 900), 0.0, 0.01));
    // the third note glides from E: (64 - 67) * 100 = -300 cents
    CHECK (near (pitchAt (out[2], 0), -300.0, 0.01));
    CHECK (near (pitchAt (out[2], 480), 0.0, 0.01));
    // the notes themselves do not move
    CHECK (out[1].start == lynx::ppq && out[1].key == 64 && out[1].length == lynx::ppq);
}

TEST (mtv4_glissando_chains_are_per_channel)
{
    using namespace mtv4;
    lynx::miditools::GlissandoOptions o;
    o.portion = 0.5f;
    o.curve = lynx::miditools::GlissandoOptions::linear;
    // channel 1's note sits between channel 0's two notes in time but is not their predecessor
    const auto out = lynx::miditools::glissando ({ note (0, 60, lynx::ppq, 0), note (lynx::ppq / 2, 72, lynx::ppq, 1), note (lynx::ppq, 64, lynx::ppq, 0) }, o, lynx::ppq / 4);
    CHECK (out.size() == 3);
    const auto& other = out[1]; // sorted by time: the channel 1 note
    CHECK (other.channel == 1 && ! other.curves.has());
    CHECK (near (pitchAt (out[2], 0), -400.0, 0.01)); // channel 0 still glides 60 -> 64
}

TEST (mtv4_glissando_adds_to_existing_curve_clamped)
{
    using namespace mtv4;
    auto second = note (lynx::ppq, 60, lynx::ppq);
    lynx::NoteCurves curves;
    curves.lane (lynx::NoteCurveLane::pitch) = { { 0.0f, 4700.0f }, { 900.0f, 100.0f } };
    second.curves = curves;

    lynx::miditools::GlissandoOptions o;
    o.portion = 0.5f;
    o.curve = lynx::miditools::GlissandoOptions::linear;
    const auto out = lynx::miditools::glissando ({ note (0, 72, lynx::ppq), second }, o, lynx::ppq / 4);
    CHECK (out.size() == 2);
    // glide (72 - 60) * 100 = +1200 cents on top of 4700: clamped to the lane's +4800
    CHECK (near (pitchAt (out[1], 0), 4800.0, 0.01));
    // past the glide the old curve is unchanged
    CHECK (near (pitchAt (out[1], 900), 100.0, 0.01));
}

TEST (mtv4_lfo_sine_on_pitch_quarter_periods)
{
    using namespace mtv4;
    lynx::miditools::LfoOptions o; // sine on pitch, 1 cycle per beat, 100 cents
    const auto out = lynx::miditools::lfo ({ note (0, 60, lynx::ppq) }, o, lynx::ppq / 4);
    CHECK (out.size() == 1 && out[0].curves.has());
    CHECK (near (pitchAt (out[0], 0), 0.0, 2.0));
    CHECK (near (pitchAt (out[0], 240), 100.0, 2.0));  // a quarter period: +depth
    CHECK (near (pitchAt (out[0], 480), 0.0, 2.0));    // half: 0
    CHECK (near (pitchAt (out[0], 720), -100.0, 2.0)); // three quarters: -depth
    CHECK (near (lynx::miditools::lfoShape (lynx::miditools::LfoOptions::sine, 0.25), 1.0, 1e-9));
    CHECK (near (lynx::miditools::lfoShape (lynx::miditools::LfoOptions::triangle, 0.25), 1.0, 1e-9));
    CHECK (near (lynx::miditools::lfoShape (lynx::miditools::LfoOptions::sawUp, 0.75), 0.5, 1e-9));
    // no rate or no depth: nothing is written
    lynx::miditools::LfoOptions still;
    still.depth = 0.0;
    CHECK (! lynx::miditools::lfo ({ note (0, 60, lynx::ppq) }, still, lynx::ppq / 4)[0].curves.has());
}

TEST (mtv4_lfo_on_pressure_stays_in_unit_range)
{
    using namespace mtv4;
    auto n = note (0, 60, lynx::ppq); // modY 0.5: the pressure baseline is 0
    lynx::miditools::LfoOptions o;
    o.lane = lynx::miditools::LfoOptions::pressure;
    o.depth = 1.0; // the full swing: the negative half must clamp at 0, never leave 0..1
    const auto out = lynx::miditools::lfo ({ n }, o, lynx::ppq / 4);
    CHECK (out[0].curves.has());
    for (int tick = 0; tick <= lynx::ppq; tick += 10)
    {
        const auto v = laneAt (out[0], lynx::NoteCurveLane::pressure, tick, 0.0f);
        CHECK (v >= 0.0f && v <= 1.0f);
    }
    CHECK (near (laneAt (out[0], lynx::NoteCurveLane::pressure, 240, 0.0f), 1.0, 0.02)); // baseline 0 + depth
    CHECK (near (laneAt (out[0], lynx::NoteCurveLane::pressure, 720, 0.0f), 0.0, 0.02)); // clamped from -1
    // timbre swings around the note's Mod X
    lynx::miditools::LfoOptions t;
    t.lane = lynx::miditools::LfoOptions::timbre;
    t.depth = 0.25;
    const auto tout = lynx::miditools::lfo ({ note (0, 60, lynx::ppq) }, t, lynx::ppq / 4);
    CHECK (near (laneAt (tout[0], lynx::NoteCurveLane::timbre, 240, 0.5f), 0.75, 0.02));
    CHECK (near (laneAt (tout[0], lynx::NoteCurveLane::timbre, 720, 0.5f), 0.25, 0.02));
}

TEST (mtv4_mpe_control_neutral_is_identity)
{
    using namespace mtv4;
    lynx::NoteCurves curves;
    curves.lane (lynx::NoteCurveLane::pitch) = { { 0.0f, -500.0f }, { 480.0f, 250.0f } };
    curves.lane (lynx::NoteCurveLane::timbre) = { { 0.0f, 0.2f }, { 480.0f, 0.8f } };
    curves.lane (lynx::NoteCurveLane::pressure) = { { 0.0f, 0.3f } };
    const auto before = curves;
    const lynx::mpecontrol::Settings neutral;
    CHECK (neutral.neutral());
    lynx::mpecontrol::apply (curves, neutral);
    CHECK (curves == before); // exact identity, point for point
    CHECK (lynx::mpecontrol::shapePitchCents (100.0f, neutral) == 100.0f);
    CHECK (near (lynx::mpecontrol::shapeUnit (0.3f, neutral.timbre), 0.3, 1e-6));
}

TEST (mtv4_mpe_control_bend_scale_and_response)
{
    using namespace mtv4;
    lynx::mpecontrol::Settings s;
    s.bendScale = 0.5f;
    CHECK (near (lynx::mpecontrol::shapePitchCents (400.0f, s), 200.0, 0.01));
    CHECK (near (lynx::mpecontrol::shapePitchCents (-400.0f, s), -200.0, 0.01));
    lynx::mpecontrol::Settings wide;
    wide.bendScale = 2.0f;
    CHECK (near (lynx::mpecontrol::shapePitchCents (4800.0f, wide), 4800.0, 0.01)); // clamped to the lane range

    // value' = offset + scale * value ^ exponent
    const lynx::mpecontrol::LaneResponse affine { 0.5f, 0.25f, 1.0f };
    CHECK (near (lynx::mpecontrol::shapeUnit (0.4f, affine), 0.45, 1e-6));
    const lynx::mpecontrol::LaneResponse squared { 1.0f, 0.0f, 2.0f };
    CHECK (near (lynx::mpecontrol::shapeUnit (0.5f, squared), 0.25, 1e-6));
    CHECK (near (lynx::mpecontrol::shapeUnit (2.0f, squared), 1.0, 1e-6)); // the input clamps to 0..1 first

    lynx::NoteCurves curves;
    curves.lane (lynx::NoteCurveLane::pitch) = { { 0.0f, 400.0f } };
    curves.lane (lynx::NoteCurveLane::timbre) = { { 0.0f, 0.4f } };
    s.timbre = affine;
    lynx::mpecontrol::apply (curves, s);
    CHECK (near (curves.lane (lynx::NoteCurveLane::pitch)[0].value, 200.0, 0.01));
    CHECK (near (curves.lane (lynx::NoteCurveLane::timbre)[0].value, 0.45, 1e-6));
    CHECK (curves.lane (lynx::NoteCurveLane::pressure).empty()); // an empty lane stays empty
}
