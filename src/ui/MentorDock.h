#pragma once

// Mentor v1 (2026-12-29): the Mentor's presence inside the Studio — a small dock (the orb, the mode,
// the Mentor's current line) and the Glow, the sheet that draws the pointing ring. The Mentor is part
// of the system, present from the start; this is where it lives while the producer works.
//
// The golden rule (POLICIA-MALO-QA, gate G5): the Mentor POINTS, never executes. The dock only reads
// a snapshot of the project (core/MentorGuide.h) and lights the control the guide names; accepting
// the hint changes nothing by itself — the producer's hand does every edit. The live voice Mentor is
// the SoundMentor cloud's layer (core/MentorCloud.h): not connected in this build, and the dock says
// so in words instead of faking it.

#include <functional>
#include <memory>

#include <juce_gui_basics/juce_gui_basics.h>

#include "core/MentorGuide.h"

namespace lynx::mentordockui
{
// The pointing sheet: transparent, blind to the mouse (clicks fall through to the real control), it
// draws one pulsing lime ring over the control the guide points at — and nothing else. Its bounds are
// the host window's; the target is given in its own space.
class Glow final : public juce::Component,
                   private juce::Timer
{
public:
    Glow();
    ~Glow() override;

    void setTarget (juce::Rectangle<int> rect); // empty: nothing glows
    juce::Rectangle<int> target() const noexcept { return targetRect; }

    void paint (juce::Graphics& g) override;

private:
    void timerCallback() override;
    juce::Rectangle<int> targetRect;
    double phase = 0.0;
};

struct Host
{
    // The project's current state, read from the engine (the dock polls it; it never writes).
    std::function<mentorguide::Snapshot()> snapshot;
    // Where a hint points: the control's bounds in the Glow's space; empty = no glow for this hint.
    std::function<juce::Rectangle<int> (mentorguide::Hint)> targetRect;
    Glow* glow = nullptr; // the sheet the dock drives (owned by the host component)
};

// The dock itself (orb + "THE MENTOR · mode" + the current line + the mode chips).
std::unique_ptr<juce::Component> makeDock (Host host);
} // namespace lynx::mentordockui
