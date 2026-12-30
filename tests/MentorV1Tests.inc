// Mentor v1 (2026-12-29): the Mentor as part of the system, present from the start — the guided arrival
// (core/MentorTemplates.h: five genres, their templates from TEMPLATES-RESEARCH.md, the project each one
// builds), the local guide that only points (core/MentorGuide.h, the G5 golden rule: it signals, never
// executes) and the honest cloud boundary (core/MentorCloud.h: no endpoint exists, nothing fakes a live
// Mentor). What these tests cannot prove (the JUCE app: the lobby's pages, the dock on screen, the glow
// over the real controls) is verified in the Mac build, by hand, against the checklist in the commit.

#include <set>
#include <string>

#include "core/MentorCloud.h"
#include "core/MentorGuide.h"
#include "core/MentorTemplates.h"

TEST (mentorv1_genre_table_is_sane)
{
    using namespace lynx::mentortemplates;
    const auto& table = genres();
    CHECK ((int) table.size() == 5);
    std::set<std::string> genreIds;
    for (const auto& g : table)
    {
        CHECK (genreIds.insert (g.id).second); // genre ids unique
        CHECK (g.bpm >= 100 && g.bpm <= 160);
        CHECK (! g.templates.empty());
        CHECK (g.templates.front().bpm == g.bpm); // the headline tempo is the first template's
        std::set<std::string> templateIds;
        for (const auto& t : g.templates)
        {
            CHECK (templateIds.insert (t.id).second); // template ids unique per genre
            CHECK (t.bpm >= 100 && t.bpm <= 160);
            CHECK (! t.sections.empty());
            CHECK (! t.channels.empty());
            int bars = 0;
            for (const auto& s : t.sections)
            {
                CHECK (s.bars > 0);
                bars += s.bars;
                CHECK (startBar (t, (std::size_t) (&s - &t.sections.front())) <= bars); // contiguous, in order
            }
            CHECK (totalBars (t) == bars);
        }
    }
    // the five genres of the research, by id, with the totals its draft specs promise
    const auto* psy = findGenre ("psytrance");
    const auto* techno = findGenre ("techno");
    const auto* house = findGenre ("house");
    const auto* dubstep = findGenre ("dubstep");
    const auto* prog = findGenre ("progressive");
    CHECK (psy != nullptr && techno != nullptr && house != nullptr && dubstep != nullptr && prog != nullptr);
    if (psy != nullptr && techno != nullptr && house != nullptr && dubstep != nullptr && prog != nullptr)
    {
        const auto* fullOn = findTemplate (*psy, "full-on");
        const auto* peakTime = findTemplate (*techno, "peak-time");
        const auto* classic = findTemplate (*house, "classic");
        const auto* techHouse = findTemplate (*house, "tech-house");
        const auto* festival = findTemplate (*dubstep, "festival");
        const auto* club = findTemplate (*prog, "club");
        CHECK (fullOn != nullptr && peakTime != nullptr && classic != nullptr
            && techHouse != nullptr && festival != nullptr && club != nullptr);
        if (fullOn != nullptr)   CHECK (totalBars (*fullOn) == 320);
        if (peakTime != nullptr) { CHECK (totalBars (*peakTime) == 240); CHECK (peakTime->bpm == 132); }
        if (classic != nullptr)  CHECK (totalBars (*classic) == 192);
        if (techHouse != nullptr) { CHECK (totalBars (*techHouse) == 208); CHECK (techHouse->bpm == 126); }
        if (festival != nullptr) CHECK (totalBars (*festival) == 128);
        if (club != nullptr)     CHECK (totalBars (*club) == 224);
    }
    CHECK (findGenre ("reggaeton") == nullptr);
}

TEST (mentorv1_templates_build_what_they_promise)
{
    using namespace lynx::mentortemplates;
    for (const auto& g : genres())
        for (const auto& t : g.templates)
        {
            const auto song = buildSong (g, t);
            CHECK (song.bpm == (double) t.bpm);
            CHECK (song.mode == lynx::PlayMode::song);
            // the channels, in order, each on its own mixer insert and its own instrument track
            CHECK ((int) song.channels.size() == (int) t.channels.size());
            for (std::size_t i = 0; i < t.channels.size() && i < song.channels.size(); ++i)
            {
                CHECK (song.channels[i].name == t.channels[i].name);
                CHECK (song.channels[i].mixerTrack == (int) i + 1);
                CHECK (! lynx::trackmodes::instrumentTracksOf (song, (int) i).empty());
            }
            // the master limiter the house template carries
            bool limiter = false;
            for (const auto& fx : song.mixer[0].effects)
                limiter = limiter || fx.kind == lynx::EffectKind::limiter;
            CHECK (limiter);
            // the named returns on free inserts after the channels
            for (std::size_t r = 0; r < t.returns.size(); ++r)
                CHECK (song.mixer[t.channels.size() + 1 + r].name == t.returns[r]);
            // one plain marker per section, at its first bar, in order
            const auto& markers = song.markers();
            CHECK ((int) markers.size() == (int) t.sections.size());
            int bar = 1;
            for (std::size_t i = 0; i < t.sections.size() && i < markers.size(); ++i)
            {
                CHECK (markers[i].name == t.sections[i].name);
                CHECK (markers[i].tick == (std::int64_t) (bar - 1) * song.barTicks());
                CHECK (markers[i].action == lynx::Marker::none);
                bar += t.sections[i].bars;
            }
        }
    // the index entry builds the same song; a bad pick falls back to scratch, never to a crash
    const auto byIndex = buildSong (1, 0);
    const auto& techno = genres()[1];
    CHECK (byIndex.bpm == (double) techno.templates[0].bpm);
    CHECK ((int) byIndex.channels.size() == (int) techno.templates[0].channels.size());
    CHECK (buildSong (99, 0).markers().empty());
    CHECK (buildSong (0, 99).markers().empty());
}

TEST (mentorv1_scratch_is_the_empty_linear_template)
{
    using namespace lynx::mentortemplates;
    const auto song = buildScratchSong();
    const auto plain = lynx::trackonly::linearTemplate();
    CHECK (song.markers().empty()); // no structure drawn: starting from zero means zero
    CHECK (song.channels.size() == plain.channels.size());
    CHECK (song.bpm == plain.bpm);
    CHECK (song.mode == lynx::PlayMode::song);
}

TEST (mentorv1_guide_truth_table)
{
    using namespace lynx::mentorguide;
    // Solo never points, whatever the project looks like
    for (const auto s : { Snapshot { 0, 0, 0, false }, Snapshot { 4, 2, 16, true }, Snapshot { 1, 0, 0, false } })
        CHECK (nextHint (Mode::solo, s) == Hint::none);
    // Analysis always answers the analysis entry
    CHECK (nextHint (Mode::analysis, { 0, 0, 0, false }) == Hint::analysis);
    CHECK (nextHint (Mode::analysis, { 8, 4, 64, true }) == Hint::analysis);
    // Mentor mode: the first-hour order — instrument, clip, notes, listen, balance
    CHECK (nextHint (Mode::mentor, { 0, 0, 0, false }) == Hint::addTrack);
    CHECK (nextHint (Mode::mentor, { 0, 5, 9, true }) == Hint::addTrack); // channels first, always
    CHECK (nextHint (Mode::mentor, { 3, 0, 0, false }) == Hint::addClip);
    CHECK (nextHint (Mode::mentor, { 3, 2, 0, false }) == Hint::writeNotes);
    CHECK (nextHint (Mode::mentor, { 3, 2, 8, false }) == Hint::pressPlay);
    CHECK (nextHint (Mode::mentor, { 3, 2, 8, true }) == Hint::openMixer);
    // every hint has a line; the guide only ever points (it holds no Song and executes nothing)
    for (const auto h : { Hint::none, Hint::addTrack, Hint::addClip, Hint::writeNotes, Hint::pressPlay, Hint::openMixer, Hint::analysis })
        CHECK (lineFor (h) != nullptr && lineFor (h)[0] != '\0');
}

TEST (mentorv1_cloud_stub_is_honest)
{
    using namespace lynx::mentorcloud;
    UnavailableSession stub;
    CHECK (stub.status() == Status::notConfigured);
    CHECK (stub.endpointBase().empty());
    CHECK (! stub.start());
    CHECK (! stub.say ("hello"));
    CHECK (! stub.sendContext ("{}"));
    CHECK (stub.status() == Status::notConfigured); // a refused start changes nothing: no fake live state
    // the factory never invents a connection, not even for a plausible-looking base
    for (const auto* base : { "", "https://mentor.soundmentor.example" })
    {
        auto session = createSession (base);
        CHECK (session != nullptr);
        CHECK (session->status() == Status::notConfigured);
        CHECK (! session->start());
    }
}
