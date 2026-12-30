#pragma once

// SoundMentor v6 (2026-12-29): THE WORLD globe button — the way out of every room, always visible,
// always in the same place (Mauricio's law: enter and leave with a button, always). A small
// self-painted sphere, dark with a lime light: three meridian ellipses whose widths breathe with
// cos (phase + k·π/3) so the wireframe reads as rotating, two latitude lines, a specular highlight
// and the lime rim. It repaints only itself at 30 Hz, and only while interface motion is on
// (ui/Motion.h): with animations off it stands still and starts no timer.

#include <functional>

#include <juce_gui_basics/juce_gui_basics.h>

namespace lynx::worldglobe
{
class GlobeButton final : public juce::Component,
                          public juce::SettableTooltipClient,
                          private juce::Timer
{
public:
    GlobeButton();
    ~GlobeButton() override;

    std::function<void()> onClick; // the host wires this to "back to the lobby"

    juce::String getTooltip() override;
    void paint (juce::Graphics& g) override;
    void mouseUp (const juce::MouseEvent& e) override;

private:
    void timerCallback() override;
    double phase = 0.0;
};
} // namespace lynx::worldglobe
