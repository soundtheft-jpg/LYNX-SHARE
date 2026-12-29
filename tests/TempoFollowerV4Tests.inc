// SoundMentor v4: the Tempo Follower (core/TempoFollower.h; comparison matrix row 9). Synthetic click trains at
// known tempos are the ground truth: the follower must read them back, refuse silence and a steady tone, and move
// when the tempo moves.

#include "core/TempoFollower.h"

namespace tfv4
{
constexpr double sr = 48000.0;

// `seconds` of clicks (30 ms decaying 180 Hz bursts) every beat of `bpm`, in blocks of 512 like an audio callback
inline void feedClicks (lynx::tempofollow::Follower& f, double bpm, double seconds)
{
    const long long total = (long long) std::llround (seconds * sr);
    const double period = 60.0 / bpm;
    std::vector<float> block (512);
    for (long long done = 0; done < total;)
    {
        const auto n = (std::size_t) std::min<long long> ((long long) block.size(), total - done);
        for (std::size_t i = 0; i < n; ++i)
        {
            const double t = (double) (done + (long long) i) / sr;
            const double ph = std::fmod (t, period);
            double s = 0.0;
            if (ph < 0.030)
                s = std::sin (2.0 * 3.141592653589793 * 180.0 * ph) * std::exp (-ph * 90.0);
            block[i] = (float) s;
        }
        f.push (block.data(), n, sr);
        done += (long long) n;
    }
}

inline void feedSilence (lynx::tempofollow::Follower& f, double seconds)
{
    std::vector<float> block (512, 0.0f);
    const long long total = (long long) std::llround (seconds * sr);
    for (long long done = 0; done < total; done += 512)
        f.push (block.data(), (std::size_t) std::min<long long> (512, total - done), sr);
}

inline void feedTone (lynx::tempofollow::Follower& f, double seconds)
{
    std::vector<float> block (512);
    const long long total = (long long) std::llround (seconds * sr);
    for (long long done = 0; done < total;)
    {
        const auto n = (std::size_t) std::min<long long> ((long long) block.size(), total - done);
        for (std::size_t i = 0; i < n; ++i)
            block[i] = (float) (0.5 * std::sin (2.0 * 3.141592653589793 * 220.0 * (double) (done + (long long) i) / sr));
        f.push (block.data(), n, sr);
        done += (long long) n;
    }
}
} // namespace tfv4

TEST (tempo_follower_reads_120)
{
    lynx::tempofollow::Follower f;
    tfv4::feedClicks (f, 120.0, 10.0);
    CHECK (f.hasLock());
    CHECK (std::abs (f.bpm() - 120.0) <= 2.0);
    CHECK (f.beatPhase() >= 0.0 && f.beatPhase() < 1.0);
}

TEST (tempo_follower_reads_90)
{
    lynx::tempofollow::Follower f;
    tfv4::feedClicks (f, 90.0, 10.0);
    CHECK (f.hasLock());
    CHECK (std::abs (f.bpm() - 90.0) <= 2.0);
}

TEST (tempo_follower_refuses_silence_and_tone)
{
    lynx::tempofollow::Follower quiet;
    tfv4::feedSilence (quiet, 6.0);
    CHECK (! quiet.hasLock());
    lynx::tempofollow::Follower tone;
    tfv4::feedTone (tone, 6.0);
    CHECK (! tone.hasLock());
}

TEST (tempo_follower_tracks_a_step)
{
    lynx::tempofollow::Follower f;
    tfv4::feedClicks (f, 120.0, 5.0);
    CHECK (std::abs (f.bpm() - 120.0) <= 2.0);
    tfv4::feedClicks (f, 100.0, 10.0);
    CHECK (f.hasLock());
    CHECK (std::abs (f.bpm() - 100.0) <= 4.0);
}

TEST (tempo_follower_is_deterministic)
{
    lynx::tempofollow::Follower a, b;
    tfv4::feedClicks (a, 132.0, 8.0);
    tfv4::feedClicks (b, 132.0, 8.0);
    CHECK (a.bpm() == b.bpm());
    CHECK (std::abs (a.bpm() - 132.0) <= 2.0);
}
