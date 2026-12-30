#include "ui/AccountPanel.h"

#include "ui/CloudClient.h"
#include "ui/I18n.h"
#include "ui/Theme.h"

// AccountPanel: see ui/AccountPanel.h. Two faces in one card: signed out (sign in / create
// account) and signed in (the profile form, the members count, sign out). All layout is redone
// in resized() from the current face; every server answer lands in the status line in words.

namespace lynx::accountui
{
namespace
{
void styleEditor (juce::TextEditor& editor)
{
    using namespace theme;
    editor.setColour (juce::TextEditor::backgroundColourId, colour::bg3);
    editor.setColour (juce::TextEditor::textColourId, colour::textPrimary);
    editor.setColour (juce::TextEditor::outlineColourId, colour::borderStrong);
    editor.setColour (juce::TextEditor::focusedOutlineColourId, colour::accent);
}

void styleLabel (juce::Label& label, float size, bool bold, juce::Colour c)
{
    label.setFont (theme::font (size, bold));
    label.setColour (juce::Label::textColourId, c);
}

class Panel final : public juce::Component
{
public:
    explicit Panel (Host hostIn) : host (std::move (hostIn))
    {
        setComponentID ("account.panel");

        styleLabel (titleLabel, 15.0f, true, theme::colour::accent);
        titleLabel.setText (tr ("SOUNDMENTOR ACCOUNT"), juce::dontSendNotification);
        addAndMakeVisible (titleLabel);

        closeButton.setButtonText ("x");
        closeButton.onClick = [this] { if (host.close != nullptr) host.close(); };
        addAndMakeVisible (closeButton);

        styleLabel (statusLabel, theme::type::small, false, theme::colour::textSecondary);
        statusLabel.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (statusLabel);

        signInModeButton.setButtonText (tr ("Sign in"));
        signInModeButton.onClick = [this] { creating = false; refreshFace(); };
        addAndMakeVisible (signInModeButton);
        registerModeButton.setButtonText (tr ("Create account"));
        registerModeButton.onClick = [this] { creating = true; refreshFace(); };
        addAndMakeVisible (registerModeButton);

        for (auto* editor : { &emailEditor, &passwordEditor, &nameEditor, &artistEditor,
                              &pNameEditor, &pArtistEditor, &pCityEditor, &pGenresEditor, &pColorEditor })
        {
            styleEditor (*editor);
            addAndMakeVisible (*editor);
        }
        styleEditor (pBioEditor);
        pBioEditor.setMultiLine (true, true);
        addAndMakeVisible (pBioEditor);

        emailEditor.setTextToShowWhenEmpty (tr ("Email"), theme::colour::textDisabled);
        passwordEditor.setTextToShowWhenEmpty (tr ("Password"), theme::colour::textDisabled);
        passwordEditor.setPasswordCharacter ((juce::juce_wchar) 0x2022);
        nameEditor.setTextToShowWhenEmpty (tr ("Your name"), theme::colour::textDisabled);
        artistEditor.setTextToShowWhenEmpty (tr ("Artist name"), theme::colour::textDisabled);
        pNameEditor.setTextToShowWhenEmpty (tr ("Your name"), theme::colour::textDisabled);
        pArtistEditor.setTextToShowWhenEmpty (tr ("Artist name"), theme::colour::textDisabled);
        pCityEditor.setTextToShowWhenEmpty (tr ("City"), theme::colour::textDisabled);
        pGenresEditor.setTextToShowWhenEmpty (tr ("Genres - techno, house..."), theme::colour::textDisabled);
        pColorEditor.setTextToShowWhenEmpty (tr ("Avatar colour - #ccff00"), theme::colour::textDisabled);
        pBioEditor.setTextToShowWhenEmpty (tr ("Bio - who you are as an artist"), theme::colour::textDisabled);

        actionButton.onClick = [this] { submitAuth(); };
        addAndMakeVisible (actionButton);
        saveButton.setButtonText (tr ("Save profile"));
        saveButton.onClick = [this] { saveProfile(); };
        addAndMakeVisible (saveButton);
        signOutButton.setButtonText (tr ("Sign out"));
        signOutButton.onClick = [this] { signOut(); };
        addAndMakeVisible (signOutButton);

        styleLabel (membersLabel, theme::type::small, false, theme::colour::textSecondary);
        addAndMakeVisible (membersLabel);

        refreshFace();
        if (cloudclient::signedIn())
            loadProfileFace();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        g.fillAll (juce::Colours::black.withAlpha (0.72f));
        g.setColour (colour::bg1);
        g.fillRoundedRectangle (cardRect().toFloat(), 18.0f);
        g.setColour (colour::borderStrong);
        g.drawRoundedRectangle (cardRect().toFloat().reduced (0.5f), 18.0f, 1.0f);
    }

    void resized() override
    {
        auto card = cardRect().reduced (22);
        auto header = card.removeFromTop (30);
        closeButton.setBounds (header.removeFromRight (34));
        header.removeFromRight (8);
        titleLabel.setBounds (header);
        card.removeFromTop (6);
        statusLabel.setBounds (card.removeFromTop (34));
        card.removeFromTop (8);

        if (cloudclient::signedIn())
        {
            signInModeButton.setVisible (false);
            registerModeButton.setVisible (false);
            auto modes = card.removeFromTop (0);
            juce::ignoreUnused (modes);
            pNameEditor.setBounds (card.removeFromTop (32));
            card.removeFromTop (6);
            pArtistEditor.setBounds (card.removeFromTop (32));
            card.removeFromTop (6);
            pBioEditor.setBounds (card.removeFromTop (64));
            card.removeFromTop (6);
            pCityEditor.setBounds (card.removeFromTop (32));
            card.removeFromTop (6);
            pGenresEditor.setBounds (card.removeFromTop (32));
            card.removeFromTop (6);
            pColorEditor.setBounds (card.removeFromTop (32));
            card.removeFromTop (12);
            auto row = card.removeFromTop (36);
            saveButton.setBounds (row.removeFromLeft (150));
            row.removeFromLeft (10);
            signOutButton.setBounds (row.removeFromLeft (130));
            card.removeFromTop (10);
            membersLabel.setBounds (card.removeFromTop (20));
        }
        else
        {
            auto modes = card.removeFromTop (34);
            signInModeButton.setBounds (modes.removeFromLeft (150));
            modes.removeFromLeft (8);
            registerModeButton.setBounds (modes.removeFromLeft (170));
            card.removeFromTop (10);
            emailEditor.setBounds (card.removeFromTop (32));
            card.removeFromTop (6);
            passwordEditor.setBounds (card.removeFromTop (32));
            card.removeFromTop (6);
            if (creating)
            {
                nameEditor.setBounds (card.removeFromTop (32));
                card.removeFromTop (6);
                artistEditor.setBounds (card.removeFromTop (32));
                card.removeFromTop (10);
            }
            actionButton.setBounds (card.removeFromTop (38));
        }
    }

private:
    juce::Rectangle<int> cardRect() const
    {
        const auto bounds = getLocalBounds();
        const auto w = juce::jmin (540, bounds.getWidth() - 32);
        const auto h = juce::jmin (cloudclient::signedIn() ? 600 : 470, bounds.getHeight() - 32);
        return { bounds.getCentreX() - w / 2, bounds.getCentreY() - h / 2, w, h };
    }

    void refreshFace()
    {
        const bool in = cloudclient::signedIn();
        emailEditor.setVisible (! in);
        passwordEditor.setVisible (! in);
        nameEditor.setVisible (! in && creating);
        artistEditor.setVisible (! in && creating);
        actionButton.setVisible (! in);
        actionButton.setButtonText (creating ? tr ("Create account") : tr ("Sign in"));
        signInModeButton.setVisible (! in);
        registerModeButton.setVisible (! in);
        pNameEditor.setVisible (in);
        pArtistEditor.setVisible (in);
        pBioEditor.setVisible (in);
        pCityEditor.setVisible (in);
        pGenresEditor.setVisible (in);
        pColorEditor.setVisible (in);
        saveButton.setVisible (in);
        signOutButton.setVisible (in);
        membersLabel.setVisible (in);
        resized();
        repaint();
    }

    void setStatus (const juce::String& text)
    {
        statusLabel.setText (text, juce::dontSendNotification);
    }

    juce::String failureWords (const cloudclient::Answer& answer, bool registering)
    {
        if (answer.status == 0)
            return tr ("Could not reach the SoundMentor server - check the connection and try again.");
        if (answer.status == 401)
            return tr ("Wrong email or password.");
        if (answer.status == 409 && registering)
            return tr ("That email already has an account - sign in instead.");
        const auto detail = answer.json.getProperty ("detail", {}).toString();
        if (detail.isNotEmpty())
            return detail;
        const auto error = answer.json.getProperty ("error", {}).toString();
        return error.isNotEmpty() ? error : tr ("The server said no (") + juce::String (answer.status) + ").";
    }

    void submitAuth()
    {
        const auto email = emailEditor.getText().trim();
        const auto password = passwordEditor.getText();
        if (email.isEmpty() || password.length() < 8)
        {
            setStatus (tr ("An email and a password of 8 or more characters, please."));
            return;
        }
        setStatus (tr ("Talking to the SoundMentor server..."));
        auto safe = juce::Component::SafePointer<Panel> (this);
        if (creating)
        {
            smcloud::Profile profile;
            profile.email = email.toStdString();
            profile.displayName = nameEditor.getText().trim().toStdString();
            profile.artistName = artistEditor.getText().trim().toStdString();
            if (profile.artistName.empty())
                profile.artistName = profile.displayName;
            cloudclient::registerAccount (profile, password, [safe] (cloudclient::Answer answer) {
                if (safe == nullptr)
                    return;
                if (answer.ok)
                    safe->loadProfileFace();
                else
                    safe->setStatus (safe->failureWords (answer, true));
            });
        }
        else
        {
            cloudclient::signIn (email, password, [safe] (cloudclient::Answer answer) {
                if (safe == nullptr)
                    return;
                if (answer.ok)
                    safe->loadProfileFace();
                else
                    safe->setStatus (safe->failureWords (answer, false));
            });
        }
    }

    void loadProfileFace()
    {
        const auto profile = cloudclient::account().profile;
        pNameEditor.setText (juce::String (profile.displayName), juce::dontSendNotification);
        pArtistEditor.setText (juce::String (profile.artistName), juce::dontSendNotification);
        pBioEditor.setText (juce::String (profile.bio), juce::dontSendNotification);
        pCityEditor.setText (juce::String (profile.city), juce::dontSendNotification);
        pGenresEditor.setText (juce::String (profile.genres), juce::dontSendNotification);
        pColorEditor.setText (juce::String (profile.avatarColor), juce::dontSendNotification);
        setStatus (tr ("Signed in as ") + juce::String (profile.artistName.empty() ? profile.displayName : profile.artistName)
                   + ". " + tr ("Community, the live Mentor and the cloud are on."));
        refreshFace();
        auto safe = juce::Component::SafePointer<Panel> (this);
        cloudclient::fetchMembers ([safe] (cloudclient::Answer answer) {
            if (safe == nullptr || ! answer.ok || ! answer.json.isArray())
                return;
            safe->membersLabel.setText (tr ("Members in the world: ") + juce::String (answer.json.size()),
                                        juce::dontSendNotification);
        });
    }

    void saveProfile()
    {
        auto profile = cloudclient::account().profile;
        profile.displayName = pNameEditor.getText().trim().toStdString();
        profile.artistName = pArtistEditor.getText().trim().toStdString();
        profile.bio = pBioEditor.getText().trim().toStdString();
        profile.city = pCityEditor.getText().trim().toStdString();
        profile.genres = pGenresEditor.getText().trim().toStdString();
        profile.avatarColor = pColorEditor.getText().trim().toStdString();
        setStatus (tr ("Saving..."));
        auto safe = juce::Component::SafePointer<Panel> (this);
        cloudclient::saveProfile (profile, [safe] (cloudclient::Answer answer) {
            if (safe == nullptr)
                return;
            safe->setStatus (answer.ok ? tr ("Profile saved - that is the face the world sees.")
                                        : safe->failureWords (answer, false));
        });
    }

    void signOut()
    {
        auto safe = juce::Component::SafePointer<Panel> (this);
        cloudclient::signOut ([safe] (cloudclient::Answer) {
            if (safe == nullptr)
                return;
            safe->setStatus (tr ("Signed out. Everything local keeps working, as always."));
            safe->refreshFace();
        });
    }

    Host host;
    bool creating = false;

    juce::Label titleLabel, statusLabel, membersLabel;
    juce::TextButton closeButton, signInModeButton, registerModeButton, actionButton, saveButton, signOutButton;
    juce::TextEditor emailEditor, passwordEditor, nameEditor, artistEditor;
    juce::TextEditor pNameEditor, pArtistEditor, pBioEditor, pCityEditor, pGenresEditor, pColorEditor;
};
} // namespace

std::unique_ptr<juce::Component> makePanel (Host host) { return std::make_unique<Panel> (std::move (host)); }
} // namespace lynx::accountui
