#include "ui/Lobby.h"

#include <array>
#include <cmath>

#include "core/MentorTemplates.h"
#include "ui/I18n.h"
#include "ui/Motion.h"
#include "ui/SoundMentorArt.h"
#include "ui/Theme.h"

// Reskin Pass 3: see ui/Lobby.h. One self-painted component (the Start page's card pattern, without its
// lists): the world plate under a black veil, the Mentor's orb breathing slowly (Settings › Animations
// gates it, as every interface motion), the eight portals of the approved view with their renders, and
// the Projects bar that opens today's Start page. Only The Studio and Projects act; the six rooms that
// do not exist yet are drawn dimmed and tagged SOON, and take no clicks (no fake buttons).
//
// Mentor v1: the same overlay carries the guided arrival on two more pages — the genre cards and the
// chosen genre's templates (core/MentorTemplates.h) — reached by the pill under the greeting. Picking
// a template (or Start from scratch) hands the indices to the host, which builds the project and
// closes the lobby over the Studio. Esc steps back one page; from the world page it closes, as before.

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
    explicit LobbyOverlay (Host hostIn)
        : host (std::move (hostIn)), world (soundmentor::worldImage()), mark (soundmentor::markImage()),
          page (host.startAtArrival ? Page::genres : Page::world)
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
        if (page == Page::world && ! orbGlow.isEmpty())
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

        if (page == Page::world)
            paintWorld (g);
        else
            paintArrival (g);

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
        const auto hit = hitAt (e.getPosition());
        if (hit == hitStudio && page == Page::world)
        {
            if (host.enterStudio != nullptr) host.enterStudio();
            return;
        }
        if (hit == hitProjects && page == Page::world)
        {
            if (host.openProjects != nullptr) host.openProjects();
            return;
        }
        if (hit == hitClose)
        {
            if (host.close != nullptr) host.close();
            return;
        }
        if (hit == hitPill && page == Page::world)
        {
            page = Page::genres;
            hover = -1;
            repaint();
            return;
        }
        if (hit == hitBack)
        {
            stepBack();
            return;
        }
        if (hit == hitScratch)
        {
            if (host.startGuided != nullptr)
                host.startGuided (page == Page::templates ? genreSel : -1, -1);
            return;
        }
        if (hit >= hitGenreBase && page == Page::genres)
        {
            genreSel = hit - hitGenreBase;
            page = Page::templates;
            hover = -1;
            repaint();
            return;
        }
        if (hit >= hitTemplateBase && page == Page::templates)
        {
            if (host.startGuided != nullptr)
                host.startGuided (genreSel, hit - hitTemplateBase);
            return;
        }
        // the rooms that are SOON take no clicks
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey)
        {
            if (page != Page::world)
                stepBack();
            else if (host.close != nullptr)
                host.close();
        }
        return true; // (the window's keys stay with the lobby while it shows, as with the Start page)
    }
    bool keyStateChanged (bool) override { return true; }

private:
    enum class Page { world, genres, templates };
    enum Hit { hitNone = -1, hitStudio = 0, hitProjects = 1, hitClose = 2, hitPill = 3, hitScratch = 4, hitBack = 5,
               hitGenreBase = 100, hitTemplateBase = 200 };

    void stepBack()
    {
        page = page == Page::templates ? Page::genres : Page::world;
        hover = -1;
        repaint();
    }

    int hitAt (juce::Point<int> p) const
    {
        if (closeRect.contains (p))
            return hitClose;
        if (page == Page::world)
        {
            if (projectsRect.contains (p))
                return hitProjects;
            if (pillRect.contains (p))
                return hitPill;
            if (! cells.empty() && cells[(std::size_t) studioIndex].contains (p))
                return hitStudio;
            return hitNone;
        }
        if (backRect.contains (p))
            return hitBack;
        if (scratchRect.contains (p))
            return hitScratch;
        if (page == Page::genres)
        {
            const auto& table = mentortemplates::genres();
            for (int i = 0; i < (int) table.size() && i < (int) genreCells.size(); ++i)
                if (genreCells[(std::size_t) i].contains (p))
                    return hitGenreBase + i;
        }
        else if (genreSel >= 0)
        {
            const auto& table = mentortemplates::genres();
            if (genreSel < (int) table.size())
                for (int i = 0; i < (int) table[(std::size_t) genreSel].templates.size() && i < (int) templateRows.size(); ++i)
                    if (templateRows[(std::size_t) i].contains (p))
                        return hitTemplateBase + i;
        }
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

        // the arrival's pill under the greeting (the Mentor's question, one click to the genres)
        const auto pillW = 360;
        pillRect = { bounds.getCentreX() - pillW / 2, taglineRect.getBottom() + 14, pillW, 40 };

        const auto footerH = 18, projectsH = 54;
        footerRect = { area.getX(), bounds.getBottom() - 20 - footerH, area.getWidth(), footerH };
        projectsRect = { area.getX(), footerRect.getY() - 12 - projectsH, area.getWidth(), projectsH };

        // the portals: four by two in what is left
        const auto grid = juce::Rectangle<int> (area.getX(), pillRect.getBottom() + 14,
                                                area.getWidth(), projectsRect.getY() - 14 - (pillRect.getBottom() + 14));
        const auto gap = 16;
        const auto cellW = juce::jmax (0, (grid.getWidth() - 3 * gap) / 4);
        const auto cellH = juce::jmax (0, (grid.getHeight() - gap) / 2);
        for (int row = 0; row < 2; ++row)
            for (int col = 0; col < 4; ++col)
                cells[(std::size_t) (row * 4 + col)] = { grid.getX() + col * (cellW + gap), grid.getY() + row * (cellH + gap), cellW, cellH };

        // the arrival pages: back chip and titles under the header, the scratch bar where Projects sits,
        // the cards / rows centred in what is left
        backRect = { area.getX(), top + 6, 76, 26 };
        titleRect = { area.getX(), top + 44, area.getWidth(), 34 };
        subRect = { area.getX(), titleRect.getBottom() + 4, area.getWidth(), 20 };
        scratchRect = projectsRect;
        const auto mid = juce::Rectangle<int> (area.getX(), subRect.getBottom() + 22, area.getWidth(),
                                               scratchRect.getY() - 22 - (subRect.getBottom() + 22));
        {
            const auto& table = mentortemplates::genres();
            const auto n = (int) table.size();
            const auto cardW = juce::jmin (230, juce::jmax (0, (mid.getWidth() - (n - 1) * gap) / juce::jmax (1, n)));
            const auto cardH = juce::jmin (210, mid.getHeight());
            const auto rowW = n * cardW + (n - 1) * gap;
            auto x = mid.getX() + (mid.getWidth() - rowW) / 2;
            const auto y = mid.getY() + (mid.getHeight() - cardH) / 2;
            genreCells.fill ({});
            for (int i = 0; i < n && i < (int) genreCells.size(); ++i, x += cardW + gap)
                genreCells[(std::size_t) i] = { x, y, cardW, cardH };
        }
        {
            const auto rowH = 58, rowGap = 10;
            const auto rowW = juce::jmin (760, mid.getWidth());
            auto y = mid.getY() + juce::jmax (0, (mid.getHeight() - (3 * rowH + 2 * rowGap)) / 2);
            templateRows.fill ({});
            for (int i = 0; i < (int) templateRows.size(); ++i, y += rowH + rowGap)
                templateRows[(std::size_t) i] = { mid.getX() + (mid.getWidth() - rowW) / 2, y, rowW, rowH };
        }
    }

    void paintWorld (juce::Graphics& g)
    {
        using namespace theme;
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

        paintPill (g);

        for (int i = 0; i < (int) cells.size(); ++i)
            paintPortal (g, i);

        paintProjects (g);
    }

    void paintPill (juce::Graphics& g)
    {
        using namespace theme;
        const bool over = hover == hitPill;
        g.setColour (over ? colour::bg4 : colour::bg3);
        g.fillRoundedRectangle (pillRect.toFloat(), 20.0f);
        g.setColour (colour::accent.withAlpha (over ? 0.95f : 0.55f));
        g.drawRoundedRectangle (pillRect.toFloat().reduced (0.5f), 20.0f, 1.4f);
        g.setFont (font (13.0f, true));
        g.setColour (colour::accent);
        g.drawText (tr ("WHAT ARE WE PRODUCING TODAY?"), pillRect, juce::Justification::centred, false);
    }

    void paintArrival (juce::Graphics& g)
    {
        using namespace theme;
        const auto& table = mentortemplates::genres();

        // the way back, one page at a time (Esc does the same)
        const bool backOver = hover == hitBack;
        g.setColour (backOver ? colour::bg4 : colour::bg3);
        g.fillRoundedRectangle (backRect.toFloat(), 13.0f);
        g.setColour (backOver ? colour::accent : colour::borderStrong);
        g.drawRoundedRectangle (backRect.toFloat().reduced (0.5f), 13.0f, 1.0f);
        g.setFont (font (11.0f, true));
        g.setColour (backOver ? colour::accent : colour::textSecondary);
        g.drawText (tr ("BACK"), backRect, juce::Justification::centred, false);

        if (page == Page::genres)
        {
            g.setFont (font (24.0f, true));
            g.setColour (colour::textPrimary);
            g.drawText (tr ("What are we producing today?"), titleRect, juce::Justification::centred, false);
            g.setFont (font (type::small));
            g.setColour (colour::textSecondary);
            g.drawText (tr ("Pick a genre — the Mentor sets the tempo, the tracks and the structure. Or start from scratch below."),
                        subRect, juce::Justification::centred, false);
            for (int i = 0; i < (int) table.size() && i < (int) genreCells.size(); ++i)
                paintGenreCard (g, i, table[(std::size_t) i]);
        }
        else if (genreSel >= 0 && genreSel < (int) table.size())
        {
            const auto& genre = table[(std::size_t) genreSel];
            g.setFont (font (24.0f, true));
            g.setColour (colour::textPrimary);
            g.drawText (tr (genre.name), titleRect, juce::Justification::centred, false);
            g.setFont (font (type::small));
            g.setColour (colour::textSecondary);
            g.drawText (tr (genre.tagline), subRect, juce::Justification::centred, false);
            for (int i = 0; i < (int) genre.templates.size() && i < (int) templateRows.size(); ++i)
                paintTemplateRow (g, i, genre.templates[(std::size_t) i]);
        }

        paintScratch (g);
    }

    void paintGenreCard (juce::Graphics& g, int index, const mentortemplates::Genre& genre)
    {
        using namespace theme;
        const auto cell = genreCells[(std::size_t) index];
        if (cell.isEmpty())
            return;
        const bool over = hover == hitGenreBase + index;
        const auto card = cell.reduced (2);
        g.setColour (over ? colour::bg3 : colour::bg2);
        g.fillRoundedRectangle (card.toFloat(), 14.0f);
        g.setColour (colour::accent.withAlpha (over ? 0.9f : 0.35f));
        g.drawRoundedRectangle (card.toFloat().reduced (0.5f), 14.0f, over ? 1.8f : 1.1f);

        auto text = card.reduced (16, 18);
        g.setFont (font (17.0f, true));
        g.setColour (colour::textPrimary);
        g.drawText (tr (genre.name), text.removeFromTop (24), juce::Justification::centredLeft, false);
        g.setFont (font (type::small));
        g.setColour (colour::textSecondary);
        g.drawText (tr (genre.tagline), text.removeFromTop (54), juce::Justification::topLeft, true);
        auto bottom = card.reduced (16, 0);
        bottom.setTop (card.getBottom() - 46);
        g.setFont (font (12.0f, true));
        g.setColour (colour::accent);
        g.drawText (tr ("{0} BPM", { juce::String (genre.bpm) }), bottom.removeFromTop (18), juce::Justification::centredLeft, false);
        g.setFont (font (type::small));
        g.setColour (colour::textSecondary);
        g.drawText (tr ("{0} templates", { juce::String ((int) genre.templates.size()) }),
                    bottom.removeFromTop (16), juce::Justification::centredLeft, false);
    }

    void paintTemplateRow (juce::Graphics& g, int index, const mentortemplates::Template& t)
    {
        using namespace theme;
        const auto row = templateRows[(std::size_t) index];
        if (row.isEmpty())
            return;
        const bool over = hover == hitTemplateBase + index;
        const auto card = row.reduced (1);
        g.setColour (over ? colour::bg3 : colour::bg2);
        g.fillRoundedRectangle (card.toFloat(), 12.0f);
        g.setColour (over ? colour::accent : colour::borderStrong);
        g.drawRoundedRectangle (card.toFloat().reduced (0.5f), 12.0f, over ? 1.6f : 1.0f);

        auto text = card.reduced (18, 0);
        auto start = text.removeFromRight (90);
        g.setFont (font (15.0f, true));
        g.setColour (colour::textPrimary);
        g.drawText (tr (t.name), text.removeFromTop (24).withY (card.getY() + 8), juce::Justification::centredLeft, false);
        g.setFont (font (type::small));
        g.setColour (colour::textSecondary);
        g.drawText (tr ("{0} sections · {1} bars · {2} tracks · {3} BPM",
                        { juce::String ((int) t.sections.size()), juce::String (mentortemplates::totalBars (t)),
                          juce::String ((int) t.channels.size()), juce::String (t.bpm) }),
                    text.removeFromTop (16), juce::Justification::centredLeft, false);
        g.setFont (font (12.0f, true));
        g.setColour (colour::accent);
        g.drawText (tr ("START →"), start, juce::Justification::centredRight, false);
    }

    void paintScratch (juce::Graphics& g)
    {
        using namespace theme;
        const bool over = hover == hitScratch;
        g.setColour (over ? colour::bg4 : colour::bg3);
        g.fillRoundedRectangle (scratchRect.toFloat(), 12.0f);
        g.setColour (over ? colour::accent : colour::borderStrong);
        g.drawRoundedRectangle (scratchRect.toFloat().reduced (0.5f), 12.0f, 1.2f);
        auto text = scratchRect.reduced (18, 0);
        g.setFont (font (14.0f, true));
        g.setColour (colour::textPrimary);
        g.drawText (tr ("START FROM SCRATCH"), text, juce::Justification::centredLeft, false);
        g.setFont (font (type::small));
        g.setColour (colour::textSecondary);
        const auto labelW = juce::GlyphArrangement::getStringWidth (font (14.0f, true), tr ("START FROM SCRATCH"));
        auto sub = text.withX (text.getX() + (int) labelW + 16);
        sub.setWidth (juce::jmax (0, sub.getWidth() - 110));
        g.drawText (tr ("The empty arrangement — tempo, tracks and map are yours"), sub, juce::Justification::centredLeft, true);
        g.setFont (font (12.0f, true));
        g.setColour (colour::accent);
        g.drawText (tr ("OPEN →"), text, juce::Justification::centredRight, false);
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
    std::array<juce::Rectangle<int>, 5> genreCells;
    std::array<juce::Rectangle<int>, 3> templateRows;
    juce::Rectangle<int> headerMark, headerWord, headerWorld, closeRect;
    juce::Rectangle<int> orbRect, orbGlow, captionRect, greetingRect, taglineRect, pillRect;
    juce::Rectangle<int> projectsRect, footerRect;
    juce::Rectangle<int> backRect, titleRect, subRect, scratchRect;
    Page page;
    int genreSel = -1;
    int hover = -1;
    double phase = 0.0;
};
} // namespace

std::unique_ptr<juce::Component> makeOverlay (Host host) { return std::make_unique<LobbyOverlay> (std::move (host)); }
} // namespace lynx::lobbyui
