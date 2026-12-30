#pragma once

// SoundMentor v6 (2026-12-29): the Vocal Booth's local side. The room's law (Mauricio, 2026-12-28): a
// STOCK roster only — about three female and three male vocalists, no "create your own vocalist" — and
// the flow is write it, hum it or sing it, and hear it back as that vocalist. The singing itself is the
// SoundMentor cloud's engine (it lives outside this AGPL fork, with the Mentor's live layer): NO
// endpoint exists yet, so a render request here is answered honestly — the take is kept, marked
// awaiting the cloud, and nothing pretends a rendered vocal exists. Everything on this side of that
// line is real and local: the roster, the line, the hummed melody (which the Studio can play back
// through its own synths as the take's preview), and the takes list, kept on the producer's machine.
//
// Plain data, no JUCE, no network: unit-tested.

#include <string>
#include <vector>

namespace lynx::vocalbooth
{
struct Vocalist
{
    const char* id;
    const char* name;
    const char* voice; // "female" / "male"
    const char* range; // the sung range, in words ("alto", "tenor"...)
    const char* style; // what the voice is for, in words
};

// The stock roster. Six voices, three and three, each a different colour; the ids are stable (takes
// name their vocalist by id and must keep meaning it).
inline const std::vector<Vocalist>& roster()
{
    static const std::vector<Vocalist> table {
        { "valentina", "Valentina", "female", "mezzo-soprano", "Warm pop lead, close and clear" },
        { "lucia", "Lucía", "female", "soprano", "Bright hooks and high harmonies" },
        { "camila", "Camila", "female", "alto", "Deep, soulful, late-night house" },
        { "mateo", "Mateo", "male", "tenor", "Clean melodic lead" },
        { "diego", "Diego", "male", "baritone", "Warm spoken-sung, intimate" },
        { "santiago", "Santiago", "male", "bass-baritone", "Low chants and dark energy" },
    };
    return table;
}

inline const Vocalist* findVocalist (const std::string& id)
{
    for (const auto& v : roster())
        if (id == v.id)
            return &v;
    return nullptr;
}

// One take of the Booth: a line, its melody (the hum, as MIDI notes; empty = the line has no melody
// yet) and the vocalist who should sing it. `state` is the truth about the take, never a promise:
//   draft         — written, not sent anywhere
//   awaitingCloud — a render was asked for; the singing engine is the cloud's and is not connected
//                   in this build, so the take waits, exactly as it says
enum class TakeState { draft, awaitingCloud };

struct Take
{
    std::string name;
    std::string vocalistId;
    std::string line;
    std::vector<int> melody; // MIDI notes of the hum, in order (0..127)
    TakeState state = TakeState::draft;
};

struct Booth
{
    std::vector<Take> takes;
    int selectedVocalist = 0; // index into roster()

    // Ask for the sung render of take `index`. The cloud engine is not connected in this build (the
    // same honest boundary as core/MentorCloud.h), so this NEVER reports a render: it marks the take
    // awaitingCloud and returns false. The take, its line and its melody stay safe on this machine.
    bool requestRender (int index)
    {
        if (index < 0 || index >= (int) takes.size())
            return false;
        takes[(std::size_t) index].state = TakeState::awaitingCloud;
        return false; // no render happened; the take says so itself
    }

    // The takes kept on this machine, as lines (the room's file; '|' separated, '\' escapes '|' and
    // '\'). Round-trips exactly through parse().
    std::string serialize() const
    {
        std::string out;
        for (const auto& t : takes)
        {
            out += escape (t.name) + "|" + escape (t.vocalistId) + "|" + escape (t.line) + "|";
            for (std::size_t i = 0; i < t.melody.size(); ++i)
            {
                if (i > 0)
                    out += ",";
                out += std::to_string (t.melody[i]);
            }
            out += t.state == TakeState::awaitingCloud ? "|cloud\n" : "|draft\n";
        }
        return out;
    }

    static Booth parse (const std::string& text)
    {
        Booth booth;
        std::size_t pos = 0;
        while (pos < text.size())
        {
            const auto end = text.find ('\n', pos);
            const auto line = text.substr (pos, end == std::string::npos ? std::string::npos : end - pos);
            pos = end == std::string::npos ? text.size() : end + 1;
            if (line.empty())
                continue;
            const auto fields = splitEscaped (line);
            if (fields.size() != 5)
                continue;
            Take t;
            t.name = fields[0];
            t.vocalistId = fields[1];
            t.line = fields[2];
            if (! fields[3].empty())
            {
                std::size_t p = 0;
                while (p < fields[3].size())
                {
                    const auto comma = fields[3].find (',', p);
                    t.melody.push_back (std::stoi (fields[3].substr (p, comma == std::string::npos ? std::string::npos : comma - p)));
                    p = comma == std::string::npos ? fields[3].size() : comma + 1;
                }
            }
            t.state = fields[4] == "cloud" ? TakeState::awaitingCloud : TakeState::draft;
            booth.takes.push_back (std::move (t));
        }
        return booth;
    }

private:
    static std::string escape (const std::string& s)
    {
        std::string out;
        for (const auto c : s)
        {
            if (c == '\\' || c == '|')
                out += '\\';
            if (c != '\n')
                out += c;
        }
        return out;
    }

    static std::vector<std::string> splitEscaped (const std::string& line)
    {
        std::vector<std::string> out;
        std::string current;
        for (std::size_t i = 0; i < line.size(); ++i)
        {
            if (line[i] == '\\' && i + 1 < line.size())
                current += line[++i];
            else if (line[i] == '|')
            {
                out.push_back (current);
                current.clear();
            }
            else
                current += line[i];
        }
        out.push_back (current);
        return out;
    }
};
} // namespace lynx::vocalbooth
