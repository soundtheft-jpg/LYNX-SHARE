// Round 190np: the main window's first-run onboarding (core/Onboarding.h has the logic, ui/Onboarding.h the cards): the
// welcome card, its choices, the "Next: 3 things to try" card, the empty-state hints and the contextual tips.
// Part of MainComponent (its members are defined here to keep MainComponent.cpp's hooks short).

#include "ui/MainComponent.h"
#include "ui/OpenLink.h" // round 190xr: links in offline mode
#include "engine/SafeText.h"
#include "engine/SafeWrite.h"

#include "core/ClipLauncher.h"
#include "core/DemoSongs.h"
#include "core/Discover.h"
#include "core/FeatureMap.h"
#include "ui/WindowOwner.h"
#include "core/FirstSongTour.h"
#include "ui/AudioCheck.h"
#include "ui/ClipGridComponent.h" // (round 190yv: clipGridFillHintEnabled)
#include "ui/FirstSongTour.h"
#include "ui/CouldNotOpen.h"
#include "ui/I18n.h"
#include "ui/NewProjectDialog.h"
#include "ui/StartFromPanel.h"
#include "ui/StartPage.h"
#include "ui/Lobby.h" // reskin Pass 3: the SoundMentor world's lobby
#include "core/MentorTemplates.h" // Mentor v1 (2026-12-29): the guided arrival's genre templates
#include "ui/Rooms.h" // SoundMentor v6 (2026-12-29): the World's rooms, one per door of the lobby
#include "ui/AccountPanel.h" // SoundMentor v7 (2026-12-30): the account panel over the lobby
#include "ui/CloudClient.h" // SoundMentor v7: the member's session with the SoundMentor server
#include "core/FilterMatch.h" // SoundMentor v6: The Filter's local read of the open project
#include "ui/LoopStarterWindow.h" // round 190zg-A: the Start page's task starters
#include "ui/StemExtract.h"
#include "ui/FileChoosers.h"
#include "core/PlaylistOps.h"
#include "ui/SetupWizard.h"
#include "ui/Updater.h"
#include "ui/HowTo.h" // round 190qx
#include "ui/DetailView.h"
#include "ui/TrackerComponent.h"
#include "ui/ToolWindow.h"
#include "platform/Paths.h"

namespace lynx
{
using onboarding::Choice;

namespace
{
juce::File onboardingFile() { return platform::settingsFile ("onboarding.txt"); }

// the Simple layout's own Welcome screen must not open over a choice made on the welcome card
void markSimpleWelcomeSeen (SimpleWorkflow* simple, bool persistent)
{
    if (simple != nullptr)
        if (auto* tour = simple->tourForSnapshot())
            tour->machineForCheck().welcomeShown();
    if (! persistent)
        return;
    const auto file = FirstSongTour::stateFile();
    auto state = tour::parse (safewrite::loadTextLatest (file).toStdString());
    if (! state.welcomeSeen)
    {
        state.welcomeSeen = true;
        safewrite::saveSetting (file, juce::String (tour::serialize (state)));
    }
}
} // namespace

void MainComponent::loadOnboarding()
{
    onboard = onboarding::parse (safewrite::loadTextLatest (onboardingFile()).toStdString()); // (a save still on its way counts, without a wait for the disk)
}

// Round 190wv (W4 P3): written off the message thread (safewrite::LaterWriter). A window's first tip saved it at once,
// and the file's flush to the disk (FlushFileBuffers) held the message thread 241 ms of the Mixer's 367 ms maximise in W4's
// stall sampler (LYNX.pdb: maybeShowWindowTip → saveOnboarding → safewrite::writeWith → FileOutputStream::flush).
// The state in memory is the truth meanwhile; the app's quit flushes what is pending (Workspace's destructor).
void MainComponent::saveOnboarding()
{
    if (persistent)
        safewrite::replaceWithTextLater (onboardingFile(), juce::String (onboarding::serialize (onboard)));
}

void MainComponent::setOnboardingForSnapshot (bool on)
{
    onboardingOn = on;
    if (! on)
    {
        hideGettingStarted();
        closeTip();
    }
    updateEmptyHint();
}

// --- the welcome card ---------------------------------------------------------------------------------------------------
void MainComponent::showWelcomeCard (bool firstRun, bool reask)
{
    if (setupOverlay != nullptr)
        return;
    if (firstRun)
    {
        onboard.pending = true; // (until it is answered it comes back: a restart for another language, the app closed)
        saveOnboarding();
        // the first run's background scan (the old wizard started it on Finish; round 190fp: only when "every start" is on)
        if (persistent && backgroundScanAtStart() && ! engine.getPluginHost().backgroundScan().running)
            engine.getPluginHost().startBackgroundScan();
    }
    auto safe = juce::Component::SafePointer<MainComponent> (this);
    onboardui::WelcomeHost host;
    host.choose = [safe, firstRun, reask] (Choice choice) {
        juce::MessageManager::callAsync ([safe, firstRun, reask, choice] { // (the card's own button is still running)
            if (safe == nullptr)
                return;
            safe->setupOverlay.reset();
            if (firstRun && safe->persistent)
            {
                markSetupWizardDone();
                // issue #233: the automatic update check waits for this answer (updater::startAutomaticCheck returns
                // while setup-done.txt is missing); answered with the toggle ticked, the first check runs now
                if (safe->welcomeUpdates)
                    updater::startAutomaticCheck();
            }
            safe->applyWelcomeChoice (choice);
            if (reask && startpage::enabled()) // (round 191u c5: in place of the start page it came before; reskin Pass 3: the lobby, the world's door, stands where the page stood)
                safe->showLobby();
            // round 190vg: the tour of the main windows, offered once after a first-run answer (not after Skip, nor with
            // "I'm new to making music": that one starts the first-song tour)
            if (firstRun && safe->persistent && choice != Choice::none && choice != Choice::newcomer)
                safe->offerToolsTour();
            if (safe->isShowing())
                safe->grabKeyboardFocus();
        });
    };
    host.moreSetup = [safe, firstRun] {
        juce::MessageManager::callAsync ([safe, firstRun] {
            if (safe == nullptr)
                return;
            safe->setupOverlay.reset();
            onboarding::answer (safe->onboard, Choice::none); // (the old wizard decides the rest, as before)
            safe->saveOnboarding();
            if (firstRun && safe->persistent)
                markSetupWizardDone();
            setupWizardAfterWelcomeCard(); // round 190yv (K-onboarding ac1f8a): the card asked for the language and the layout
            safe->showSetupWizard(); // (its Updates section shows the card's choice; its Finish runs the first check)
        });
    };
    host.language = [safe] (const juce::String& id) {
        if (safe != nullptr)
            safe->showLanguageChoice (id);
    };
    host.testSound = [safe] {
        if (safe != nullptr)
            showAudioCheck (safe->engine);
    };
    host.deviceName = [safe]() -> juce::String {
        if (safe == nullptr || ! safe->persistent)
            return tr ("Speakers (system default)");
        if (auto* device = safe->engine.getDeviceManager().getCurrentAudioDevice())
            return device->getName();
        return tr ("No audio device");
    };
    host.scanStatus = [safe]() -> juce::String {
        if (safe == nullptr || ! safe->persistent)
            return tr ("Plugins: scanning in the background");
        auto& plugins = safe->engine.getPluginHost();
        const auto s = plugins.backgroundScan();
        const auto known = plugins.getKnownPlugins().getNumTypes();
        if (s.running)
            return tr ("Plugins: scanning in the background");
        return tr ("Plugins: {0} found", { juce::String (known) });
    };
    // issue #233 (rollup 0.1.31 step 2): round 190ns's Updates choice on the card's bottom row, ticked by default; any answer
    // applies it (the snapshot / test windows only remember it: welcomeUpdatesForCheck)
    host.updatesShown = updater::offered();
    host.updatesOn = persistent ? updater::automatic() : true;
    welcomeUpdates = host.updatesOn;
    host.updates = [safe] (bool on) {
        if (safe == nullptr)
            return;
        safe->welcomeUpdates = on;
        if (safe->persistent)
            updater::setAutomatic (on);
    };
    if (reask) // round 191u (round 3, item c5): "Keep my setup" stores "keep"; nothing else changes
    {
        host.updatesShown = false;
        host.keep = [safe] {
            juce::MessageManager::callAsync ([safe] {
                if (safe == nullptr)
                    return;
                safe->setupOverlay.reset();
                onboarding::keepSetup (safe->onboard);
                safe->saveOnboarding();
                if (startpage::enabled())
                    safe->showLobby(); // (reskin Pass 3: the lobby stands where the Start page stood)
                else if (safe->isShowing())
                    safe->grabKeyboardFocus();
            });
        };
    }
    setupOverlay = onboardui::makeWelcomeOverlay (std::move (host));
    addAndMakeVisible (*setupOverlay);
    setupOverlay->setBounds (getLocalBounds());
    setupOverlay->toFront (true);
    hostSetupOverlayNatively();
}

// Round 190zg-A (audit C-startPage 379581): FL 2026's task starters on the Start page. FL's four are templates (Data/Templates/
// Utility) that its Welcome window opens and then starts a tool on [REA_rodada181b: "Create a chord progression" opens FL's
// Chord Progression Tool with the source "Welcome window"; "Remix a song" posts FL's remix message, the stem split of
// REA_rodada167x F19]. FL's Launch Loop Starter and Remix a song templates hold one Sampler channel (FL's Empty template,
// round 190qj); Create a chord progression and Record Audio start from instruments and drums (LYNX's default project).
// LYNX runs its own tools: Loop Starter, the Piano roll's chord progression generator, stem extraction on the chosen song,
// and an armed audio track. 0..3 in the Start page's order; asks to save the open project first.
void MainComponent::runStartTask (int task)
{
    confirmDiscard ([safe = juce::Component::SafePointer<MainComponent> (this), task] {
        if (safe == nullptr)
            return;
        auto& m = *safe;
        const auto empty = [] { const auto i = builtInTemplateIndex ("Empty"); return i >= 0 ? makeNewProject (i) : makeNewProject(); };
        switch (task)
        {
            case 0: // Launch Loop Starter
                m.startNewProject (empty(), {});
                loopstarterui::open (m.engine, true); // (FL: the rack in Loop Starter mode with a new loop, capture 190zg raw/fl02)
                break;
            case 1: // Create a chord progression
                m.startNewProject (makeDefaultTemplateProject (nullptr), {});
                m.showPanel (Panel::pianoRoll);
                m.runAction ("pianoRoll.chordProgression");
                break;
            case 2: // Remix a song: FL's small "Remix" window (capture 190zg raw/fl13-remix-form.png: "Remix a song", Browse...,
                    // its note, Cancel; Cancel keeps the new empty project), then the song on the Playlist and its stems
            {
                m.startNewProject (empty(), {});
                juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                                  .withIconType (juce::MessageBoxIconType::NoIcon)
                                                  .withTitle (tr ("Remix"))
                                                  .withMessage (tr ("Remix a song") + "\n\n"
                                                                + tr ("NOTE: You are free to remix songs for personal use.\nJust don't publish them without the author's permission."))
                                                  .withButton (tr ("Browse..."))
                                                  .withButton (tr ("Cancel")),
                                              [safe] (int result) {
                                                  if (safe != nullptr && result == 1)
                                                      safe->chooseSongToRemix();
                                              });
                break;
            }
            case 3: // Record Audio: an audio track on a free mixer track, armed; the track's input button picks the input
            {
                m.startNewProject (makeDefaultTemplateProject (nullptr), {});
                int track = -1;
                m.engine.editSong ([&track] (Song& s) { track = trackmodes::addAudioTrack (s); });
                if (const auto insert = track >= 0 ? trackmodes::armableInsert (m.engine.getSong(), track) : -1; insert > 0)
                    m.engine.setInsertArmed (insert, true);
                m.showPanel (Panel::playlist);
                break;
            }
            default: break;
        }
    });
}

// Round 190zg-A: Remix a song's Browse...: the song on the Playlist, then stem extraction on it (drums, bass, instruments,
// vocals on new tracks; FL also detects the tempo and the downbeat first, REA_rodada167x F19: not done here)
void MainComponent::chooseSongToRemix()
{
    fileChooser = lynx::ui::makeFileChooser (tr ("Remix a song"), juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                             engine.getSampleLibrary().wildcard());
    lynx::ui::launchChooser (fileChooser, juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                             [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::FileChooser& fc) {
                                 const auto file = fc.getResult();
                                 if (safe == nullptr || ! file.existsAsFile())
                                     return;
                                 safe->showPanel (Panel::playlist);
                                 const auto before = safe->engine.getSong().playlist.size();
                                 safe->playlist.addAudioClipAtPlayhead (file);
                                 if (safe->engine.getSong().playlist.size() > before)
                                     lynx::extractStemsFromClip (safe->engine, (int) safe->engine.getSong().playlist.size() - 1, {});
                             });
}

void MainComponent::showStartPage()
{
    // issue #252 (round 190oq): never over the welcome card / setup wizard or another overlay
    if (setupOverlay != nullptr)
        return;
    auto safe = juce::Component::SafePointer<MainComponent> (this);
    startpageui::Host host;
    for (int i = 0; i < recent.getNumFiles(); ++i)
    {
        const auto f = recent.getFile (i);
        startpage::Recent r;
        r.path = f.getFullPathName().toStdString();
        r.name = f.getFileNameWithoutExtension().toStdString();
        r.folder = f.getParentDirectory().getFullPathName().toStdString();
        r.exists = f.existsAsFile();
        r.modifiedMs = r.exists ? f.getLastModificationTime().toMilliseconds() : 0;
        r.bytes = r.exists ? f.getSize() : 0;
        host.recent.push_back (std::move (r));
    }
    const auto entries = startfrom::entries();
    for (const auto& e : entries)
    {
        host.templates.push_back (e.name);
        using Kind = startfrom::Entry::Kind;
        // round 190yl (C-startPage 3f016d): a template's own line, as the New project window has it
        const auto own = e.kind == Kind::lynxDefault || e.kind == Kind::builtIn ? templateChoiceDescription (e.choice) : juce::String();
        host.templateDetails.push_back (own.isNotEmpty() ? own
                                        : e.kind == Kind::demo ? tr ("Demo song") : e.kind == Kind::lynxDefault ? tr ("SoundMentor's default project")
                                        : e.kind == Kind::builtIn ? tr ("Template") : tr ("Your template"));
    }
    // issue #418 (round 190vm): the user's order of these entries, one name a line in the settings folder
    if (persistent)
    {
        juce::StringArray lines;
        lines.addLines (safewrite::loadTextLatest (platform::settingsFile ("start-page-order.txt")));
        lines.removeEmptyStrings();
        for (const auto& l : lines)
            host.templateOrder.push_back (l.toStdString());
        host.saveOrder = [] (const std::vector<std::string>& order) {
            juce::StringArray lines;
            for (const auto& n : order)
                lines.add (lynx::utf8text::toJuce (n));
            const auto file = platform::settingsFile ("start-page-order.txt");
            if (lines.isEmpty())
                safewrite::removeSetting (file);
            else
                safewrite::saveSetting (file, lines.joinIntoString ("\n"));
        };
    }
    const auto closeThen = [safe] (std::function<void (MainComponent&)> then) {
        juce::MessageManager::callAsync ([safe, then = std::move (then)] { // (the page's own button is still running)
            if (safe == nullptr)
                return;
            safe->setupOverlay.reset();
            if (safe->isShowing())
                safe->grabKeyboardFocus();
            if (then)
                then (*safe);
        });
    };
    host.close = [closeThen] { closeThen ({}); };
    // round 190yl (audit C-startPage 907248): the recent rows' menu
    host.forget = [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::String& path) {
        if (safe != nullptr)
            safe->forgetRecent (juce::File (path));
    };
    host.locate = [closeThen] (const juce::String& path) {
        closeThen ([path] (MainComponent& m) { m.locateRecent (juce::File (path)); });
    };
    host.open = [closeThen] (const juce::String& path) {
        closeThen ([path] (MainComponent& m) {
            const juce::File file (path);
            if (! file.existsAsFile())
            {
                // round 190yl (audit C-startPage 907248): a moved project offers its way out, not only the alert
                juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                                  .withIconType (juce::MessageBoxIconType::WarningIcon)
                                                  .withTitle (tr ("Open"))
                                                  .withMessage (tr ("{0} is no longer there.", { file.getFullPathName() }))
                                                  .withButton (tr ("Locate..."))
                                                  .withButton (tr ("Remove from the list"))
                                                  .withButton (tr ("Cancel")),
                                              [safe = juce::Component::SafePointer<MainComponent> (&m), file] (int result) {
                                                  if (safe == nullptr)
                                                      return;
                                                  if (result == 1)
                                                      safe->locateRecent (file);
                                                  else if (result == 2)
                                                      safe->forgetRecent (file);
                                              });
                return;
            }
            m.confirmDiscard ([safe = juce::Component::SafePointer<MainComponent> (&m), file] {
                if (safe != nullptr)
                    safe->openFile (file);
            });
        });
    };
    host.newProject = [closeThen] { closeThen ([] (MainComponent& m) { m.newProject (true); }); };
    // round 190zg-A (audit C-startPage 379581): FL 2026's task starters, its titles and lines (its templates' .nfo files,
    // Data/Templates/Utility/*; shot 190ob raw/s01-flstart.png)
    {
        const std::pair<const char*, const char*> tasks[] = {
            { TR_NOOP ("Launch Loop Starter"), TR_NOOP ("Create the ideal loop and set your track in motion") },
            { TR_NOOP ("Create a chord progression"), TR_NOOP ("Lay the foundation and set the mood of your track with piano, bass, lead, and drums.") },
            { TR_NOOP ("Remix a song"), TR_NOOP ("Split music into vocals, instruments bass and drums.") },
            { TR_NOOP ("Record Audio"), TR_NOOP ("Select an audio input and start recording in the Playlist.") } };
        for (int t = 0; t < (int) std::size (tasks); ++t)
            host.tasks.push_back ({ tr (tasks[t].first), tr (tasks[t].second), [closeThen, t] { closeThen ([t] (MainComponent& m) { m.runStartTask (t); }); } });
    }
    host.openDialog = [closeThen] { closeThen ([] (MainComponent& m) { m.chooseFileToOpen(); }); };
    host.newFromTemplate = [closeThen, entries] (int index) {
        if (index < 0 || index >= (int) entries.size())
            return;
        closeThen ([entry = entries[(std::size_t) index]] (MainComponent& m) {
            m.confirmDiscard ([safe = juce::Component::SafePointer<MainComponent> (&m), entry] {
                if (safe == nullptr)
                    return;
                if (auto song = startfrom::songOf (entry))
                    safe->startNewProject (std::move (*song), {});
                else
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, tr ("New from template"),
                                                            ui::couldNotOpenText (templateFileOf (entry.choice), tr ("{0} could not be opened.", { entry.name })));
            });
        });
    };
    // round 191u (round 2, item b1): the "Did you know" strip, and "Choose a layout" among the ways to start
    addStartPageSuggestions (host);
    host.tryIt = [closeThen] (const juce::String& id) {
        closeThen ([id] (MainComponent& m) {
            if (const auto* f = featuremap::find (id.toStdString()))
                m.runTryIt (f->tryIt);
        });
    };
    if (discover::startSuggestions)
        host.tasks.push_back ({ tr ("Choose a layout"), tr ("Pattern, Clip-launch or Simple: pick the one that fits how you work."),
                                [closeThen] { closeThen ([] (MainComponent& m) { m.showWelcomeCard (false); }); } });
    host.showAtStart = startpage::enabled();
    host.setShowAtStart = [safe] (bool on) {
        startpage::setEnabled (on);
        if (safe != nullptr)
            safe->saveUiSettings();
    };
    setupOverlay = startpageui::makeOverlay (std::move (host));
    addAndMakeVisible (*setupOverlay);
    setupOverlay->setBounds (getLocalBounds());
    setupOverlay->toFront (true);
    hostSetupOverlayNatively();
}

// issue #449 (round 190xm): the Start page action shows the page, or closes it when it is up (as its × does)
bool MainComponent::isStartPageShowing() const
{
    return setupOverlay != nullptr && setupOverlay->getComponentID() == "startpage.overlay";
}

void MainComponent::closeStartPage()
{
    if (! isStartPageShowing())
        return;
    setupOverlay.reset();
    if (isShowing())
        grabKeyboardFocus();
}

// Reskin Pass 3 (the SoundMentor world): the lobby in the Start page's overlay slot — the first screen after
// the splash. The Studio is the DAW behind it (closing the lobby is the whole action, as the Start page's
// closeStartPage path); Projects swaps the lobby for today's Start page, so recent projects and templates
// stay one click away. Never over the welcome card / setup wizard or another overlay (showStartPage's rule).
void MainComponent::showLobby (bool atArrival)
{
    if (setupOverlay != nullptr)
        return;
    auto safe = juce::Component::SafePointer<MainComponent> (this);
    const auto leaveLobby = [safe] (std::function<void (MainComponent&)> then) {
        juce::MessageManager::callAsync ([safe, then = std::move (then)] { // (the lobby's own click is still running)
            if (safe == nullptr)
                return;
            if (safe->isLobbyShowing())
                safe->setupOverlay.reset();
            if (safe->isShowing())
                safe->grabKeyboardFocus();
            if (then)
                then (*safe);
        });
    };
    lobbyui::Host host;
    // SoundMentor v7: the lobby greets the member by their artist name when signed in, and its
    // account chip (the member's live state, read at paint time) opens the account panel.
    if (cloudclient::signedIn())
    {
        const auto profile = cloudclient::account().profile;
        host.userName = juce::String (profile.artistName.empty() ? profile.displayName : profile.artistName);
    }
    host.accountLabel = [] {
        if (! cloudclient::signedIn())
            return juce::String (tr ("SIGN IN"));
        const auto profile = cloudclient::account().profile;
        const auto name = juce::String (profile.artistName.empty() ? profile.displayName : profile.artistName);
        return name.isNotEmpty() ? name : juce::String (tr ("MY ACCOUNT"));
    };
    host.openAccount = [safe] {
        juce::MessageManager::callAsync ([safe] { // (the lobby's own click is still running)
            if (safe != nullptr)
                safe->showAccount();
        });
    };
    host.enterStudio = [leaveLobby] { leaveLobby ({}); };
    host.close = [leaveLobby] { leaveLobby ({}); };
    host.openProjects = [leaveLobby] { leaveLobby ([] (MainComponent& m) { m.showStartPage(); }); };
    // Mentor v1: the guided arrival — the lobby can open straight on the genres page, and a template
    // choice (or "start from scratch") lands as a new project once the lobby has closed.
    host.startAtArrival = atArrival;
    host.startGuided = [leaveLobby] (int genre, int templ) {
        leaveLobby ([genre, templ] (MainComponent& m) { m.startGuidedProject (genre, templ); });
    };
    // SoundMentor v6 (2026-12-29): every door of the World is a real room now. A door's click leaves
    // the lobby and opens that room in the same overlay slot; door 0 is the Studio itself, where
    // leaving the lobby IS the whole action (as enterStudio above).
    host.enterRoom = [leaveLobby] (int room) {
        leaveLobby ([room] (MainComponent& m) { if (room > 0) m.showRoom (room); });
    };
    setupOverlay = lobbyui::makeOverlay (std::move (host));
    addAndMakeVisible (*setupOverlay);
    setupOverlay->setBounds (getLocalBounds());
    setupOverlay->toFront (true);
    hostSetupOverlayNatively();
}

// Mentor v1: the guided arrival's landing. The project the arrival built — the genre template with its
// tempo, its channels on their own tracks and its structure drawn as markers, or the empty Linear
// template from scratch — becomes the working project, through the same unsaved-changes guard as
// File › New (confirmDiscard) and the same start path (startNewProject).
void MainComponent::startGuidedProject (int genre, int templ)
{
    auto song = templ < 0 ? mentortemplates::buildScratchSong()
                          : mentortemplates::buildSong (genre, templ);
    confirmDiscard ([this, song = std::move (song)]() mutable {
        startNewProject (std::move (song), {});
    });
}

// SoundMentor v7 (2026-12-30): the account panel floats over the lobby (its own overlay member,
// not the lobby's slot: the lobby stays alive underneath and its account chip re-reads the
// member's state at the next paint — closeAccount repaints it so the chip and the greeting are
// never stale after a sign-in).
void MainComponent::showAccount()
{
    if (accountOverlay != nullptr)
        return;
    accountui::Host host;
    auto safe = juce::Component::SafePointer<MainComponent> (this);
    host.close = [safe] {
        juce::MessageManager::callAsync ([safe] {
            if (safe != nullptr)
                safe->closeAccount();
        });
    };
    accountOverlay = accountui::makePanel (std::move (host));
    addAndMakeVisible (*accountOverlay);
    accountOverlay->setBounds (getLocalBounds());
    accountOverlay->toFront (true);
}

void MainComponent::closeAccount()
{
    accountOverlay.reset();
    if (setupOverlay != nullptr)
        setupOverlay->repaint(); // the lobby's chip + greeting re-read the member's state
    if (isShowing())
        grabKeyboardFocus();
}

bool MainComponent::isLobbyShowing() const
{
    return setupOverlay != nullptr && setupOverlay->getComponentID() == "lobby.overlay";
}

void MainComponent::closeLobby()
{
    if (! isLobbyShowing())
        return;
    setupOverlay.reset();
    if (isShowing())
        grabKeyboardFocus();
}

// SoundMentor v6 (2026-12-29, Mauricio: "quiero ver todo, quiero ver el Vocal Booth, absolutamente
// todo"): a room of the World, hosted in the lobby's overlay slot. Each room works on the LOCAL
// side in full (the core models under src/core/: VocalBooth, ArtworkLab, BrandingBooth,
// PhotoshootRoom, WeaponsVault, FilterMatch, MarketingRoom, CommunityFeed); what only the
// SoundMentor cloud can do stays an honest, labelled edge inside the room itself. A room leaves
// through its globe — backToWorld lands on the lobby, never in a dead end — and two bridges lead
// INTO the Studio: a Vocal Booth hum becomes a real pattern on a real channel, and a Weapon opens
// on the Playlist through the same code path as a file drop.
void MainComponent::showRoom (int roomIndex)
{
    if (roomIndex <= 0 || setupOverlay != nullptr)
        return;
    roomsui::Host host;
    auto safe = juce::Component::SafePointer<MainComponent> (this);
    host.backToWorld = [safe] {
        juce::MessageManager::callAsync ([safe] { // (the room's own click is still running)
            if (safe == nullptr)
                return;
            safe->closeRoom();
            safe->showLobby();
        });
    };
    host.projectStats = [this] {
        const auto& song = engine.getSong();
        filtermatch::ProjectStats stats;
        stats.bpm = song.bpm;
        stats.tracks = (int) song.playlistTracks.size();
        stats.clips = (int) song.playlist.size();
        std::int64_t end = 0;
        for (const auto& clip : song.playlist)
            end = std::max (end, clip.start + clip.length);
        const auto barTicks = (std::int64_t) ppq * (std::int64_t) std::max (1, song.beatsPerBar);
        stats.bars = (int) ((end + barTicks - 1) / barTicks);
        long notes = 0;
        for (const auto& pattern : song.patterns)
            notes += (long) pattern.notes.size();
        stats.notes = (int) std::min (notes, 1000000000L);
        stats.sections = (int) song.markers().size();
        for (const auto& channel : song.channels)
        {
            const auto name = juce::String (channel.name).toLowerCase();
            if (name.contains ("vocal") || name.contains ("vox") || name.contains ("voice"))
                stats.hasVocal = true;
        }
        return stats;
    };
    host.projectTitle = [this] {
        const auto& info = engine.getSong().info;
        if (! info.title.empty())
            return juce::String (info.title);
        if (currentFile.existsAsFile())
            return currentFile.getFileNameWithoutExtension();
        return juce::String ("Untitled");
    };
    host.artistName = [this] { return juce::String (engine.getSong().info.author); };
    auto roomsFolder = PluginHost::settingsFolder().getChildFile ("rooms");
    roomsFolder.createDirectory();
    host.dataFolder = roomsFolder;
    host.sendMelodyToStudio = [this] (const std::vector<int>& notes, const juce::String& line) {
        if (notes.empty())
            return;
        closeRoom();
        const auto name = (line.isNotEmpty() ? line : juce::String ("Vocal hum")).substring (0, 40);
        ChannelDef channel;
        channel.instrument = InstrumentKind::synth; // the house basic synth sings the hum back
        channel.name = name.toStdString();
        const auto index = rack.addChannel (std::move (channel), false);
        if (index < 0)
            return;
        engine.setSelectedChannel (index);
        int patternIndex = -1;
        engine.editSong ([&] (Song& s) {
            Pattern pattern;
            pattern.name = name.toStdString();
            std::int64_t tick = 0;
            for (const auto key : notes)
            {
                Note note;
                note.channel = index;
                note.key = juce::jlimit (0, 127, key);
                note.start = tick;
                note.length = ppq; // one quarter per hummed note: the line, at reading pace
                pattern.notes.push_back (note);
                tick += ppq;
            }
            patternIndex = (int) s.patterns.size();
            s.patterns.push_back (std::move (pattern));
        });
        if (patternIndex >= 0)
        {
            selectPattern (patternIndex);
            openPianoRoll(); // land looking at the hum, ready to shape it
        }
    };
    host.importAudioToStudio = [this] (const juce::String& path) {
        if (path.isEmpty())
            return;
        closeRoom();
        showPanel (Panel::playlist);
        juce::StringArray files;
        files.add (path);
        playlist.placeFilesAtPlayhead (files); // (the drop's own code path, as File › Import audio)
    };
    setupOverlay = roomsui::makeRoom (roomIndex, std::move (host));
    if (setupOverlay == nullptr)
        return;
    setupOverlay->setComponentID ("room.overlay");
    addAndMakeVisible (*setupOverlay);
    setupOverlay->setBounds (getLocalBounds());
    setupOverlay->toFront (true);
    hostSetupOverlayNatively();
}

bool MainComponent::isRoomShowing() const
{
    return setupOverlay != nullptr && setupOverlay->getComponentID() == "room.overlay";
}

void MainComponent::closeRoom()
{
    if (! isRoomShowing())
        return;
    setupOverlay.reset();
    if (isShowing())
        grabKeyboardFocus();
}

void MainComponent::applyWelcomeChoice (Choice choice)
{
    onboarding::answer (onboard, choice);
    saveOnboarding();
    if (choice == Choice::none) // Skip / × / Esc: the Pattern layout as it is, nothing started
    {
        updateEmptyHint();
        return;
    }
    const auto style = onboarding::layoutFor (choice);
    if (style == layoutstyle::Style::simple)
        markSimpleWelcomeSeen (simpleWorkflow.get(), persistent);
    if (style != layoutStyle || (style == layoutstyle::Style::simple && simpleWorkflow == nullptr))
    {
        setLayoutStyle (style); // (the runtime switch, as View › Layout style: F3 of the 190nj study)
        saveUiSettings();
    }
    // round 191u (item d1, owner decision O5): the choice's plugin-window default (Live and the timeline DAWs float them)
    if (onboarding::detachFor (choice) != engine.detachesNewPlugins())
        setDetachNewPlugins (onboarding::detachFor (choice));
    switch (onboarding::starterFor (choice))
    {
        case onboarding::Starter::starterBeat:
            if (simpleWorkflow != nullptr && simpletracks::isEmptySong (engine.getSong()))
            {
                simpleWorkflow->doTourStep (tour::beat); // (Simple's own starter: a Drums track with a beat, its tempo)
                const auto& song = engine.getSong();
                for (int t = (int) song.playlistTracks.size() - 1; t >= 0; --t)
                    if (simpletracks::kindOf (song, t) == simpletracks::Kind::drums)
                    {
                        playlist.selectTrack (t);
                        simpleWorkflow->trackSelected (t); // (its Drum Machine in the dock)
                        break;
                    }
            }
            break;
        case onboarding::Starter::newTrackCard:
            if (simpleWorkflow != nullptr && simpletracks::isEmptySong (engine.getSong()) && ! simpleWorkflow->isChooserShowing())
                simpleWorkflow->showChooser();
            break;
        case onboarding::Starter::tour:
            if (simpleWorkflow != nullptr)
                simpleWorkflow->startOrContinueTour();
            break;
        default:
            break;
    }
    // the Mixer of the timeline group comes up with the first track (coordinator 190np: shown at once, it covered the
    // New-track card); F9 shows it any time before that
    mixerAfterFirstTrack = onboarding::showsMixer (choice) && simpletracks::isEmptySong (engine.getSong());
    if (onboarding::showsMixer (choice) && ! mixerAfterFirstTrack)
        showPanel (Panel::mixer);
    if (! onboarding::next3 (choice).empty())
        showGettingStarted();
    updateEmptyHint();
}

void MainComponent::setDetachNewPlugins (bool on)
{
    engine.setDetachNewPlugins (on);
    setEditorsDetached (on); // (round 190ev: LYNX's own editor windows follow FL's option too)
    saveUiSettings();
}

// Round 191u (item c1): Help › Work like ▸. The welcome card's choice without its starters: the layout and the plugin
// windows, remembered as the card's answer, and a hint naming both.
void MainComponent::applyWorkLike (Choice choice)
{
    if (choice == Choice::none)
        return;
    onboarding::answer (onboard, choice);
    onboard.next3Hidden = true; // (no Next-3 card: Help › Getting started still shows it)
    saveOnboarding();
    const auto style = onboarding::layoutFor (choice);
    if (style == layoutstyle::Style::simple)
        markSimpleWelcomeSeen (simpleWorkflow.get(), persistent);
    if (style != layoutStyle || (style == layoutstyle::Style::simple && simpleWorkflow == nullptr))
    {
        setLayoutStyle (style);
        saveUiSettings();
    }
    if (onboarding::detachFor (choice) != engine.detachesNewPlugins())
        setDetachNewPlugins (onboarding::detachFor (choice));
    if (platform::testMode())
        platform::testModeLog ("work like " + juce::String (onboarding::choiceId (choice)) + ": layout " + juce::String ((int) style)
                               + ", detach " + juce::String (engine.detachesNewPlugins() ? 1 : 0));
    const auto who = tr (onboarding::workLikeTitle (choice)), layoutName = tr (discover::layoutShortName (style));
    ui::postHint ({ engine.detachesNewPlugins() ? tr ("Now working like {0}: the {1} layout, and plugin windows float.", { who, layoutName })
                                                : tr ("Now working like {0}: the {1} layout, and plugin windows stay docked.", { who, layoutName }),
                    {} },
                  5000);
    updateEmptyHint();
}

juce::PopupMenu MainComponent::workLikeMenu()
{
    juce::PopupMenu menu;
    const auto chosen = onboarding::chosen (onboard);
    for (const auto c : onboarding::workLikeOrder)
        menu.addItem (tr (onboarding::workLikeTitle (c)), true, c == chosen && onboarding::layoutFor (c) == layoutStyle,
                      [safe = juce::Component::SafePointer<MainComponent> (this), c] {
                          if (safe != nullptr)
                              safe->applyWorkLike (c);
                      });
    return menu;
}

// --- Next: 3 things to try ----------------------------------------------------------------------------------------------
void MainComponent::showGettingStarted()
{
    auto choice = onboarding::chosen (onboard);
    if (onboarding::next3 (choice).empty())
        choice = onboarding::choiceForLayout (layoutStyle);
    if (onboard.next3Hidden)
    {
        onboard.next3Hidden = false;
        saveOnboarding();
    }
    if (next3Card == nullptr)
    {
        next3Card = std::make_unique<onboardui::Next3Card>();
        auto safe = juce::Component::SafePointer<MainComponent> (this);
        next3Card->act = [safe] (onboarding::Item item) {
            juce::MessageManager::callAsync ([safe, item] {
                if (safe != nullptr)
                    safe->next3Act (item);
            });
        };
        next3Card->close = [safe] {
            juce::MessageManager::callAsync ([safe] {
                if (safe != nullptr)
                    safe->hideGettingStarted();
            });
        };
        // round 190rs (G-25, T-8): the layout's own Learn tutorial in the app's language (was the English wiki page)
        next3Card->tutorials = [safe] {
            const auto style = safe != nullptr ? safe->layoutStyle : layoutstyle::Style::pattern;
            const auto slug = style == layoutstyle::Style::clipLaunch ? "learn/clip-launch-tour/"
                              : style == layoutstyle::Style::simple   ? "learn/simple-beat/"
                                                                      : "learn/pattern-tour/";
            lynx::openWebLink (howto::siteUrl (slug));
        };
    }
    if (persistent)
        onboardCtx.plugins = engine.getPluginHost().getKnownPlugins().getNumTypes();
    const auto all = onboarding::tick (onboard, choice, engine.getSong(), onboardCtx);
    next3Card->show (choice, onboard.ticked, all);
    placeOnboardingCards();
}

void MainComponent::hideGettingStarted()
{
    if (next3Card == nullptr)
        return;
    onboardui::removeHosted (*next3Card);
    next3Card.reset();
    if (! onboard.next3Hidden)
    {
        onboard.next3Hidden = true; // (Help › Getting started shows it again)
        saveOnboarding();
    }
}

void MainComponent::next3Act (onboarding::Item item)
{
    using onboarding::Item;
    switch (item)
    {
        case Item::play:
            if (! engine.getTransport().playing.load())
                playStop();
            break;
        case Item::addLoop:
            if (layoutStyle == layoutstyle::Style::simple)
                showLoopsDock();
            else
                showPanel (Panel::browser);
            break;
        case Item::recordVoice:
        case Item::recordAudio:
            if (simpleWorkflow != nullptr && layoutStyle == layoutstyle::Style::simple)
            {
                simpletracks::Request q;
                q.kind = simpletracks::Kind::voice;
                q.input = 0;
                q.inputStereo = false;
                simpleWorkflow->add (std::move (q)); // (armed: Record takes the voice)
            }
            else
                showPanel (Panel::mixer);
            break;
        case Item::steps: showPanel (Panel::channelRack); break;
        case Item::openFlp:
        case Item::openAls: chooseFileToOpen(); break;
        case Item::plugins: showSetupWizard(); break; // (its plugin folders and Scan now)
        case Item::slotClip: showPanel (Panel::browser); break;
        case Item::instrumentTrack:
            if (simpleWorkflow != nullptr && layoutStyle == layoutstyle::Style::simple)
                simpleWorkflow->doTourStep (tour::instrument);
            break;
        case Item::openMixer: showPanel (Panel::mixer); break;
        default: break;
    }
    updateOnboarding();
    placeOnboardingCards();
}

void MainComponent::onboardingTick()
{
    // what the view shows (sticky): the transport ran, the Mixer is up, a clip launched, plugins are known
    auto changed = false;
    const auto set = [&changed] (bool& flag, bool now) {
        if (now && ! flag)
        {
            flag = true;
            changed = true;
        }
    };
    set (onboardCtx.played, engine.getTransport().playing.load());
    set (onboardCtx.mixerShown, workspace.isPanelVisible (Panel::mixer));
    if (const auto* launcher = engine.launcherState())
        set (onboardCtx.sceneLaunched, launcher->anyPlaying.load());
    if (persistent)
        if (const auto known = engine.getPluginHost().getKnownPlugins().getNumTypes(); known != onboardCtx.plugins)
        {
            onboardCtx.plugins = known;
            changed = true;
        }
    if (changed)
        updateOnboarding();
    placeOnboardingCards(); // (the Loops dock or the Simple dock opened or closed: the card stays beside them, never over them)
}

void MainComponent::updateOnboarding()
{
    if (! onboardingOn)
        return;
    if (mixerAfterFirstTrack && ! simpletracks::isEmptySong (engine.getSong()))
    {
        mixerAfterFirstTrack = false;
        if (! workspace.isPanelVisible (Panel::mixer))
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this)] {
                if (safe != nullptr)
                {
                    safe->showPanel (Panel::mixer);
                    safe->placeOnboardingCards();
                }
            });
    }
    if (next3Card != nullptr)
    {
        const auto before = onboard.ticked;
        const auto choice = next3Card->getChoice();
        const auto all = onboarding::tick (onboard, choice, engine.getSong(), onboardCtx);
        const auto wasAll = onboard.ticked == before && all;
        next3Card->show (choice, onboard.ticked, all);
        if (onboard.ticked != before)
        {
            saveOnboarding();
            placeOnboardingCards(); // (the "all done" line makes it taller)
        }
        if (all && ! wasAll) // "Nice, that's the basics": it goes away by itself after a while
            juce::Timer::callAfterDelay (8000, [safe = juce::Component::SafePointer<MainComponent> (this)] {
                if (safe != nullptr && safe->next3Card != nullptr)
                    safe->hideGettingStarted();
            });
    }
    updateEmptyHint();
}

// --- the empty-state hint -----------------------------------------------------------------------------------------------
void MainComponent::updateEmptyHint()
{
    using onboarding::EmptyHint;
    // round 190re (regression sweep): "Nothing to play in Song mode yet" goes as soon as it is no longer true: a project
    // opened, a clip placed, Pattern mode, another layout. It stayed up over a full Playlist until clicked away.
    if (tipCard != nullptr && tipCard->getTip() == onboarding::Tip::songModeEmpty
        && ! onboarding::songModeEmptySignal (engine.getSong().mode == PlayMode::song, engine.getSong(), layoutStyle))
        closeTip();
    auto kind = EmptyHint::none;
    // round 190yv (audit d7af48): the Session's "clips are in the Arrangement" card follows Settings' hint switch too
    clipGridFillHintEnabled() = onboardingOn && ! onboard.hintsOff;
    if (onboardingOn)
    {
        auto simpleCard = false;
        if (simpleWorkflow != nullptr && layoutStyle == layoutstyle::Style::simple)
        {
            const auto* tour = simpleWorkflow->tourForSnapshot();
            simpleCard = simpleWorkflow->isChooserShowing() || simpleWorkflow->isStartFromShowing() || (tour != nullptr && tour->isWelcomeShowing())
                      || simpleWorkflow->tourRunning();
        }
        kind = onboarding::emptyHintFor (layoutStyle, engine.getSong(), simpleCard, ! onboard.hintsOff);
        if (kind == EmptyHint::clipGrid && clipGridView == nullptr)
            kind = EmptyHint::none;
    }
    juce::Component* parent = kind == EmptyHint::clipGrid ? clipGridView.get() : kind == EmptyHint::none ? nullptr : static_cast<juce::Component*> (&playlist);
    if (emptyHint != nullptr && (emptyHint->getKind() != kind || emptyHint->getView() != parent))
    {
        emptyHint->attachTo (nullptr);
        emptyHint.reset();
    }
    if (kind == EmptyHint::none)
        return;
    if (emptyHint == nullptr)
    {
        auto safe = juce::Component::SafePointer<MainComponent> (this);
        const auto later = [safe] (std::function<void (MainComponent&)> fn) {
            return [safe, fn] {
                juce::MessageManager::callAsync ([safe, fn] {
                    if (safe != nullptr)
                        fn (*safe);
                });
            };
        };
        std::vector<onboardui::EmptyHintCard::Button> buttons;
        std::function<juce::Rectangle<int>()> where;
        if (kind == EmptyHint::playlist)
        {
            buttons.push_back ({ tr ("Channel Rack (F6)"), later ([] (MainComponent& m) { m.showPanel (Panel::channelRack); }), "empty.channelRack" });
            buttons.push_back ({ tr ("Open a demo song"), later ([] (MainComponent& m) {
                                     m.confirmDiscard ([safe = juce::Component::SafePointer<MainComponent> (&m)] {
                                         if (safe != nullptr)
                                             safe->startNewProject (demos::make (1), {});
                                     });
                                 }),
                                 "empty.demo" });
            buttons.push_back ({ tr ("Open an .flp project..."), later ([] (MainComponent& m) { m.chooseFileToOpen(); }), "empty.open" });
            where = [this] { return playlist.gridAreaForHints(); };
        }
        else if (kind == EmptyHint::clipGrid)
        {
            buttons.push_back ({ tr ("Browse loops"), later ([] (MainComponent& m) { m.showPanel (Panel::browser); }), "empty.browse" });
            buttons.push_back ({ tr ("Open an .als set..."), later ([] (MainComponent& m) { m.chooseFileToOpen(); }), "empty.open" });
            where = [this] {
                auto* grid = clipGridView.get();
                if (grid == nullptr)
                    return juce::Rectangle<int>();
                auto b = grid->getLocalBounds();
                return b.withHeight (juce::jmax (260, b.getHeight() * 55 / 100));
            };
        }
        else
        {
            buttons.push_back ({ tr ("+ Add track"), later ([] (MainComponent& m) {
                                     if (m.simpleWorkflow != nullptr)
                                         m.simpleWorkflow->showChooser();
                                 }),
                                 "empty.addTrack" });
            buttons.push_back ({ tr ("Open Loops"), later ([] (MainComponent& m) { m.showLoopsDock(); }), "empty.loops" });
            buttons.push_back ({ tr ("First-song tour"), later ([] (MainComponent& m) { m.startFirstSongTourAnywhere(); }), "empty.tour" });
            where = [this] { return playlist.gridAreaForHints(); };
        }
        emptyHint = std::make_unique<onboardui::EmptyHintCard> (kind, std::move (buttons), std::move (where));
    }
    emptyHint->attachTo (parent);
}

// --- Help › First-song tour in every layout -----------------------------------------------------------------------------
void MainComponent::startFirstSongTourAnywhere (bool ask)
{
    // round 190rs (G-11, owner D-5): an FL or Live user who picks the tour is asked before his layout changes
    if (ask && layoutStyle != layoutstyle::Style::simple)
    {
        juce::Component::SafePointer<MainComponent> safe (this);
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, tr ("First-song tour"),
                                            tr ("The first-song tour runs in the Simple layout. Switch to it? (View › Layout brings you back.)"),
                                            tr ("Switch and start"), tr ("Cancel"), nullptr, juce::ModalCallbackFunction::create ([safe] (int result) {
                                                if (result == 1 && safe != nullptr)
                                                    safe->startFirstSongTourAnywhere (false);
                                            }));
        return;
    }
    markSimpleWelcomeSeen (simpleWorkflow.get(), persistent);
    if (layoutStyle != layoutstyle::Style::simple || simpleWorkflow == nullptr)
    {
        setLayoutStyle (layoutstyle::Style::simple); // (the tour's controls are the Simple layout's)
        saveUiSettings();
    }
    if (simpleWorkflow != nullptr)
        simpleWorkflow->startOrContinueTour();
    updateEmptyHint();
}

// --- contextual tips ----------------------------------------------------------------------------------------------------
bool MainComponent::maybeShowTip (onboarding::Tip tip, juce::Component* anchor)
{
    if (! onboardingOn || anchor == nullptr || ! tipGate.canShow (tip, onboard) || setupOverlay != nullptr)
        return false;
    tipGate.shown();
    closeTip();
    tipCard = std::make_unique<onboardui::TipCard> (tip);
    tipAnchor = anchor;
    tipInsideAnchor = false;
    auto safe = juce::Component::SafePointer<MainComponent> (this);
    const auto close = [safe] {
        juce::MessageManager::callAsync ([safe] {
            if (safe != nullptr)
                safe->closeTip();
        });
    };
    tipCard->action = [safe, tip, close] {
        if (safe == nullptr)
            return;
        if (tip == onboarding::Tip::songModeEmpty)
        {
            if (safe->patternModeButton.onClick) // (Pattern mode: the pattern being edited plays)
                safe->patternModeButton.onClick();
        }
        else
            juce::MessageManager::callAsync ([safe] {
                if (safe != nullptr)
                    safe->showAudioSettings();
            });
        close();
    };
    tipCard->gotIt = [safe, tip, close] {
        if (safe == nullptr)
            return;
        onboarding::TipGate::gotIt (safe->onboard, tip);
        safe->saveOnboarding();
        close();
    };
    tipCard->noMore = [safe, close] {
        if (safe == nullptr)
            return;
        onboarding::TipGate::noMoreTips (safe->onboard);
        safe->saveOnboarding();
        close();
    };
    placeOnboardingCards();
    return true;
}

void MainComponent::closeTip()
{
    if (tipCard == nullptr)
        return;
    onboardui::removeHosted (*tipCard);
    tipCard.reset();
    tipAnchor = nullptr;
    tipInsideAnchor = false;
}

// --- round 190qx: the window tips -----------------------------------------------------------------------------------------
namespace
{
howto::Window guideFor (onboarding::Tip tip)
{
    switch (tip)
    {
        case onboarding::Tip::mixerRouting: return howto::Window::mixer;
        case onboarding::Tip::pianoRoll: return howto::Window::pianoRoll;
        case onboarding::Tip::tracker: return howto::Window::tracker;
        case onboarding::Tip::deviceView: return howto::Window::deviceView;
        case onboarding::Tip::automationLanes:
        case onboarding::Tip::songModeEmpty:
        case onboarding::Tip::recordNoInput: break;
    }
    return howto::Window::automation;
}
} // namespace

bool MainComponent::windowTipsPending() const noexcept
{
    if (! onboardingOn || onboard.tipsOff || onboard.hintsOff)
        return false;
    for (int t = (int) onboarding::Tip::mixerRouting; t < onboarding::tipCount; ++t)
        if ((onboard.tipsSeen & (1u << (std::uint32_t) t)) == 0)
            return true;
    return false;
}

bool MainComponent::maybeShowWindowTip (onboarding::Tip tip, juce::Component* window)
{
    if (! onboardingOn || window == nullptr || setupOverlay != nullptr || ! onboarding::TipGate::canShowWindowTip (tip, onboard, tipCard != nullptr))
        return false;
    // once ever: retired as it shows (a gentle tip, never asked again)
    onboarding::TipGate::gotIt (onboard, tip);
    saveOnboarding();
    tipCard = std::make_unique<onboardui::TipCard> (tip);
    tipAnchor = window;
    tipInsideAnchor = true;
    auto safe = juce::Component::SafePointer<MainComponent> (this);
    const auto close = [safe] {
        juce::MessageManager::callAsync ([safe] {
            if (safe != nullptr)
                safe->closeTip();
        });
    };
    tipCard->action = [safe, tip, close] {
        if (safe == nullptr)
            return;
        const auto anchor = safe->tipAnchor;
        close();
        juce::MessageManager::callAsync ([tip, anchor] { howto::show (guideFor (tip), anchor.getComponent()); });
    };
    tipCard->gotIt = [close] { close(); };
    tipCard->noMore = [safe, close] {
        if (safe == nullptr)
            return;
        onboarding::TipGate::noMoreTips (safe->onboard);
        safe->saveOnboarding();
        close();
    };
    placeOnboardingCards();
    return true;
}

void MainComponent::windowTipTick()
{
    if (tipCard != nullptr)
    {
        // a window tip goes with its window
        if (tipInsideAnchor && (tipAnchor == nullptr || ! tipAnchor->isShowing()))
            closeTip();
        return;
    }
    if (mixer.isShowing() && mixer.getWidth() > 300)
        maybeShowWindowTip (onboarding::Tip::mixerRouting, &mixer);
    else if (pianoRoll.isShowing() && pianoRoll.getWidth() > 300)
        maybeShowWindowTip (onboarding::Tip::pianoRoll, &pianoRoll);
    else if (isTrackerOpen())
    {
        if (auto* window = findToolWindow ("tracker"); window != nullptr && window->isShowing())
            maybeShowWindowTip (onboarding::Tip::tracker, window->getContentComponent() != nullptr ? window->getContentComponent() : (juce::Component*) window);
    }
    else if (detailView != nullptr && detailView->isShowing() && detailView->getPage() == DetailView::Page::devices)
        maybeShowWindowTip (onboarding::Tip::deviceView, detailView.get());
}

// --- placing the cards ---------------------------------------------------------------------------------------------------
void MainComponent::placeOnboardingCards()
{
    if (next3Card != nullptr)
    {
        // the lower right of the Playlist (M2): clear of the toolbar, the ruler, the first tracks and the drop lane, and
        // above the Simple dock / Clip-launch detail view (not part of the Playlist's own bounds) and its scroll bar
        auto area = playlist.isShowing() || (! persistent && playlist.isVisible()) ? onboardui::areaIn (*this, playlist) : juce::Rectangle<int>();
        const auto w = onboardui::Next3Card::width, h = next3Card->idealHeight();
        if (area.getWidth() < w + 40 || area.getHeight() < h + PlaylistComponent::toolbarHeight + 60)
            area = getLocalBounds().withTrimmedTop (toolbarHeight);
        auto bounds = juce::Rectangle<int> (area.getRight() - w - 28, area.getBottom() - h - 36, w, h)
                          .constrainedWithin (getLocalBounds().withTrimmedTop (toolbarHeight));
        // never over the Mixer (shown with the timeline choice, or by F9): above it, else at the Playlist's top
        if (mixer.isShowing() || (! persistent && mixer.isVisible()))
            if (const auto m = onboardui::areaIn (*this, mixer).withTrimmedTop (-30); m.intersects (bounds)) // (with its panel's title row)
            {
                const auto top = area.getY() + PlaylistComponent::toolbarHeight + 16;
                bounds.setY (m.getY() - h - 16 >= top ? m.getY() - h - 16 : top);
            }
        onboardui::hostOnTop (*next3Card, *this, bounds);
    }
    if (tipCard != nullptr)
    {
        const auto w = onboardui::TipCard::width, h = tipCard->idealHeight();
        auto bounds = juce::Rectangle<int> (getWidth() / 2 - w / 2, toolbarHeight + 8, w, h);
        if (tipAnchor != nullptr && (tipAnchor->isShowing() || (! persistent && tipAnchor->isVisible())))
        {
            const auto ring = onboardui::areaIn (*this, *tipAnchor);
            const tour::Box r { ring.getX(), ring.getY(), ring.getWidth(), ring.getHeight() };
            const tour::Box all { 0, 0, getWidth(), getHeight() };
            if (const auto p = tour::placeCard (r, all, w, h, 10); p.side != tour::Side::none)
                bounds = { p.card.x, p.card.y, p.card.w, p.card.h };
        }
        if (tipInsideAnchor && tipAnchor != nullptr)
        {
            // (round 190qx) a window tip: inside its window's top-right corner, under the title row; a window of its own
            // (the Tracker) holds the card itself
            auto* host = tipAnchor->getTopLevelComponent() == getTopLevelComponent() ? (juce::Component*) this : tipAnchor.getComponent();
            const auto area = host == this ? onboardui::areaIn (*this, *tipAnchor) : tipAnchor->getLocalBounds();
            bounds = juce::Rectangle<int> (area.getRight() - w - 16, area.getY() + 40, w, h).constrainedWithin (host->getLocalBounds());
            onboardui::hostOnTop (*tipCard, *host, bounds);
            return;
        }
        onboardui::hostOnTop (*tipCard, *this, bounds);
    }
}
} // namespace lynx

namespace lynx
{
void MainComponent::checkRecordTip()
{
    if (! onboardingOn)
        return;
    const auto o = engine.getRecordOptions();
    int inputs = 0;
    if (auto* device = engine.getDeviceManager().getCurrentAudioDevice())
        inputs = device->getActiveInputChannels().countNumberOfSetBits();
    if (onboarding::recordNoInputSignal (o.recordAudio, o.recordNotes, layoutStyle == layoutstyle::Style::simple, inputs, ! engine.getArmedInserts().empty()))
        maybeShowTip (onboarding::Tip::recordNoInput, &recordButton);
}
} // namespace lynx
