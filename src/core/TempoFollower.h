#pragma once

// Tempo Follower (SoundMentor v4; comparison matrix row 9, POLICIA-COMPARACION-ABLETON): the transport follows the
// tempo of a live incoming audio signal in real time, as Live's Tempo Follower does. This is the streaming
// counterpart of core/TempoDetect.h (which reads a whole file): the follower eats the input block by block, keeps
// the last seconds of an onset-strength curve and reads a period out of its autocorrelation, with hysteresis so
// the published tempo does not jitter. It only MEASURES: the transport decides what to do with the reading (the
// engine feeds it from the input monitor path and, while following is on, steers the song tempo towards bpm()).
// No JUCE, no allocation after construction.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace lynx::tempofollow
{
// The follower's tuning. The range matches tempodetect's defaults (70..180 BPM): estimates outside it are folded
// by octaves into it, as both detectors do.
struct Options
{
    double minBpm = 70.0, maxBpm = 180.0;
    double hopSeconds = 0.010;      // the onset curve's step
    double windowSeconds = 12.0;    // how much onset history the autocorrelation reads
    double estimateEverySeconds = 0.25; // autocorrelation cadence (its cost is bounded by this, not by the block size)
    float lockConfidence = 0.35f;   // confidence at which hasLock() turns true
};

class Follower
{
public:
    explicit Follower (const Options& options = {}) : o (options)
    {
        ring.assign ((std::size_t) std::max (16.0, std::ceil (o.windowSeconds / o.hopSeconds)), 0.0f);
    }

    void reset()
    {
        std::fill (ring.begin(), ring.end(), 0.0f);
        head = 0;
        filled = 0;
        hopCarry = 0.0;
        hopEnergy = 0.0;
        hopFrames = 0;
        prevHopLevel = 0.0f;
        peakLevel = 0.0f;
        sinceEstimate = 0.0;
        periodHops = 0.0;
        conf = 0.0f;
        anchorHop = -1;
        totalHops = 0;
        pendingAdopt = 0.0;
        pendingCount = 0;
    }

    // One block of the monitored input (mono). Any block size; the hop grid is kept across blocks.
    void push (const float* mono, std::size_t frames, double sampleRate)
    {
        if (mono == nullptr || frames == 0 || sampleRate <= 0.0)
            return;
        const double hopFramesWanted = o.hopSeconds * sampleRate;
        std::size_t i = 0;
        while (i < frames)
        {
            const auto take = (std::size_t) std::min<double> ((double) (frames - i), hopFramesWanted - hopCarry);
            for (std::size_t k = 0; k < take; ++k)
            {
                const double s = (double) mono[i + k];
                hopEnergy += s * s;
            }
            hopCarry += (double) take;
            hopFrames += take;
            i += take;
            if (hopCarry >= hopFramesWanted - 1e-9)
            {
                finishHop();
                hopCarry = 0.0;
                hopEnergy = 0.0;
                hopFrames = 0;
            }
        }
        sinceEstimate += (double) frames / sampleRate;
        if (sinceEstimate >= o.estimateEverySeconds && filled >= 200)
        {
            sinceEstimate = 0.0;
            estimate();
        }
    }

    // The followed tempo (0 = nothing measured yet). While hasLock() is false the value is a guess, not a reading.
    double bpm() const noexcept { return periodHops > 0.0 ? 60.0 / (periodHops * o.hopSeconds) : 0.0; }
    float confidence() const noexcept { return conf; }
    bool hasLock() const noexcept { return periodHops > 0.0 && conf >= o.lockConfidence; }

    // Where the beat falls at the end of the audio pushed so far (0..1 of the current period; -1 = no lock). The
    // anchor is the strongest onset of the last period, projected forward on the measured grid.
    double beatPhase() const noexcept
    {
        if (! hasLock() || anchorHop < 0)
            return -1.0;
        const double p = ((double) totalHops - (double) anchorHop) / periodHops;
        return p - std::floor (p);
    }

private:
    void finishHop()
    {
        const float level = hopFrames > 0 ? (float) std::sqrt (hopEnergy / (double) hopFrames) : 0.0f;
        peakLevel = std::max (level, peakLevel * 0.999f);
        // energy flux with a gate at 8 % of the recent peak level: a click's attack clears it at once, the small
        // per-hop ripple of a steady tone (a non-integer number of cycles per hop) never does, so a held note or a
        // drone reads as no pulse instead of a tempo
        const float onset = peakLevel > 1e-4f ? std::max (0.0f, level - prevHopLevel - 0.08f * peakLevel) : 0.0f;
        prevHopLevel = level;
        ring[(std::size_t) head] = onset;
        head = (head + 1) % (int) ring.size();
        filled = std::min (filled + 1, (int) ring.size());
        ++totalHops;
    }

    float at (int back) const noexcept // the onset `back` hops ago (0 = newest)
    {
        int idx = head - 1 - back;
        idx %= (int) ring.size();
        if (idx < 0)
            idx += (int) ring.size();
        return ring[(std::size_t) idx];
    }

    void estimate()
    {
        const int n = filled;
        const double minPeriod = 60.0 / o.maxBpm / o.hopSeconds;  // in hops
        const double maxPeriod = 60.0 / o.minBpm / o.hopSeconds;
        const int lagMin = std::max (2, (int) std::floor (minPeriod));
        const int lagMax = std::min (n - 2, (int) std::ceil (maxPeriod));
        if (lagMax <= lagMin)
            return;

        double best = -1.0, mean = 0.0;
        int bestLag = 0, counted = 0;
        std::vector<double> ac ((std::size_t) (lagMax - lagMin + 1), 0.0);
        for (int lag = lagMin; lag <= lagMax; ++lag)
        {
            double sum = 0.0;
            const int m = n - lag;
            for (int k = 0; k < m; ++k)
                sum += (double) at (k) * (double) at (k + lag);
            sum /= (double) m;
            ac[(std::size_t) (lag - lagMin)] = sum;
            mean += sum;
            ++counted;
            if (sum > best)
            {
                best = sum;
                bestLag = lag;
            }
        }
        if (counted == 0 || best <= 0.0)
        {
            conf = 0.0f;
            return;
        }
        mean /= (double) counted;

        // parabolic interpolation around the peak for a sub-hop period
        double refined = (double) bestLag;
        if (bestLag > lagMin && bestLag < lagMax)
        {
            const double a = ac[(std::size_t) (bestLag - 1 - lagMin)], b = best, c = ac[(std::size_t) (bestLag + 1 - lagMin)];
            const double denom = a - 2.0 * b + c;
            if (denom < 0.0)
                refined += 0.5 * (a - c) / denom;
        }

        const float newConf = (float) std::clamp ((best / std::max (mean, 1e-12) - 1.0) / 3.0, 0.0, 1.0);
        conf = newConf;

        // anchor: the strongest onset within the last refined period
        const int span = std::min (n - 1, (int) std::ceil (refined));
        float strongest = -1.0f;
        int strongestBack = -1;
        for (int k = 0; k < span; ++k)
            if (at (k) > strongest)
            {
                strongest = at (k);
                strongestBack = k;
            }
        if (strongestBack >= 0)
            anchorHop = totalHops - 1 - strongestBack;

        // hysteresis: blend with a consistent reading; adopt a different one only when it repeats with confidence
        if (periodHops <= 0.0)
        {
            periodHops = refined;
            return;
        }
        const double rel = std::abs (refined - periodHops) / periodHops;
        if (rel < 0.06)
        {
            periodHops += 0.35 * (refined - periodHops);
            pendingCount = 0;
        }
        else if (newConf >= o.lockConfidence)
        {
            if (pendingCount > 0 && std::abs (refined - pendingAdopt) / pendingAdopt < 0.06)
            {
                if (++pendingCount >= 2)
                {
                    periodHops = refined;
                    pendingCount = 0;
                }
            }
            else
            {
                pendingAdopt = refined;
                pendingCount = 1;
            }
        }
        else
            pendingCount = 0;
    }

    Options o;
    std::vector<float> ring;
    int head = 0, filled = 0;
    double hopCarry = 0.0, hopEnergy = 0.0;
    std::size_t hopFrames = 0;
    float prevHopLevel = 0.0f;
    float peakLevel = 0.0f;
    double sinceEstimate = 0.0;
    double periodHops = 0.0;
    float conf = 0.0f;
    long long totalHops = 0;
    long long anchorHop = -1;
    double pendingAdopt = 0.0;
    int pendingCount = 0;
};
} // namespace lynx::tempofollow
