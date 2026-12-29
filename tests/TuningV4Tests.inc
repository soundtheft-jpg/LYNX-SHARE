// V4: Tuning Systems (comparison matrix rows 65-67, core/Tuning.h): the .scl / .kbm readers, the mapping law
// documented in Tuning.h's header, and the application of the current tuning in hostpitch::of
// (core/HostNotePitch.h). The expected cents are the formats' own arithmetic: a ratio r is 1200 * log2(r)
// cents (3/2 = 701.955...), 19-TET's step is 1200 / 19 = 63.157895...

#include "core/HostNotePitch.h"
#include "core/Tuning.h"

namespace tuningv4
{
inline bool near (double got, double want, double tol = 1e-3) { return std::abs (got - want) <= tol; }

// 19 equal steps, written out as a .scl file carries them (cents values, '.' form)
inline const char* scl19tet = R"(! 19tet.scl
!
19-tone equal temperament
 19
!
 63.157895
 126.315789
 189.473684
 252.631579
 315.789474
 378.947368
 442.105263
 505.263158
 568.421053
 631.578947
 694.736842
 757.894737
 821.052632
 884.210526
 947.368421
 1010.526316
 1073.684211
 1136.842105
 1200.000000
)";

// a Pythagorean diatonic scale, ratios only (the last line is the bare-integer ratio form, 2 = 2/1)
inline const char* sclPythagorean = R"(! pyth.scl
!
Pythagorean diatonic
 7
!
 9/8
 81/64
 4/3
 3/2
 27/16
 243/128
 2
)";

// a 4-note pattern over the 19-TET scale: degree, degree, omitted ('x'), degree; the reference note is the
// middle note itself (60 at 440 Hz, artificial but legal), so the cents below read off the degrees directly
inline const char* kbmSmall = R"(! kbm test
!
! Size of map:
4
! First MIDI note number to retune:
0
! Last MIDI note number to retune:
127
! Middle note where the first entry of the mapping is mapped to:
60
! Reference note for which frequency is given:
60
! Frequency to tune the above note to (floating point e.g. 440.0):
440.0
! Scale degree to consider as formal octave:
19
! Keyboard map:
0
2
x
5
)";

// the same map with a narrow first..last range (60..67)
inline const char* kbmNarrow = R"(! kbm narrow
4
60
67
60
60
440.0
19
0
2
x
5
)";
} // namespace tuningv4

TEST (tuning_v4_default_is_identity_and_hostpitch_unchanged)
{
    using namespace tuningv4;
    lynx::tuning::clearTuning();
    const auto& current = lynx::tuning::currentTuning();
    CHECK (current.isIdentity() && ! current.hasScale());
    CHECK (current.centsForNote (60) == 0.0 && current.centsForNote (69) == 0.0);
    CHECK (near (current.frequencyForNote (69), 440.0, 1e-9));
    CHECK (near (current.frequencyForNote (60), 261.6255653, 1e-6)); // plain 12-TET C4 off A4 440

    // hostpitch::of without a tuning is the old law, bit for bit: +70 cents goes out one key up, 30 flat (VST3)
    const auto bent = lynx::hostpitch::of (60, 70.0f);
    CHECK (bent.key == 61 && near (bent.tuning, -30.0, 1e-3)); // (hostpitch's law is single precision)
    const auto plain = lynx::hostpitch::of (60, 0.0f);
    CHECK (plain.key == 60 && plain.tuning == 0.0f);
    const auto midi = lynx::hostpitch::of (60, 70.0f, lynx::hostpitch::Format::midi);
    CHECK (midi.key == 61 && midi.tuning == 0.0f); // MIDI-only formats drop the tuning
}

TEST (tuning_v4_scl_19tet)
{
    using namespace tuningv4;
    const auto t = lynx::tuning::TuningSystem::parseScl (scl19tet);
    CHECK (t.has_value());
    if (! t)
        return;
    CHECK (t->description() == "19-tone equal temperament" && t->scaleCount() == 19 && t->hasScale() && ! t->hasKbm());
    CHECK (! t->isIdentity());
    CHECK (near (t->pitchCentsForDegree (1), 63.157895));  // one step, 1200 / 19
    CHECK (near (t->pitchCentsForDegree (19), 1200.0));    // the formal octave
    CHECK (near (t->pitchCentsForDegree (20), 1263.157895)); // wraps by the octave degree
    CHECK (near (t->pitchCentsForDegree (-1), -63.157895));
    // the anchor: A4 (69, the reference note) is untouched, middle C takes degree 0 against it
    CHECK (near (t->centsForNote (69), 0.0, 1e-9));
    CHECK (near (t->centsForNote (60), 331.578947)); // 900 - 9 steps
    CHECK (near (t->centsForNote (61), 294.736842)); // 800 - 8 steps
    CHECK (near (t->frequencyForNote (69, 440.0), 440.0, 1e-9));
    CHECK (near (t->frequencyForNote (88, 440.0), 880.0)); // 19 steps up from A4: exactly the octave
    CHECK (near (t->frequencyForNote (60, 440.0), 316.854238));
    // a bad file is refused, with a reason
    std::string error;
    CHECK (! lynx::tuning::TuningSystem::parseScl ("! only a comment\n", &error) && ! error.empty());
    CHECK (! lynx::tuning::TuningSystem::parseScl ("desc\n3\n100.0\n", &error)); // fewer pitches than counted
}

TEST (tuning_v4_scl_pythagorean_ratios)
{
    using namespace tuningv4;
    const auto t = lynx::tuning::TuningSystem::parseScl (sclPythagorean);
    CHECK (t.has_value());
    if (! t)
        return;
    CHECK (t->scaleCount() == 7);
    CHECK (near (t->pitchCentsForDegree (1), 203.910002)); // 9/8
    CHECK (near (t->pitchCentsForDegree (4), 701.955001)); // 3/2, the fifth
    CHECK (near (t->pitchCentsForDegree (7), 1200.0));     // the bare integer 2 = 2/1
    // continuous default mapping: note 64 takes degree 4 (the fifth); the reference note 69 takes degree 9
    // (octave + degree 2 = 1200 + 407.82), so the offset and the frequency follow from those two pitches
    CHECK (near (t->centsForNote (64), -405.865003));
    CHECK (near (t->frequencyForNote (64, 440.0), 260.740741, 1e-6));
    CHECK (near (t->frequencyForNote (69, 440.0), 440.0, 1e-9));
}

TEST (tuning_v4_kbm_map_with_omitted_note)
{
    using namespace tuningv4;
    const auto t = lynx::tuning::TuningSystem::load (scl19tet, kbmSmall);
    CHECK (t.has_value());
    if (! t)
        return;
    CHECK (t->hasKbm() && t->middleNote() == 60 && t->referenceNote() == 60);
    CHECK (t->degreeForNote (60) == 0 && t->degreeForNote (61) == 2 && t->degreeForNote (63) == 5);
    CHECK (! t->degreeForNote (62).has_value() && ! t->isMapped (62)); // the 'x' entry
    CHECK (t->degreeForNote (64) == 19);  // one pattern repetition up adds the formal octave degree
    CHECK (t->degreeForNote (59) == -14); // one repetition down: entry 5 - 19
    CHECK (t->centsForNote (62) == 0.0);  // unmapped notes keep 12-TET
    CHECK (near (t->centsForNote (61), 26.315789)); // degree 2 against the 100-cent step
    CHECK (near (t->centsForNote (63), 15.789474)); // degree 5 against 300 cents
    CHECK (near (t->frequencyForNote (60), 440.0, 1e-9)); // the .kbm's reference note and frequency
    CHECK (near (t->frequencyForNote (63), 528.045197));

    // a second map with a narrow first..last range leaves the notes outside it unmapped
    auto ranged = *t;
    CHECK (ranged.loadKbm (kbmNarrow));
    CHECK (! ranged.isMapped (59) && ! ranged.isMapped (68) && ranged.centsForNote (68) == 0.0);
    CHECK (ranged.isMapped (60) && ranged.isMapped (67));
    std::string error;
    CHECK (! ranged.loadKbm ("! nothing\n", &error) && ! error.empty());
}

TEST (tuning_v4_global_state_and_hostpitch_application)
{
    using namespace tuningv4;
    const auto t = lynx::tuning::TuningSystem::parseScl (scl19tet);
    CHECK (t.has_value());
    if (! t)
        return;
    lynx::tuning::setCurrentTuning (*t);
    CHECK (! lynx::tuning::currentTuning().isIdentity());
    CHECK (near (lynx::tuning::currentTuning().centsForNote (60), 331.578947));
    // the tuning joins the note's fine pitch before hostpitch's rounding: note 60 at +331.579 cents goes out
    // on key 63, 31.579 cents sharp, on VST3
    const auto sent = lynx::hostpitch::of (60, 0.0f);
    CHECK (sent.key == 63 && near (sent.tuning, 31.578947, 1e-3));
    const auto bent = lynx::hostpitch::of (60, 10.0f); // the note's own cents ride on top
    CHECK (bent.key == 63 && near (bent.tuning, 41.578947, 1e-3));
    // clearing restores the old behaviour exactly
    lynx::tuning::clearTuning();
    CHECK (lynx::tuning::currentTuning().isIdentity());
    const auto plain = lynx::hostpitch::of (60, 0.0f);
    CHECK (plain.key == 60 && plain.tuning == 0.0f);
}
