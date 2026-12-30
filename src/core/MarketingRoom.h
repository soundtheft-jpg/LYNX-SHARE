#pragma once

// SoundMentor v6 (2026-12-29): the Marketing room's release campaign — a local working surface for
// the one job every release needs and no DAW does: the run-up. A campaign is a checklist on a
// timeline (announce, teaser, the Filter's report, release day, the follow-up), copy templates the
// artist bends into their own words, and a progress count — all kept on this machine, all real:
// checking a task checks it, the progress is the count, and the copy export writes the artist's
// posts to a text file they can paste anywhere. Posting itself happens on the artist's own
// accounts, by their own hand — this room prepares, it does not publish, and it never pretends to.
// Plain data, no JUCE, no network: unit-tested.

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace lynx::marketing
{
struct Task
{
    const char* id;
    const char* title;
    int dayOffset = 0; // against release day (0): negative = before, positive = after
};

// The release run-up, in order. Ids are stable (a saved campaign names its done tasks by id).
inline const std::vector<Task>& checklist()
{
    static const std::vector<Task> table {
        { "announce", "Announce the release date", -14 },
        { "teaser", "Post a teaser clip from the Visualizer", -10 },
        { "presskit", "Refresh the press kit with the new cover", -7 },
        { "filter", "Run the track through The Filter and note its best fits", -5 },
        { "countdown", "Countdown post: three days out", -3 },
        { "releaseday", "Release day: the track, the cover, the link, everywhere", 0 },
        { "thankyou", "Thank the first listeners, reply to every comment", 1 },
        { "bts", "Behind the scenes: a clip from the Studio session", 3 },
        { "remix", "Invite the remix: post the stems call in Community", 7 },
    };
    return table;
}

// A post's draft text for a platform, with the campaign's own words in it. {title} and {artist}
// are the only substitutions, and they are the artist's to bend afterwards.
inline std::string copyFor (const std::string& platform, const std::string& title, const std::string& artist)
{
    if (platform == "instagram")
        return "New music. \"" + title + "\" — out now. Made in SoundMentor, start to finish. "
               "Link in bio. — " + artist;
    if (platform == "tiktok")
        return "POV: the drop you have been waiting for. \"" + title + "\" out now. #" + artist + " #newmusic";
    if (platform == "x")
        return "\"" + title + "\" is out now. Produced, mixed and mastered in one place. Listen: (your link) — " + artist;
    return "\"" + title + "\" — the new release from " + artist + ". Out now, everywhere you listen.";
}

struct Campaign
{
    std::string releaseTitle;
    std::string artistName;
    std::vector<std::string> doneIds; // checklist ids, checked

    bool isDone (const std::string& id) const
    {
        return std::find (doneIds.begin(), doneIds.end(), id) != doneIds.end();
    }

    void setDone (const std::string& id, bool done)
    {
        if (done && ! isDone (id))
            doneIds.push_back (id);
        if (! done)
            doneIds.erase (std::remove (doneIds.begin(), doneIds.end(), id), doneIds.end());
    }

    // (done, total): the room's progress reads exactly this.
    std::pair<int, int> progress() const
    {
        int done = 0;
        for (const auto& t : checklist())
            if (isDone (t.id))
                ++done;
        return { done, (int) checklist().size() };
    }

    // The campaign kept on this machine (title | artist | done-id,done-id...). Round-trips via
    // parse(); '|' and ',' inside names are not supported (names with them lose them — the room's
    // fields are short, and the law is stated here rather than hidden).
    std::string serialize() const
    {
        std::string out = clean (releaseTitle) + "|" + clean (artistName) + "|";
        for (std::size_t i = 0; i < doneIds.size(); ++i)
        {
            if (i > 0)
                out += ",";
            out += doneIds[i];
        }
        return out + "\n";
    }

    static Campaign parse (const std::string& text)
    {
        Campaign c;
        const auto a = text.find ('|');
        const auto b = a == std::string::npos ? a : text.find ('|', a + 1);
        if (a == std::string::npos || b == std::string::npos)
            return c;
        c.releaseTitle = text.substr (0, a);
        c.artistName = text.substr (a + 1, b - a - 1);
        auto rest = text.substr (b + 1);
        if (! rest.empty() && rest.back() == '\n')
            rest.pop_back();
        std::size_t p = 0;
        while (p < rest.size())
        {
            const auto comma = rest.find (',', p);
            const auto id = rest.substr (p, comma == std::string::npos ? std::string::npos : comma - p);
            if (! id.empty())
                c.doneIds.push_back (id);
            p = comma == std::string::npos ? rest.size() : comma + 1;
        }
        return c;
    }

private:
    static std::string clean (std::string s)
    {
        for (auto& ch : s)
            if (ch == '|' || ch == ',' || ch == '\n')
                ch = ' ';
        return s;
    }
};
} // namespace lynx::marketing
