#include "ui/Rooms.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
#include <memory>
#include <utility>
#include <vector>

#include <juce_graphics/juce_graphics.h>

#include "core/ArtworkLab.h"
#include "core/BrandingBooth.h"
#include "core/CommunityFeed.h"
#include "core/FilterMatch.h"
#include "core/MarketingRoom.h"
#include "core/MentorTemplates.h"
#include "core/PhotoshootRoom.h"
#include "core/SoundMentorCloud.h"
#include "core/VocalBooth.h"
#include "core/WeaponsVault.h"
#include "ui/CloudClient.h"
#include "ui/FileChoosers.h"
#include "ui/I18n.h"
#include "ui/Theme.h"
#include "ui/WorldGlobeButton.h"

// SoundMentor v6: see ui/Rooms.h. Every room is one self-contained overlay component in the Lobby's
// pattern: it paints its own shell (black veil, header, the globe at the top right), keeps its state
// in its core model, persists under the host's data folder on every change, and loads on open.
// Honesty law, per room: what is local is real and works; what is the SoundMentor cloud's (the sung
// render, live label matching, the members-wide feed) is said in words inside the room, and no
// control pretends otherwise — no fake buttons anywhere.

namespace lynx::roomsui
{
namespace
{
// --- small shared helpers -----------------------------------------------------------------------

juce::String noteName (int midiNote)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const auto n = juce::jlimit (0, 127, midiNote);
    return juce::String (names[n % 12]) + juce::String (n / 12 - 1);
}

juce::String melodyText (const std::vector<int>& notes)
{
    juce::String out;
    for (std::size_t i = 0; i < notes.size(); ++i)
    {
        if (i > 0)
            out += " ";
        out += noteName (notes[i]);
    }
    return out;
}

juce::String readTextFile (const juce::File& file)
{
    return file.existsAsFile() ? file.loadFileAsString() : juce::String();
}

void writeTextFile (const juce::File& file, const juce::String& text)
{
    file.getParentDirectory().createDirectory();
    file.replaceWithText (text);
}

bool writePng (const juce::File& file, const juce::Image& image)
{
    file.getParentDirectory().createDirectory();
    juce::FileOutputStream stream (file);
    if (! stream.openedOk())
        return false;
    stream.setPosition (0);
    stream.truncate();
    juce::PNGImageFormat png;
    png.writeImageToStream (image, stream);
    stream.flush();
    return true;
}

void styleEditor (juce::TextEditor& editor)
{
    using namespace theme;
    editor.setColour (juce::TextEditor::backgroundColourId, colour::bg3);
    editor.setColour (juce::TextEditor::textColourId, colour::textPrimary);
    editor.setColour (juce::TextEditor::outlineColourId, colour::borderStrong);
    editor.setColour (juce::TextEditor::focusedOutlineColourId, colour::accent);
}

void styleCombo (juce::ComboBox& box)
{
    using namespace theme;
    box.setColour (juce::ComboBox::backgroundColourId, colour::bg3);
    box.setColour (juce::ComboBox::textColourId, colour::textPrimary);
    box.setColour (juce::ComboBox::outlineColourId, colour::borderStrong);
    box.setColour (juce::ComboBox::arrowColourId, colour::accent);
}

void styleLabel (juce::Label& label, float size, bool bold, juce::Colour colourToUse)
{
    label.setFont (theme::font (size, bold));
    label.setColour (juce::Label::textColourId, colourToUse);
}

// A vertical stack of rows inside a viewport: the rooms' lists (takes, tracks, posts, fits).
class ListView final : public juce::Component
{
public:
    ListView()
    {
        viewport.setViewedComponent (&content, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);
    }

    ~ListView() override
    {
        viewport.setViewedComponent (nullptr, false); // content is a member, never the viewport's to delete
    }

    void clearRows()
    {
        rows.clear();
        relayout();
    }

    void addRow (std::unique_ptr<juce::Component> row, int height)
    {
        content.addAndMakeVisible (*row);
        rows.push_back ({ std::move (row), height });
        relayout();
    }

    void resized() override
    {
        viewport.setBounds (getLocalBounds());
        relayout();
    }

private:
    struct Row
    {
        std::unique_ptr<juce::Component> comp;
        int height = 40;
    };

    void relayout()
    {
        const auto width = juce::jmax (40, getWidth() - viewport.getScrollBarThickness() - 2);
        int y = 0;
        for (auto& row : rows)
        {
            row.comp->setBounds (0, y, width, row.height);
            y += row.height + 6;
        }
        content.setSize (juce::jmax (getWidth(), 1), juce::jmax (y, getHeight(), 1));
    }

    juce::Viewport viewport;
    juce::Component content;
    std::vector<Row> rows;
};

// One list row: a title, a small line under it, a body text, and up to three real buttons stacked
// at the right. Rows can also be plain selectable (the Booth's roster).
class TextRow final : public juce::Component
{
public:
    juce::String title, sub, body;
    bool selected = false;
    std::function<void()> onSelect;

    void addButton (const juce::String& text, std::function<void()> action)
    {
        auto button = std::make_unique<juce::TextButton> (text);
        button->onClick = std::move (action);
        addAndMakeVisible (*button);
        buttons.push_back (std::move (button));
        resized();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto bounds = getLocalBounds().toFloat();
        g.setColour (selected ? colour::accentMuted : colour::bg2);
        g.fillRoundedRectangle (bounds, 8.0f);
        g.setColour (selected ? colour::accent : colour::borderStrong);
        g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);

        auto text = getLocalBounds().reduced (12, 7);
        if (! buttons.empty())
            text.setWidth (text.getWidth() - 182);
        g.setFont (font (type::small, true));
        g.setColour (colour::textPrimary);
        g.drawText (title, text.removeFromTop (16), juce::Justification::centredLeft, true);
        if (sub.isNotEmpty())
        {
            g.setFont (font (type::caption));
            g.setColour (colour::accent);
            g.drawText (sub, text.removeFromTop (14), juce::Justification::centredLeft, true);
        }
        if (body.isNotEmpty())
        {
            g.setFont (font (type::caption));
            g.setColour (colour::textSecondary);
            g.drawText (body, text, juce::Justification::topLeft, true);
        }
    }

    void resized() override
    {
        const auto buttonArea = getLocalBounds().removeFromRight (176).reduced (4, 6);
        const auto each = buttons.empty() ? 0 : juce::jmin (28, (buttonArea.getHeight() - 4 * ((int) buttons.size() - 1)) / (int) buttons.size());
        auto area = buttonArea;
        for (auto& button : buttons)
        {
            button->setBounds (area.removeFromTop (each));
            area.removeFromTop (4);
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (onSelect != nullptr && e.mouseWasClicked())
            onSelect();
    }

private:
    std::vector<std::unique_ptr<juce::TextButton>> buttons;
};

// A strip of clickable cards (marks, palettes, photo grades): title + one line each, the chosen
// one lit in lime. Selection is real state, reported through onSelect.
class CardStrip final : public juce::Component
{
public:
    struct Card
    {
        juce::String title, line;
    };

    std::vector<Card> cards;
    int columns = 4;
    int selected = 0;
    std::function<void (int)> onSelect;

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto rects = cardRects();
        for (int i = 0; i < (int) cards.size() && i < (int) rects.size(); ++i)
        {
            const auto card = rects[(std::size_t) i].toFloat();
            g.setColour (i == selected ? colour::accentMuted : colour::bg3);
            g.fillRoundedRectangle (card, 8.0f);
            g.setColour (i == selected ? colour::accent : colour::borderStrong);
            g.drawRoundedRectangle (card.reduced (0.5f), 8.0f, 1.0f);
            auto text = rects[(std::size_t) i].reduced (9, 6);
            g.setFont (font (type::small, true));
            g.setColour (colour::textPrimary);
            g.drawText (cards[(std::size_t) i].title, text.removeFromTop (16), juce::Justification::centredLeft, true);
            g.setFont (font (type::caption));
            g.setColour (colour::textSecondary);
            g.drawText (cards[(std::size_t) i].line, text, juce::Justification::topLeft, true);
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mouseWasClicked())
            return;
        const auto rects = cardRects();
        for (int i = 0; i < (int) rects.size(); ++i)
            if (rects[(std::size_t) i].contains (e.getPosition()))
            {
                selected = i;
                repaint();
                if (onSelect != nullptr)
                    onSelect (i);
                return;
            }
    }

private:
    std::vector<juce::Rectangle<int>> cardRects() const
    {
        std::vector<juce::Rectangle<int>> out;
        if (cards.empty() || columns <= 0)
            return out;
        const auto rows = ((int) cards.size() + columns - 1) / columns;
        const auto cellW = (getWidth() - (columns - 1) * 8) / columns;
        const auto cellH = (getHeight() - (rows - 1) * 8) / rows;
        for (int i = 0; i < (int) cards.size(); ++i)
            out.push_back ({ (i % columns) * (cellW + 8), (i / columns) * (cellH + 8), cellW, cellH });
        return out;
    }
};

// An image shown whole, aspect kept, centred (the Photoshoot preview).
class ImageView final : public juce::Component
{
public:
    juce::Image image;

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto bounds = getLocalBounds();
        g.setColour (colour::bg0);
        g.fillRoundedRectangle (bounds.toFloat(), 10.0f);
        if (! image.isValid())
            return;
        const auto scale = juce::jmin (bounds.getWidth() / (float) image.getWidth(),
                                       bounds.getHeight() / (float) image.getHeight());
        const auto w = juce::roundToInt (image.getWidth() * scale), h = juce::roundToInt (image.getHeight() * scale);
        g.drawImage (image, bounds.getCentreX() - w / 2, bounds.getCentreY() - h / 2, w, h,
                     0, 0, image.getWidth(), image.getHeight(), false);
    }
};

// The shell every room wears: black veil, the room's name, the footer line, and the globe at the
// top right wired to host.backToWorld — always visible, always the way out.
class RoomBase : public juce::Component
{
public:
    RoomBase (Host hostIn, juce::String titleIn)
        : host (std::move (hostIn)), roomTitle (std::move (titleIn))
    {
        setOpaque (true);
        globe.onClick = [this]
        {
            if (host.backToWorld != nullptr)
                host.backToWorld();
        };
        addAndMakeVisible (globe);
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        g.fillAll (juce::Colours::black);
        g.fillAll (colour::bg1.withAlpha (0.88f));
        g.setFont (font (19.0f, true));
        g.setColour (colour::textPrimary);
        g.drawText (roomTitle, 28, 16, getWidth() - 160, 30, juce::Justification::centredLeft, false);
        g.setFont (font (type::small, true));
        g.setColour (colour::accent);
        g.drawText (tr ("SOUNDMENTOR · THE WORLD"), getWidth() - 330, 22, 240, 18,
                    juce::Justification::centredRight, false);
        g.setColour (colour::accent.withAlpha (0.5f));
        g.fillRect (28, 54, getWidth() - 56, 1);
    }

    void resized() override
    {
        globe.setBounds (getWidth() - 64, 8, 46, 46);
        layoutBody (getLocalBounds().withTrimmedTop (66).reduced (28, 14));
    }

protected:
    virtual void layoutBody (juce::Rectangle<int> area) = 0;

    juce::File dataFile (const juce::String& name) const { return host.dataFolder.getChildFile (name); }

    Host host;

private:
    juce::String roomTitle;
    worldglobe::GlobeButton globe;
};

// --- 1 · VOCAL BOOTH ----------------------------------------------------------------------------
// Real and local: the stock roster (six voices, core/VocalBooth.h), the line, the hummed melody
// tapped on the piano strip, and the takes, kept in booth-takes.txt. The hum can be sent to the
// Studio (the host plays it through the DAW's own synths). SoundMentor v7 (2026-12-30): the sung
// render and stem separation are REAL cloud jobs now — submitted to the SoundMentor server from
// this room, polled here, and landed back here (or into the Studio) when done. The GPU engine
// behind the server is the server's own configuration: when it is not configured, the job's state
// says exactly that in the room. Signed out, a render request only marks the take Awaiting cloud,
// as in v6 — nothing pretends a vocal was rendered.

// A simple one-octave strip: twelve painted keys, C4..B4; a click adds the note to the melody.
class PianoStrip final : public juce::Component
{
public:
    std::function<void (int)> onNote;

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto bounds = getLocalBounds();
        const auto keyW = bounds.getWidth() / 12.0f;
        for (int i = 0; i < 12; ++i)
        {
            const auto key = juce::Rectangle<float> (bounds.getX() + i * keyW, (float) bounds.getY(),
                                                     keyW - 1.0f, (float) bounds.getHeight());
            const auto pc = (60 + i) % 12;
            const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
            g.setColour (black ? colour::keyBlack : colour::keyWhite);
            g.fillRoundedRectangle (key, 3.0f);
            g.setColour (black ? colour::textSecondary : colour::bg0);
            g.setFont (font (type::caption, true));
            auto keyLabel = key;
            g.drawText (noteName (60 + i), keyLabel.removeFromBottom (14.0f), juce::Justification::centred, false);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto index = juce::jlimit (0, 11, (int) (e.position.x / (getWidth() / 12.0f)));
        if (onNote != nullptr)
            onNote (60 + index);
    }
};

class BoothRoom final : public RoomBase,
                        private juce::Timer // SoundMentor v7: polls the cloud jobs it submitted
{
public:
    explicit BoothRoom (Host hostIn) : RoomBase (hostIn, tr ("VOCAL BOOTH"))
    {
        booth = vocalbooth::Booth::parse (readTextFile (dataFile ("booth-takes.txt")).toStdString());
        if (booth.takes.empty() && ! dataFile ("booth-takes.txt").existsAsFile())
        {
            // First run: the Booth opens with one draft take waiting, so the room shows its shape.
            vocalbooth::Take seed;
            seed.name = "Hook - Neon Skyline";
            seed.vocalistId = "valentina";
            seed.line = "We run the night, we chase the light";
            seed.melody = { 69, 72, 76, 76, 74, 72, 69 };
            seed.state = vocalbooth::TakeState::draft;
            booth.takes.push_back (std::move (seed));
            saveBooth();
        }

        styleLabel (rosterTitle, theme::type::small, true, theme::colour::accent);
        rosterTitle.setText (tr ("THE ROSTER — STOCK VOICES"), juce::dontSendNotification);
        addAndMakeVisible (rosterTitle);
        addAndMakeVisible (rosterList);

        styleLabel (lineTitle, theme::type::small, true, theme::colour::accent);
        lineTitle.setText (tr ("THE LINE"), juce::dontSendNotification);
        addAndMakeVisible (lineTitle);
        lineEditor.setMultiLine (true, true);
        lineEditor.setReturnKeyStartsNewLine (true);
        lineEditor.setScrollbarsShown (true);
        styleEditor (lineEditor);
        addAndMakeVisible (lineEditor);

        styleLabel (humTitle, theme::type::small, true, theme::colour::accent);
        humTitle.setText (tr ("HUM IT — TAP THE MELODY"), juce::dontSendNotification);
        addAndMakeVisible (humTitle);
        piano.onNote = [this] (int note)
        {
            melody.push_back (note);
            refreshMelody();
        };
        addAndMakeVisible (piano);
        styleLabel (melodyLabel, theme::type::small, false, theme::colour::textSecondary);
        addAndMakeVisible (melodyLabel);
        clearButton.setButtonText (tr ("Clear"));
        clearButton.onClick = [this]
        {
            melody.clear();
            refreshMelody();
        };
        addAndMakeVisible (clearButton);

        takeNameEditor.setMultiLine (false);
        takeNameEditor.setTextToShowWhenEmpty (tr ("Take name"), theme::colour::textDisabled);
        styleEditor (takeNameEditor);
        addAndMakeVisible (takeNameEditor);
        saveTakeButton.setButtonText (tr ("Save take"));
        saveTakeButton.onClick = [this] { saveTake(); };
        addAndMakeVisible (saveTakeButton);

        styleLabel (takesTitle, theme::type::small, true, theme::colour::accent);
        takesTitle.setText (tr ("YOUR TAKES — KEPT ON THIS MACHINE"), juce::dontSendNotification);
        addAndMakeVisible (takesTitle);
        addAndMakeVisible (takesList);

        styleLabel (statusLabel, theme::type::small, false, theme::colour::textSecondary);
        statusLabel.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (statusLabel);

        // SoundMentor v7: the cloud door of the Booth — stem separation runs on the SoundMentor
        // server (the GPU engine behind it is the server's to configure; the room shows the job's
        // real state and says so when the engine is not configured yet).
        stemsButton.setButtonText (tr ("Separate stems of a track (cloud)..."));
        stemsButton.onClick = [this] { chooseStemsFile(); };
        addAndMakeVisible (stemsButton);

        refreshRoster();
        refreshMelody();
        refreshTakes();
        if (! cloudclient::signedIn())
            statusLabel.setText (tr ("Sign in from the World lobby and the Booth's cloud opens: sung renders and stem separation."),
                                 juce::dontSendNotification);
    }

protected:
    void layoutBody (juce::Rectangle<int> area) override
    {
        auto left = area.removeFromLeft (juce::jmin (400, area.getWidth() / 2));
        area.removeFromLeft (24);
        auto right = area;

        rosterTitle.setBounds (left.removeFromTop (18));
        left.removeFromTop (6);
        rosterList.setBounds (left.removeFromTop (300));
        left.removeFromTop (14);
        takesTitle.setBounds (left.removeFromTop (18));
        left.removeFromTop (6);
        takesList.setBounds (left);

        lineTitle.setBounds (right.removeFromTop (18));
        right.removeFromTop (6);
        lineEditor.setBounds (right.removeFromTop (84));
        right.removeFromTop (14);
        humTitle.setBounds (right.removeFromTop (18));
        right.removeFromTop (6);
        piano.setBounds (right.removeFromTop (64));
        right.removeFromTop (8);
        auto melodyRow = right.removeFromTop (28);
        clearButton.setBounds (melodyRow.removeFromRight (90));
        melodyRow.removeFromRight (8);
        melodyLabel.setBounds (melodyRow);
        right.removeFromTop (16);
        auto saveRow = right.removeFromTop (34);
        saveTakeButton.setBounds (saveRow.removeFromRight (130));
        saveRow.removeFromRight (8);
        takeNameEditor.setBounds (saveRow);
        right.removeFromTop (16);
        stemsButton.setBounds (right.removeFromTop (34));
        right.removeFromTop (10);
        statusLabel.setBounds (right);
    }

private:
    void saveBooth()
    {
        writeTextFile (dataFile ("booth-takes.txt"), juce::String (booth.serialize()));
    }

    void refreshRoster()
    {
        rosterList.clearRows();
        const auto& roster = vocalbooth::roster();
        for (int i = 0; i < (int) roster.size(); ++i)
        {
            auto row = std::make_unique<TextRow>();
            const auto& v = roster[(std::size_t) i];
            row->title = juce::String (v.name);
            row->sub = juce::String (v.voice) + " · " + juce::String (v.range);
            row->body = juce::String (v.style);
            row->selected = i == booth.selectedVocalist;
            row->onSelect = [this, i]
            {
                booth.selectedVocalist = i;
                refreshRoster();
            };
            rosterList.addRow (std::move (row), 52);
        }
    }

    void refreshMelody()
    {
        melodyLabel.setText (melody.empty() ? tr ("No melody yet — tap the keys.")
                                            : melodyText (melody),
                             juce::dontSendNotification);
    }

    void refreshTakes()
    {
        takesList.clearRows();
        for (int i = (int) booth.takes.size() - 1; i >= 0; --i)
        {
            const auto& take = booth.takes[(std::size_t) i];
            auto row = std::make_unique<TextRow>();
            row->title = take.name.empty() ? tr ("Untitled take") : juce::String (take.name);
            const auto* singer = vocalbooth::findVocalist (take.vocalistId);
            row->sub = (singer != nullptr ? juce::String (singer->name) : juce::String (take.vocalistId))
                     + " · " + (take.state == vocalbooth::TakeState::awaitingCloud ? tr ("Awaiting cloud") : tr ("Draft"));
            row->body = take.line.empty() ? melodyText (take.melody) : juce::String (take.line);
            row->addButton (tr ("Send hum to Studio"), [this, i]
            {
                if (host.sendMelodyToStudio != nullptr && i < (int) booth.takes.size())
                    host.sendMelodyToStudio (booth.takes[(std::size_t) i].melody,
                                             juce::String (booth.takes[(std::size_t) i].line));
                statusLabel.setText (tr ("The hum is in the Studio — it plays through the DAW's own synths."),
                                     juce::dontSendNotification);
            });
            row->addButton (tr ("Request sung render"), [this, i] { requestRender (i); });
            const auto render = renderFiles.find (i);
            if (render != renderFiles.end())
            {
                const auto path = render->second;
                row->addButton (tr ("Send render to Studio"), [this, path]
                {
                    if (host.importAudioToStudio != nullptr)
                        host.importAudioToStudio (path);
                });
            }
            takesList.addRow (std::move (row), 92);
        }
    }

    // SoundMentor v7: the sung render is a real cloud job now. Signed in, the take's descriptor
    // (vocalist, line, melody) goes to the SoundMentor server as a "vocal" job and the room polls
    // it; the server's own words (queued, running, the engine not configured) are what the member
    // reads — the room invents nothing. Signed out, the take is marked and kept, as in v6.
    void requestRender (int index)
    {
        booth.requestRender (index); // marks the take awaitingCloud
        saveBooth();
        refreshTakes();
        if (! cloudclient::signedIn())
        {
            statusLabel.setText (tr ("Sign in from the World lobby to send this take to the cloud's voice engine. Your take is kept here."),
                                 juce::dontSendNotification);
            return;
        }
        if (index < 0 || index >= (int) booth.takes.size())
            return;
        const auto& take = booth.takes[(std::size_t) index];
        std::string melodyJson = "[";
        for (std::size_t n = 0; n < take.melody.size(); ++n)
            melodyJson += (n > 0 ? "," : "") + std::to_string (take.melody[n]);
        melodyJson += "]";
        const auto descriptor = "{\"take\":" + smcloud::jsonString (take.name)
                              + ",\"vocalist\":" + smcloud::jsonString (take.vocalistId)
                              + ",\"line\":" + smcloud::jsonString (take.line)
                              + ",\"melody\":" + melodyJson + "}";
        juce::MemoryBlock body (descriptor.c_str(), descriptor.size());
        statusLabel.setText (tr ("Sending the take to the SoundMentor cloud..."), juce::dontSendNotification);
        auto safe = juce::Component::SafePointer<BoothRoom> (this);
        cloudclient::submitJob ("vocal", juce::String (take.name) + ".json", body,
                                [safe, index] (cloudclient::Answer answer) {
            if (safe == nullptr)
                return;
            if (! answer.ok)
            {
                safe->statusLabel.setText (tr ("The cloud did not take the job (") + juce::String (answer.status)
                                               + "). " + tr ("Your take is kept here."),
                                           juce::dontSendNotification);
                return;
            }
            const auto jobId = jobIdOf (answer.json);
            safe->renderJobs[index] = jobId;
            safe->statusLabel.setText (tr ("The cloud is on it — job ") + juce::String (jobId)
                                           + ". " + tr ("The render lands back in this room."),
                                       juce::dontSendNotification);
            safe->startTimer (4000);
        }, "application/json"); // a take's input is its descriptor (line, melody, vocalist), not audio
    }

    void chooseStemsFile()
    {
        if (! cloudclient::signedIn())
        {
            statusLabel.setText (tr ("Sign in from the World lobby first — stem separation runs on the SoundMentor cloud."),
                                 juce::dontSendNotification);
            return;
        }
        chooser = ui::makeFileChooser (tr ("Separate stems of a track..."), juce::File(),
                                       "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg;*.m4a");
        const auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
        ui::launchChooser (chooser, flags, [safe = juce::Component::SafePointer<BoothRoom> (this)] (const juce::FileChooser& fc) {
            if (safe == nullptr)
                return;
            const auto file = fc.getResult();
            if (file.existsAsFile())
                safe->submitStems (file);
        });
    }

    void submitStems (const juce::File& file)
    {
        juce::MemoryBlock body;
        if (! file.loadFileAsData (body))
        {
            statusLabel.setText (tr ("Could not read that file."), juce::dontSendNotification);
            return;
        }
        statusLabel.setText (tr ("Sending ") + file.getFileName() + tr (" to the cloud for stem separation..."),
                             juce::dontSendNotification);
        auto safe = juce::Component::SafePointer<BoothRoom> (this);
        cloudclient::submitJob ("stems", file.getFileName(), body, [safe, name = file.getFileName()] (cloudclient::Answer answer) {
            if (safe == nullptr)
                return;
            if (! answer.ok)
            {
                safe->statusLabel.setText (tr ("The cloud did not take the job (") + juce::String (answer.status) + ").",
                                           juce::dontSendNotification);
                return;
            }
            safe->stemsJobId = jobIdOf (answer.json);
            safe->statusLabel.setText (tr ("Separating ") + name + tr (" — job ") + juce::String (safe->stemsJobId)
                                           + ". " + tr ("The stems land in the Studio when they are done."),
                                       juce::dontSendNotification);
            safe->startTimer (4000);
        });
    }

    void timerCallback() override
    {
        if (renderJobs.empty() && stemsJobId.isEmpty())
        {
            stopTimer();
            return;
        }
        auto safe = juce::Component::SafePointer<BoothRoom> (this);
        for (const auto& [takeIndex, jobId] : renderJobs)
            cloudclient::fetchJob (jobId, [safe, takeIndex, jobId] (cloudclient::Answer answer) {
                if (safe != nullptr && answer.ok)
                    safe->onRenderJob (takeIndex, jobId, answer);
            });
        if (stemsJobId.isNotEmpty())
        {
            const auto jobId = stemsJobId;
            cloudclient::fetchJob (jobId, [safe, jobId] (cloudclient::Answer answer) {
                if (safe != nullptr && answer.ok)
                    safe->onStemsJob (jobId, answer);
            });
        }
    }

    // The server wraps a job as {"job": {...}} with status/error fields; read them defensively.
    static juce::var jobObject (const juce::var& json)
    {
        const auto inner = json.getProperty ("job", {});
        return inner.isObject() ? inner : json;
    }

    static juce::String jobIdOf (const juce::var& json) { return jobObject (json).getProperty ("id", {}).toString(); }

    static juce::String jobStateOf (const juce::var& json)
    {
        const auto job = jobObject (json);
        auto state = job.getProperty ("status", {});
        if (state.isVoid())
            state = job.getProperty ("state", {});
        return state.toString();
    }

    static juce::String jobDetailOf (const juce::var& json)
    {
        const auto job = jobObject (json);
        auto detail = job.getProperty ("error", {});
        if (detail.isVoid() || detail.toString().isEmpty())
            detail = job.getProperty ("detail", {});
        return detail.toString();
    }

    void onRenderJob (int takeIndex, const juce::String& jobId, const cloudclient::Answer& answer)
    {
        const auto state = jobStateOf (answer.json);
        const auto detail = jobDetailOf (answer.json);
        if (state == "completed")
        {
            renderJobs.erase (takeIndex);
            const auto name = takeIndex < (int) booth.takes.size()
                                  ? juce::String (booth.takes[(std::size_t) takeIndex].name) : juce::String ("render");
            auto target = dataFile ("booth-results").getChildFile (name + " - sung.wav");
            auto safe = juce::Component::SafePointer<BoothRoom> (this);
            cloudclient::downloadJobResult (jobId, target, [safe, takeIndex, target] (bool ok, int) {
                if (safe == nullptr)
                    return;
                if (ok)
                {
                    safe->renderFiles[takeIndex] = target.getFullPathName();
                    safe->statusLabel.setText (tr ("Your sung render arrived — it is in the Booth, ready for the Studio."),
                                               juce::dontSendNotification);
                    safe->refreshTakes();
                }
                else
                    safe->statusLabel.setText (tr ("The render finished but the download failed — reopen the Booth to retry."),
                                               juce::dontSendNotification);
            });
        }
        else if (state == "failed" || state == "queued_local" || state == "submit_failed")
        {
            renderJobs.erase (takeIndex);
            statusLabel.setText (tr ("Job ") + juce::String (jobId) + ": " + state
                                     + (detail.isNotEmpty() ? " — " + detail : juce::String())
                                     + ". " + tr ("Your take is kept here."),
                                 juce::dontSendNotification);
        }
        else
        {
            statusLabel.setText (tr ("Job ") + juce::String (jobId) + ": " + state + "...", juce::dontSendNotification);
        }
    }

    void onStemsJob (const juce::String& jobId, const cloudclient::Answer& answer)
    {
        const auto state = jobStateOf (answer.json);
        const auto detail = jobDetailOf (answer.json);
        if (state == "completed")
        {
            stemsJobId.clear();
            auto target = dataFile ("stems-results").getChildFile ("stems-" + juce::String (jobId) + ".wav");
            auto safe = juce::Component::SafePointer<BoothRoom> (this);
            cloudclient::downloadJobResult (jobId, target, [safe, target] (bool ok, int) {
                if (safe == nullptr)
                    return;
                if (ok && safe->host.importAudioToStudio != nullptr)
                {
                    safe->statusLabel.setText (tr ("Stems are back — opening them in the Studio."),
                                               juce::dontSendNotification);
                    safe->host.importAudioToStudio (target.getFullPathName());
                }
                else
                    safe->statusLabel.setText (tr ("The stems finished but the download failed — reopen the Booth to retry."),
                                               juce::dontSendNotification);
            });
        }
        else if (state == "failed" || state == "queued_local" || state == "submit_failed")
        {
            stemsJobId.clear();
            statusLabel.setText (tr ("Job ") + juce::String (jobId) + ": " + state
                                     + (detail.isNotEmpty() ? " — " + detail : juce::String()) + ".",
                                 juce::dontSendNotification);
        }
        else
        {
            statusLabel.setText (tr ("Job ") + juce::String (jobId) + ": " + state + "...", juce::dontSendNotification);
        }
    }

    void saveTake()
    {
        const auto& roster = vocalbooth::roster();
        const auto index = juce::jlimit (0, (int) roster.size() - 1, booth.selectedVocalist);
        vocalbooth::Take take;
        take.name = takeNameEditor.getText().trim().toStdString();
        if (take.name.empty())
            take.name = "Take " + std::to_string (booth.takes.size() + 1);
        take.vocalistId = roster[(std::size_t) index].id;
        take.line = lineEditor.getText().trim().toStdString();
        take.melody = melody;
        booth.takes.push_back (std::move (take));
        saveBooth();
        refreshTakes();
        statusLabel.setText (tr ("Take saved on this machine."), juce::dontSendNotification);
    }

    vocalbooth::Booth booth;
    std::vector<int> melody;

    // SoundMentor v7: the cloud jobs this room is watching (take index -> server job id, and the
    // renders that already landed), plus the stems job in flight.
    std::map<int, juce::String> renderJobs; // the server's job ids are strings, not numbers
    std::map<int, juce::String> renderFiles;
    juce::String stemsJobId;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Label rosterTitle, lineTitle, humTitle, takesTitle, melodyLabel, statusLabel;
    ListView rosterList, takesList;
    juce::TextEditor lineEditor, takeNameEditor;
    PianoStrip piano;
    juce::TextButton clearButton, saveTakeButton, stemsButton;
};

// --- 2 · ARTWORK LAB ----------------------------------------------------------------------------
// Real and local: a cover drawn on this machine from the project's title, artist and genre —
// core/ArtworkLab.h's deterministic layout (same title + seed = same cover; "New variation" is a
// new seed). The painter below renders the spec at any size; the export writes a real PNG at
// CoverSpec::sizePx into dataFolder/artwork. No image service, no network: nothing leaves the
// machine, and there is no cloud boundary in this room at all.

void drawCoverArt (juce::Graphics& g, juce::Rectangle<int> area, const artworklab::CoverSpec& spec)
{
    using namespace theme;
    const auto palette = artworklab::paletteFor (spec.genreIndex);
    const auto size = (float) juce::jmin (area.getWidth(), area.getHeight());
    const auto origin = juce::Point<float> ((float) area.getX(), (float) area.getY());
    const auto role = [&palette] (int which) {
        return juce::Colour (which == 2 ? palette.second : palette.accent);
    };

    g.setColour (juce::Colour (palette.background));
    g.fillRect (area);

    for (const auto& shape : artworklab::layout (spec))
    {
        const auto rect = juce::Rectangle<float> (origin.x + shape.x * size, origin.y + shape.y * size,
                                                  shape.w * size, shape.h * size);
        const auto colourToUse = role (shape.colourRole).withAlpha (shape.alpha);
        if (shape.kind == 0) // ring
        {
            g.setColour (colourToUse);
            g.drawEllipse (rect, juce::jmax (1.5f, size * 0.007f));
        }
        else if (shape.kind == 1) // beam: a light bar leaning ~20°
        {
            g.saveState();
            g.addTransform (juce::AffineTransform::rotation (0.35f, rect.getCentreX(), rect.getCentreY()));
            g.setColour (colourToUse);
            g.fillRect (rect);
            g.restoreState();
        }
        else if (shape.kind == 2) // bar
        {
            g.setColour (colourToUse);
            g.fillRect (rect);
        }
        else // horizon: a soft band of light at the base
        {
            juce::ColourGradient gradient (colourToUse, rect.getX(), rect.getY(),
                                           role (shape.colourRole).withAlpha (0.0f), rect.getX(), rect.getBottom(), false);
            g.setGradientFill (gradient);
            g.fillRect (rect);
        }
    }

    // the words, over the art, clear of the bars at the base
    g.setColour (juce::Colour (palette.text));
    g.setFont (font (size * 0.072f, true));
    g.drawText (juce::String (spec.title), (int) (origin.x + size * 0.08f), (int) (origin.y + size * 0.58f),
                (int) (size * 0.84f), (int) (size * 0.10f), juce::Justification::centredLeft, false);
    g.setColour (role (1));
    g.setFont (font (size * 0.038f, true));
    g.drawText (juce::String (spec.artist), (int) (origin.x + size * 0.08f), (int) (origin.y + size * 0.68f),
                (int) (size * 0.84f), (int) (size * 0.06f), juce::Justification::centredLeft, false);
}

class CoverCanvas final : public juce::Component
{
public:
    artworklab::CoverSpec spec;

    void paint (juce::Graphics& g) override
    {
        const auto side = juce::jmin (getWidth(), getHeight());
        drawCoverArt (g, { (getWidth() - side) / 2, (getHeight() - side) / 2, side, side }, spec);
    }
};

class ArtworkRoom final : public RoomBase
{
public:
    explicit ArtworkRoom (Host hostIn) : RoomBase (hostIn, tr ("ARTWORK LAB"))
    {
        canvas.spec.title = (host.projectTitle != nullptr ? host.projectTitle() : juce::String()).toStdString();
        canvas.spec.artist = (host.artistName != nullptr ? host.artistName() : juce::String()).toStdString();
        if (canvas.spec.title.empty() || canvas.spec.title == "Untitled") // a fresh project: the Lab still opens on a real cover
            canvas.spec.title = "Neon Skyline";
        if (canvas.spec.artist.empty())
            canvas.spec.artist = "SoundMentor";

        styleLabel (titleLabel, theme::type::small, true, theme::colour::accent);
        titleLabel.setText (tr ("TITLE"), juce::dontSendNotification);
        addAndMakeVisible (titleLabel);
        titleEditor.setMultiLine (false);
        titleEditor.setText (juce::String (canvas.spec.title));
        titleEditor.onTextChange = [this]
        {
            canvas.spec.title = titleEditor.getText().toStdString();
            canvas.repaint();
        };
        styleEditor (titleEditor);
        addAndMakeVisible (titleEditor);

        styleLabel (artistLabel, theme::type::small, true, theme::colour::accent);
        artistLabel.setText (tr ("ARTIST"), juce::dontSendNotification);
        addAndMakeVisible (artistLabel);
        artistEditor.setMultiLine (false);
        artistEditor.setText (juce::String (canvas.spec.artist));
        artistEditor.onTextChange = [this]
        {
            canvas.spec.artist = artistEditor.getText().toStdString();
            canvas.repaint();
        };
        styleEditor (artistEditor);
        addAndMakeVisible (artistEditor);

        styleLabel (genreLabel, theme::type::small, true, theme::colour::accent);
        genreLabel.setText (tr ("GENRE"), juce::dontSendNotification);
        addAndMakeVisible (genreLabel);
        const auto& genreTable = mentortemplates::genres();
        for (int i = 0; i < (int) genreTable.size(); ++i)
            genreBox.addItem (juce::String (genreTable[(std::size_t) i].name), i + 1);
        genreBox.setSelectedId (canvas.spec.genreIndex + 1, juce::dontSendNotification);
        genreBox.onChange = [this]
        {
            canvas.spec.genreIndex = genreBox.getSelectedId() - 1;
            canvas.repaint();
        };
        styleCombo (genreBox);
        addAndMakeVisible (genreBox);

        variationButton.setButtonText (tr ("New variation"));
        variationButton.onClick = [this]
        {
            ++canvas.spec.seed;
            seedLabel.setText (tr ("Variation") + " " + juce::String ((int) canvas.spec.seed), juce::dontSendNotification);
            canvas.repaint();
        };
        addAndMakeVisible (variationButton);
        styleLabel (seedLabel, theme::type::small, false, theme::colour::textSecondary);
        seedLabel.setText (tr ("Variation") + " 1", juce::dontSendNotification);
        addAndMakeVisible (seedLabel);

        exportButton.setButtonText (tr ("Export PNG"));
        exportButton.onClick = [this] { exportPng(); };
        addAndMakeVisible (exportButton);
        styleLabel (savedLabel, theme::type::small, false, theme::colour::textSecondary);
        savedLabel.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (savedLabel);

        addAndMakeVisible (canvas);
    }

protected:
    void layoutBody (juce::Rectangle<int> area) override
    {
        auto controls = area.removeFromLeft (300);
        area.removeFromLeft (24);
        canvas.setBounds (area);

        titleLabel.setBounds (controls.removeFromTop (18));
        controls.removeFromTop (4);
        titleEditor.setBounds (controls.removeFromTop (32));
        controls.removeFromTop (12);
        artistLabel.setBounds (controls.removeFromTop (18));
        controls.removeFromTop (4);
        artistEditor.setBounds (controls.removeFromTop (32));
        controls.removeFromTop (12);
        genreLabel.setBounds (controls.removeFromTop (18));
        controls.removeFromTop (4);
        genreBox.setBounds (controls.removeFromTop (32));
        controls.removeFromTop (16);
        auto variationRow = controls.removeFromTop (34);
        seedLabel.setBounds (variationRow.removeFromRight (110));
        variationRow.removeFromRight (8);
        variationButton.setBounds (variationRow);
        controls.removeFromTop (16);
        exportButton.setBounds (controls.removeFromTop (36));
        controls.removeFromTop (10);
        savedLabel.setBounds (controls);
    }

private:
    void exportPng()
    {
        juce::Image image (juce::Image::RGB, canvas.spec.sizePx, canvas.spec.sizePx, true);
        {
            juce::Graphics g (image);
            drawCoverArt (g, image.getBounds(), canvas.spec);
        }
        auto name = juce::String (canvas.spec.title).trim().removeCharacters ("/\\:*?\"<>|");
        if (name.isEmpty())
            name = "cover";
        const auto file = dataFile ("artwork").getChildFile (name + ".png");
        savedLabel.setText (writePng (file, image)
                                ? tr ("Saved:") + " " + file.getFullPathName()
                                : tr ("The PNG could not be written."),
                            juce::dontSendNotification);
    }

    juce::Label titleLabel, artistLabel, genreLabel, seedLabel, savedLabel;
    juce::TextEditor titleEditor, artistEditor;
    juce::ComboBox genreBox;
    juce::TextButton variationButton, exportButton;
    CoverCanvas canvas;
};

// --- 3 · BRANDING BOOTH -------------------------------------------------------------------------
// Real and local: the artist's kit (name, tagline, mark, palette — core/BrandingBooth.h), kept in
// branding-kit.txt. The mark is drawn by hand from the choice (orb, diamond, wave, initials) and
// exported as it must always be: TRANSPARENT PNGs, floating, at 1024/512/256/128, plus the brand
// sheet as text (the house logo law). The preview stands over a dark checkerboard so the
// transparency is visible, never implied. No cloud boundary in this room.

void drawMark (juce::Graphics& g, juce::Rectangle<float> area, const brandingbooth::Kit& kit)
{
    using namespace theme;
    const auto* palette = kit.palette();
    const auto accent = juce::Colour (palette->accent);
    const auto centre = area.getCentre();
    const auto side = juce::jmin (area.getWidth(), area.getHeight());
    const auto markId = kit.markId;

    if (markId == "diamond")
    {
        juce::Path gem;
        gem.startNewSubPath (centre.x, area.getY());
        gem.lineTo (area.getRight(), centre.y);
        gem.lineTo (centre.x, area.getBottom());
        gem.lineTo (area.getX(), centre.y);
        gem.closeSubPath();
        g.setColour (accent.withAlpha (0.22f));
        g.fillPath (gem);
        g.setColour (accent);
        g.strokePath (gem, juce::PathStrokeType (juce::jmax (2.0f, side * 0.012f)));
        juce::Path facets;
        facets.startNewSubPath (area.getX(), centre.y);
        facets.lineTo (area.getRight(), centre.y);
        facets.startNewSubPath (centre.x, area.getY());
        facets.lineTo (centre.x, area.getBottom());
        facets.startNewSubPath (centre.x, area.getY());
        facets.lineTo (area.getX(), centre.y);
        facets.startNewSubPath (centre.x, area.getY());
        facets.lineTo (area.getRight(), centre.y);
        facets.startNewSubPath (area.getX(), centre.y);
        facets.lineTo (centre.x, area.getBottom());
        facets.startNewSubPath (area.getRight(), centre.y);
        facets.lineTo (centre.x, area.getBottom());
        g.setColour (accent.withAlpha (0.55f));
        g.strokePath (facets, juce::PathStrokeType (juce::jmax (1.2f, side * 0.007f)));
    }
    else if (markId == "wave")
    {
        juce::Path wave;
        const int steps = 72;
        for (int i = 0; i <= steps; ++i)
        {
            const auto t = i / (float) steps;
            const auto x = area.getX() + t * area.getWidth();
            const auto y = centre.y + (float) std::sin (t * juce::MathConstants<float>::twoPi * 2.0f) * area.getHeight() * 0.26f;
            if (i == 0)
                wave.startNewSubPath (x, y);
            else
                wave.lineTo (x, y);
        }
        g.setColour (accent);
        g.strokePath (wave, juce::PathStrokeType (juce::jmax (3.0f, side * 0.055f),
                                                  juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    else if (markId == "initials")
    {
        auto letters = juce::String (kit.artistName).trim().substring (0, 2).toUpperCase();
        if (letters.isEmpty())
            letters = "?";
        g.setFont (font (side * 0.52f, true));
        const auto rect = area.toNearestInt();
        g.setColour (accent); // the lime shadow the letters stand on
        g.drawText (letters, rect.translated (juce::roundToInt (side * 0.016f), juce::roundToInt (side * 0.02f)),
                    juce::Justification::centred, false);
        g.setColour (juce::Colour (0xffe8ecf2)); // chrome
        g.drawText (letters, rect, juce::Justification::centred, false);
    }
    else // the orb: a living sphere of light, the Mentor's own shape
    {
        const auto sphere = juce::Rectangle<float> (centre.x - side * 0.5f, centre.y - side * 0.5f, side, side);
        juce::ColourGradient body (juce::Colours::white.withAlpha (0.85f), centre.x - side * 0.18f, centre.y - side * 0.20f,
                                   accent, centre.x + side * 0.5f, centre.y + side * 0.5f, true);
        body.addColour (0.45, accent.withAlpha (0.9f));
        g.setGradientFill (body);
        g.fillEllipse (sphere);
        g.setColour (juce::Colours::white.withAlpha (0.55f));
        g.fillEllipse (centre.x - side * 0.30f, centre.y - side * 0.36f, side * 0.20f, side * 0.13f);
        g.setColour (accent);
        g.drawEllipse (sphere, juce::jmax (1.6f, side * 0.010f));
    }
}

// The mark's preview: always over a dark checkerboard — transparency you can see.
class MarkPreview final : public juce::Component
{
public:
    brandingbooth::Kit kit;

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds();
        const int cell = 14;
        for (int y = 0; y * cell < bounds.getHeight(); ++y)
            for (int x = 0; x * cell < bounds.getWidth(); ++x)
            {
                g.setColour ((x + y) % 2 == 0 ? juce::Colour (0xff2a2a2e) : juce::Colour (0xff1b1b1f));
                g.fillRect (x * cell, y * cell, cell, cell);
            }
        drawMark (g, bounds.toFloat().reduced (bounds.getWidth() * 0.16f, bounds.getHeight() * 0.16f), kit);
    }
};

class BrandingRoom final : public RoomBase
{
public:
    explicit BrandingRoom (Host hostIn) : RoomBase (hostIn, tr ("BRANDING BOOTH"))
    {
        kit = brandingbooth::Kit::parse (readTextFile (dataFile ("branding-kit.txt")).toStdString());
        if (kit.artistName.empty() && host.artistName != nullptr)
            kit.artistName = host.artistName().toStdString();

        styleLabel (artistLabel, theme::type::small, true, theme::colour::accent);
        artistLabel.setText (tr ("ARTIST"), juce::dontSendNotification);
        addAndMakeVisible (artistLabel);
        artistEditor.setMultiLine (false);
        artistEditor.setText (juce::String (kit.artistName));
        artistEditor.onTextChange = [this]
        {
            kit.artistName = artistEditor.getText().toStdString();
            saveKit();
            preview.kit = kit;
            preview.repaint();
        };
        styleEditor (artistEditor);
        addAndMakeVisible (artistEditor);

        styleLabel (taglineLabel, theme::type::small, true, theme::colour::accent);
        taglineLabel.setText (tr ("TAGLINE"), juce::dontSendNotification);
        addAndMakeVisible (taglineLabel);
        taglineEditor.setMultiLine (false);
        taglineEditor.setText (juce::String (kit.tagline));
        taglineEditor.onTextChange = [this]
        {
            kit.tagline = taglineEditor.getText().toStdString();
            saveKit();
        };
        styleEditor (taglineEditor);
        addAndMakeVisible (taglineEditor);

        styleLabel (markLabel, theme::type::small, true, theme::colour::accent);
        markLabel.setText (tr ("THE MARK"), juce::dontSendNotification);
        addAndMakeVisible (markLabel);
        for (const auto& mark : brandingbooth::marks())
            markStrip.cards.push_back ({ juce::String (mark.id == std::string ("orb") ? "Orb"
                                                 : mark.id == std::string ("diamond") ? "Diamond"
                                                 : mark.id == std::string ("wave") ? "Wave" : "Initials"),
                                         juce::String (mark.name) });
        markStrip.columns = 4;
        markStrip.selected = indexOfMark (kit.markId);
        markStrip.onSelect = [this] (int i)
        {
            kit.markId = brandingbooth::marks()[(std::size_t) i].id;
            saveKit();
            preview.kit = kit;
            preview.repaint();
        };
        addAndMakeVisible (markStrip);

        styleLabel (paletteLabel, theme::type::small, true, theme::colour::accent);
        paletteLabel.setText (tr ("THE PALETTE"), juce::dontSendNotification);
        addAndMakeVisible (paletteLabel);
        for (const auto& palette : brandingbooth::palettes())
            paletteStrip.cards.push_back ({ juce::String (palette.name), juce::String (palette.id) });
        paletteStrip.columns = 5;
        paletteStrip.selected = indexOfPalette (kit.paletteId);
        paletteStrip.onSelect = [this] (int i)
        {
            kit.paletteId = brandingbooth::palettes()[(std::size_t) i].id;
            saveKit();
            preview.kit = kit;
            preview.repaint();
        };
        addAndMakeVisible (paletteStrip);

        preview.kit = kit;
        addAndMakeVisible (preview);
        styleLabel (previewLabel, theme::type::caption, false, theme::colour::textDisabled);
        previewLabel.setText (tr ("Transparent — the checkerboard is not part of the logo."), juce::dontSendNotification);
        addAndMakeVisible (previewLabel);

        exportButton.setButtonText (tr ("Export logo kit"));
        exportButton.onClick = [this] { exportKit(); };
        addAndMakeVisible (exportButton);
        styleLabel (statusLabel, theme::type::small, false, theme::colour::textSecondary);
        statusLabel.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (statusLabel);
    }

protected:
    void layoutBody (juce::Rectangle<int> area) override
    {
        auto right = area.removeFromRight (juce::jmin (340, area.getWidth() / 2));
        area.removeFromRight (24);
        auto left = area;

        artistLabel.setBounds (left.removeFromTop (18));
        left.removeFromTop (4);
        artistEditor.setBounds (left.removeFromTop (32));
        left.removeFromTop (12);
        taglineLabel.setBounds (left.removeFromTop (18));
        left.removeFromTop (4);
        taglineEditor.setBounds (left.removeFromTop (32));
        left.removeFromTop (16);
        markLabel.setBounds (left.removeFromTop (18));
        left.removeFromTop (4);
        markStrip.setBounds (left.removeFromTop (64));
        left.removeFromTop (14);
        paletteLabel.setBounds (left.removeFromTop (18));
        left.removeFromTop (4);
        paletteStrip.setBounds (left.removeFromTop (64));
        left.removeFromTop (18);
        exportButton.setBounds (left.removeFromTop (36));
        left.removeFromTop (10);
        statusLabel.setBounds (left);

        preview.setBounds (right.removeFromTop (juce::jmin (right.getWidth(), 340)));
        right.removeFromTop (6);
        previewLabel.setBounds (right.removeFromTop (16));
    }

private:
    static int indexOfMark (const std::string& id)
    {
        const auto& table = brandingbooth::marks();
        for (int i = 0; i < (int) table.size(); ++i)
            if (id == table[(std::size_t) i].id)
                return i;
        return 0;
    }

    static int indexOfPalette (const std::string& id)
    {
        const auto& table = brandingbooth::palettes();
        for (int i = 0; i < (int) table.size(); ++i)
            if (id == table[(std::size_t) i].id)
                return i;
        return 0;
    }

    void saveKit()
    {
        writeTextFile (dataFile ("branding-kit.txt"), juce::String (kit.serialize()));
    }

    void exportKit()
    {
        const auto folder = dataFile ("branding");
        folder.createDirectory();
        juce::String written;
        for (const auto size : brandingbooth::Kit::exportSizes())
        {
            juce::Image image (juce::Image::ARGB, size, size, true); // transparent: the logo law
            {
                juce::Graphics g (image);
                drawMark (g, juce::Rectangle<float> (size * 0.06f, size * 0.06f, size * 0.88f, size * 0.88f), kit);
            }
            const auto file = folder.getChildFile ("logo-" + juce::String (size) + ".png");
            if (writePng (file, image))
                written += (written.isEmpty() ? "" : ", ") + file.getFileName();
        }
        writeTextFile (folder.getChildFile ("brand-sheet.txt"), juce::String (kit.brandSheet()));
        statusLabel.setText (written.isEmpty()
                                 ? tr ("The logo kit could not be written.")
                                 : tr ("Exported to") + " " + folder.getFullPathName() + ": " + written + ", brand-sheet.txt",
                             juce::dontSendNotification);
    }

    brandingbooth::Kit kit;
    juce::Label artistLabel, taglineLabel, markLabel, paletteLabel, previewLabel, statusLabel;
    juce::TextEditor artistEditor, taglineEditor;
    CardStrip markStrip, paletteStrip;
    MarkPreview preview;
    juce::TextButton exportButton;
};

// --- 4 · PHOTOSHOOT -----------------------------------------------------------------------------
// Real and local: the artist's own photo, a grade from core/PhotoshootRoom.h applied pixel by
// pixel on this machine (brightness, contrast around mid-grey, saturation against the grey,
// warmth on red/blue, vignette by corner distance, deterministic grain), previewed on a reduced
// copy and exported at full size into dataFolder/photoshoot with the grade in the file name. The
// photo never leaves the machine. (The generated multi-angle press shoot of the promo films is a
// cloud-side craft; this room never pretends to be it.)

juce::Image applyGrade (const juce::Image& source, const photoshoot::Grade& grade)
{
    auto image = source.convertedToFormat (juce::Image::ARGB);
    juce::Image::BitmapData data (image, juce::Image::BitmapData::readWrite);
    const auto width = data.width, height = data.height;
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            const auto pixel = data.getPixelColour (x, y);
            float r = pixel.getFloatRed(), gr = pixel.getFloatGreen(), b = pixel.getFloatBlue();

            r = (r - 0.5f) * grade.contrast + 0.5f + grade.brightness;
            gr = (gr - 0.5f) * grade.contrast + 0.5f + grade.brightness;
            b = (b - 0.5f) * grade.contrast + 0.5f + grade.brightness;

            const auto grey = 0.299f * r + 0.587f * gr + 0.114f * b;
            r = grey + (r - grey) * grade.saturation;
            gr = grey + (gr - grey) * grade.saturation;
            b = grey + (b - grey) * grade.saturation;

            r += grade.warmth * 0.10f;
            b -= grade.warmth * 0.10f;

            if (grade.vignette > 0.0f)
            {
                const auto dx = width > 1 ? (x / (float) (width - 1)) * 2.0f - 1.0f : 0.0f;
                const auto dy = height > 1 ? (y / (float) (height - 1)) * 2.0f - 1.0f : 0.0f;
                const auto distance = juce::jmin (1.0f, std::sqrt (dx * dx + dy * dy) / 1.4142f);
                const auto factor = 1.0f - grade.vignette * 0.75f * distance * distance;
                r *= factor;
                gr *= factor;
                b *= factor;
            }

            if (grade.grain > 0.0f)
            {
                // deterministic hash of (x, y): the same photo grades the same way every time
                auto hash = (std::uint32_t) (x * 374761393 + y * 668265263);
                hash = (hash ^ (hash >> 13)) * 1274126177u;
                const auto noise = ((hash >> 8) & 0xffff) / 65535.0f - 0.5f;
                const auto amount = noise * grade.grain * 0.35f;
                r += amount;
                gr += amount;
                b += amount;
            }

            data.setPixelColour (x, y, juce::Colour::fromFloatRGBA (juce::jlimit (0.0f, 1.0f, r),
                                                                    juce::jlimit (0.0f, 1.0f, gr),
                                                                    juce::jlimit (0.0f, 1.0f, b),
                                                                    pixel.getFloatAlpha()));
        }
    }
    return image;
}

class PhotoshootRoom final : public RoomBase
{
public:
    explicit PhotoshootRoom (Host hostIn) : RoomBase (hostIn, tr ("PHOTOSHOOT"))
    {
        chooseButton.setButtonText (tr ("Choose photo..."));
        chooseButton.onClick = [this] { choosePhoto(); };
        addAndMakeVisible (chooseButton);
        styleLabel (fileLabel, theme::type::small, false, theme::colour::textSecondary);
        fileLabel.setText (tr ("No photo chosen yet — pick one and the grades are yours to try."),
                           juce::dontSendNotification);
        addAndMakeVisible (fileLabel);

        styleLabel (gradeLabel, theme::type::small, true, theme::colour::accent);
        gradeLabel.setText (tr ("THE GRADE"), juce::dontSendNotification);
        addAndMakeVisible (gradeLabel);
        for (const auto& grade : photoshoot::grades())
            gradeStrip.cards.push_back ({ juce::String (grade.name), juce::String (grade.line) });
        gradeStrip.columns = 3;
        gradeStrip.selected = 0;
        gradeStrip.onSelect = [this] (int) { refreshPreview(); };
        addAndMakeVisible (gradeStrip);

        exportButton.setButtonText (tr ("Export"));
        exportButton.onClick = [this] { exportPhoto(); };
        exportButton.setVisible (false); // no photo, no export: no dead buttons
        addAndMakeVisible (exportButton);
        styleLabel (statusLabel, theme::type::small, false, theme::colour::textSecondary);
        statusLabel.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (statusLabel);

        addAndMakeVisible (preview);
    }

protected:
    void layoutBody (juce::Rectangle<int> area) override
    {
        auto left = area.removeFromLeft (360);
        area.removeFromLeft (24);
        preview.setBounds (area);

        chooseButton.setBounds (left.removeFromTop (34));
        left.removeFromTop (8);
        fileLabel.setBounds (left.removeFromTop (18));
        left.removeFromTop (16);
        gradeLabel.setBounds (left.removeFromTop (18));
        left.removeFromTop (4);
        gradeStrip.setBounds (left.removeFromTop (124));
        left.removeFromTop (16);
        exportButton.setBounds (left.removeFromTop (36));
        left.removeFromTop (10);
        statusLabel.setBounds (left);
    }

private:
    const photoshoot::Grade& currentGrade() const
    {
        return photoshoot::grades()[(std::size_t) juce::jlimit (0, (int) photoshoot::grades().size() - 1,
                                                                 gradeStrip.selected)];
    }

    void choosePhoto()
    {
        chooser = ui::makeFileChooser (tr ("Choose a photo..."), juce::File(),
                                       "*.jpg;*.jpeg;*.png;*.bmp;*.gif;*.webp");
        const auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
        ui::launchChooser (chooser, flags, [safe = juce::Component::SafePointer<PhotoshootRoom> (this)] (const juce::FileChooser& fc)
        {
            if (safe == nullptr)
                return;
            const auto file = fc.getResult();
            if (file.existsAsFile())
                safe->setPhoto (file);
        });
    }

    void setPhoto (const juce::File& file)
    {
        auto image = juce::ImageFileFormat::loadFrom (file);
        if (! image.isValid())
        {
            statusLabel.setText (tr ("That file could not be read as a photo."), juce::dontSendNotification);
            return;
        }
        sourceFile = file;
        sourceImage = image;
        fileLabel.setText (file.getFileName(), juce::dontSendNotification);
        exportButton.setVisible (true);
        refreshPreview();
    }

    void refreshPreview()
    {
        if (! sourceImage.isValid())
            return;
        // the preview grades a reduced copy (max 520 px on a side); the export grades the original
        const auto scale = juce::jmin (1.0f, 520.0f / (float) juce::jmax (sourceImage.getWidth(), sourceImage.getHeight()));
        auto reduced = scale < 1.0f ? sourceImage.rescaled (juce::roundToInt (sourceImage.getWidth() * scale),
                                                            juce::roundToInt (sourceImage.getHeight() * scale),
                                                            juce::Graphics::highResamplingQuality)
                                    : sourceImage;
        preview.image = applyGrade (reduced, currentGrade());
        preview.repaint();
    }

    void exportPhoto()
    {
        if (! sourceImage.isValid())
            return;
        const auto graded = applyGrade (sourceImage, currentGrade());
        const auto file = dataFile ("photoshoot")
                              .getChildFile (juce::String (photoshoot::exportName (sourceFile.getFullPathName().toStdString(),
                                                                                   currentGrade().id)));
        statusLabel.setText (writePng (file, graded) ? tr ("Saved:") + " " + file.getFullPathName()
                                                     : tr ("The photo could not be written."),
                             juce::dontSendNotification);
    }

    juce::File sourceFile;
    juce::Image sourceImage;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::TextButton chooseButton, exportButton;
    juce::Label fileLabel, gradeLabel, statusLabel;
    CardStrip gradeStrip;
    ImageView preview;
};

// First-run starter for the vault: a short demo loop rendered procedurally right here (no
// samples, no files shipped) — a 132 BPM A-minor arp over a soft four-on-the-floor kick, four
// bars of 44.1 kHz stereo PCM written as a plain WAV. False when the file could not be written.
bool writeDemoLoopWav (const juce::File& target)
{
    constexpr double sampleRate = 44100.0, bpm = 132.0;
    const int beats = 16;
    const int total = (int) (beats * 60.0 / bpm * sampleRate);
    std::vector<float> left ((std::size_t) total, 0.0f), right ((std::size_t) total, 0.0f);
    auto addTone = [&] (std::vector<float>& buf, double freq, double start, double dur, double gain, double decay)
    {
        const int s0 = (int) (start * sampleRate), n = (int) (dur * sampleRate);
        for (int i = 0; i < n && s0 + i < total; ++i)
        {
            const double t = i / sampleRate;
            const double env = std::exp (-decay * t);
            buf[(std::size_t) (s0 + i)] += (float) (gain * env * (std::sin (2.0 * juce::MathConstants<double>::pi * freq * t)
                                                                  + 0.3 * std::sin (4.0 * juce::MathConstants<double>::pi * freq * t)));
        }
    };
    const double arpNotes[] = { 220.0, 261.63, 329.63, 440.0, 329.63, 261.63 }; // A3 C4 E4 A4 E4 C4
    const double step = 60.0 / bpm / 2.0;                                          // eighth notes
    for (int i = 0; i < beats * 2; ++i)
    {
        addTone (left, arpNotes[i % 6], i * step, step * 1.8, 0.20, 6.0);
        addTone (right, arpNotes[i % 6], i * step, step * 1.8, 0.20, 6.0);
    }
    for (int b = 0; b < beats; ++b) // the kick: a sine dropping 120 -> 45 Hz under a fast decay
    {
        const int s0 = (int) (b * 60.0 / bpm * sampleRate), n = (int) (0.24 * sampleRate);
        for (int i = 0; i < n && s0 + i < total; ++i)
        {
            const double t = i / sampleRate;
            const double phase = 2.0 * juce::MathConstants<double>::pi * (45.0 * t + 75.0 * (1.0 - std::exp (-40.0 * t)) / 40.0);
            const float v = (float) (0.5 * std::exp (-9.0 * t) * std::sin (phase));
            left[(std::size_t) (s0 + i)] += v;
            right[(std::size_t) (s0 + i)] += v;
        }
    }
    juce::FileOutputStream out (target);
    if (! out.openedOk())
        return false;
    out.setPosition (0);
    out.truncate();
    auto writeTag = [&out] (const char* tag) { out.write (tag, 4); };
    auto writeU32 = [&out] (juce::uint32 v) { out.write (&v, 4); }; // WAV is little-endian; the hosts this ships on are too
    auto writeU16 = [&out] (juce::uint16 v) { out.write (&v, 2); };
    const juce::uint32 dataBytes = (juce::uint32) total * 4;
    writeTag ("RIFF"); writeU32 (36 + dataBytes); writeTag ("WAVE");
    writeTag ("fmt "); writeU32 (16); writeU16 (1); writeU16 (2);
    writeU32 (44100); writeU32 (44100 * 4); writeU16 (4); writeU16 (16);
    writeTag ("data"); writeU32 (dataBytes);
    for (int i = 0; i < total; ++i)
        for (float s : { left[(std::size_t) i], right[(std::size_t) i] })
        {
            const auto v = (juce::int16) juce::jlimit (-32767, 32767, (int) (s * 32767.0f));
            out.write (&v, 2);
        }
    out.flush();
    return target.existsAsFile() && target.getSize() == (juce::int64) dataBytes + 44;
}

// --- 5 · UNRELEASED WEAPONS ---------------------------------------------------------------------
// Real and local: custody of the unreleased tracks in a folder on this machine
// (core/WeaponsVault.h) — tracks are copied in, listed, protected (read-only file + size and hash
// in the manifest), verified, removed, and handed to the Studio to open. HONEST NOTE, shown in the
// room too: the hash is an integrity check against accidents and tampering hands, NOT a
// cryptographic signature. No network, no account — the vault keeps working with no subscription.

class WeaponsRoom final : public RoomBase
{
public:
    explicit WeaponsRoom (Host hostIn)
        : RoomBase (hostIn, tr ("UNRELEASED WEAPONS")),
          vault (std::filesystem::path (hostIn.dataFolder.getChildFile ("weapons").getFullPathName().toStdString()))
    {
        if (! hostIn.dataFolder.getChildFile ("weapons").exists())
        {
            // First run: the vault opens holding one protected demo weapon, rendered on the spot.
            const auto temp = hostIn.dataFolder.getChildFile ("neon-skyline-demo.wav");
            hostIn.dataFolder.createDirectory();
            if (writeDemoLoopWav (temp))
            {
                const auto name = vault.addTrack (std::filesystem::path (temp.getFullPathName().toStdString()));
                if (! name.empty())
                    vault.setProtected (name, true);
                temp.deleteFile();
            }
        }
        addButton.setButtonText (tr ("Add track..."));
        addButton.onClick = [this] { addTrack(); };
        addAndMakeVisible (addButton);
        verifyButton.setButtonText (tr ("Verify vault"));
        verifyButton.onClick = [this] { verifyVault(); };
        addAndMakeVisible (verifyButton);

        styleLabel (noteLabel, theme::type::caption, false, theme::colour::textDisabled);
        noteLabel.setText (tr ("Protection records each track's size and an integrity hash in the vault's manifest — an integrity check, not a cryptographic signature."),
                           juce::dontSendNotification);
        noteLabel.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (noteLabel);

        styleLabel (statusLabel, theme::type::small, false, theme::colour::textSecondary);
        statusLabel.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (statusLabel);
        addAndMakeVisible (trackList);

        refreshList();
    }

protected:
    void layoutBody (juce::Rectangle<int> area) override
    {
        auto buttons = area.removeFromTop (34);
        verifyButton.setBounds (buttons.removeFromRight (150));
        buttons.removeFromRight (8);
        addButton.setBounds (buttons.removeFromLeft (150));
        area.removeFromTop (8);
        noteLabel.setBounds (area.removeFromTop (28));
        area.removeFromTop (4);
        statusLabel.setBounds (area.removeFromTop (20));
        area.removeFromTop (8);
        trackList.setBounds (area);
    }

private:
    void refreshList()
    {
        trackList.clearRows();
        for (const auto& track : vault.list())
        {
            auto row = std::make_unique<TextRow>();
            row->title = juce::String (track.fileName);
            row->sub = track.protectedTrack ? tr ("Protected — in the manifest") : tr ("In the vault");
            const auto name = track.fileName;
            const bool isProtected = track.protectedTrack;
            row->addButton (isProtected ? tr ("Unprotect") : tr ("Protect"), [this, name, isProtected]
            {
                vault.setProtected (name, ! isProtected);
                refreshList();
            });
            row->addButton (tr ("Remove"), [this, name]
            {
                if (vault.removeTrack (name))
                    statusLabel.setText (tr ("Removed from the vault."), juce::dontSendNotification);
                else
                    statusLabel.setText (tr ("That track could not be removed — a protected track must be unprotected first."),
                                         juce::dontSendNotification);
                refreshList();
            });
            row->addButton (tr ("Open in Studio"), [this, name]
            {
                if (host.importAudioToStudio != nullptr)
                    host.importAudioToStudio (juce::String (vault.filePath (name).string()));
            });
            trackList.addRow (std::move (row), 110);
        }
    }

    void addTrack()
    {
        chooser = ui::makeFileChooser (tr ("Add a track to the vault..."), juce::File(),
                                       "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg;*.m4a");
        const auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
        ui::launchChooser (chooser, flags, [safe = juce::Component::SafePointer<WeaponsRoom> (this)] (const juce::FileChooser& fc)
        {
            if (safe == nullptr)
                return;
            const auto file = fc.getResult();
            if (! file.existsAsFile())
                return;
            const auto added = safe->vault.addTrack (std::filesystem::path (file.getFullPathName().toStdString()));
            safe->statusLabel.setText (added.empty() ? tr ("That track could not be copied into the vault.")
                                                     : tr ("In the vault:") + " " + juce::String (added),
                                       juce::dontSendNotification);
            safe->refreshList();
        });
    }

    void verifyVault()
    {
        const auto broken = vault.verify();
        if (broken.empty())
        {
            statusLabel.setColour (juce::Label::textColourId, theme::colour::ledOn);
            statusLabel.setText (tr ("All protected weapons intact"), juce::dontSendNotification);
        }
        else
        {
            statusLabel.setColour (juce::Label::textColourId, theme::colour::warning);
            juce::String names;
            for (const auto& name : broken)
                names += (names.isEmpty() ? "" : ", ") + juce::String (name);
            statusLabel.setText (tr ("Changed or missing since protection:") + " " + names, juce::dontSendNotification);
        }
    }

    weaponsvault::Vault vault;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TextButton addButton, verifyButton;
    juce::Label noteLabel, statusLabel;
    ListView trackList;
};

// --- 6 · THE FILTER -----------------------------------------------------------------------------
// The local half is real: the project's own numbers (from the host) scored against LOCAL STYLE
// PROFILES (core/FilterMatch.h), every score with its reasons in words. CLOUD BOUNDARY, stated in
// the room's header: the live matching against real labels is the SoundMentor cloud's layer and is
// not connected in this build — the profiles below are style profiles, never real labels, and no
// result exists until the producer presses the button.

class FitRow final : public juce::Component
{
public:
    const filtermatch::Profile* profile = nullptr;
    int score = 0;
    std::vector<std::string> reasons;

    static int heightFor (const filtermatch::Fit& fit)
    {
        return 52 + (int) fit.reasons.size() * 15 + 8;
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto bounds = getLocalBounds().toFloat();
        g.setColour (colour::bg2);
        g.fillRoundedRectangle (bounds, 8.0f);
        g.setColour (colour::borderStrong);
        g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);

        auto text = getLocalBounds().reduced (12, 8);
        auto head = text.removeFromTop (18);
        g.setFont (font (type::small, true));
        g.setColour (colour::textPrimary);
        g.drawText (profile != nullptr ? juce::String (profile->name) : juce::String(),
                    head.removeFromLeft (head.getWidth() - 60), juce::Justification::centredLeft, true);
        g.setFont (font (type::title, true));
        g.setColour (colour::accent);
        g.drawText (juce::String (score) + "%", head, juce::Justification::centredRight, false);
        g.setFont (font (type::caption));
        g.setColour (colour::textSecondary);
        g.drawText (profile != nullptr ? juce::String (profile->style) : juce::String(),
                    text.removeFromTop (14), juce::Justification::centredLeft, true);
        text.removeFromTop (4);

        // the score bar: the fill's width is the score itself
        const auto bar = text.removeFromTop (8).toFloat();
        g.setColour (colour::bg6);
        g.fillRoundedRectangle (bar, 4.0f);
        g.setColour (colour::accent);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * score / 100.0f), 4.0f);
        text.removeFromTop (5);

        g.setFont (font (type::caption));
        g.setColour (colour::textSecondary);
        for (const auto& reason : reasons)
            g.drawText (juce::String (reason), text.removeFromTop (15), juce::Justification::centredLeft, true);
    }
};

class FilterRoom final : public RoomBase
{
public:
    explicit FilterRoom (Host hostIn) : RoomBase (hostIn, tr ("THE FILTER"))
    {
        styleLabel (honestLabel, theme::type::small, false, theme::colour::textSecondary);
        honestLabel.setText (tr ("Local style profiles — the live matching against real labels is the SoundMentor cloud's layer and is not connected in this build."),
                             juce::dontSendNotification);
        honestLabel.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (honestLabel);

        analyseButton.setButtonText (tr ("Analyse my track"));
        analyseButton.onClick = [this] { analyse(); };
        addAndMakeVisible (analyseButton);
        styleLabel (statsLabel, theme::type::small, false, theme::colour::textSecondary);
        statsLabel.setText (tr ("No analysis yet — press the button and your project is read as it stands."),
                            juce::dontSendNotification);
        addAndMakeVisible (statsLabel);
        addAndMakeVisible (fitList);
    }

protected:
    void layoutBody (juce::Rectangle<int> area) override
    {
        honestLabel.setBounds (area.removeFromTop (32));
        area.removeFromTop (10);
        auto row = area.removeFromTop (36);
        analyseButton.setBounds (row.removeFromLeft (190));
        row.removeFromLeft (12);
        statsLabel.setBounds (row);
        area.removeFromTop (12);
        fitList.setBounds (area);
    }

private:
    void analyse()
    {
        if (host.projectStats == nullptr)
        {
            statsLabel.setText (tr ("The host did not provide the project's numbers."), juce::dontSendNotification);
            return;
        }
        const auto stats = host.projectStats();
        statsLabel.setText (tr ("{0} BPM · {1} bars · {2} tracks · {3} clips · {4} notes · {5} sections",
                                { juce::String (filtermatch::trimNumber (stats.bpm)), juce::String (stats.bars),
                                  juce::String (stats.tracks), juce::String (stats.clips),
                                  juce::String (stats.notes), juce::String (stats.sections) }),
                            juce::dontSendNotification);
        fitList.clearRows();
        for (const auto& fit : filtermatch::analyse (stats))
        {
            auto row = std::make_unique<FitRow>();
            row->profile = fit.profile;
            row->score = fit.score;
            row->reasons = fit.reasons;
            fitList.addRow (std::move (row), FitRow::heightFor (fit));
        }
    }

    juce::Label honestLabel, statsLabel;
    juce::TextButton analyseButton;
    ListView fitList;
};

// --- 7 · MARKETING ------------------------------------------------------------------------------
// Real and local: the release run-up as a working checklist on a timeline (core/MarketingRoom.h),
// kept in marketing-campaign.txt, and platform copy drafted from the campaign's own words —
// regenerated when the platform or the title changes, editable by the artist, and exportable as
// one text file with the four versions. The room prepares; posting happens on the artist's own
// accounts, by their own hand — it never pretends to publish.

class ChecklistRow final : public juce::Component
{
public:
    juce::String title, day;
    std::function<void (bool)> onToggled;

    ChecklistRow()
    {
        box.setColour (juce::ToggleButton::textColourId, theme::colour::textPrimary);
        box.onClick = [this]
        {
            if (onToggled != nullptr)
                onToggled (box.getToggleState());
        };
        addAndMakeVisible (box);
    }

    void setChecked (bool checked)
    {
        box.setToggleState (checked, juce::dontSendNotification);
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto bounds = getLocalBounds().toFloat();
        g.setColour (colour::bg2);
        g.fillRoundedRectangle (bounds, 8.0f);
        g.setColour (colour::borderStrong);
        g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);
        auto text = getLocalBounds().reduced (40, 6);
        auto dayRect = text.removeFromRight (86);
        g.setFont (font (type::small, true));
        g.setColour (colour::accent);
        g.drawText (day, dayRect, juce::Justification::centredRight, false);
        g.setFont (font (type::small));
        g.setColour (colour::textPrimary);
        g.drawText (title, text, juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        box.setBounds (getLocalBounds().removeFromLeft (36).reduced (6, 4));
    }

private:
    juce::ToggleButton box;
};

juce::String dayText (int offset)
{
    if (offset == 0)
        return tr ("Release day");
    return offset < 0 ? juce::String (offset) + "d" : "+" + juce::String (offset) + "d";
}

class MarketingRoom final : public RoomBase
{
public:
    explicit MarketingRoom (Host hostIn) : RoomBase (hostIn, tr ("MARKETING"))
    {
        campaign = marketing::Campaign::parse (readTextFile (dataFile ("marketing-campaign.txt")).toStdString());
        if (campaign.releaseTitle.empty() && host.projectTitle != nullptr)
            campaign.releaseTitle = host.projectTitle().toStdString();
        if (campaign.artistName.empty() && host.artistName != nullptr)
            campaign.artistName = host.artistName().toStdString();

        styleLabel (titleLabel, theme::type::small, true, theme::colour::accent);
        titleLabel.setText (tr ("RELEASE TITLE"), juce::dontSendNotification);
        addAndMakeVisible (titleLabel);
        titleEditor.setMultiLine (false);
        titleEditor.setText (juce::String (campaign.releaseTitle));
        titleEditor.onTextChange = [this]
        {
            campaign.releaseTitle = titleEditor.getText().toStdString();
            saveCampaign();
            refreshCopy();
        };
        styleEditor (titleEditor);
        addAndMakeVisible (titleEditor);

        styleLabel (artistLabel, theme::type::small, true, theme::colour::accent);
        artistLabel.setText (tr ("ARTIST"), juce::dontSendNotification);
        addAndMakeVisible (artistLabel);
        artistEditor.setMultiLine (false);
        artistEditor.setText (juce::String (campaign.artistName));
        artistEditor.onTextChange = [this]
        {
            campaign.artistName = artistEditor.getText().toStdString();
            saveCampaign();
        };
        styleEditor (artistEditor);
        addAndMakeVisible (artistEditor);

        styleLabel (platformLabel, theme::type::small, true, theme::colour::accent);
        platformLabel.setText (tr ("POST COPY"), juce::dontSendNotification);
        addAndMakeVisible (platformLabel);
        platformBox.addItem ("Instagram", 1);
        platformBox.addItem ("TikTok", 2);
        platformBox.addItem ("X", 3);
        platformBox.addItem (tr ("Generic"), 4);
        platformBox.setSelectedId (1, juce::dontSendNotification);
        platformBox.onChange = [this] { refreshCopy(); };
        styleCombo (platformBox);
        addAndMakeVisible (platformBox);
        copyEditor.setMultiLine (true, true);
        copyEditor.setReturnKeyStartsNewLine (true);
        copyEditor.setScrollbarsShown (true);
        styleEditor (copyEditor);
        addAndMakeVisible (copyEditor);

        exportButton.setButtonText (tr ("Export posts"));
        exportButton.onClick = [this] { exportPosts(); };
        addAndMakeVisible (exportButton);
        styleLabel (statusLabel, theme::type::small, false, theme::colour::textSecondary);
        statusLabel.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (statusLabel);

        styleLabel (progressLabel, theme::type::title, true, theme::colour::textPrimary);
        addAndMakeVisible (progressLabel);
        addAndMakeVisible (checklistView);
        buildChecklist();
        refreshProgress();
        refreshCopy();
    }

protected:
    void layoutBody (juce::Rectangle<int> area) override
    {
        auto right = area.removeFromRight (juce::jmin (430, area.getWidth() / 2));
        area.removeFromRight (24);
        auto left = area;

        titleLabel.setBounds (left.removeFromTop (18));
        left.removeFromTop (4);
        titleEditor.setBounds (left.removeFromTop (32));
        left.removeFromTop (12);
        artistLabel.setBounds (left.removeFromTop (18));
        left.removeFromTop (4);
        artistEditor.setBounds (left.removeFromTop (32));
        left.removeFromTop (16);
        platformLabel.setBounds (left.removeFromTop (18));
        left.removeFromTop (4);
        platformBox.setBounds (left.removeFromTop (32));
        left.removeFromTop (8);
        copyEditor.setBounds (left.removeFromTop (120));
        left.removeFromTop (14);
        exportButton.setBounds (left.removeFromTop (36));
        left.removeFromTop (10);
        statusLabel.setBounds (left);

        progressLabel.setBounds (right.removeFromTop (22));
        right.removeFromTop (8);
        checklistView.setBounds (right);
    }

private:
    static std::string platformKey (int selectedId)
    {
        switch (selectedId)
        {
            case 1: return "instagram";
            case 2: return "tiktok";
            case 3: return "x";
            default: return "generic";
        }
    }

    void saveCampaign()
    {
        writeTextFile (dataFile ("marketing-campaign.txt"), juce::String (campaign.serialize()));
    }

    void buildChecklist()
    {
        checklistView.clearRows();
        for (const auto& task : marketing::checklist())
        {
            auto row = std::make_unique<ChecklistRow>();
            row->title = juce::String (task.title);
            row->day = dayText (task.dayOffset);
            row->setChecked (campaign.isDone (task.id));
            const auto id = std::string (task.id);
            row->onToggled = [this, id] (bool done)
            {
                campaign.setDone (id, done);
                saveCampaign();
                refreshProgress();
            };
            checklistView.addRow (std::move (row), 40);
        }
    }

    void refreshProgress()
    {
        const auto progress = campaign.progress();
        progressLabel.setText (juce::String (progress.first) + " / " + juce::String (progress.second) + " " + tr ("done"),
                               juce::dontSendNotification);
    }

    void refreshCopy()
    {
        copyEditor.setText (juce::String (marketing::copyFor (platformKey (platformBox.getSelectedId()),
                                                              campaign.releaseTitle, campaign.artistName)),
                            false);
    }

    void exportPosts()
    {
        static const char* platforms[] = { "instagram", "tiktok", "x", "generic" };
        static const char* names[] = { "INSTAGRAM", "TIKTOK", "X", "GENERIC" };
        juce::String out;
        for (int i = 0; i < 4; ++i)
        {
            out += juce::String (names[i]) + "\n"
                 + juce::String (marketing::copyFor (platforms[i], campaign.releaseTitle, campaign.artistName)) + "\n\n";
        }
        const auto file = dataFile ("marketing-posts.txt");
        writeTextFile (file, out);
        statusLabel.setText (tr ("Saved:") + " " + file.getFullPathName(), juce::dontSendNotification);
    }

    marketing::Campaign campaign;
    juce::Label titleLabel, artistLabel, platformLabel, progressLabel, statusLabel;
    juce::TextEditor titleEditor, artistEditor, copyEditor;
    juce::ComboBox platformBox;
    juce::TextButton exportButton;
    ListView checklistView;
};

// --- 8 · COMMUNITY ------------------------------------------------------------------------------
// The feed's local half, complete on this machine (core/CommunityFeed.h): posts in the cloud
// feed's real shape — track shares, "looking for" posts, tips — kept in community-feed.txt, with
// the member's own moderation (report hides a post, block hides an author). CLOUD BOUNDARY, stated
// in the room: the members-wide feed is the SoundMentor cloud's layer; everything posted here is
// kept on this machine only.

class CommunityRoom final : public RoomBase
{
public:
    explicit CommunityRoom (Host hostIn) : RoomBase (hostIn, tr ("COMMUNITY"))
    {
        feed = community::Feed::parse (readTextFile (dataFile ("community-feed.txt")).toStdString());
        if (feed.all().empty() && ! dataFile ("community-feed.txt").existsAsFile())
        {
            // First run: the local feed opens populated with starter posts in the feed's real
            // shape (a track share, a "looking for", a tip) — local demo content, replaced by the
            // member's own posts as they write them.
            community::Post trackPost;
            trackPost.author = "Nova Reyes";
            trackPost.kind = community::PostKind::trackShare;
            trackPost.text = "Finished this one at 132 - a peak-time roller built start to finish in the Studio. Tell me where the drop loses you.";
            feed.addPost (trackPost);
            community::Post lookingPost;
            lookingPost.author = "Diego Marin";
            lookingPost.kind = community::PostKind::lookingFor;
            lookingPost.text = "Stems are ready and the instrumental is mixed - it just needs a voice on top.";
            lookingPost.wants = "a singer";
            feed.addPost (lookingPost);
            community::Post tipPost;
            tipPost.author = "Lucia Ferrer";
            tipPost.kind = community::PostKind::tip;
            tipPost.text = "Print your reverb tails to audio before the final mix - the arrangement reads fuller and the export stays honest.";
            feed.addPost (tipPost);
            saveFeed();
        }
        author = host.artistName != nullptr ? host.artistName() : juce::String();
        if (author.isEmpty())
            author = tr ("You");

        styleLabel (honestLabel, theme::type::caption, false, theme::colour::textDisabled);
        honestLabel.setText (cloudclient::signedIn()
                                 ? tr ("Community — connecting to the members-wide feed...")
                                 : tr ("Your local Community — sign in from the World lobby and this room joins the members-wide feed, live. Everything you post here meanwhile is kept on this machine."),
                             juce::dontSendNotification);
        honestLabel.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (honestLabel);

        kindBox.addItem (tr ("Track share"), 1);
        kindBox.addItem (tr ("Looking for"), 2);
        kindBox.addItem (tr ("Tip"), 3);
        kindBox.setSelectedId (1, juce::dontSendNotification);
        kindBox.onChange = [this] { refreshComposer(); };
        styleCombo (kindBox);
        addAndMakeVisible (kindBox);

        textEditor.setMultiLine (true, true);
        textEditor.setReturnKeyStartsNewLine (true);
        textEditor.setScrollbarsShown (true);
        textEditor.setTextToShowWhenEmpty (tr ("Say it to the Community..."), theme::colour::textDisabled);
        styleEditor (textEditor);
        addAndMakeVisible (textEditor);

        wantsEditor.setMultiLine (false);
        wantsEditor.setTextToShowWhenEmpty (tr ("Wants — a singer, a remixer..."), theme::colour::textDisabled);
        styleEditor (wantsEditor);
        addAndMakeVisible (wantsEditor);

        attachButton.setButtonText (tr ("Attach audio..."));
        attachButton.onClick = [this] { attachAudio(); };
        addAndMakeVisible (attachButton);
        styleLabel (audioLabel, theme::type::caption, false, theme::colour::textSecondary);
        addAndMakeVisible (audioLabel);

        postButton.setButtonText (tr ("Post"));
        postButton.onClick = [this] { post(); };
        addAndMakeVisible (postButton);

        addAndMakeVisible (feedList);

        styleLabel (blockedLabel, theme::type::small, false, theme::colour::textSecondary);
        addAndMakeVisible (blockedLabel);
        unblockButton.setButtonText (tr ("Unblock all"));
        unblockButton.onClick = [this]
        {
            const auto names = feed.blockedAuthors(); // a copy: unblock edits the list itself
            for (const auto& name : names)
                feed.unblock (name);
            saveFeed();
            refreshFeed();
        };
        addAndMakeVisible (unblockButton);

        // SoundMentor v7: in the online comments view this button walks back to the feed.
        backButton.setButtonText (tr ("Back to feed"));
        backButton.onClick = [this]
        {
            view = View::feed;
            postButton.setButtonText (tr ("Post"));
            refreshFeed();
        };
        addAndMakeVisible (backButton);
        backButton.setVisible (false);

        refreshComposer();
        refreshFeed();

        // SoundMentor v7: signed in, the room joins the members-wide feed. The answer replaces
        // the list; a failure keeps the local feed and says why, in the label above.
        if (cloudclient::signedIn())
            fetchOnlineFeed();
    }

protected:
    void layoutBody (juce::Rectangle<int> area) override
    {
        honestLabel.setBounds (area.removeFromTop (28));
        area.removeFromTop (8);
        auto composer = area.removeFromTop (150);
        kindBox.setBounds (composer.removeFromTop (30));
        composer.removeFromTop (6);
        textEditor.setBounds (composer.removeFromTop (58));
        composer.removeFromTop (6);
        auto bottomRow = composer.removeFromTop (32);
        postButton.setBounds (bottomRow.removeFromRight (110));
        bottomRow.removeFromRight (8);
        if (currentKind() == community::PostKind::lookingFor)
        {
            wantsEditor.setBounds (bottomRow);
        }
        else
        {
            attachButton.setBounds (bottomRow.removeFromLeft (140));
            bottomRow.removeFromLeft (8);
            audioLabel.setBounds (bottomRow.removeFromLeft (180));
            wantsEditor.setBounds (bottomRow); // hidden in this mode; kept laid out
        }
        area.removeFromTop (12);
        auto footer = area.removeFromBottom (30);
        area.removeFromBottom (6);
        feedList.setBounds (area);
        if (view == View::comments)
        {
            backButton.setBounds (footer.removeFromRight (130));
            footer.removeFromRight (8);
        }
        else
        {
            unblockButton.setBounds (footer.removeFromRight (130));
            footer.removeFromRight (8);
        }
        blockedLabel.setBounds (footer);
    }

private:
    community::PostKind currentKind() const
    {
        switch (kindBox.getSelectedId())
        {
            case 1: return community::PostKind::trackShare;
            case 2: return community::PostKind::lookingFor;
            default: return community::PostKind::tip;
        }
    }

    void refreshComposer()
    {
        const auto kind = currentKind();
        wantsEditor.setVisible (kind == community::PostKind::lookingFor);
        attachButton.setVisible (kind == community::PostKind::trackShare);
        audioLabel.setVisible (kind == community::PostKind::trackShare);
        resized(); // the composer's bottom row reflows around what is visible
    }

    void saveFeed()
    {
        writeTextFile (dataFile ("community-feed.txt"), juce::String (feed.serialize()));
    }

    void attachAudio()
    {
        chooser = ui::makeFileChooser (tr ("Attach audio..."), juce::File(),
                                       "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg;*.m4a");
        const auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
        ui::launchChooser (chooser, flags, [safe = juce::Component::SafePointer<CommunityRoom> (this)] (const juce::FileChooser& fc)
        {
            if (safe == nullptr)
                return;
            const auto file = fc.getResult();
            if (file.existsAsFile())
            {
                safe->attachedAudio = file.getFullPathName();
                safe->audioLabel.setText (file.getFileName(), juce::dontSendNotification);
            }
        });
    }

    void post()
    {
        const auto text = textEditor.getText().trim();
        // SoundMentor v7, online: the composer writes to the members-wide feed (or, in the
        // comments view, to the open post's comments). The local path below is the offline law.
        if (online && view == View::comments)
        {
            if (text.isEmpty())
                return;
            auto safe = juce::Component::SafePointer<CommunityRoom> (this);
            const auto target = commentsForId;
            cloudclient::createComment (target, text, [safe, target] (cloudclient::Answer answer) {
                if (safe == nullptr)
                    return;
                if (answer.ok)
                {
                    safe->textEditor.clear();
                    safe->fetchComments (target);
                }
                else
                    safe->honestLabel.setText (tr ("That comment did not reach the server — you may be offline."),
                                                juce::dontSendNotification);
            });
            return;
        }
        if (online)
        {
            if (text.isEmpty())
                return;
            const auto kind = currentKind();
            const auto wants = kind == community::PostKind::lookingFor ? wantsEditor.getText().trim() : juce::String();
            auto safe = juce::Component::SafePointer<CommunityRoom> (this);
            cloudclient::createPost (kind == community::PostKind::trackShare ? "post"
                                     : kind == community::PostKind::lookingFor ? "looking" : "tip",
                                     text, wants,
                                     [safe] (cloudclient::Answer answer) {
                if (safe == nullptr)
                    return;
                if (answer.ok)
                {
                    safe->textEditor.clear();
                    safe->wantsEditor.clear();
                    safe->fetchOnlineFeed();
                }
                else
                    safe->honestLabel.setText (tr ("That post did not reach the server — you may be offline. Your local feed is below."),
                                                juce::dontSendNotification);
            });
            return;
        }
        community::Post post;
        post.author = author.toStdString();
        post.kind = currentKind();
        post.text = text.toStdString();
        if (post.kind == community::PostKind::trackShare)
            post.audioPath = attachedAudio.toStdString();
        if (post.kind == community::PostKind::lookingFor)
            post.wants = wantsEditor.getText().trim().toStdString();
        if (post.text.empty() && post.audioPath.empty())
            return;
        feed.addPost (std::move (post));
        saveFeed();
        textEditor.clear();
        wantsEditor.clear();
        attachedAudio.clear();
        audioLabel.setText ({}, juce::dontSendNotification);
        refreshFeed();
    }

    // --- SoundMentor v7: the members-wide feed, online ---------------------------------------
    // The server's post objects are read defensively (a couple of key spellings per field) so a
    // small server-side naming drift degrades to defaults instead of breaking the room.
    static juce::String strField (const juce::var& obj, const char* key, const char* alt = nullptr)
    {
        auto value = obj.getProperty (key, {});
        if (value.isVoid() && alt != nullptr)
            value = obj.getProperty (alt, {});
        return value.toString();
    }

    static int intField (const juce::var& obj, const char* key, const char* alt = nullptr)
    {
        auto value = obj.getProperty (key, {});
        if (value.isVoid() && alt != nullptr)
            value = obj.getProperty (alt, {});
        return (int) value;
    }

    // The server sends the author as an object ({artist_name, display_name}); a plain string
    // author is accepted too, so the room survives either shape.
    static juce::String authorNameOf (const juce::var& item)
    {
        const auto authorVar = item.getProperty ("author", {});
        if (authorVar.isObject())
        {
            auto name = authorVar.getProperty ("artist_name", {}).toString();
            if (name.isEmpty())
                name = authorVar.getProperty ("display_name", {}).toString();
            return name;
        }
        auto name = authorVar.toString();
        if (name.isEmpty())
            name = strField (item, "artist_name", "author_name");
        return name;
    }

    static const juce::Array<juce::var>* arrayField (const juce::var& json, const char* key)
    {
        if (json.isArray())
            return json.getArray();
        if (json.isObject())
        {
            const auto inner = json.getProperty (key, {});
            if (inner.isArray())
                return inner.getArray();
        }
        return nullptr;
    }

    void fetchOnlineFeed()
    {
        auto safe = juce::Component::SafePointer<CommunityRoom> (this);
        cloudclient::fetchFeed ([safe] (cloudclient::Answer answer) {
            if (safe == nullptr)
                return;
            const auto* posts = arrayField (answer.json, "posts");
            if (! answer.ok || posts == nullptr)
            {
                safe->online = false;
                safe->honestLabel.setText (tr ("Community online is unreachable right now — showing your local feed."),
                                            juce::dontSendNotification);
                safe->refreshFeed();
                return;
            }
            safe->onlinePosts.clear();
            for (const auto& item : *posts)
            {
                smcloud::OnlinePost post;
                post.id = intField (item, "id");
                post.authorId = intField (item, "author_id", "user_id");
                post.author = authorNameOf (item).toStdString();
                post.kind = strField (item, "kind").toStdString();
                post.text = strField (item, "text").toStdString();
                post.wants = strField (item, "wants").toStdString();
                post.likes = intField (item, "likes", "like_count");
                const auto likedVar = item.getProperty ("liked_by_me", item.getProperty ("liked", {}));
                post.likedByMe = likedVar.isBool() ? (bool) likedVar : (int) likedVar != 0;
                post.comments = intField (item, "comments", "comment_count");
                safe->onlinePosts.push_back (std::move (post));
            }
            safe->online = true;
            safe->view = View::feed;
            safe->honestLabel.setText (tr ("Community — LIVE: the members-wide feed. What you post here reaches every member."),
                                        juce::dontSendNotification);
            safe->refreshFeed();
        });
    }

    void fetchComments (int postId)
    {
        auto safe = juce::Component::SafePointer<CommunityRoom> (this);
        cloudclient::fetchComments (postId, [safe, postId] (cloudclient::Answer answer) {
            if (safe == nullptr)
                return;
            const auto* comments = arrayField (answer.json, "comments");
            if (! answer.ok || comments == nullptr)
            {
                safe->honestLabel.setText (tr ("The comments did not load — you may be offline."),
                                            juce::dontSendNotification);
                return;
            }
            safe->onlineComments.clear();
            for (const auto& item : *comments)
            {
                smcloud::OnlineComment comment;
                comment.id = intField (item, "id");
                comment.author = authorNameOf (item).toStdString();
                comment.text = strField (item, "text").toStdString();
                safe->onlineComments.push_back (std::move (comment));
            }
            safe->commentsForId = postId;
            safe->view = View::comments;
            safe->postButton.setButtonText (tr ("Comment"));
            safe->refreshFeed();
            safe->resized();
        });
    }

    void refreshFeed()
    {
        feedList.clearRows();
        if (online && view == View::comments)
        {
            backButton.setVisible (true);
            unblockButton.setVisible (false);
            for (const auto& comment : onlineComments)
            {
                auto row = std::make_unique<TextRow>();
                row->title = juce::String (comment.author);
                row->sub = tr ("Comment");
                row->body = juce::String (comment.text);
                feedList.addRow (std::move (row), 72);
            }
            blockedLabel.setText (tr ("Comments — write yours above and press Comment."),
                                  juce::dontSendNotification);
            return;
        }
        backButton.setVisible (false);
        if (online)
        {
            for (const auto& post : onlinePosts)
            {
                auto row = std::make_unique<TextRow>();
                row->title = juce::String (post.author);
                row->sub = post.kind == "track" ? tr ("Track share")
                         : post.kind == "looking" ? tr ("Looking for")
                         : post.kind == "tip" ? tr ("Tip") : tr ("Post");
                juce::String body = juce::String (post.text);
                if (! post.wants.empty())
                    body += (body.isEmpty() ? "" : "\n") + tr ("Wants:") + " " + juce::String (post.wants);
                body += (body.isEmpty() ? "" : "\n") + juce::String (post.likes) + " "
                      + (post.likes == 1 ? tr ("like") : tr ("likes")) + " · "
                      + juce::String (post.comments) + " " + tr ("comments");
                row->body = body;
                const auto id = post.id;
                row->addButton (post.likedByMe ? tr ("Liked") : tr ("Like"), [this, id]
                {
                    auto safe = juce::Component::SafePointer<CommunityRoom> (this);
                    cloudclient::toggleLike (id, [safe] (cloudclient::Answer answer) {
                        if (safe != nullptr && answer.ok)
                            safe->fetchOnlineFeed();
                    });
                });
                row->addButton (tr ("Comments"), [this, id] { fetchComments (id); });
                feedList.addRow (std::move (row), 96);
            }
            blockedLabel.setText (tr ("The members-wide feed — local moderation lives in your local feed."),
                                  juce::dontSendNotification);
            unblockButton.setVisible (false);
            return;
        }
        for (const auto* post : feed.visible())
        {
            auto row = std::make_unique<TextRow>();
            row->title = juce::String (post->author);
            row->sub = post->kind == community::PostKind::trackShare ? tr ("Track share")
                     : post->kind == community::PostKind::lookingFor ? tr ("Looking for") : tr ("Tip");
            juce::String body = juce::String (post->text);
            if (! post->wants.empty())
                body += (body.isEmpty() ? "" : "\n") + tr ("Wants:") + " " + juce::String (post->wants);
            if (! post->audioPath.empty())
                body += (body.isEmpty() ? "" : "\n") + juce::File (juce::String (post->audioPath)).getFileName();
            row->body = body;
            const auto id = post->id;
            const auto authorName = post->author;
            row->addButton (tr ("Report"), [this, id]
            {
                feed.report (id);
                saveFeed();
                refreshFeed();
            });
            row->addButton (tr ("Block author"), [this, authorName]
            {
                feed.block (authorName);
                saveFeed();
                refreshFeed();
            });
            feedList.addRow (std::move (row), 96);
        }
        const auto blockedCount = (int) feed.blockedAuthors().size();
        blockedLabel.setText (tr ("Blocked authors:") + " " + juce::String (blockedCount), juce::dontSendNotification);
        unblockButton.setVisible (blockedCount > 0);
    }

    community::Feed feed;
    juce::String author, attachedAudio;
    std::unique_ptr<juce::FileChooser> chooser;

    // SoundMentor v7: the online half — the members-wide feed and the open post's comments,
    // present only while the server keeps answering (the local feed above is the fallback law).
    enum class View { feed, comments };
    bool online = false;
    View view = View::feed;
    std::vector<smcloud::OnlinePost> onlinePosts;
    std::vector<smcloud::OnlineComment> onlineComments;
    int commentsForId = 0;

    juce::Label honestLabel, audioLabel, blockedLabel;
    juce::ComboBox kindBox;
    juce::TextEditor textEditor, wantsEditor;
    juce::TextButton attachButton, postButton, unblockButton, backButton;
    ListView feedList;
};
} // namespace

std::unique_ptr<juce::Component> makeRoom (int roomIndex, Host host)
{
    switch (roomIndex)
    {
        case 1: return std::make_unique<BoothRoom> (std::move (host));
        case 2: return std::make_unique<ArtworkRoom> (std::move (host));
        case 3: return std::make_unique<BrandingRoom> (std::move (host));
        case 4: return std::make_unique<PhotoshootRoom> (std::move (host));
        case 5: return std::make_unique<WeaponsRoom> (std::move (host));
        case 6: return std::make_unique<FilterRoom> (std::move (host));
        case 7: return std::make_unique<MarketingRoom> (std::move (host));
        case 8: return std::make_unique<CommunityRoom> (std::move (host));
        default: return nullptr; // 0 is The Studio — the host's own surface, not a room
    }
}
} // namespace lynx::roomsui
