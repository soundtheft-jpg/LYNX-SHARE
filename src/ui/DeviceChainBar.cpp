// The bottom device chain (see DeviceChainBar.h). House rules held: every colour from
// theme::colour, every visible string through tr(), no control that does not work — the cards are
// the chain, and clicking one opens that device's editor, exactly as a click on the device does
// in the Mixer.
#include "ui/DeviceChainBar.h"

#include "ui/I18n.h"
#include "ui/Theme.h"

namespace lynx::devicechainui
{
namespace
{

bool sameEntries (const std::vector<devicechain::Entry>& a, const std::vector<devicechain::Entry>& b)
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (a[i].kind != b[i].kind || a[i].channel != b[i].channel || a[i].slot != b[i].slot
            || a[i].enabled != b[i].enabled)
            return false;
    return true;
}

} // namespace

Bar::Bar (Host hostIn)
    : host (std::move (hostIn))
{
    setWantsKeyboardFocus (false);
    refresh();
    startTimer (400); // follow the Mixer's selection without wiring into its internals
}

Bar::~Bar() { stopTimer(); }

void Bar::refresh()
{
    if (host.song == nullptr || host.selectedInsert == nullptr)
        return;
    const auto insert = host.selectedInsert();
    auto now = devicechain::entriesFor (host.song(), insert);
    if (insert == shownInsert && sameEntries (now, entries))
        return;
    shownInsert = insert;
    entries = std::move (now);
    resized();
    repaint();
}

void Bar::resized()
{
    cards.clear();
    auto area = getLocalBounds().reduced (10, 0);
    area.removeFromLeft (168); // the title block
    area = area.withSizeKeepingCentre (area.getWidth(), 58);
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        if (area.getWidth() < 120)
            break;
        cards.push_back (area.removeFromLeft (168));
        area.removeFromLeft (8);
    }
}

void Bar::paint (juce::Graphics& g)
{
    using namespace theme;
    const auto bounds = getLocalBounds();
    g.fillAll (colour::bg1);
    g.setColour (colour::borderStrong);
    g.fillRect (bounds.getX(), bounds.getY(), bounds.getWidth(), 1);

    // The title block: what this strip is, and whose chain it is showing.
    auto title = bounds.reduced (10, 0).removeFromLeft (168).toFloat();
    g.setColour (colour::accent);
    g.setFont (font (11.0f, true));
    g.drawText (tr ("DEVICE CHAIN"), title.removeFromTop (20.0f), juce::Justification::bottomLeft);
    g.setColour (colour::textPrimary);
    g.setFont (font (13.0f, true));
    const auto who = shownInsert <= 0 ? tr ("Master")
                                      : tr ("Insert {0}", { juce::String (shownInsert) });
    const auto named = host.insertName != nullptr ? host.insertName (shownInsert) : juce::String();
    g.drawText (named.isNotEmpty() && named != who ? who + " · " + named : who,
                title.removeFromTop (22.0f), juce::Justification::centredLeft);

    if (entries.empty())
    {
        g.setColour (colour::textDisabled);
        g.setFont (font (12.5f));
        g.drawText (tr ("Nothing on this insert yet — add a plugin from the Browser and it lands here."),
                    bounds.reduced (188, 0), juce::Justification::centredLeft);
        return;
    }

    for (std::size_t i = 0; i < cards.size() && i < entries.size(); ++i)
    {
        const auto& e = entries[i];
        auto card = cards[i].toFloat();
        const bool hover = (int) i == hoverCard;
        g.setColour (hover ? colour::bg4 : colour::bg3);
        g.fillRoundedRectangle (card, radius::md);
        g.setColour (colour::border);
        g.drawRoundedRectangle (card.reduced (0.5f), radius::md, 1.0f);
        // The kind tag and the on/off dot: lime when the device sounds, dim when it is bypassed.
        g.setColour (e.enabled ? colour::accent : colour::textDisabled);
        g.fillEllipse (card.getX() + 10.0f, card.getY() + 10.0f, 7.0f, 7.0f);
        g.setFont (font (9.5f, true));
        g.drawText (e.kind == devicechain::Entry::Kind::instrument ? tr ("INST") : tr ("FX"),
                    juce::Rectangle<float> (card.getX() + 22.0f, card.getY() + 4.0f, 60.0f, 16.0f),
                    juce::Justification::centredLeft);
        if (! e.enabled)
        {
            g.setColour (colour::textDisabled);
            g.drawText (tr ("OFF"), juce::Rectangle<float> (card.getRight() - 40.0f, card.getY() + 4.0f, 32.0f, 16.0f),
                        juce::Justification::centredRight);
        }
        g.setColour (e.enabled ? colour::textPrimary : colour::textDisabled);
        g.setFont (font (13.0f, true));
        const auto name = host.nameFor != nullptr ? host.nameFor (shownInsert, e) : juce::String ("—");
        g.drawText (name, card.reduced (10.0f, 0.0f).withTrimmedTop (24.0f), juce::Justification::centredLeft);
        // The order arrow between cards: the chain reads left to right, as the signal flows.
        if (i + 1 < cards.size() && i + 1 < entries.size())
        {
            g.setColour (colour::accent);
            g.setFont (font (13.0f, true));
            g.drawText (">", juce::Rectangle<float> (card.getRight() - 1.0f, card.getCentreY() - 10.0f, 10.0f, 20.0f),
                        juce::Justification::centred);
        }
    }
}

void Bar::mouseMove (const juce::MouseEvent& e)
{
    int hit = -1;
    for (std::size_t i = 0; i < cards.size(); ++i)
        if (cards[i].contains (e.getPosition()))
            hit = (int) i;
    if (hit != hoverCard)
    {
        hoverCard = hit;
        setMouseCursor (hit >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void Bar::mouseExit (const juce::MouseEvent&)
{
    if (hoverCard != -1)
    {
        hoverCard = -1;
        repaint();
    }
}

void Bar::mouseUp (const juce::MouseEvent& e)
{
    for (std::size_t i = 0; i < cards.size() && i < entries.size(); ++i)
        if (cards[i].contains (e.getPosition()))
        {
            const auto& entry = entries[i];
            if (entry.kind == devicechain::Entry::Kind::instrument)
            {
                if (host.openInstrument != nullptr)
                    host.openInstrument (entry.channel);
            }
            else if (host.openEffect != nullptr)
                host.openEffect (shownInsert, entry.slot);
            return;
        }
}

std::unique_ptr<juce::Component> makeBar (Host host)
{
    return std::make_unique<Bar> (std::move (host));
}

} // namespace lynx::devicechainui
