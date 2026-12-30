// SoundMentor v7 (2026-12-30): the motors' pure cores, held to what they promise — the cloud's
// wire builders and the account record (core/SoundMentorCloud.h: exact JSON bodies, an account
// file that round-trips and never carries a password), and the live Mentor's protocol core
// (core/MentorLive.h: point_at targets map onto the guide's hints and NOTHING else exists to
// call, the session.update carries exactly one tool, the context item is well-formed, and the
// PCM/resample helpers convert honestly).
// What these tests cannot prove (the server answering, the WebSocket talking, a voice heard) is
// verified against the running server and in the Mac build, by hand.

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "core/MentorLive.h"
#include "core/SoundMentorCloud.h"

TEST (v7_cloud_json_escape_is_exact)
{
    using namespace lynx::smcloud;
    CHECK (jsonEscape ("plain") == "plain");
    CHECK (jsonEscape ("a\"b") == "a\\\"b");
    CHECK (jsonEscape ("a\\b") == "a\\\\b");
    CHECK (jsonEscape ("a\nb") == "a\\nb");
    CHECK (jsonEscape (std::string ("a\tb\rc")) == "a\\tb\\rc");
    CHECK (jsonString ("x") == "\"x\"");
}

TEST (v7_cloud_bodies_carry_the_right_fields)
{
    using namespace lynx::smcloud;
    CHECK (loginBody ("a@b.c", "secret123")
           == "{\"email\":\"a@b.c\",\"password\":\"secret123\"}");
    Profile p;
    p.email = "m@x.io";
    p.displayName = "Mauricio";
    p.artistName = "SoundTheft";
    CHECK (registerBody (p, "pw123456")
           == "{\"email\":\"m@x.io\",\"password\":\"pw123456\",\"display_name\":\"Mauricio\","
              "\"artist_name\":\"SoundTheft\"}");
    p.bio = "DJ \"resident\"";
    const auto body = profileBody (p);
    CHECK (body.find ("\"bio\":\"DJ \\\"resident\\\"\"") != std::string::npos);
    CHECK (body.find ("\"artist_name\":\"SoundTheft\"") != std::string::npos);
    CHECK (postBody ("looking", "need a voice", "a singer")
           == "{\"kind\":\"looking\",\"text\":\"need a voice\",\"wants\":\"a singer\"}");
    CHECK (commentBody ("nice") == "{\"text\":\"nice\"}");
}

TEST (v7_account_round_trips_and_holds_no_password)
{
    using namespace lynx::smcloud;
    Account a;
    a.baseUrl = "http://24.199.121.181:8642";
    a.token = "tok|with\\pipes";
    a.profile.id = 7;
    a.profile.email = "a@b.c";
    a.profile.displayName = "Name | One";
    a.profile.artistName = "Artist";
    a.profile.bio = "bio";
    a.profile.city = "Cancun";
    a.profile.genres = "techno, house";
    a.profile.avatarColor = "#ccff00";
    const auto text = serializeAccount (a);
    const auto back = parseAccount (text);
    CHECK (back.signedIn());
    CHECK (back.baseUrl == a.baseUrl);
    CHECK (back.token == a.token);
    CHECK (back.profile.id == 7);
    CHECK (back.profile.displayName == "Name | One");
    CHECK (back.profile.genres == "techno, house");
    CHECK (back.profile.avatarColor == "#ccff00");
    CHECK (text.find ("password") == std::string::npos); // the record never carries one
    CHECK (! parseAccount ("").signedIn());
    CHECK (! parseAccount ("garbage").signedIn());
    Account empty;
    CHECK (! empty.signedIn());
}

TEST (v7_point_targets_map_to_hints_and_nothing_else)
{
    using namespace lynx::mentorlive;
    using lynx::mentorguide::Hint;
    CHECK (hintForPointTarget ("add_track") == Hint::addTrack);
    CHECK (hintForPointTarget ("add_clip") == Hint::addClip);
    CHECK (hintForPointTarget ("write_notes") == Hint::writeNotes);
    CHECK (hintForPointTarget ("press_play") == Hint::pressPlay);
    CHECK (hintForPointTarget ("open_mixer") == Hint::openMixer);
    // There is no target that edits: unknown words point at nothing.
    CHECK (hintForPointTarget ("delete_track") == Hint::none);
    CHECK (hintForPointTarget ("set_volume") == Hint::none);
    CHECK (hintForPointTarget ("") == Hint::none);
    CHECK (std::string (pointTargetName (Hint::pressPlay)) == "press_play");
    CHECK (std::string (pointTargetName (Hint::analysis)) == "");
}

TEST (v7_session_update_has_exactly_one_tool_and_it_points)
{
    const auto update = lynx::mentorlive::sessionUpdateJson();
    CHECK (update.find ("\"type\":\"session.update\"") != std::string::npos);
    CHECK (update.find ("\"name\":\"point_at\"") != std::string::npos);
    // One tool only: the word "function" appears once (the tool's own type).
    std::size_t count = 0, pos = 0;
    while ((pos = update.find ("\"type\":\"function\"", pos)) != std::string::npos)
    {
        ++count;
        ++pos;
    }
    CHECK (count == 1);
    CHECK (update.find ("delete") == std::string::npos);
    CHECK (update.find ("execute") == std::string::npos);
}

TEST (v7_context_item_is_well_formed)
{
    lynx::mentorlive::ProjectContext c;
    c.projectTitle = "Neon Skyline";
    c.tempo = 132.0;
    c.channels = 4;
    c.clips = 9;
    c.notes = 128;
    c.playing = true;
    c.selectedChannel = "Kick";
    const auto text = lynx::mentorlive::contextText (c);
    CHECK (text.find ("Neon Skyline") != std::string::npos);
    CHECK (text.find ("132 BPM") != std::string::npos);
    CHECK (text.find ("playing") != std::string::npos);
    const auto json = lynx::mentorlive::contextItemJson (c);
    CHECK (json.find ("\"type\":\"conversation.item.create\"") != std::string::npos);
    CHECK (json.find ("\"input_text\"") != std::string::npos);
    const auto out = lynx::mentorlive::functionOutputJson ("call_1", true);
    CHECK (out.find ("\"call_id\":\"call_1\"") != std::string::npos);
    CHECK (out.find ("pointed") != std::string::npos);
}

TEST (v7_pcm_and_resample_convert_honestly)
{
    const float in[4] = { 0.0f, 0.5f, -0.5f, 2.0f }; // 2.0 clips to full scale
    const auto pcm = lynx::mentorlive::floatsToPcm16 (in, 4);
    CHECK (pcm.size() == 4);
    CHECK (pcm[0] == 0);
    CHECK (pcm[1] > 16000 && pcm[1] < 17000);
    CHECK (pcm[2] < -16000 && pcm[2] > -17000);
    CHECK (pcm[3] == 32767);
    float back[4] = {};
    lynx::mentorlive::pcm16ToFloats (pcm.data(), pcm.size(), back);
    CHECK (std::abs (back[1] - 0.5f) < 0.001f);
    CHECK (std::abs (back[2] + 0.5f) < 0.001f);

    const float mono[3] = { 0.0f, 1.0f, 0.0f };
    const auto same = lynx::mentorlive::resampleMono (mono, 3, 24000.0, 24000.0);
    CHECK (same.size() == 3 && same[1] == 1.0f);
    const auto half = lynx::mentorlive::resampleMono (mono, 3, 48000.0, 24000.0);
    CHECK (half.size() == 1); // 3 samples at 48k -> 1 (integer) at 24k, the peak kept at [0]... see below
    const float ramp[4] = { 0.0f, 0.25f, 0.5f, 1.0f };
    const auto up = lynx::mentorlive::resampleMono (ramp, 4, 24000.0, 48000.0);
    CHECK (up.size() == 8);
    CHECK (std::abs (up[2] - 0.25f) < 0.001f);
    CHECK (std::abs (up[3] - 0.375f) < 0.001f); // interpolated midpoint
    CHECK (lynx::mentorlive::resampleMono (mono, 0, 24000.0, 48000.0).empty());
}
