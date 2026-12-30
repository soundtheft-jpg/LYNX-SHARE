#pragma once

// SoundMentor v6 (2026-12-29): the selected channel's chain, as data. Mauricio, testing v5 by hand,
// clicked a mixer channel and nothing showed him what the channel carries: the chain lived only in the
// Mixer's side panel ("Mixer – Insert N"), while his reference (his own Ableton) shows the whole chain
// — instrument first, then every effect in order — at the BOTTOM of the window the moment a channel is
// clicked. This header is the chain as plain data, read from the Song: the channels routed to the
// insert (their instruments), then the insert's effect slots in chain order. The Studio's bottom
// device bar (ui/DeviceChainBar.h) draws exactly this list and follows the Mixer's selection; the
// names a card shows are the UI's own (quickpick::slotName, as the Device View titles its cards), so
// core stays free of the engine and this list is unit-testable against a hand-built Song.
//
// The golden rule holds here too: this is a VIEW of the chain. It edits nothing.

#include <vector>

#include "core/Song.h"

namespace lynx::devicechain
{
struct Entry
{
    enum class Kind { instrument, effect };
    Kind kind = Kind::effect;
    int channel = -1; // instrument entries: the channel's index in Song::channels
    int slot = -1;    // effect entries: the slot's index in the insert's effects
    bool enabled = true; // the slot's own on/off (instruments: the channel not muted)
};

// The chain of mixer insert `insert` (0 = Master), in signal order: every channel routed to the insert
// (in channel order), then the insert's effect slots in their chain order. An insert outside the
// Song's mixer gives an empty list.
inline std::vector<Entry> entriesFor (const Song& song, int insert)
{
    std::vector<Entry> out;
    if (insert < 0 || insert >= (int) song.mixer.size())
        return out;
    for (int c = 0; c < (int) song.channels.size(); ++c)
    {
        const auto& channel = song.channels[(std::size_t) c];
        if (channel.mixerTrack != insert)
            continue;
        Entry e;
        e.kind = Entry::Kind::instrument;
        e.channel = c;
        e.enabled = ! channel.muted;
        out.push_back (e);
    }
    const auto& effects = song.mixer[(std::size_t) insert].effects;
    for (int s = 0; s < (int) effects.size(); ++s)
    {
        Entry e;
        e.kind = Entry::Kind::effect;
        e.slot = s;
        e.enabled = effects[(std::size_t) s].enabled;
        out.push_back (e);
    }
    return out;
}

// The insert a Playlist / arrangement track's channel plays through is the channel's own mixerTrack;
// this is the same list from the channel's side (the bar's other door: a click on an arrangement
// track shows its channel's chain). A channel outside the Song gives an empty list.
inline std::vector<Entry> entriesForChannel (const Song& song, int channel)
{
    if (channel < 0 || channel >= (int) song.channels.size())
        return {};
    return entriesFor (song, song.channels[(std::size_t) channel].mixerTrack);
}
} // namespace lynx::devicechain
