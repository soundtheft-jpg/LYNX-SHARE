// SoundMentor v6 (2026-12-29): the v6 core headers, held to what they promise — the living orb
// (core/OrbMotion.h: radius, highlight and sparks all MOVE with the phase), the selected channel's
// device chain as data (core/DeviceChain.h), the Vocal Booth's stock roster and its honest cloud
// stub (core/VocalBooth.h), The Filter's local scoring (core/FilterMatch.h: tempo 40 / length 25 /
// structure 20 / substance 15, reasons always present), the Unreleased Weapons vault's custody on
// disk (core/WeaponsVault.h: unique names, protection by size + FNV hash, tamper alarm), the
// Community feed's local moderation (core/CommunityFeed.h), the Artwork Lab's deterministic covers
// (core/ArtworkLab.h), the Branding Booth's kit (core/BrandingBooth.h), the Photoshoot grades
// (core/PhotoshootRoom.h), the Marketing campaign (core/MarketingRoom.h), the Browser search's new
// punctuation-blind matching (core/SearchQuery.cpp v6: "ProQ" finds "FabFilter Pro-Q 4", wildcards
// unchanged) and the first-run language law (ui/I18nLocale.h: English first, always).
// What these tests cannot prove (the JUCE rooms on screen: the orb painted and breathing in the
// Lobby, the device bar under the Studio, a grade applied pixel by pixel, the PNG exports) is
// verified in the Mac build, by hand. The Weapons tests use a real temporary folder on disk and
// remove it when they are done.

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "core/ArtworkLab.h"
#include "core/BrandingBooth.h"
#include "core/CommunityFeed.h"
#include "core/DeviceChain.h"
#include "core/FilterMatch.h"
#include "core/MarketingRoom.h"
#include "core/OrbMotion.h"
#include "core/PhotoshootRoom.h"
#include "core/SearchQuery.h"
#include "core/VocalBooth.h"
#include "core/WeaponsVault.h"
#include "ui/I18nLocale.h"

TEST (v6_orbmotion_moves_and_stays_in_bounds)
{
    using namespace lynx::orbmotion;
    const auto a = lookAt (0.0);
    const auto b = lookAt (1.3);
    // the orb must actually MOVE: radius, highlight and sparks all change with the phase
    CHECK (std::abs (a.radiusScale - b.radiusScale) > 1.0e-3f);
    CHECK (std::abs (a.highlightAngle - b.highlightAngle) > 1.0e-3f);
    CHECK (std::abs (a.glowAlpha - b.glowAlpha) > 1.0e-3f);
    bool sparkMoved = false;
    for (std::size_t i = 0; i < a.sparks.size(); ++i)
        sparkMoved = sparkMoved || std::abs (a.sparks[i].angle - b.sparks[i].angle) > 1.0e-3f
                                || std::abs (a.sparks[i].alpha - b.sparks[i].alpha) > 1.0e-3f;
    CHECK (sparkMoved);
    // and it stays inside its bounds, across a long sweep of phases
    for (double t = -5.0; t < 60.0; t += 0.37)
    {
        const auto look = lookAt (t);
        CHECK (look.breath >= 0.0f && look.breath <= 1.0f);
        CHECK (look.radiusScale >= 0.95f && look.radiusScale <= 1.05f);
        CHECK (look.glowAlpha >= 0.0f && look.glowAlpha <= 1.0f);
        CHECK (look.highlightLift >= -1.0f && look.highlightLift <= 1.0f);
        CHECK (look.rimAlpha >= 0.0f && look.rimAlpha <= 1.0f);
        CHECK (look.coreAlpha >= 0.0f && look.coreAlpha <= 1.0f);
        CHECK (look.sparks.size() == 6);
        for (const auto& s : look.sparks)
        {
            CHECK (s.distance >= 0.0f && s.distance <= 1.15f);
            CHECK (s.size > 0.0f);
            CHECK (s.alpha >= 0.0f && s.alpha <= 1.0f);
        }
    }
}

TEST (v6_orbmotion_is_deterministic)
{
    using namespace lynx::orbmotion;
    const auto a = lookAt (2.5);
    const auto b = lookAt (2.5);
    CHECK (a.breath == b.breath);
    CHECK (a.radiusScale == b.radiusScale);
    CHECK (a.highlightAngle == b.highlightAngle);
    CHECK (a.sparks[3].angle == b.sparks[3].angle);
    CHECK (a.sparks[3].distance == b.sparks[3].distance);
    // a full breath later (3.6 s) the breath wave is back where it was, the turning light is not
    const auto c = lookAt (2.5 + 3.6);
    CHECK (std::abs (a.breath - c.breath) < 1.0e-4f);
    CHECK (std::abs (a.highlightAngle - c.highlightAngle) > 0.1f);
}

// The DeviceChain tests build a real Song, whose construction pulls Song.cpp's whole link chain
// (MidiGenerate, MidiTools, NoteTools...). A minimal standalone harness may define
// LYNX_V6_HARNESS_NO_DEVICECHAIN to skip just these two tests; the full build never defines it.
#ifndef LYNX_V6_HARNESS_NO_DEVICECHAIN
TEST (v6_devicechain_instruments_then_effects)
{
    using namespace lynx::devicechain;
    lynx::Song song;
    song.mixer.push_back (lynx::MixerTrack {}); // 0 = Master
    song.mixer.push_back (lynx::MixerTrack {}); // 1
    song.mixer.push_back (lynx::MixerTrack {}); // 2
    auto addChannel = [&] (int insert, bool muted) {
        lynx::ChannelDef channel;
        channel.mixerTrack = insert;
        channel.muted = muted;
        song.channels.push_back (channel);
    };
    addChannel (1, false); // channel 0
    addChannel (2, false); // channel 1: another insert, must not appear in insert 1's chain
    addChannel (1, true);  // channel 2: routed to 1, muted
    addChannel (1, false); // channel 3
    lynx::EffectSlot on, off;
    on.enabled = true;
    off.enabled = false;
    song.mixer[1].effects.push_back (on);
    song.mixer[1].effects.push_back (off);

    const auto chain = entriesFor (song, 1);
    CHECK ((int) chain.size() == 5); // 3 instruments, then 2 effects
    CHECK (chain[0].kind == Entry::Kind::instrument && chain[0].channel == 0 && chain[0].enabled);
    CHECK (chain[1].kind == Entry::Kind::instrument && chain[1].channel == 2 && ! chain[1].enabled); // muted channel
    CHECK (chain[2].kind == Entry::Kind::instrument && chain[2].channel == 3 && chain[2].enabled);
    CHECK (chain[3].kind == Entry::Kind::effect && chain[3].slot == 0 && chain[3].enabled);
    CHECK (chain[4].kind == Entry::Kind::effect && chain[4].slot == 1 && ! chain[4].enabled);
    // the Master carries no routed channel and no effects here: an empty chain, not a crash
    CHECK (entriesFor (song, 0).empty());
    // insert 2 sees only its own channel
    const auto chain2 = entriesFor (song, 2);
    CHECK ((int) chain2.size() == 1 && chain2[0].kind == Entry::Kind::instrument && chain2[0].channel == 1);
}

TEST (v6_devicechain_out_of_range_and_channel_door)
{
    using namespace lynx::devicechain;
    lynx::Song song;
    song.mixer.push_back (lynx::MixerTrack {});
    song.mixer.push_back (lynx::MixerTrack {});
    lynx::ChannelDef channel;
    channel.mixerTrack = 1;
    song.channels.push_back (channel);
    lynx::EffectSlot fx;
    song.mixer[1].effects.push_back (fx);

    CHECK (entriesFor (song, -1).empty());
    CHECK (entriesFor (song, 2).empty());
    CHECK (entriesFor (song, 99).empty());
    // the channel's door gives the same list as its insert's door
    const auto byChannel = entriesForChannel (song, 0);
    const auto byInsert = entriesFor (song, 1);
    CHECK (byChannel.size() == byInsert.size());
    CHECK ((int) byChannel.size() == 2);
    CHECK (byChannel[0].kind == Entry::Kind::instrument && byChannel[0].channel == 0);
    CHECK (byChannel[1].kind == Entry::Kind::effect && byChannel[1].slot == 0);
    CHECK (entriesForChannel (song, -1).empty());
    CHECK (entriesForChannel (song, 1).empty());
}
#endif // LYNX_V6_HARNESS_NO_DEVICECHAIN

TEST (v6_vocalbooth_roster_is_three_and_three)
{
    using namespace lynx::vocalbooth;
    const auto& table = roster();
    CHECK ((int) table.size() == 6);
    int female = 0, male = 0;
    std::set<std::string> ids;
    for (const auto& v : table)
    {
        CHECK (ids.insert (v.id).second); // ids unique
        CHECK (v.name != nullptr && v.name[0] != '\0');
        CHECK (v.range != nullptr && v.range[0] != '\0');
        if (std::string (v.voice) == "female")
            ++female;
        else if (std::string (v.voice) == "male")
            ++male;
        else
            CHECK (false); // every voice is one of the two
    }
    CHECK (female == 3);
    CHECK (male == 3);
    CHECK (findVocalist ("valentina") != nullptr);
    CHECK (findVocalist ("santiago") != nullptr);
    CHECK (findVocalist ("no-such-voice") == nullptr);
}

TEST (v6_vocalbooth_render_stub_is_honest_and_roundtrips)
{
    using namespace lynx::vocalbooth;
    Booth booth;
    Take take;
    take.name = "Hook | Take 1";
    take.vocalistId = "lucia";
    take.line = "we run \\ into the light";
    take.melody = { 60, 62, 64, 67 };
    booth.takes.push_back (take);
    // the stub NEVER renders: it returns false even for a good take — and says so on the take itself
    CHECK (! booth.requestRender (0));
    CHECK (booth.takes[0].state == TakeState::awaitingCloud);
    // a bad index renders nothing and changes nothing
    Booth other;
    other.takes.push_back (take);
    CHECK (! other.requestRender (5));
    CHECK (! other.requestRender (-1));
    CHECK (other.takes[0].state == TakeState::draft);
    // serialize / parse round-trips exactly, escapes and state included
    const auto parsed = Booth::parse (booth.serialize());
    CHECK ((int) parsed.takes.size() == 1);
    CHECK (parsed.takes[0].name == take.name);
    CHECK (parsed.takes[0].vocalistId == take.vocalistId);
    CHECK (parsed.takes[0].line == take.line);
    CHECK (parsed.takes[0].melody == take.melody);
    CHECK (parsed.takes[0].state == TakeState::awaitingCloud);
    CHECK (Booth::parse ("").takes.empty());
    CHECK (Booth {}.serialize().empty());
}

TEST (v6_filtermatch_profiles_and_trimnumber)
{
    using namespace lynx::filtermatch;
    CHECK ((int) profiles().size() == 7);
    std::set<std::string> ids;
    for (const auto& p : profiles())
    {
        CHECK (ids.insert (p.id).second);
        CHECK (p.bpmLo < p.bpmHi);
        CHECK (p.minBars > 0);
        CHECK (p.idealSections > 0);
    }
    CHECK (trimNumber (132.0) == "132");
    CHECK (trimNumber (124.5) == "124.5");
    CHECK (trimNumber (128.0) == "128");
    CHECK (trimNumber (120.5) == "120.5");
}

TEST (v6_filtermatch_scoring_weights_and_order)
{
    using namespace lynx::filtermatch;
    const auto& peak = profiles()[0]; // peak-techno: 128-138 BPM, 160+ bars, 6 sections
    CHECK (std::string (peak.id) == "peak-techno");
    // a project built exactly to the profile earns every point: 40 + 25 + 20 + 15
    ProjectStats perfect;
    perfect.bpm = 132.0;
    perfect.bars = 240;
    perfect.sections = 6;
    perfect.clips = 20;
    perfect.notes = 200;
    const auto fit = scoreAgainst (perfect, peak);
    CHECK (fit.score == 100);
    CHECK (fit.profile == &peak);
    CHECK ((int) fit.reasons.size() == 4); // tempo, length, structure, substance — the whole story
    // an empty project at no tempo earns nothing, but still gets its reasons
    const auto empty = scoreAgainst (ProjectStats {}, peak);
    CHECK (empty.score == 0);
    CHECK (! empty.reasons.empty());
    // tempo alone, exactly in range, on an otherwise empty project: the 40 and nothing else
    ProjectStats tempoOnly;
    tempoOnly.bpm = 130.0;
    CHECK (scoreAgainst (tempoOnly, peak).score == 40);
    // no profile ever scores above 100, and every fit in a report carries reasons
    for (const auto& f : analyse (perfect))
    {
        CHECK (f.score >= 0 && f.score <= 100);
        CHECK (! f.reasons.empty());
        CHECK (f.profile != nullptr);
    }
    // analyse orders best first: a melodic-house-shaped project puts that profile on top, at 100
    ProjectStats melodic;
    melodic.bpm = 122.0;
    melodic.bars = 200;
    melodic.sections = 7;
    melodic.clips = 16;
    melodic.notes = 128;
    const auto report = analyse (melodic);
    CHECK ((int) report.size() == 7);
    CHECK (std::string (report.front().profile->id) == "melodic-house");
    CHECK (report.front().score == 100);
    for (std::size_t i = 1; i < report.size(); ++i)
        CHECK (report[i - 1].score >= report[i].score); // descending, all the way down
}

TEST (v6_weaponsvault_add_copies_with_unique_names)
{
    using namespace lynx::weaponsvault;
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / "lynx-v6-vault-add";
    fs::remove_all (root);
    const auto sourceDir = root / "incoming";
    fs::create_directories (sourceDir);
    auto writeFile = [] (const fs::path& file, const std::string& bytes) {
        std::ofstream out (file, std::ios::binary);
        out << bytes;
    };
    writeFile (sourceDir / "weapon.wav", "RIFF-secret-weapon-bytes");
    Vault vault (root / "vault");
    CHECK (vault.addTrack (sourceDir / "weapon.wav") == "weapon.wav");
    // the same name again is kept, made unique with " (2)" — never overwritten
    CHECK (vault.addTrack (sourceDir / "weapon.wav") == "weapon (2).wav");
    CHECK (vault.addTrack (sourceDir / "weapon.wav") == "weapon (3).wav");
    // a missing source copies nothing
    CHECK (vault.addTrack (sourceDir / "ghost.wav").empty());
    const auto& tracks = vault.list();
    CHECK ((int) tracks.size() == 3);
    for (const auto& t : tracks)
        CHECK (! t.protectedTrack);
    // the copy is real: the vault's file holds the source's bytes
    std::ifstream in (vault.filePath ("weapon.wav"), std::ios::binary);
    const std::string copied ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
    CHECK (copied == "RIFF-secret-weapon-bytes");
    fs::remove_all (root);
    CHECK (! fs::exists (root));
}

TEST (v6_weaponsvault_protect_verify_and_remove)
{
    using namespace lynx::weaponsvault;
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / "lynx-v6-vault-protect";
    fs::remove_all (root);
    const auto sourceDir = root / "incoming";
    fs::create_directories (sourceDir);
    {
        std::ofstream out (sourceDir / "gem.wav", std::ios::binary);
        out << "unreleased-gem-audio";
    }
    Vault vault (root / "vault");
    CHECK (vault.addTrack (sourceDir / "gem.wav") == "gem.wav");
    CHECK (vault.verify().empty()); // nothing protected, nothing broken
    CHECK (! vault.setProtected ("not-there.wav", true));
    CHECK (vault.setProtected ("gem.wav", true));
    // the manifest record is real: size and a 16-hex-digit FNV hash, and the file is read-only
    const auto& tracks = vault.list();
    CHECK ((int) tracks.size() == 1);
    CHECK (tracks[0].protectedTrack);
    CHECK (tracks[0].sizeBytes == std::string ("unreleased-gem-audio").size());
    CHECK ((int) tracks[0].hash.size() == 16);
    CHECK ((fs::status (vault.filePath ("gem.wav")).permissions() & fs::perms::owner_write) == fs::perms::none);
    CHECK (vault.verify().empty()); // untouched: the alarm is silent
    // a protected track cannot be removed
    CHECK (! vault.removeTrack ("gem.wav"));
    CHECK (fs::exists (vault.filePath ("gem.wav")));
    // tamper with it (write access restored by hand, as an editor would) and the vault sees it
    fs::permissions (vault.filePath ("gem.wav"), fs::perms::owner_write, fs::perm_options::add);
    {
        std::ofstream out (vault.filePath ("gem.wav"), std::ios::binary | std::ios::app);
        out << "x";
    }
    const auto broken = vault.verify();
    CHECK ((int) broken.size() == 1 && broken[0] == "gem.wav");
    // unprotect, and only then can it leave the vault
    CHECK (vault.setProtected ("gem.wav", false));
    CHECK (vault.verify().empty());
    CHECK (vault.removeTrack ("gem.wav"));
    CHECK (! fs::exists (vault.filePath ("gem.wav")));
    CHECK (! vault.removeTrack ("gem.wav")); // already gone
    fs::remove_all (root);
    CHECK (! fs::exists (root));
}

TEST (v6_community_feed_visibility_and_moderation)
{
    using namespace lynx::community;
    Feed feed;
    Post a; a.author = "ana"; a.kind = PostKind::tip; a.text = "sidechain the reverb";
    Post b; b.author = "beto"; b.kind = PostKind::trackShare; b.text = "new weapon"; b.audioPath = "weapon.wav";
    Post c; c.author = "ana"; c.kind = PostKind::lookingFor; c.text = "need vox"; c.wants = "a singer";
    CHECK (feed.addPost (a) == 1); // ids climb from 1
    CHECK (feed.addPost (b) == 2);
    CHECK (feed.addPost (c) == 3);
    auto visible = feed.visible();
    CHECK ((int) visible.size() == 3);
    CHECK (visible[0]->id == 3 && visible[1]->id == 2 && visible[2]->id == 1); // newest first
    // report hides the one post, and only that one
    CHECK (feed.report (2));
    CHECK (! feed.report (999));
    visible = feed.visible();
    CHECK ((int) visible.size() == 2 && visible[0]->id == 3 && visible[1]->id == 1);
    // block hides everything that author posts; unblock brings them back (the reported post stays hidden)
    feed.block ("ana");
    CHECK (feed.isBlocked ("ana"));
    visible = feed.visible();
    CHECK (visible.empty());
    feed.unblock ("ana");
    CHECK (! feed.isBlocked ("ana"));
    visible = feed.visible();
    CHECK ((int) visible.size() == 2 && visible[0]->id == 3 && visible[1]->id == 1);
    CHECK ((int) feed.all().size() == 3); // moderation hides; it never deletes
}

TEST (v6_community_roundtrip_includes_blocked)
{
    using namespace lynx::community;
    Feed feed;
    Post a; a.author = "a|na"; a.kind = PostKind::trackShare; a.text = "drop | at 32"; a.audioPath = "w.wav";
    Post b; b.author = "beto"; b.kind = PostKind::tip; b.text = "tune first";
    feed.addPost (a);
    feed.addPost (b);
    feed.report (1);
    feed.block ("spammer");
    auto parsed = Feed::parse (feed.serialize());
    CHECK ((int) parsed.all().size() == 2);
    CHECK (parsed.all()[0].author == "a|na"); // the escape survives the trip
    CHECK (parsed.all()[0].text == "drop | at 32");
    CHECK (parsed.all()[0].kind == PostKind::trackShare);
    CHECK (parsed.all()[0].reported);
    CHECK (! parsed.all()[1].reported);
    CHECK (parsed.isBlocked ("spammer")); // blocked authors ride along in the file
    CHECK ((int) parsed.visible().size() == 1 && parsed.visible()[0]->id == 2);
    // ids are never reused, not even across a save/load
    Post d; d.author = "cora"; d.text = "next";
    CHECK (parsed.addPost (d) == 3);
    CHECK (Feed::parse ("").all().empty());
}

TEST (v6_artworklab_palettes)
{
    using namespace lynx::artworklab;
    std::set<std::string> seen;
    for (int i = 0; i <= 4; ++i)
    {
        const auto p = paletteFor (i);
        const auto key = std::to_string (p.background) + "/" + std::to_string (p.accent) + "/"
                       + std::to_string (p.second) + "/" + std::to_string (p.text);
        CHECK (seen.insert (key).second); // the five genre palettes are all different
    }
    // an index outside the table gets the house palette, exactly
    const Palette house;
    for (const int i : { -1, 5, 99 })
    {
        const auto p = paletteFor (i);
        CHECK (p.background == house.background && p.accent == house.accent
            && p.second == house.second && p.text == house.text);
    }
    CHECK (house.accent == 0xffccff00u); // the house lime
    CHECK (house.background == 0xff0f1216u); // the house black
}

TEST (v6_artworklab_layout_is_deterministic_and_in_bounds)
{
    using namespace lynx::artworklab;
    CoverSpec spec;
    spec.title = "Neon Skyline";
    spec.artist = "SoundTheft";
    spec.genreIndex = 1;
    spec.seed = 42;
    const auto first = layout (spec);
    const auto second = layout (spec);
    CHECK (! first.empty());
    CHECK (first.size() == second.size()); // same spec = same layout, always
    for (std::size_t i = 0; i < first.size(); ++i)
    {
        CHECK (first[i].kind == second[i].kind);
        CHECK (first[i].x == second[i].x && first[i].y == second[i].y);
        CHECK (first[i].w == second[i].w && first[i].h == second[i].h);
    }
    for (const auto& s : first)
    {
        CHECK (s.x >= -0.15f && s.x <= 1.15f);
        CHECK (s.y >= -0.15f && s.y <= 1.15f);
        CHECK (s.w > 0.0f && s.h > 0.0f);
        CHECK (s.kind >= 0 && s.kind <= 3);
    }
    // the composition is all there: rings, beams, the bar row and the horizon glow
    int rings = 0, beams = 0, bars = 0, glows = 0;
    for (const auto& s : first)
    {
        if (s.kind == 0) ++rings;
        if (s.kind == 1) ++beams;
        if (s.kind == 2) ++bars;
        if (s.kind == 3) ++glows;
    }
    CHECK (rings == 3);
    CHECK (beams >= 2 && beams <= 3);
    CHECK (bars == 9);
    CHECK (glows == 1);
    // another seed is another cover
    CoverSpec other = spec;
    other.seed = 7;
    const auto varied = layout (other);
    bool differs = varied.size() != first.size();
    for (std::size_t i = 0; i < first.size() && i < varied.size(); ++i)
        differs = differs || first[i].x != varied[i].x || first[i].y != varied[i].y || first[i].h != varied[i].h;
    CHECK (differs);
}

TEST (v6_brandingbooth_tables_sheet_and_sizes)
{
    using namespace lynx::brandingbooth;
    CHECK ((int) marks().size() == 4);
    CHECK ((int) palettes().size() == 5);
    std::set<std::string> ids;
    for (const auto& m : marks())
        CHECK (ids.insert (m.id).second);
    ids.clear();
    for (const auto& p : palettes())
        CHECK (ids.insert (p.id).second);
    CHECK (Kit::exportSizes() == std::vector<int> ({ 1024, 512, 256, 128 }));
    Kit kit;
    kit.artistName = "SoundTheft";
    kit.tagline = "Cancun to the world";
    const auto sheet = kit.brandSheet();
    CHECK (sheet.find ("SoundTheft") != std::string::npos); // the sheet names the artist
    CHECK (sheet.find ("1024") != std::string::npos);       // ... and the export sizes
    CHECK (sheet.find ("512") != std::string::npos);
    CHECK (sheet.find ("transparent PNG") != std::string::npos); // the logo law, in writing
    // an unknown mark or palette falls back to the first entry, never to a null
    Kit odd;
    odd.markId = "no-such-mark";
    odd.paletteId = "no-such-palette";
    CHECK (odd.mark() == &marks().front());
    CHECK (odd.palette() == &palettes().front());
    CHECK (std::string (kit.mark()->id) == "orb"); // the defaults
    CHECK (std::string (kit.palette()->id) == "lime");
}

TEST (v6_brandingbooth_roundtrip)
{
    using namespace lynx::brandingbooth;
    Kit kit;
    kit.artistName = "Dianna | La Jefa";
    kit.tagline = "sabor \\ y sonido";
    kit.markId = "diamond";
    kit.paletteId = "gold";
    const auto parsed = Kit::parse (kit.serialize());
    CHECK (parsed.artistName == kit.artistName);
    CHECK (parsed.tagline == kit.tagline);
    CHECK (parsed.markId == "diamond");
    CHECK (parsed.paletteId == "gold");
    CHECK (std::string (parsed.mark()->id) == "diamond");
    CHECK (std::string (parsed.palette()->id) == "gold");
    // an empty file is the default kit (orb, lime), not a crash
    const auto blank = Kit::parse ("");
    CHECK (blank.markId == "orb" && blank.paletteId == "lime");
}

TEST (v6_photoshoot_grades_and_export_name)
{
    using namespace lynx::photoshoot;
    const auto& table = grades();
    CHECK ((int) table.size() == 6);
    std::set<std::string> ids;
    for (const auto& g : table)
        CHECK (ids.insert (g.id).second);
    // the first grade is "original", and it is exactly neutral
    const auto& original = table.front();
    CHECK (std::string (original.id) == "original");
    CHECK (original.brightness == 0.0f && original.contrast == 1.0f && original.saturation == 1.0f);
    CHECK (original.warmth == 0.0f && original.vignette == 0.0f && original.grain == 0.0f);
    // every other grade changes something (a look that changes nothing is not a look)
    for (std::size_t i = 1; i < table.size(); ++i)
    {
        const auto& g = table[i];
        CHECK (g.brightness != 0.0f || g.contrast != 1.0f || g.saturation != 1.0f
            || g.warmth != 0.0f || g.vignette != 0.0f || g.grain != 0.0f);
    }
    CHECK (findGrade ("stage-smoke") != nullptr);
    CHECK (findGrade ("no-such-grade") == nullptr);
    CHECK (exportName ("dir/artist.jpg", "stage-smoke") == "artist_stage-smoke.png");
    CHECK (exportName ("artist.jpg", "original") == "artist_original.png");
    CHECK (exportName ("a/b/photo", "neon-night") == "photo_neon-night.png");
}

TEST (v6_marketing_checklist_and_progress)
{
    using namespace lynx::marketing;
    const auto& table = checklist();
    CHECK ((int) table.size() == 9);
    std::set<std::string> ids;
    for (std::size_t i = 0; i < table.size(); ++i)
    {
        CHECK (ids.insert (table[i].id).second); // ids unique
        if (i > 0)
            CHECK (table[i].dayOffset > table[i - 1].dayOffset); // the run-up runs in time order
    }
    CHECK (table.front().dayOffset < 0); // it starts before release day...
    CHECK (table.back().dayOffset > 0);  // ...and ends after it
    Campaign campaign;
    CHECK (campaign.progress() == std::make_pair (0, 9));
    campaign.setDone ("announce", true);
    CHECK (campaign.isDone ("announce"));
    CHECK (campaign.progress() == std::make_pair (1, 9));
    campaign.setDone ("announce", true); // checking twice is still one check
    CHECK (campaign.progress() == std::make_pair (1, 9));
    CHECK ((int) campaign.doneIds.size() == 1);
    campaign.setDone ("releaseday", true);
    CHECK (campaign.progress() == std::make_pair (2, 9));
    campaign.setDone ("announce", false);
    CHECK (! campaign.isDone ("announce"));
    CHECK (campaign.progress() == std::make_pair (1, 9));
}

TEST (v6_marketing_copy_and_roundtrip)
{
    using namespace lynx::marketing;
    for (const auto* platform : { "instagram", "tiktok", "x", "anything-else" })
    {
        const auto copy = copyFor (platform, "Neon Skyline", "SoundTheft");
        CHECK (copy.find ("Neon Skyline") != std::string::npos); // the title is substituted...
        CHECK (copy.find ("SoundTheft") != std::string::npos);  // ...and so is the artist
        CHECK (copy.find ("{title}") == std::string::npos);      // no placeholder survives
        CHECK (copy.find ("{artist}") == std::string::npos);
    }
    CHECK (copyFor ("instagram", "A", "B") != copyFor ("tiktok", "A", "B")); // each platform its own words
    Campaign campaign;
    campaign.releaseTitle = "Neon Skyline";
    campaign.artistName = "SoundTheft";
    campaign.setDone ("announce", true);
    campaign.setDone ("filter", true);
    const auto parsed = Campaign::parse (campaign.serialize());
    CHECK (parsed.releaseTitle == "Neon Skyline");
    CHECK (parsed.artistName == "SoundTheft");
    CHECK (parsed.isDone ("announce") && parsed.isDone ("filter"));
    CHECK (! parsed.isDone ("teaser"));
    CHECK (parsed.progress() == std::make_pair (2, 9));
    CHECK (Campaign::parse ("").progress() == std::make_pair (0, 9));
}

TEST (v6_search_punctuation_blind_matching)
{
    using namespace lynx::search;
    const std::string plugin = "FabFilter Pro-Q 4";
    // v6: the same plugin is found however the punctuation is typed — or not typed at all
    CHECK (matches ("ProQ", plugin));
    CHECK (matches ("proq", plugin));
    CHECK (matches ("pro q", plugin));
    CHECK (matches ("Pro-Q", plugin));
    CHECK (matches ("pro_q", plugin));
    CHECK (matches ("fabfilter proq", plugin));
    // the blind form invents nothing: a different plugin still does not match
    CHECK (! matches ("proq", "Serum 2"));
    CHECK (! matches ("serum", plugin));
    // and the plain substring law underneath is untouched
    CHECK (matches ("fabfilter", plugin));
    CHECK (matches ("pro", plugin));
    CHECK (! matches ("fabfilter serum", plugin));
    CHECK (matches ("", plugin)); // an empty query matches everything
}

TEST (v6_search_negation_blind_and_wildcards_unchanged)
{
    using namespace lynx::search;
    const std::string plugin = "FabFilter Pro-Q 4";
    // a negated term excludes in its blind form too: "-proq" keeps "Pro-Q 4" out
    CHECK (! matches ("-proq", plugin));
    CHECK (! matches ("fabfilter -proq", plugin));
    CHECK (! matches ("NOT proq", plugin));
    CHECK (matches ("-proq", "Serum 2")); // ...and only that plugin
    CHECK (matches ("-serum", plugin));
    // wildcards did NOT change: they still match the whole raw name, punctuation and all
    CHECK (matches ("pro*4", "Pro-Q 4"));
    CHECK (! matches ("pro*4", plugin)); // not a substring law: the name does not start with "pro"
    CHECK (! matches ("pro*4", "Pro-Q 3"));
    CHECK (matches ("*pro-q*", plugin));
    CHECK (! matches ("proq*", plugin)); // the blind form does not leak into wildcard terms
}

TEST (v6_i18n_first_run_language_is_english)
{
    using namespace lynx::i18n;
    // English wins even when the available list starts with Spanish (Mauricio's v5 Mac did not)
    CHECK (firstRunLanguage ({ "es", "en" }) == "en");
    CHECK (firstRunLanguage ({ "fr", "es", "en" }) == "en");
    CHECK (firstRunLanguage ({ "en" }) == "en");
    // without English, the first available language is the honest fallback
    CHECK (firstRunLanguage ({ "es", "fr" }) == "es");
    CHECK (firstRunLanguage ({ "de" }) == "de");
    // and with nothing available there is nothing to pick
    CHECK (firstRunLanguage ({}) == "");
}
