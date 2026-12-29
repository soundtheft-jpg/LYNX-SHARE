#pragma once

// Auto-tagging for the Browser (v4, matrix row 159 — Live 12.1 suggests tags for samples; LYNX had none): given a
// short sample (< 60 s, Live's auto-tagging territory) it suggests tags from a small CLOSED vocabulary, each with a
// confidence 0..1, and only the tags at or above `tagThreshold` are returned. Pure heuristics over the features the
// core already computes (core/AudioFeatures.h: magnitude spectra, SuperFlux onsets, HPCP chroma) plus plain envelope
// statistics — no ML, no new dependency, fully deterministic: the same buffer always yields the same tags.
//
// The vocabulary (fixed; the Browser shows these and nothing else):
//   duration class — exactly one of "one-shot" (< 1 s) or "loop" (>= 1 s), when the sample is not silence;
//   content class  — "kick", "snare", "clap", "hat", "perc", "bass", "melodic", "drum-loop", by the laws below.
// Laws (band energies from the mean magnitude spectrum; decay = from the envelope's first frame at >= 90 % of
// the peak frame RMS to its last frame at >= 10 % of it):
//   kick     low band (< 150 Hz) holds >= 55 % of the energy, decay <= 0.40 s, duration <= 1 s;
//   hat      high band (>= 5 kHz) holds >= 30 %, duration <= 0.25 s, low band < 40 %;
//   clap     >= 3 onsets inside some 0.25 s window and the mid band (150 Hz..5 kHz) holds >= 40 %;
//   snare    mid band >= 45 %, high band >= 10 %, decay <= 0.5 s, 0.08 s <= duration <= 1 s, low band < 55 %;
//   perc     percussive (decay <= 0.5 s or duration <= 0.3 s) but none of kick/hat/clap/snare matched;
//   bass     low band >= 55 % and sustained (decay > 0.35 s, duration >= 0.3 s) — a kick is the same spectrum
//            with a fast decay, so the two never fire together;
//   melodic  one pitch class holds >= 30 % of the HPCP pitch profile and the low band holds < 55 %;
//   drum-loop >= 4 onsets, near-periodic (inter-onset coefficient of variation <= 0.20), duration >= 1.5 s and
//            mid+high bands hold >= 35 % (a periodic pitched phrase is a "loop" by duration class, not a drum loop).
// Silence (peak < 1e-4) yields no tags at all, not even a duration class.
//
// Buffer API only: core/SampleFiles.h is the extension list, it reads no audio; the core's WAV readers
// (core/TakeRecording.h's readWav, core/HarmorResynth.h's readWavMono) are format-specific helpers of their own
// modules, so the caller decodes the file (engine sample library) and passes the mono buffer in.
// Header-only on purpose: lynx_core's sources are an explicit list in CMakeLists.txt (no glob), so a .cpp here
// would need a CMakeLists edit; everything below is inline and the analysis runs on the caller's thread (call it
// from a worker, like the other AudioFeatures users).

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

#include "core/AudioFeatures.h"

namespace lynx::autotag
{
// A suggested tag and how sure the heuristics are (0..1). Only tags with confidence >= tagThreshold are returned.
struct Tag
{
    std::string name;
    float confidence = 0.0f;
    bool operator== (const Tag&) const = default;
};

// The confidence a tag must reach to be suggested at all (documented in the header laws above).
inline constexpr float tagThreshold = 0.5f;
// Auto-tagging is for short samples (Live 12.1's territory): at most this much of the buffer is analysed.
inline constexpr double maxTagSeconds = 60.0;

namespace detail
{
inline double clamp01 (double v) noexcept { return std::clamp (v, 0.0, 1.0); }

// Frame-RMS envelope statistics: the peak's time and the decay time after it (see the header's law wording).
struct Envelope
{
    float peak = 0.0f;       // the buffer's peak absolute value
    double decaySeconds = 0.0;
};
inline Envelope envelopeOf (const float* samples, std::size_t count, double sampleRate)
{
    Envelope out;
    for (std::size_t i = 0; i < count; ++i)
        out.peak = std::max (out.peak, std::abs (samples[i]));
    const std::size_t frame = 256;
    const auto frames = (count + frame - 1) / frame;
    std::vector<double> rms (frames, 0.0);
    for (std::size_t f = 0; f < frames; ++f)
    {
        double sum = 0.0;
        const auto begin = f * frame, end = std::min (count, begin + frame);
        for (std::size_t i = begin; i < end; ++i)
            sum += (double) samples[i] * samples[i];
        rms[f] = std::sqrt (sum / (double) std::max<std::size_t> (1, end - begin));
    }
    // Decay is measured between envelope landmarks, not from the single loudest frame (a sustained tone's frame
    // RMS wobbles by phase and rounding, so the loudest frame can be the last one): from the first frame at
    // >= 90 % of the peak frame's RMS to the last frame still at >= 10 % of it. A sound sustained to the end of
    // the buffer decays for ~its whole duration, which is what keeps "bass"/"melodic" and "kick" apart.
    double peakRms = 0.0;
    for (const auto v : rms)
        peakRms = std::max (peakRms, v);
    std::size_t firstHigh = 0, lastAudible = 0;
    bool seenHigh = false;
    for (std::size_t f = 0; f < frames; ++f)
    {
        if (! seenHigh && rms[f] >= 0.9 * peakRms)
        {
            firstHigh = f;
            seenHigh = true;
        }
        if (rms[f] >= 0.1 * peakRms)
            lastAudible = f;
    }
    out.decaySeconds = (double) (lastAudible - firstHigh) * (double) frame / sampleRate;
    return out;
}

// Mean magnitude-spectrum energy shares of the low / mid / high bands (see the header for the edges).
struct Bands { double low = 0.0, mid = 0.0, high = 0.0; };
inline Bands bandShares (const features::Mono& audio, std::size_t count)
{
    Bands out;
    double low = 0.0, mid = 0.0, high = 0.0;
    features::spectra (audio, 0, count, 2048, 1024,
                       [&] (std::size_t, const std::vector<float>& magnitudes) {
                           for (std::size_t b = 1; b < magnitudes.size(); ++b)
                           {
                               const double hz = (double) b * audio.sampleRate / 2048.0;
                               const double e = (double) magnitudes[b] * magnitudes[b];
                               if (hz < 150.0) low += e;
                               else if (hz < 5000.0) mid += e;
                               else high += e;
                           }
                       });
    const double total = low + mid + high;
    if (total > 0.0)
        out = { low / total, mid / total, high / total };
    return out;
}

// Onset times (seconds) from the SuperFlux curve: local maxima above 30 % of the curve's peak, at least 0.07 s
// apart. (features::pickPeaks' delta is in raw curve units, which scale with the signal; the relative rule here
// keeps the tagger level-independent.)
inline std::vector<double> onsetTimes (const features::Mono& audio)
{
    std::vector<double> times;
    const auto flux = features::flux (audio);
    if (flux.curve.empty() || flux.hopSeconds <= 0.0)
        return times;
    float peak = 0.0f;
    for (const auto v : flux.curve)
        peak = std::max (peak, v);
    if (peak <= 0.0f)
        return times;
    const auto minGap = (std::size_t) std::max (1.0, 0.07 / flux.hopSeconds);
    std::size_t last = 0;
    bool haveLast = false;
    for (std::size_t i = 0; i < flux.curve.size(); ++i)
    {
        const auto v = flux.curve[i];
        if (v < 0.3f * peak)
            continue;
        bool isMax = true;
        for (std::size_t j = i > 3 ? i - 3 : 0; j < std::min (flux.curve.size(), i + 4) && isMax; ++j)
            if (j != i && flux.curve[j] > v)
                isMax = false;
        if (! isMax || (haveLast && i - last < minGap))
            continue;
        times.push_back ((double) i * flux.hopSeconds + flux.latencySeconds);
        last = i;
        haveLast = true;
    }
    return times;
}

// The strongest pitch class's share of the summed HPCP pitch profile (0 when the profile is empty / flat).
inline double chromaDominance (const features::Mono& audio)
{
    const auto chroma = features::chroma (audio);
    std::array<double, 12> sum {};
    double total = 0.0;
    for (const auto& frame : chroma.pitch)
        for (int pc = 0; pc < 12; ++pc)
        {
            sum[(std::size_t) pc] += frame[(std::size_t) pc];
            total += frame[(std::size_t) pc];
        }
    if (total <= 0.0)
        return 0.0;
    return *std::max_element (sum.begin(), sum.end()) / total;
}
} // namespace detail

// The suggested tags for a mono buffer, best confidence first (ties keep the vocabulary order above). Empty for
// silence, an empty buffer or a bad sample rate.
inline std::vector<Tag> suggestTags (const float* samples, std::size_t count, double sampleRate)
{
    std::vector<Tag> out;
    if (samples == nullptr || count == 0 || sampleRate <= 0.0)
        return out;
    count = std::min (count, (std::size_t) (maxTagSeconds * sampleRate));
    const double duration = (double) count / sampleRate;
    const auto envelope = detail::envelopeOf (samples, count, sampleRate);
    if (envelope.peak < 1.0e-4f)
        return out; // silence: no tags, not even a duration class

    const features::Mono audio { samples, nullptr, count, sampleRate };
    const auto bands = detail::bandShares (audio, count);
    const auto onsets = detail::onsetTimes (audio);
    const double decay = envelope.decaySeconds;

    const auto add = [&out] (const char* name, double confidence) {
        if (confidence >= (double) tagThreshold)
            out.push_back ({ name, (float) detail::clamp01 (confidence) });
    };

    // duration class: exactly one, and the most certain thing on the list
    add (duration < 1.0 ? "one-shot" : "loop", duration < 1.0 ? 0.95 : 0.90);

    const bool isKick = bands.low >= 0.55 && decay <= 0.40 && duration <= 1.0;
    if (isKick)
        add ("kick", 0.55 + 0.45 * bands.low);
    const bool isHat = bands.high >= 0.30 && duration <= 0.25 && bands.low < 0.40;
    if (isHat)
        add ("hat", 0.45 + 0.60 * bands.high);
    bool clapCluster = false;
    for (std::size_t i = 0; i < onsets.size() && ! clapCluster; ++i)
    {
        int inWindow = 0;
        for (const auto t : onsets)
            if (t >= onsets[i] && t <= onsets[i] + 0.25)
                ++inWindow;
        clapCluster = inWindow >= 3;
    }
    const bool isClap = clapCluster && bands.mid >= 0.40 && bands.low < 0.55;
    if (isClap)
        add ("clap", 0.50 + 0.50 * bands.mid);
    const bool isSnare = ! isClap && bands.mid >= 0.45 && bands.high >= 0.10 && decay <= 0.5
                         && duration >= 0.08 && duration <= 1.0 && bands.low < 0.55;
    if (isSnare)
        add ("snare", 0.45 + 0.55 * bands.mid);
    if (! isKick && ! isHat && ! isClap && ! isSnare && (decay <= 0.5 || duration <= 0.3))
        add ("perc", 0.55);
    if (! isKick && bands.low >= 0.55 && decay > 0.35 && duration >= 0.3)
        add ("bass", 0.50 + 0.45 * bands.low);
    const double dominance = detail::chromaDominance (audio);
    if (dominance >= 0.30 && bands.low < 0.55)
        add ("melodic", 0.40 + 0.60 * dominance);
    if (onsets.size() >= 4 && duration >= 1.5 && bands.mid + bands.high >= 0.35)
    {
        double mean = 0.0;
        for (std::size_t i = 1; i < onsets.size(); ++i)
            mean += onsets[i] - onsets[i - 1];
        mean /= (double) (onsets.size() - 1);
        double variance = 0.0;
        for (std::size_t i = 1; i < onsets.size(); ++i)
            variance += (onsets[i] - onsets[i - 1] - mean) * (onsets[i] - onsets[i - 1] - mean);
        const double cv = mean > 0.0 ? std::sqrt (variance / (double) (onsets.size() - 1)) / mean : 1.0;
        if (cv <= 0.20)
            add ("drum-loop", 0.60 + 1.5 * (0.20 - cv));
    }

    std::stable_sort (out.begin(), out.end(),
                      [] (const Tag& a, const Tag& b) { return a.confidence > b.confidence; });
    return out;
}

inline std::vector<Tag> suggestTags (const std::vector<float>& samples, double sampleRate)
{
    return suggestTags (samples.data(), samples.size(), sampleRate);
}
} // namespace lynx::autotag
