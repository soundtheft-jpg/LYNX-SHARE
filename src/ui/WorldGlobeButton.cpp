#include "ui/WorldGlobeButton.h"

#include <cmath>

#include <juce_graphics/juce_graphics.h>

#include "ui/I18n.h"
#include "ui/Motion.h"
#include "ui/Theme.h"

// SoundMentor v6: see ui/WorldGlobeButton.h. The globe is drawn, never an image: a dark sphere, its
// wireframe meridians turning (each meridian is an ellipse centred on the sphere whose width is the
// diameter times |cos (phase + k·π/3)| — as the phase advances the ellipses narrow, flip and widen,
// which the eye reads as rotation), two fixed latitude ellipses, a specular dot where the light
// falls, and the house lime on the rim. 30 Hz, self-repaint only, and frozen when motion is off.

namespace lynx::worldglobe
{
GlobeButton::GlobeButton()
{
    setComponentID ("world.globe");
    setOpaque (false);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    if (ui::motion::enabled())
        startTimerHz (30);
}

GlobeButton::~GlobeButton() { stopTimer(); }

juce::String GlobeButton::getTooltip()
{
    // The host sets the real text with setTooltip (MainComponent: "THE WORLD — back to the lobby
    // of every room"); the literal below is only the fallback if nobody set one.
    const auto tip = juce::SettableTooltipClient::getTooltip();
    return tip.isNotEmpty() ? tip : tr ("THE WORLD — back to the lobby");
}

void GlobeButton::timerCallback()
{
    phase += 0.07;
    repaint();
}

void GlobeButton::mouseUp (const juce::MouseEvent& e)
{
    if (e.mouseWasClicked() && getLocalBounds().contains (e.getPosition()) && onClick != nullptr)
        onClick();
}

void GlobeButton::paint (juce::Graphics& g)
{
    using namespace theme;
    const auto bounds = getLocalBounds().toFloat().reduced (1.5f);
    const auto centre = bounds.getCentre();
    const auto diameter = juce::jmin (bounds.getWidth(), bounds.getHeight());
    const auto radius = diameter * 0.5f;
    const auto sphere = juce::Rectangle<float> (centre.x - radius, centre.y - radius, diameter, diameter);

    // the dark body, lit from the upper left
    {
        juce::ColourGradient body (colour::bg4, centre.x - radius * 0.4f, centre.y - radius * 0.4f,
                                   colour::bg0, centre.x + radius, centre.y + radius, true);
        body.addColour (0.55, colour::bg2);
        g.setGradientFill (body);
        g.fillEllipse (sphere);
    }

    // the meridians: three wireframe ellipses turning around the vertical axis
    for (int k = 0; k < 3; ++k)
    {
        const auto w = diameter * (float) std::abs (std::cos (phase + (double) k * juce::MathConstants<double>::pi / 3.0));
        const auto meridian = juce::Rectangle<float> (centre.x - w * 0.5f, sphere.getY(), w, diameter);
        g.setColour (colour::accent.withAlpha (0.28f + 0.30f * (w / diameter)));
        g.drawEllipse (meridian, 1.1f);
    }

    // the latitudes: two fixed ellipses, above and below the equator
    for (const auto offset : { -0.42f, 0.42f })
    {
        const auto h = diameter * 0.30f;
        const auto latitude = juce::Rectangle<float> (sphere.getX(), centre.y + offset * radius - h * 0.5f,
                                                      diameter, h);
        g.setColour (colour::accent.withAlpha (0.35f));
        g.drawEllipse (latitude, 1.1f);
    }

    // the specular highlight where the lime light lands
    {
        const auto spot = juce::Rectangle<float> (centre.x - radius * 0.52f, centre.y - radius * 0.58f,
                                                  radius * 0.42f, radius * 0.30f);
        juce::ColourGradient glint (juce::Colours::white.withAlpha (0.55f), spot.getCentreX(), spot.getCentreY(),
                                    juce::Colours::white.withAlpha (0.0f), spot.getRight(), spot.getBottom(), true);
        g.setGradientFill (glint);
        g.fillEllipse (spot);
    }

    // the lime rim
    g.setColour (colour::accent.withAlpha (0.85f));
    g.drawEllipse (sphere, 1.6f);
}
} // namespace lynx::worldglobe
