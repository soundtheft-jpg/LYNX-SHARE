#pragma once

// Tuning systems (comparison matrix rows 65-67): load a Scala scale (.scl) and an optional keyboard map (.kbm),
// apply the tuning to a note, and hand the resulting offset to hosted plugins through core/HostNotePitch.h.
// The .scl / .kbm formats are the open Scala formats (Huygens-Fokker / Scala); this reader is written from the
// format specification, nothing else. Header only, no JUCE, like the rest of src/core.
//
// The formats, in brief:
// - .scl: '!' lines are comments. The first remaining line is the description, the second the number of notes,
//   then one pitch per line: a value with a '.' is cents, a value with a '/' is a ratio (3/2), a bare integer is
//   the ratio n/1. Degree 0 (1/1, 0 cents) is implicit and is NOT one of the pitch lines; the last pitch line is
//   normally the formal octave (2/1 or 1200.0).
// - .kbm: '!' lines are comments. The remaining lines, in order, are: size of map, first MIDI note to retune,
//   last MIDI note to retune, middle note (where the first map entry goes), reference note, reference frequency,
//   scale degree to consider as formal octave; then the map entries, one per line, each a scale degree number
//   or 'x' for a note that is not mapped.
//
// The mapping law used here (documented, so the tests can pin it):
// - No .kbm (continuous Scala-style default mapping): MIDI note 60 is scale degree 0, and every MIDI step up or
//   down moves one scale degree. The pattern of degrees wraps every `octaveDegree` degrees (the scale's note
//   count when no .kbm says otherwise), each wrap adding the pitch of that degree (normally 1200 cents).
// - With a .kbm: the map is a pattern of `mapSize` consecutive MIDI notes starting at the middle note. The note
//   at pattern position p takes degree map[p]; each whole pattern repetition above / below the middle note adds
//   / subtracts the formal octave degree. Notes outside the first..last range, and notes whose entry is 'x',
//   are unmapped: they keep 12-TET (offset 0, the plain 12-TET frequency).
// - Absolute pitch is anchored on the reference note: it sounds at the reference frequency (440 Hz for note 69
//   unless a .kbm or the caller says otherwise). A note's tuned pitch is
//   pitchCents(its degree) - pitchCents(the reference note's degree) above that anchor, so
//   centsForNote(n) = tuned pitch - (n - referenceNote) * 100, i.e. the offset against 12-TET.
//   If the reference note itself is unmapped by the .kbm, the middle note becomes the anchor instead (its
//   degree is 0 by construction) and the reference frequency is read as the middle note's frequency.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace lynx::tuning
{
namespace detail
{
inline std::string trimmed (const std::string& s)
{
    std::size_t b = 0, e = s.size();
    while (b < e && std::isspace ((unsigned char) s[b]))
        ++b;
    while (e > b && std::isspace ((unsigned char) s[e - 1]))
        --e;
    return s.substr (b, e - b);
}

// the lines that carry data: not blank, not a '!' comment
inline std::vector<std::string> significantLines (const std::string& text)
{
    std::vector<std::string> out;
    std::string line;
    const auto push = [&out] (const std::string& raw) {
        const auto t = trimmed (raw);
        if (! t.empty() && t[0] != '!')
            out.push_back (t);
    };
    for (const char c : text)
    {
        if (c == '\n')
        {
            push (line);
            line.clear();
        }
        else if (c != '\r')
            line += c;
    }
    push (line);
    return out;
}

inline std::string firstToken (const std::string& line)
{
    const auto t = trimmed (line);
    const auto sp = t.find_first_of (" \t");
    return sp == std::string::npos ? t : t.substr (0, sp);
}

inline bool parseInt (const std::string& token, int& out)
{
    try
    {
        std::size_t used = 0;
        const auto v = std::stoi (token, &used);
        if (used == 0)
            return false;
        out = v;
        return true;
    }
    catch (...)
    {
        return false;
    }
}

inline bool parseDouble (const std::string& token, double& out)
{
    try
    {
        std::size_t used = 0;
        const auto v = std::stod (token, &used);
        if (used == 0 || ! std::isfinite (v))
            return false;
        out = v;
        return true;
    }
    catch (...)
    {
        return false;
    }
}

// one .scl pitch line: '.' (or an exponent) = cents, '/' = ratio, bare integer = ratio n/1
inline bool parsePitch (const std::string& token, double& centsOut)
{
    const auto slash = token.find ('/');
    if (slash != std::string::npos)
    {
        double num = 0, den = 0;
        if (! parseDouble (token.substr (0, slash), num) || ! parseDouble (token.substr (slash + 1), den) || num <= 0 || den == 0)
            return false;
        centsOut = 1200.0 * std::log2 (num / den);
        return true;
    }
    if (token.find ('.') != std::string::npos || token.find ('e') != std::string::npos || token.find ('E') != std::string::npos)
        return parseDouble (token, centsOut);
    double n = 0;
    if (! parseDouble (token, n) || n <= 0)
        return false;
    centsOut = 1200.0 * std::log2 (n);
    return true;
}

inline long long floorDiv (long long a, long long b) // b > 0
{
    const auto q = a / b, r = a % b;
    return r < 0 ? q - 1 : q;
}
inline long long floorMod (long long a, long long b) // b > 0, result in [0, b)
{
    const auto r = a % b;
    return r < 0 ? r + b : r;
}
} // namespace detail

class TuningSystem
{
public:
    TuningSystem() = default; // identity: no scale loaded, every offset 0 (12-TET)

    // --- reading -----------------------------------------------------------

    // A whole .scl file's text. Nullopt (and `error`, when given, says why) on a malformed file.
    static std::optional<TuningSystem> parseScl (const std::string& text, std::string* error = nullptr)
    {
        TuningSystem t;
        if (! t.loadScl (text, error))
            return std::nullopt;
        return t;
    }

    bool loadScl (const std::string& text, std::string* error = nullptr)
    {
        const auto fail = [error] (const char* why) {
            if (error != nullptr)
                *error = why;
            return false;
        };
        const auto lines = detail::significantLines (text);
        if (lines.size() < 2)
            return fail ("scl: description or note count missing");
        int count = 0;
        if (! detail::parseInt (detail::firstToken (lines[1]), count) || count <= 0)
            return fail ("scl: bad note count");
        if ((int) lines.size() < 2 + count)
            return fail ("scl: fewer pitch lines than the note count");
        std::vector<double> degrees ((std::size_t) count + 1, 0.0); // degree 0 = 1/1 = 0 cents, implicit
        for (int i = 1; i <= count; ++i)
            if (! detail::parsePitch (detail::firstToken (lines[(std::size_t) (1 + i)]), degrees[(std::size_t) i]))
                return fail ("scl: bad pitch line");
        description_ = lines[0];
        degrees_ = std::move (degrees);
        hasScale_ = true;
        identityCache_ = -1;
        return true;
    }

    // A whole .kbm file's text, applied on top of this system's scale. Same error contract as loadScl.
    bool loadKbm (const std::string& text, std::string* error = nullptr)
    {
        const auto fail = [error] (const char* why) {
            if (error != nullptr)
                *error = why;
            return false;
        };
        const auto lines = detail::significantLines (text);
        if (lines.size() < 7)
            return fail ("kbm: header incomplete");
        int mapSize = 0, first = 0, last = 0, middle = 0, refNote = 0, octaveDegree = 0;
        double refFreq = 0;
        if (! detail::parseInt (detail::firstToken (lines[0]), mapSize) || mapSize <= 0
            || ! detail::parseInt (detail::firstToken (lines[1]), first)
            || ! detail::parseInt (detail::firstToken (lines[2]), last)
            || ! detail::parseInt (detail::firstToken (lines[3]), middle)
            || ! detail::parseInt (detail::firstToken (lines[4]), refNote)
            || ! detail::parseDouble (detail::firstToken (lines[5]), refFreq) || refFreq <= 0
            || ! detail::parseInt (detail::firstToken (lines[6]), octaveDegree))
            return fail ("kbm: bad header value");
        if ((int) lines.size() < 7 + mapSize)
            return fail ("kbm: fewer map entries than the map size");
        std::vector<int> map ((std::size_t) mapSize, -1);
        for (int i = 0; i < mapSize; ++i)
        {
            const auto token = detail::firstToken (lines[(std::size_t) (7 + i)]);
            if (token == "x" || token == "X")
                map[(std::size_t) i] = -1; // not mapped
            else if (! detail::parseInt (token, map[(std::size_t) i]))
                return fail ("kbm: bad map entry");
        }
        mapSize_ = mapSize;
        firstNote_ = first;
        lastNote_ = last;
        middleNote_ = middle;
        referenceNote_ = refNote;
        referenceFreq_ = refFreq;
        octaveDegree_ = octaveDegree;
        map_ = std::move (map);
        hasKbm_ = true;
        identityCache_ = -1;
        return true;
    }

    // .scl text plus, when `kbmText` is not empty, the .kbm text on top of it.
    static std::optional<TuningSystem> load (const std::string& sclText, const std::string& kbmText, std::string* error = nullptr)
    {
        auto t = parseScl (sclText, error);
        if (! t || (! kbmText.empty() && ! t->loadKbm (kbmText, error)))
            return std::nullopt;
        return t;
    }

    // --- the scale -----------------------------------------------------------

    const std::string& description() const noexcept { return description_; }
    bool hasScale() const noexcept { return hasScale_; }
    bool hasKbm() const noexcept { return hasKbm_; }
    int scaleCount() const noexcept { return hasScale_ ? (int) degrees_.size() - 1 : 0; } // the .scl note count
    int middleNote() const noexcept { return middleNote_; }
    int referenceNote() const noexcept { return referenceNote_; }
    double referenceFrequency() const noexcept { return referenceFreq_; }

    // the degree a note takes under the mapping law above; nullopt when the note is unmapped ('x' / out of range)
    std::optional<int> degreeForNote (int midiNote) const
    {
        if (! hasKbm_)
            return midiNote - middleNote_;
        if (midiNote < firstNote_ || midiNote > lastNote_ || mapSize_ <= 0)
            return std::nullopt;
        const auto pos = (long long) midiNote - middleNote_;
        const auto cycle = detail::floorDiv (pos, mapSize_);
        const auto idx = detail::floorMod (pos, mapSize_);
        if (idx >= (long long) map_.size() || map_[(std::size_t) idx] < 0)
            return std::nullopt;
        return (int) (map_[(std::size_t) idx] + cycle * effectiveOctaveDegree());
    }
    bool isMapped (int midiNote) const { return degreeForNote (midiNote).has_value(); }

    // the pitch of a scale degree in cents above degree 0, wrapping by the formal octave degree
    double pitchCentsForDegree (int degree) const
    {
        if (! hasScale_)
            return degree * 100.0;
        const auto octDeg = effectiveOctaveDegree();
        if (octDeg <= 0)
            return 0.0;
        const auto oct = detail::floorDiv (degree, octDeg);
        const auto rem = detail::floorMod (degree, octDeg);
        const double period = octDeg < (int) degrees_.size() ? degrees_[(std::size_t) octDeg] : 1200.0;
        const double step = rem < (int) degrees_.size() ? degrees_[(std::size_t) rem] : rem * 100.0;
        return (double) oct * period + step;
    }

    // --- applying it -----------------------------------------------------------

    // offset in cents against 12-TET for a MIDI note; 0 when no scale is loaded or the note is unmapped
    double centsForNote (int midiNote) const
    {
        if (! hasScale_)
            return 0.0;
        const auto degree = degreeForNote (midiNote);
        if (! degree)
            return 0.0;
        const auto refDegree = degreeForNote (referenceNote_);
        if (! refDegree) // the reference note is unmapped: the middle note (degree 0) anchors instead
            return pitchCentsForDegree (*degree) - (midiNote - middleNote_) * 100.0;
        return pitchCentsForDegree (*degree) - pitchCentsForDegree (*refDegree) - (midiNote - referenceNote_) * 100.0;
    }

    // the note's frequency. `refFreq` > 0 overrides the stored reference frequency (it is then read as the
    // reference note's frequency); 0 (the default) uses the .kbm's, or 440 Hz when there is none. Unmapped
    // notes and the no-scale case give the plain 12-TET frequency off the same anchor.
    double frequencyForNote (int midiNote, double refFreq = 0.0) const
    {
        const double ref = refFreq > 0 && std::isfinite (refFreq) ? refFreq : referenceFreq_;
        const auto degree = hasScale_ ? degreeForNote (midiNote) : std::nullopt;
        const auto refDegree = hasScale_ ? degreeForNote (referenceNote_) : std::nullopt;
        if (! degree || ! refDegree)
        {
            if (degree && hasScale_) // reference unmapped: anchor on the middle note, see the header note
                return ref * std::pow (2.0, pitchCentsForDegree (*degree) / 1200.0);
            return ref * std::pow (2.0, (midiNote - referenceNote_) * 100.0 / 1200.0);
        }
        return ref * std::pow (2.0, (pitchCentsForDegree (*degree) - pitchCentsForDegree (*refDegree)) / 1200.0);
    }

    // true when this system changes nothing: no scale, or every mapped note lands on its 12-TET pitch.
    // Cached (a load invalidates it), so asking per note on, as HostNotePitch does, costs a flag read.
    bool isIdentity() const
    {
        if (! hasScale_)
            return true;
        if (identityCache_ >= 0)
            return identityCache_ == 1;
        bool identity = true;
        for (int note = 0; note <= 127 && identity; ++note)
            identity = std::abs (centsForNote (note)) <= 1e-9;
        identityCache_ = identity ? 1 : 0;
        return identity;
    }

private:
    int effectiveOctaveDegree() const noexcept
    {
        if (octaveDegree_ > 0)
            return octaveDegree_;
        return hasScale_ ? scaleCount() : 12;
    }

    std::string description_;
    std::vector<double> degrees_; // degrees_[d] = cents of degree d, degrees_[0] = 0; size = scaleCount + 1
    bool hasScale_ = false;
    bool hasKbm_ = false;
    int mapSize_ = 0;
    int firstNote_ = 0, lastNote_ = 127;
    int middleNote_ = 60;    // where degree 0 / the first map entry goes
    int referenceNote_ = 69; // A4…
    double referenceFreq_ = 440.0; // …at 440 Hz, unless a .kbm or the caller says otherwise
    int octaveDegree_ = 0;   // 0 = the scale's note count
    std::vector<int> map_;   // per pattern position: a scale degree, or -1 for 'x'
    mutable int identityCache_ = -1; // -1 unknown, 0 no, 1 yes (see isIdentity)
};

// --- the current (global) tuning -------------------------------------------------
// Static-duration storage; the default is the identity (12-TET), so every caller that never loads a tuning
// hears exactly what it heard before this module existed.

inline TuningSystem& currentTuningStorage()
{
    static TuningSystem current; // identity until set
    return current;
}
inline const TuningSystem& currentTuning() { return currentTuningStorage(); }
inline void setCurrentTuning (const TuningSystem& tuning) { currentTuningStorage() = tuning; }
inline void clearTuning() { currentTuningStorage() = TuningSystem(); }
} // namespace lynx::tuning
