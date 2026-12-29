    // SoundMentor's Linear mode, v3 (2026-12-28): the owner's hands-on verdict on build v2 — "está
    // pinchurriento todavía… te había pedido que te aseguraras que fuera igualito a Ableton". The four
    // fixes, checked cold:
    //  (a) the key map: a v1 profile's stale keys.json (an early build wrote every action, defaults
    //      included) no longer pins the FL keys — KeyMap::loadJson treats a restated default as no
    //      override, so the ableton set's core chords are the effective ones (Cmd+D in the Playlist and
    //      the Piano roll, Cmd+U, Cmd+J, Cmd+L, Cmd+R, Cmd+G, Cmd+T, Cmd+Shift+T, Cmd+Shift+M), and a
    //      genuine user override still wins over the set;
    //  (a2) the profile migration (core/LinearMigration): on a scratch profile it backs the stale state
    //      up, removes it, switches Linear mode on, spares the plug-in database, and never runs twice;
    //  (b) THE WORLD: the Studio's toolbar carries the button, visible, and pressing it shows the lobby
    //      (the world was a one-way door: showLobby was only called at start-up);
    //  (c) the Studio's face in Linear mode is arrangement-first: Playlist and Piano Roll shown, Channel
    //      Rack and Mixer out of the face, the workspace's untouched default is the Linear layout, and
    //      the Linear template is a Song-mode project.
    // Included in the app class (--selftest "linear_v3", --linearv3test <report>).
    juce::String linearV3Check()
    {
        using namespace lynx;
        using workspace::Panel;
        juce::StringArray failed;
        const auto expect = [&failed] (const juce::String& what, bool ok, const juce::String& detail = {}) {
            if (! ok)
                failed.add (what + (detail.isEmpty() ? juce::String() : " (" + detail + ")"));
        };

        // --- (a) the key map, cold, as on the owner's Mac ------------------------------------------------
        juce::String staleJson;
        {
            using namespace lynx::keys;
            const oskeys::Platform mac { oskeys::Os::mac, oskeys::Desktop::none };
            const auto coreKeys = [&expect] (const juce::String& label, KeyMap& map) {
                const auto t = [&] (const char* what, Context context, Chord chord, const char* want) {
                    expect (label + ": " + what, map.find (chord, context, false) == want,
                            lynx::utf8text::toJuce (map.find (chord, context, false)));
                };
                t ("Cmd+D duplicates in the Playlist", Context::playlist, { 'D', ctrl }, "playlist.duplicate");
                t ("Cmd+D duplicates in the Piano roll", Context::pianoRoll, { 'D', ctrl }, "pianoRoll.duplicate");
                t ("Cmd+D clones in the Channel rack", Context::channelRack, { 'D', ctrl }, "rack.clone");
                t ("Cmd+U quantizes", Context::pianoRoll, { 'U', ctrl }, "pianoRoll.quickQuantize");
                t ("Cmd+J consolidates", Context::playlist, { 'J', ctrl }, "playlist.consolidateClips");
                t ("Cmd+L loops the selection", Context::playlist, { 'L', ctrl }, "playlist.loopSwitch");
                t ("Cmd+R renames the track", Context::playlist, { 'R', ctrl }, "tracks.rename");
                t ("Cmd+G groups the tracks", Context::playlist, { 'G', ctrl }, "tracks.group");
                t ("Cmd+T inserts an audio track", Context::global, { 'T', ctrl }, "tracks.insertAudio");
                t ("Cmd+Shift+T inserts a MIDI track", Context::global, { 'T', (std::uint8_t) (ctrl | shift) }, "tracks.insertMidi");
                t ("Cmd+Shift+M inserts a MIDI clip", Context::playlist, { 'M', (std::uint8_t) (ctrl | shift) }, "tracks.insertMidiClip");
            };
            staleJson = lynx::utf8text::toJuce (KeyMap (mac).toJson()); // (every action, at its defaults)
            KeyMap pinned (mac);
            expect ("(a) the stale keys.json loads", pinned.loadJson (staleJson.toStdString()));
            pinned.setShortcutSet (ShortcutSet::ableton);
            coreKeys ("(a) stale file", pinned);
            KeyMap fresh (mac);
            fresh.setShortcutSet (ShortcutSet::ableton);
            coreKeys ("(a) fresh profile", fresh);
            KeyMap own (mac);
            expect ("(a) an override file loads", own.loadJson ("{\"playlist.duplicate\": [\"Ctrl+Shift+D\"]}"));
            own.setShortcutSet (ShortcutSet::ableton);
            expect ("(a) a genuine user override still wins", own.find ({ 'D', (std::uint8_t) (ctrl | shift) }, Context::playlist, false) == "playlist.duplicate");
            expect ("(a) Cmd+D stays the user's to give away", own.find ({ 'D', ctrl }, Context::playlist, false).empty());
        }

        // --- (a2) the migration, on a scratch profile ------------------------------------------------------
        {
            const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("lynx-linear-v3-check");
            dir.deleteRecursively();
            dir.getChildFile ("Presets/Plugins").createDirectory();
            dir.getChildFile ("Presets/Plugins/db.txt").replaceWithText ("the plug-in database");
            dir.getChildFile ("keys.json").replaceWithText (staleJson);
            dir.getChildFile ("workspace.txt").replaceWithText ("a saved FL workspace");
            dir.getChildFile ("workspace-pattern.txt").replaceWithText ("a saved FL workspace");
            dir.getChildFile ("ui-options.txt").replaceWithText ("metronome=1\ntrackOnly=0\n");
            const auto report = linearmigration::run (dir.getFullPathName().toStdString());
            expect ("(a2) the migration ran", report.ran);
            expect ("(a2) the stale keys.json is set aside", ! dir.getChildFile ("keys.json").existsAsFile());
            expect ("(a2) the stale workspace is set aside", ! dir.getChildFile ("workspace.txt").existsAsFile()
                                                              && ! dir.getChildFile ("workspace-pattern.txt").existsAsFile());
            expect ("(a2) the old state is backed up, not lost", dir.getChildFile ("pre-linear-v3/keys.json").existsAsFile()
                                                                 && dir.getChildFile ("pre-linear-v3/workspace.txt").existsAsFile());
            expect ("(a2) the plug-in database is untouched", dir.getChildFile ("Presets/Plugins/db.txt").existsAsFile());
            const auto options = dir.getChildFile ("ui-options.txt").loadFileAsString();
            expect ("(a2) Linear mode is switched on", options.contains ("trackOnly=1") && ! options.contains ("trackOnly=0"));
            expect ("(a2) the other options are kept", options.contains ("metronome=1"));
            expect ("(a2) the migration never runs twice", ! linearmigration::run (dir.getFullPathName().toStdString()).ran);
            dir.deleteRecursively();
        }

        // --- (b) + (c) the Studio itself -------------------------------------------------------------------
        const auto wasTrackOnly = trackonly::enabled();
        const auto wasStyle = layoutstyle::current();
        ui::motion::enabled() = false;
        {
            AudioEngine engine (false);
            engine.setSong (Song::makeDefault());
            engine.dispatchPendingMessages();
            MainComponent ui (engine, false);
            ui.setSize (1600, 1000);
            ui.setVisible (true);
            engine.dispatchPendingMessages();
            trackonly::setEnabled (true);
            ui.setLayoutStyle (layoutstyle::Style::pattern);
            engine.dispatchPendingMessages();
            ui.resized();

            expect ("(b) THE WORLD button is on the Studio's toolbar", ui.worldButtonShownForCheck());
            expect ("(b) the lobby is not up yet", ! ui.isLobbyShowing());
            ui.pressWorldButtonForCheck();
            expect ("(b) THE WORLD shows the lobby", ui.isLobbyShowing());
            if (ui.isLobbyShowing())
                ui.closeLobby();

            expect ("(c) the workspace's default is the Linear layout", ui.getWorkspaceForSnapshot().isLinearDefaultLayout());
            ui.resetLayoutForStyle(); // (View › Reset layout: the untouched default, as a cold start builds it)
            engine.dispatchPendingMessages();
            expect ("(c) the Playlist is shown", ui.panelShownForCheck (Panel::playlist));
            expect ("(c) the Piano roll is shown under it", ui.panelShownForCheck (Panel::pianoRoll));
            expect ("(c) the Channel rack is out of the face", ! ui.panelShownForCheck (Panel::channelRack));
            expect ("(c) the Mixer is out of the face", ! ui.panelShownForCheck (Panel::mixer));
            expect ("(c) the Linear template is a Song-mode project", trackonly::linearTemplate().mode == PlayMode::song);
        }
        trackonly::setEnabled (wasTrackOnly);
        layoutstyle::setCurrent (wasStyle);

        return failed.isEmpty() ? juce::String ("OK") : "ERROR " + failed.joinIntoString ("; ");
    }
