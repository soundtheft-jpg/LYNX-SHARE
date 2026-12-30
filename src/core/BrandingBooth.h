#pragma once

// SoundMentor v6 (2026-12-29): the Branding Booth's kit — the artist's identity as data: the name,
// the mark, the palette, kept on this machine and exportable as real files (the room renders the
// mark as transparent PNGs at the sizes a release actually needs, and writes the brand sheet as
// text the artist can hand to anyone). The mark is drawn by the room from these choices (an orb, a
// diamond, a wave, the initials) — always a transparent-PNG cutout, floating, per the house logo
// law; nothing here phones home, and the kit round-trips through its text form exactly.

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace lynx::brandingbooth
{
struct Mark
{
    const char* id;
    const char* name; // in words, for the room's chooser
};

// The marks the Booth can draw. Ids are stable (saved kits name their mark by id).
inline const std::vector<Mark>& marks()
{
    static const std::vector<Mark> table {
        { "orb", "The Orb — a living sphere of light" },
        { "diamond", "The Diamond — a cut gem, Star Edge style" },
        { "wave", "The Wave — a sound wave frozen mid-air" },
        { "initials", "The Initials — the artist's letters, in chrome" },
    };
    return table;
}

struct PaletteChoice
{
    const char* id;
    const char* name;
    std::uint32_t accent = 0xffccff00;
    std::uint32_t background = 0xff0f1216;
};

inline const std::vector<PaletteChoice>& palettes()
{
    static const std::vector<PaletteChoice> table {
        { "lime", "House lime on black", 0xffccff00, 0xff0f1216 },
        { "gold", "Gold on black", 0xffffc44d, 0xff0f1216 },
        { "ice", "Ice on black", 0xff3dd6ff, 0xff0f1216 },
        { "heat", "Heat on black", 0xffff3d5e, 0xff0f1216 },
        { "chrome", "Chrome on black", 0xffe8ecf2, 0xff0f1216 },
    };
    return table;
}

struct Kit
{
    std::string artistName;
    std::string tagline;
    std::string markId = "orb";
    std::string paletteId = "lime";

    const Mark* mark() const
    {
        for (const auto& m : marks())
            if (markId == m.id)
                return &m;
        return &marks().front();
    }

    const PaletteChoice* palette() const
    {
        for (const auto& p : palettes())
            if (paletteId == p.id)
                return &p;
        return &palettes().front();
    }

    // The PNG sizes an export writes (profile, cover, post, favicon): the room renders the mark at
    // each, transparent, floating — the logo law.
    static const std::vector<int>& exportSizes()
    {
        static const std::vector<int> sizes { 1024, 512, 256, 128 };
        return sizes;
    }

    // The brand sheet: the kit as plain text (what the export hands over with the PNGs).
    std::string brandSheet() const
    {
        const auto* p = palette();
        char accent[16], background[16];
        std::snprintf (accent, sizeof (accent), "#%06x", p->accent & 0xffffff);
        std::snprintf (background, sizeof (background), "#%06x", p->background & 0xffffff);
        return "SOUNDMENTOR · BRANDING BOOTH\n"
               "Artist: " + artistName + "\n"
             + "Tagline: " + tagline + "\n"
             + "Mark: " + mark()->name + "\n"
             + "Palette: " + p->name + " (accent " + accent + ", background " + background + ")\n"
             + "Logo: transparent PNG, floating, at 1024 / 512 / 256 / 128 px.\n";
    }

    // The kit kept on this machine (one line, '|' separated, '\' escapes). Round-trips via parse().
    std::string serialize() const
    {
        return escape (artistName) + "|" + escape (tagline) + "|" + markId + "|" + paletteId + "\n";
    }

    static Kit parse (const std::string& text)
    {
        Kit kit;
        std::string fields[4];
        int field = 0;
        std::string current;
        const auto line = text.substr (0, text.find ('\n'));
        for (std::size_t i = 0; i < line.size() && field < 4; ++i)
        {
            if (line[i] == '\\' && i + 1 < line.size())
                current += line[++i];
            else if (line[i] == '|')
            {
                fields[field++] = current;
                current.clear();
            }
            else
                current += line[i];
        }
        if (field < 4)
            fields[field] = current;
        kit.artistName = fields[0];
        kit.tagline = fields[1];
        if (! fields[2].empty())
            kit.markId = fields[2];
        if (! fields[3].empty())
            kit.paletteId = fields[3];
        return kit;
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
};
} // namespace lynx::brandingbooth
