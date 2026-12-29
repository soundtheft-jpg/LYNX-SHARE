#include "ui/Lobby.h"

#include <array>
#include <cmath>

#include "ui/I18n.h"
#include "ui/Motion.h"
#include "ui/SoundMentorArt.h"
#include "ui/Theme.h"

// Reskin Pass 3: see ui/Lobby.h. One self-painted component (the Start page's card pattern, without its
// lists): the world plate under a black veil, the Mentor's orb breathing slowly (Settings › Animations
// gates it, as every interface motion), the eight portals of the approved view with their renders, and
// the Projects bar that opens today's Start page. Only The Studio and Projects act; the six rooms that
// do not exist yet are drawn dimmed and tagged SOON, and take no clicks (no fake buttons).

namespace lynx::lobbyui
{
namespace
{
struct RoomInfo
{
    const char* name;
    const char* line;
};

// the approved view's portals, in its order (index = soundmentor::portalImage's order)
const std::array<RoomInfo, 8> rooms { {
    { "THE STUDIO", "Produce in the DAW" },
    { "VOCAL BOOTH", "Sing it. Tune it. Own it." },
    { "ARTWORK LAB", "Covers & images" },
    { "BRANDING BOOTH", "Your artist identity" },
    { "PHOTOSHOOT", "Press photos, reimagined" },
    { "UNRELEASED WEAPONS", "Drop it everywhere" },
    { "THE FILTER", "Labels that fit you" },
    { "MARKETING", "Grow the audience" },
} };

constexpr int studioIndex = 0;

// an image filling `area`, centre-cropped (the plates are drawn for their aspect; a window of another
// shape crops, never stretches)
void drawCover (juce::Graphics& g, const juce::Image& image, juce::Rectangle<int> area)
{
    if (! image.isValid() || area.isEmpty())
        return;
    const auto scale = juce::jmax (area.getWidth() / (float) image.getWidth(), area.getHeight() / (float) image.getHeight());
    const auto sw = juce::roundToInt (area.getWidth() / scale), sh = juce::roundToInt (area.getHeight() / scale);
    g.drawImage (image, area.getX(), area.getY(), area.getWidth(), area.getHeight(),
                 (image.getWidth() - sw) / 2, (image.getHeight() - sh) / 2, sw, sh, false);
}

class LobbyOverlay final : public juce::Component,
                           private juce::Timer
{
public:
    explicit LobbyOverlay (Host hostIn) : host (std::move (hostIn)), world (soundmentor::worldImage()), mark (soundmentor::markImage())
    {
        setComponentID ("lobby.overlay");
        setWantsKeyboardFocus (true);
        setOpaque (true);
        for (int i = 0; i < (int) portals.size(); ++i)
            portals[(std::size_t) i] = soundmentor::portalImage (i);
        if (ui::motion::enabled())
            startTimerHz (24); // the orb's breath; nothing else here moves
    }

    ~LobbyOverlay() override { stopTimer(); }

    void timerCallback() override
    {
        phase += 0.05;
        if (! orbGlow.isEmpty())
            repaint (orbGlow);
    }

    void resized() override { layout(); }

    void visibilityChanged() override { grabFocusSoon(); }
    void parentHierarchyChanged() override { grabFocusSoon(); }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto bounds = getLocalBounds();

        // the world plate under a black veil, lime at the floor (the approved view's dark hall)
        g.fillAll (juce::Colours::black);
        drawCover (g, world, bounds);
        g.fillAll (juce::Colours::black.withAlpha (0.60f));
        {
            const auto cx = (float) bounds.getCentreX(), by = (float) bounds.getBottom();
            const auto r = bounds.getWidth() * 0.45f;
            juce::ColourGradient floorGlow (colour::accent.withAlpha (0.10f), (float) cx, by,
                                            colour::accent.withAlpha (0.0f), (float) cx + r, by, true);
            g.setGradientFill (floorGlow);
            g.fillRect (bounds);
        }

        // header: the mark and the wordmark; the world at the right, the way out beside it
        if (mark.isValid())
            g.drawImage (mark, headerMark.getX(), headerMark.getY(), headerMark.getWidth(), headerMark.getHeight(),
                         0, 0, mark.getWidth(), mark.getHeight(), false);
        g.setFont (font (17.0f, true));
        g.setColour (colour::textPrimary);
        g.drawText ("SOUNDMENTOR", headerWord, juce::Justification::centredLeft, false);
        g.setFont (font (type::small, true));
        g.setColour (colour::accent);
        g.drawText (tr ("THE WORLD"), headerWorld, juce::Justification::centredRight, false);
        paintClose (g);

        paintOrb (g);

        // the orb's greeting (the approved view's line; the Mentor's voice is a later pass)
        g.setFont (font (type::small, true));
        g.setColour (colour::accent);
        g.drawText (tr ("THE MENTOR · ONLINE"), captionRect, juce::Justification::centred, false);
        g.setFont (font (19.0f));
        g.setColour (colour::textPrimary);
        const auto name = host.userName.isNotEmpty() ? host.userName : juce::String (tr ("there"));
        g.drawText (tr ("Hey {0} — what are we creating today?", { name }), greetingRect, juce::Justification::centred, false);
        g.setFont (font (type::small));
        g.setColour (colour::textSecondary);
        g.drawText (tr ("YOUR WORLD · YOUR MENTOR · YOUR SOUND"), taglineRect, juce::Justification::centred, false);

        for (int i = 0; i < (int) cells.size(); ++i)
            paintPortal (g, i);

        paintProjects (g);

        g.setFont (font (type::caption));
        g.setColour (colour::textDisabled);
        g.drawText (tr ("ONE WORLD · NOT JUST A DAW"), footerRect, juce::Justification::centred, false);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto hit = hitAt (e.getPosition());
        if (hit != hover)
        {
            hover = hit;
            setMouseCursor (hit >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        hover = -1;
        setMouseCursor (juce::MouseCursor::NormalCursor);
        repaint();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mouseWasClicked())
            return;
        switch (hitAt (e.getPosition()))
        {
            case hitStudio:   if (host.enterStudio != nullptr)  host.enterStudio();  break;
            case hitProjects: if (host.openProjects != nullptr) host.openProjects(); break;
            case hitClose:    if (host.close != nullptr)        host.close();        break;
            default: break; // the rooms that are SOON take no clicks
        }
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey && host.close != nullptr)
            host.close();
        return true; // (the window's keys stay with the lobby while it shows, as with the Start page)
    }
    bool keyStateChanged (bool) override { return true; }

private:
    enum Hit { hitNone = -1, hitStudio = 0, hitProjects = 1, hitClose = 2 };

    int hitAt (juce::Point<int> p) const
    {
        if (closeRect.contains (p))
            return hitClose;
        if (projectsRect.contains (p))
            return hitProjects;
        if (! cells.empty() && cells[(std::size_t) studioIndex].contains (p))
            return hitStudio;
        return hitNone;
    }

    void grabFocusSoon()
    {
        if (! isShowing())
            return;
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<LobbyOverlay> (this)] {
            if (safe != nullptr && safe->isShowing())
                safe->grabKeyboardFocus();
        });
    }

    void layout()
    {
        const auto bounds = getLocalBounds();
        const auto area = bounds.reduced (36, 0);
        auto top = bounds.getY() + 20;

        headerMark = { area.getX(), top, 40, 40 };
        headerWord = { headerMark.getRight() + 12, top, 260, 40 };
        closeRect = { area.getRight() - 28, top + 5, 28, 28 };
        headerWorld = { closeRect.getX() - 190, top, 178, 40 };
        top += 58;

        // the orb and its greeting, centred as one block
        const auto orbD = 78;
        orbRect = { bounds.getCentreX() - orbD / 2, top + 16, orbD, orbD };
        orbGlow = orbRect.expanded (46, 46);
        captionRect = { area.getX(), orbRect.getBottom() + 12, area.getWidth(), 18 };
        greetingRect = { area.getX(), captionRect.getBottom() + 4, area.getWidth(), 28 };
        taglineRect = { area.getX(), greetingRect.getBottom() + 4, area.getWidth(), 18 };

        const auto footerH = 18, projectsH = 54;
        footerRect = { area.getX(), bounds.getBottom() - 20 - footerH, area.getWidth(), footerH };
        projectsRect = { area.getX(), footerRect.getY() - 12 - projectsH, area.getWidth(), projectsH };

        // the portals: four by two in what is left
        const auto grid = juce::Rectangle<int> (area.getX(), taglineRect.getBottom() + 18,
                                                area.getWidth(), projectsRect.getY() - 18 - (taglineRect.getBottom() + 18));
        const auto gap = 16;
        const auto cellW = juce::jmax (0, (grid.getWidth() - 3 * gap) / 4);
        const auto cellH = juce::jmax (0, (grid.getHeight() - gap) / 2);
        for (int row = 0; row < 2; ++row)
            for (int col = 0; col < 4; ++col)
                cells[(std::size_t) (row * 4 + col)] = { grid.getX() + col * (cellW + gap), grid.getY() + row * (cellH + gap), cellW, cellH };
    }

    void paintOrb (juce::Graphics& g)
    {
        using namespace theme;
        const auto pulse = ui::motion::enabled() ? 0.5f + 0.5f * (float) std::sin (phase) : 0.65f;
        const auto c = orbRect.getCentre().toFloat();
        juce::ColourGradient glow (colour::accent.withAlpha (0.10f + 0.12f * pulse), c.x, c.y,
                                   colour::accent.withAlpha (0.0f), c.x + (float) orbGlow.getWidth() / 2.0f, c.y, true);
        g.setGradientFill (glow);
        g.fillEllipse (orbGlow.toFloat());
        juce::ColourGradient disc (colour::bg3, c.x, c.y - (float) orbRect.getHeight() / 2.0f,
                                   colour::bg0, c.x, c.y + (float) orbRect.getHeight() / 2.0f, false);
        g.setGradientFill (disc);
        g.fillEllipse (orbRect.toFloat());
        g.setColour (colour::accent.withAlpha (0.55f + 0.35f * pulse));
        g.drawEllipse (orbRect.toFloat().reduced (1.0f), 2.0f);
        g.setColour (colour::accent.withAlpha (0.85f));
        g.fillEllipse (c.x - 5.0f, c.y - 5.0f, 10.0f, 10.0f);
    }

    void paintPortal (juce::Graphics& g, int index)
    {
        using namespace theme;
        const auto cell = cells[(std::size_t) index];
        if (cell.isEmpty())
            return;
        const bool live = index == studioIndex;
        const bool over = live && hover == hitStudio;
        const auto card = cell.reduced (2);

        g.setColour (live ? (over ? colour::bg3 : colour::bg2) : colour::bg1);
        g.fillRoundedRectangle (card.toFloat(), 12.0f);

        // the render: as much of the card as its aspect leaves over the name and line
        const auto textBlock = 52;
        auto imageArea = card.reduced (8, 8);
        imageArea.setHeight (juce::jmin (imageArea.getWidth() * 768 / 2048, juce::jmax (0, card.getHeight() - textBlock - 8)));
        juce::Path clip;
        clip.addRoundedRectangle (imageArea.toFloat(), 8.0f);
        g.saveState();
        g.reduceClipRegion (clip);
        if (! live)
            g.setOpacity (0.45f);
        drawCover (g, portals[(std::size_t) index], over ? imageArea.expanded (4, 3) : imageArea);
        g.setOpacity (1.0f);
        g.restoreState();
        if (live)
        {
            g.setColour (colour::accent.withAlpha (over ? 0.95f : 0.55f));
            g.drawRoundedRectangle (imageArea.toFloat(), 8.0f, over ? 1.8f : 1.2f);
        }

        auto text = card.reduced (12, 0);
        text.setY (imageArea.getBottom() + 7);
        auto nameRow = text.removeFromTop (20);
        const auto& info = rooms[(std::size_t) index];
        g.setFont (font (14.0f, true));
        g.setColour (live ? colour::textPrimary : colour::textSecondary);
        g.drawText (tr (info.name), nameRow, juce::Justification::centredLeft, true);
        g.setFont (font (11.0f, true));
        if (live)
        {
            g.setColour (colour::accent);
            g.drawText (tr ("ENTER →"), nameRow, juce::Justification::centredRight, false);
        }
        else
        {
            const auto tagW = 44;
            auto tag = nameRow.removeFromRight (tagW).withHeight (16).withY (nameRow.getY() + 2);
            g.setColour (colour::accent.withAlpha (0.55f));
            g.drawRoundedRectangle (tag.toFloat(), 8.0f, 1.0f);
            g.setColour (colour::accent.withAlpha (0.8f));
            g.drawText (tr ("SOON"), tag, juce::Justification::centred, false);
        }
        g.setFont (font (type::small));
        g.setColour (live ? colour::textSecondary : colour::textDisabled);
        g.drawText (tr (info.line), text.removeFromTop (16), juce::Justification::centredLeft, true);
    }

    void paintProjects (juce::Graphics& g)
    {
        using namespace theme;
        const bool over = hover == hitProjects;
        g.setColour (over ? colour::bg4 : colour::bg3);
        g.fillRoundedRectangle (projectsRect.toFloat(), 12.0f);
        g.setColour (over ? colour::accent : colour::borderStrong);
        g.drawRoundedRectangle (projectsRect.toFloat().reduced (0.5f), 12.0f, 1.2f);
        auto text = projectsRect.reduced (18, 0);
        g.setFont (font (14.0f, true));
        g.setColour (colour::textPrimary);
        g.drawText (tr ("PROJECTS"), text, juce::Justification::centredLeft, false);
        g.setFont (font (type::small));
        g.setColour (colour::textSecondary);
        const auto labelW = juce::GlyphArrangement::getStringWidth (font (14.0f, true), tr ("PROJECTS"));
        auto sub = text.withX (text.getX() + (int) labelW + 16);
        sub.setWidth (juce::jmax (0, sub.getWidth() - 110));
        g.drawText (tr ("Recent projects & templates"), sub, juce::Justification::centredLeft, true);
        g.setFont (font (12.0f, true));
        g.setColour (colour::accent);
        g.drawText (tr ("OPEN →"), text, juce::Justification::centredRight, false);
    }

    void paintClose (juce::Graphics& g)
    {
        using namespace theme;
        g.setColour (hover == hitClose ? colour::accent : colour::textSecondary);
        const auto r = closeRect.toFloat().reduced (7.0f);
        g.drawLine (r.getX(), r.getY(), r.getRight(), r.getBottom(), 1.6f);
        g.drawLine (r.getX(), r.getBottom(), r.getRight(), r.getY(), 1.6f);
    }

    Host host;
    juce::Image world, mark;
    std::array<juce::Image, 8> portals;
    std::array<juce::Rectangle<int>, 8> cells;
    juce::Rectangle<int> headerMark, headerWord, headerWorld, closeRect;
    juce::Rectangle<int> orbRect, orbGlow, captionRect, greetingRect, taglineRect;
    juce::Rectangle<int> projectsRect, footerRect;
    int hover = -1;
    double phase = 0.0;
};
} // namespace

std::unique_ptr<juce::Component> makeOverlay (Host host) { return std::make_unique<LobbyOverlay> (std::move (host)); }
} // namespace lynx::lobbyui
