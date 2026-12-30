// SoundMentor v6 (2026-12-29, Mauricio testing v5 live): THE CHAIN AT THE BOTTOM.
//
// His words, with his own DAW's device view as the picture: "cuando doy clic a mi canal, quiero
// ver mis plugins abajo" — the selected channel's whole chain (its instruments, then its insert's
// effects, in order) belongs at the BOTTOM of the Studio window, always in sight, following the
// mixer's selection. In v5 the chain lived hidden in the Mixer's right-hand panel ("Mixer –
// Insert N"), which he could not find. This bar is that chain, laid out as device cards along the
// bottom of the window in the Pattern / Linear workflow (the Clip-launch workflow keeps its own
// DetailView, and the Simple layout keeps its dock — no surface is duplicated).
//
// The bar is a VIEW, never a second editor: the chain itself comes from core/DeviceChain.h (one
// derivation, shared with the tests), the names come from the host (the same naming the Mixer
// uses), and a click on a card opens the device's own editor through the host — the Mixer's
// openSlotEditor for effects, the rack's editor toggle for instruments. Nothing here edits the
// song directly, and nothing is painted that does not work: an empty insert says so in words.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

#include "core/DeviceChain.h"

namespace lynx::devicechainui
{

struct Host
{
    std::function<const Song&()> song;                                  // the live song
    std::function<int()> selectedInsert;                                // the Mixer's selected insert
    std::function<juce::String (int insert, const devicechain::Entry&)> nameFor; // the device's display name
    std::function<juce::String (int insert)> insertName;                // "Master" / the track's name
    std::function<void (int channel)> openInstrument;                   // the rack's editor toggle
    std::function<void (int insert, int slot)> openEffect;              // the Mixer's openSlotEditor
};

class Bar final : public juce::Component,
                  private juce::Timer
{
public:
    static constexpr int barHeight = 86;

    explicit Bar (Host host);
    ~Bar() override;

    void refresh(); // rebuild the cards if the selection or the chain changed (also self-polled)

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void timerCallback() override { refresh(); }

    Host host;
    int shownInsert = -2;
    std::vector<devicechain::Entry> entries;
    std::vector<juce::Rectangle<int>> cards;
    int hoverCard = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Bar)
};

std::unique_ptr<juce::Component> makeBar (Host host);

} // namespace lynx::devicechainui
