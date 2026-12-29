// V4 generate block: the Euclidean generator's four voices (matrix row 57 — Live's Euclidean is one voice, LYNX's
// was too) and the Browser's auto-tagging (row 159, core/AutoTag.h). The expected Euclidean hits below are worked
// out by hand from notetools::euclideanHit's law, hit (steps, pulses, rotation, step) iff
// (((step + rotation) mod steps) * pulses) mod steps < pulses:
//   (8, 3, 0): multiples 0,3,6,1,4,7,2,5 -> hits at steps {0, 3, 6}
//   (5, 2, 1): shifted steps 1,2,3,4,0 -> multiples 2,4,1,3,0 -> hits at steps {2, 4}
//   (8, 3, 1): shifted steps 1..7,0 -> hits where the shifted step is in {0, 3, 6} -> steps {2, 5, 7}
//   (16, 1, 0): only step 0; (4, 4, 0): every step.

#include "core/AutoTag.h"
#include "core/MidiGenerate.h"

namespace genv4
{
inline lynx::midigen::Context bar()
{
    lynx::midigen::Context c;
    c.from = 0;
    c.to = 4 * lynx::ppq;
    c.channel = 0;
    c.grid = lynx::ppq / 4;
    c.seed = 7;
    return c;
}

// The step indices (in 1/16 steps from the range's start) at which `key` sounds, ascending.
inline std::vector<int> stepsOf (const lynx::midigen::Notes& notes, int key)
{
    std::vector<int> steps;
    for (const auto& n : notes)
        if (n.key == key)
            steps.push_back ((int) (n.start / (lynx::ppq / 4)));
    return steps;
}

inline const lynx::autotag::Tag* findTag (const std::vector<lynx::autotag::Tag>& tags, const char* name)
{
    for (const auto& t : tags)
        if (t.name == name)
            return &t;
    return nullptr;
}
} // namespace genv4

TEST (genv4_euclid_no_voices_is_the_old_law)
{
    using namespace lynx::midigen;
    EuclidOptions o; // division 1/16, pitch 36, velocity 100 by default
    o.steps = 8;
    o.density = 3;
    o.rotation = 0;
    const auto out = euclid (o, genv4::bar());
    // (8, 3, 0) hits steps {0, 3, 6} of every 8, over a 16-step bar: {0, 3, 6, 8, 11, 14}
    CHECK ((genv4::stepsOf (out, 36) == std::vector<int> { 0, 3, 6, 8, 11, 14 }));
    CHECK (out.size() == 6);
    for (const auto& n : out)
        CHECK (n.length == lynx::ppq / 4 && n.velocity == 100.0f / 127.0f && n.channel == 0);
}

TEST (genv4_euclid_all_sentinel_voice_equals_no_voices)
{
    using namespace lynx::midigen;
    EuclidOptions o;
    o.steps = 8;
    o.density = 3;
    const auto plain = euclid (o, genv4::bar());
    o.voices = { EuclidVoice {} }; // key -1, steps 0, density -1, rotation 0: every field reads "global"
    CHECK (euclid (o, genv4::bar()) == plain);
}

TEST (genv4_euclid_four_voices)
{
    using namespace lynx::midigen;
    EuclidOptions o; // globals: steps 8, density 3, rotation 0, pitch 36
    o.steps = 8;
    o.density = 3;
    o.rotation = 0;
    o.pitch = 36;
    o.voices = {
        { 38, 0, -1, 0 },  // global steps/density at key 38: {0, 3, 6} per 8
        { -1, 5, 2, 1 },   // global key 36, (5, 2, 1): {2, 4} per 5
        { 42, 4, 4, 0 },   // every step
        { 45, 16, 1, 0 },  // step 0 only
        { 50, 16, 16, 0 }, // a fifth voice: past the cap of four, never played
    };
    const auto out = euclid (o, genv4::bar());
    CHECK (out.size() == 6 + 6 + 16 + 1);
    CHECK ((genv4::stepsOf (out, 38) == std::vector<int> { 0, 3, 6, 8, 11, 14 }));
    CHECK ((genv4::stepsOf (out, 36) == std::vector<int> { 2, 4, 7, 9, 12, 14 }));
    CHECK (genv4::stepsOf (out, 42).size() == 16);
    CHECK ((genv4::stepsOf (out, 45) == std::vector<int> { 0 }));
    CHECK (genv4::stepsOf (out, 50).empty());
    // time order, voices in declared order within a step: at step 0 voices A, C and D sound (B rests)
    CHECK (out[0].start == 0 && out[0].key == 38 && out[1].start == 0 && out[1].key == 42
           && out[2].start == 0 && out[2].key == 45);
    // no undue overlaps: no (start, key) pair repeats, and starts never decrease
    for (std::size_t i = 1; i < out.size(); ++i)
        CHECK (out[i].start >= out[i - 1].start);
    for (std::size_t i = 0; i < out.size(); ++i)
        for (std::size_t j = i + 1; j < out.size(); ++j)
            CHECK (out[i].start != out[j].start || out[i].key != out[j].key);
}

TEST (genv4_euclid_voice_rotation_is_relative)
{
    using namespace lynx::midigen;
    EuclidOptions o;
    o.steps = 8;
    o.density = 3;
    o.rotation = 1; // the global rotation the voices add to
    o.voices = { { 38, 8, 3, 0 } }; // effective rotation 1: (8, 3, 1) hits {2, 5, 7} per 8
    CHECK ((genv4::stepsOf (euclid (o, genv4::bar()), 38) == std::vector<int> { 2, 5, 7, 10, 13, 15 }));
    o.voices = { { 38, 8, 3, -1 } }; // effective rotation 0: back to {0, 3, 6} per 8
    CHECK ((genv4::stepsOf (euclid (o, genv4::bar()), 38) == std::vector<int> { 0, 3, 6, 8, 11, 14 }));
}

TEST (genv4_euclid_voices_survive_the_project_text)
{
    using namespace lynx::midigen;
    Settings s;
    s.euclidOptions.voices = { { 38, 0, -1, 0 }, { -1, 5, 2, 1 } };
    CHECK (! s.isDefault());
    CHECK (decode (encode (s)) == s);
    // a project that never used voices encodes exactly as before (no euclid.voice lines)
    CHECK (encode (Settings {}) .find ("euclid.voice") == std::string::npos);
    CHECK (Settings {}.isDefault());
}

TEST (genv4_autotag_kick)
{
    // a 60 Hz sine with an exponential decay (tau 0.05) over 0.3 s: grave energy, fast decay, short
    const double sr = 44100.0;
    std::vector<float> x ((std::size_t) (0.3 * sr));
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / sr;
        x[i] = (float) (0.9 * std::sin (2.0 * 3.141592653589793 * 60.0 * t) * std::exp (-t / 0.05));
    }
    const auto tags = lynx::autotag::suggestTags (x, sr);
    const auto* kick = genv4::findTag (tags, "kick");
    CHECK (kick != nullptr && kick->confidence >= 0.8f);
    CHECK (genv4::findTag (tags, "one-shot") != nullptr);
    CHECK (genv4::findTag (tags, "bass") == nullptr); // the same spectrum sustained would be bass; decay decides
    CHECK (lynx::autotag::suggestTags (x, sr) == tags); // deterministic: same buffer, same tags
}

TEST (genv4_autotag_noise_burst_is_a_hat)
{
    // 0.05 s of white noise (a fixed LCG, zero mean): broadband, treble-heavy, very short -> "hat" by the law
    const double sr = 44100.0;
    std::vector<float> x ((std::size_t) (0.05 * sr));
    std::uint32_t s = 12345;
    for (auto& v : x)
    {
        s = s * 1664525u + 1013904223u;
        v = (float) (((double) (s >> 9) / 4194304.0) - 1.0) * 0.8f;
    }
    const auto tags = lynx::autotag::suggestTags (x, sr);
    const auto* hat = genv4::findTag (tags, "hat");
    CHECK (hat != nullptr && hat->confidence >= 0.8f);
    CHECK (genv4::findTag (tags, "kick") == nullptr);
    CHECK (genv4::findTag (tags, "one-shot") != nullptr);
}

TEST (genv4_autotag_periodic_pulse_train_is_a_loop)
{
    // 2 s, a click every 0.5 s starting at 0.25 s (the SuperFlux curve needs a few frames to warm up, so a click
    // on sample 0 is not an onset; the train itself is what is periodic)
    const double sr = 44100.0;
    std::vector<float> x ((std::size_t) (2.0 * sr), 0.0f);
    for (int k = 0; k < 4; ++k)
        for (int i = 0; i < 64; ++i)
            x[(std::size_t) (0.25 * sr + k * 0.5 * sr) + (std::size_t) i] = (i % 2 == 0 ? 0.9f : -0.9f);
    const auto tags = lynx::autotag::suggestTags (x, sr);
    CHECK (genv4::findTag (tags, "loop") != nullptr);
    const auto* drumLoop = genv4::findTag (tags, "drum-loop");
    CHECK (drumLoop != nullptr && drumLoop->confidence >= 0.7f);
    CHECK (genv4::findTag (tags, "one-shot") == nullptr);
}

TEST (genv4_autotag_silence_has_no_tags)
{
    const std::vector<float> x ((std::size_t) 44100, 0.0f);
    CHECK (lynx::autotag::suggestTags (x, 44100.0).empty());
    CHECK (lynx::autotag::suggestTags (nullptr, 0, 44100.0).empty());
}
