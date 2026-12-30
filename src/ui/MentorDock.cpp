#include "ui/MentorDock.h"

#include <cmath>

#include "core/OrbMotion.h"
#include "ui/I18n.h"
#include "ui/Motion.h"
#include "ui/Theme.h"

// Mentor v1: see ui/MentorDock.h. The Glow is a plain self-painted sheet with intercepts off; the dock
// polls the host's snapshot a few times a second (and breathes its orb at the lobby's rate when the
// interface motion is on), asks the guide for the next hint, shows its line, and moves the glow. It
// owns no Song and calls nothing on the engine: pointing is all it does (gate G5).
//
// SoundMentor v6 (2026-12-29): the dock's orb is the SAME living orb as the lobby's — Mauricio rejected
// the static disc-and-dot in the v5 hands-on test ("un circulito con un puntito… tiene que ser una
// bolita como la del video, una orbe que se mueva"), so paintOrb below paints core/OrbMotion.h's
// lookAt exactly as Lobby.cpp does (halo, breathing sphere, turning highlight, core, six sparks), at
// this dock's smaller size and with the phase advancing in seconds. One orb, one law, everywhere.

namespace lynx::mentordockui
{
Glow::Glow()
{
    setComponentID ("mentor.glow");
    setInterceptsMouseClicks (false, false); // the ring never takes a click from the real control
    setOpaque (false);
}

Glow::~Glow() { stopTimer(); }

void Glow::setTarget (juce::Rectangle<int> rect)
{
    if (rect == targetRect)
        return;
    const auto old = targetRect;
    targetRect = rect;
    if (targetRect.isEmpty())
        stopTimer();
    else if (ui::motion::enabled() && ! isTimerRunning())
        startTimerHz (24);
    repaint (old.expanded (10, 10));
    repaint (targetRect.expanded (10, 10));
}

void Glow::timerCallback()
{
    phase += 0.09;
    if (! targetRect.isEmpty())
        repaint (targetRect.expanded (10, 10));
}

void Glow::paint (juce::Graphics& g)
{
    using namespace theme;
    if (targetRect.isEmpty())
        return;
    const auto pulse = ui::motion::enabled() ? 0.5f + 0.5f * (float) std::sin (phase) : 0.65f;
    const auto ring = targetRect.toFloat().expanded (3.0f);
    g.setColour (colour::accent.withAlpha (0.16f + 0.14f * pulse));
    g.fillRoundedRectangle (ring.expanded (4.0f), 10.0f);
    g.setColour (colour::accent.withAlpha (0.55f + 0.40f * pulse));
    g.drawRoundedRectangle (ring, 8.0f, 2.2f);
}

namespace
{
class Dock final : public juce::Component,
                   private juce::Timer
{
public:
    explicit Dock (Host hostIn) : host (std::move (hostIn))
    {
        setComponentID ("mentor.dock");
        setWantsKeyboardFocus (false);
        refresh();
        startTimerHz (24); // the orb's breath; the snapshot is polled on a divider below
    }

    ~Dock() override
    {
        stopTimer();
        if (host.glow != nullptr)
            host.glow->setTarget ({});
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto bounds = getLocalBounds();
        // the neumorphic card: a raised dark plate with a soft edge, the lobby's language in small
        g.setColour (colour::bg2);
        g.fillRoundedRectangle (bounds.toFloat(), 14.0f);
        g.setColour (colour::borderStrong);
        g.drawRoundedRectangle (bounds.toFloat().reduced (0.5f), 14.0f, 1.0f);

        paintOrb (g);

        auto text = bounds.reduced (14, 10);
        text.removeFromLeft (orbRect.getWidth() + 12);
        g.setFont (font (type::small, true));
        g.setColour (colour::accent);
        g.drawText (tr ("THE MENTOR") + " · " + tr (mentorguide::modeName (mode)),
                    text.removeFromTop (16), juce::Justification::centredLeft, false);
        g.setFont (font (12.5f));
        g.setColour (colour::textPrimary);
        g.drawText (tr (mentorguide::lineFor (hint)), text.removeFromTop (34), juce::Justification::topLeft, true);

        text.removeFromTop (22); // the chips' row (their rects come from chipRect, as the clicks do)
        for (int i = 0; i < 3; ++i)
            paintChip (g, i);
        g.setFont (font (type::caption));
        g.setColour (colour::textDisabled);
        g.drawText (tr ("Live voice Mentor: SoundMentor cloud — not connected in this build"),
                    text.removeFromTop (14).withTrimmedTop (2), juce::Justification::centredLeft, true);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mouseWasClicked())
            return;
        for (int i = 0; i < 3; ++i)
            if (chipRect (i).contains (e.getPosition()))
            {
                mode = i == 0 ? mentorguide::Mode::mentor : i == 1 ? mentorguide::Mode::solo : mentorguide::Mode::analysis;
                refresh();
                repaint();
                return;
            }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        bool over = false;
        for (int i = 0; i < 3; ++i)
            over = over || chipRect (i).contains (e.getPosition());
        setMouseCursor (over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }

    void resized() override
    {
        const auto bounds = getLocalBounds().reduced (14, 10);
        orbRect = { bounds.getX(), bounds.getY() + 2, 46, 46 };
    }

private:
    void timerCallback() override
    {
        // SoundMentor v6: the phase is SECONDS (core/OrbMotion.h's lookAt takes seconds): at this
        // timer's 24 Hz each tick advances it by 1/24 s, the same rate as the lobby's orb.
        phase += 1.0 / 24.0;
        if (ui::motion::enabled() && ! orbRect.isEmpty())
            repaint (orbRect.expanded (28, 28)); // (room for the living orb's halo, ~2.2 radii)
        if (++pollDivider >= 6) // ~4 polls a second: the snapshot is counts, cheap to take
        {
            pollDivider = 0;
            refresh();
        }
    }

    // Ask the guide, show its line, move the glow. Reading only — the G5 rule lives here.
    void refresh()
    {
        if (host.snapshot == nullptr)
            return;
        const auto next = mentorguide::nextHint (mode, host.snapshot());
        if (next != hint)
        {
            hint = next;
            repaint();
        }
        if (host.glow != nullptr && host.targetRect != nullptr)
            host.glow->setTarget (host.targetRect (hint));
    }

    juce::Rectangle<int> chipRect (int i) const
    {
        auto area = getLocalBounds().reduced (14, 10);
        area.removeFromLeft (orbRect.getWidth() + 12);
        area.removeFromTop (16 + 34);
        auto chips = area.removeFromTop (22);
        const auto w = 78, gap = 8;
        return { chips.getX() + i * (w + gap), chips.getY(), w, 22 };
    }

    void paintChip (juce::Graphics& g, int i)
    {
        using namespace theme;
        const auto rect = chipRect (i);
        const bool active = (i == 0 && mode == mentorguide::Mode::mentor)
                         || (i == 1 && mode == mentorguide::Mode::solo)
                         || (i == 2 && mode == mentorguide::Mode::analysis);
        g.setColour (active ? colour::bg4 : colour::bg3);
        g.fillRoundedRectangle (rect.toFloat(), 11.0f);
        g.setColour (active ? colour::accent : colour::borderStrong);
        g.drawRoundedRectangle (rect.toFloat().reduced (0.5f), 11.0f, 1.0f);
        g.setFont (font (10.5f, true));
        g.setColour (active ? colour::accent : colour::textSecondary);
        g.drawText (tr (i == 0 ? "MENTOR" : i == 1 ? "SOLO" : "ANALYSIS"), rect, juce::Justification::centred, false);
    }

    void paintOrb (juce::Graphics& g)
    {
        using namespace theme;
        if (orbRect.isEmpty())
            return;
        // SoundMentor v6: the living orb, painted from core/OrbMotion.h's lookAt exactly as the
        // lobby's paintOrb paints it (see Lobby.cpp) — halo, breathing sphere with its turning
        // highlight, bright core, lime rim and the six orbiting sparks. With the interface motion
        // off, the orb rests at the fixed instant lookAt (1.0), as in the lobby.
        const auto look = ui::motion::enabled() ? orbmotion::lookAt (phase) : orbmotion::lookAt (1.0);
        const auto c = orbRect.getCentre().toFloat();
        const auto restR = (float) orbRect.getWidth() / 2.0f;
        const auto r = restR * look.radiusScale; // the sphere breathes (±5 %)

        // the halo: a radial wash of lime out to ~2.2 radii, breathing with glowAlpha
        const auto haloR = restR * 2.2f;
        juce::ColourGradient glow (colour::accent.withAlpha (0.30f * look.glowAlpha), c.x, c.y,
                                   colour::accent.withAlpha (0.0f), c.x + haloR, c.y, true);
        g.setGradientFill (glow);
        g.fillEllipse (juce::Rectangle<float> (haloR * 2.0f, haloR * 2.0f).withCentre (c));

        // the sphere: its bright heart displaced towards (cos, sin) of highlightAngle and lifted by
        // highlightLift, falling to the deep ground at the far side
        const auto hx = c.x + std::cos (look.highlightAngle) * r * 0.45f;
        const auto hy = c.y + std::sin (look.highlightAngle) * r * 0.45f - look.highlightLift * r * 0.25f;
        juce::ColourGradient sphere (colour::accentHover, hx, hy,
                                     colour::bg0, c.x + r, c.y, true);
        sphere.addColour (0.35, colour::accent.withAlpha (0.85f));
        sphere.addColour (0.75, colour::bg2);
        g.setGradientFill (sphere);
        const auto ball = juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c);
        g.fillEllipse (ball);

        // the bright core, riding halfway towards the highlight
        g.setColour (colour::accentHover.withAlpha (look.coreAlpha));
        const auto coreR = r * 0.22f;
        g.fillEllipse (juce::Rectangle<float> (coreR * 2.0f, coreR * 2.0f)
                           .withCentre ({ c.x + (hx - c.x) * 0.5f, c.y + (hy - c.y) * 0.5f }));

        // the lime rim light
        g.setColour (colour::accent.withAlpha (look.rimAlpha));
        g.drawEllipse (ball.reduced (1.0f), 1.8f);

        // the six sparks: points of light on their own orbits around the sphere
        for (const auto& spark : look.sparks)
        {
            const auto d = spark.distance * restR * look.radiusScale;
            const auto sx = c.x + std::cos (spark.angle) * d;
            const auto sy = c.y + std::sin (spark.angle) * d;
            const auto sr = juce::jmax (0.8f, spark.size * restR);
            g.setColour (colour::accentHover.withAlpha (spark.alpha));
            g.fillEllipse (juce::Rectangle<float> (sr * 2.0f, sr * 2.0f).withCentre ({ sx, sy }));
        }
    }

    Host host;
    mentorguide::Mode mode = mentorguide::Mode::mentor;
    mentorguide::Hint hint = mentorguide::Hint::none;
    juce::Rectangle<int> orbRect;
    int pollDivider = 0;
    double phase = 0.0;
};
} // namespace

std::unique_ptr<juce::Component> makeDock (Host host) { return std::make_unique<Dock> (std::move (host)); }
} // namespace lynx::mentordockui
