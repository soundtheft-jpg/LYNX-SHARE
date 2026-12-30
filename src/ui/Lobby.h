#pragma once

// Reskin Pass 3 (the SoundMentor world, vistas/index-v7-lobby-portales2.html): the lobby, the app's first
// screen after the splash — the entrance hall of the SoundMentor world: the world plate, the mark, the
// Mentor's orb with its greeting, and the portals with their approved renders, each with its lime
// edge light. The DAW is one room of the world, not the whole app: "The Studio" enters it (the project
// behind stays, as with the Start page's Esc), "Projects" opens today's Start page (recent projects and
// templates keep living there). Same Host pattern and overlay slot as the Start page
// (ui/StartPage.h): MainComponent hosts it in setupOverlay and tells them apart by component id.
//
// SoundMentor v6 (2026-12-29): THE NINE DOORS ARE ALL LIVE. Mauricio's order, testing v5 by hand: the
// world has nine doors (the Studio plus Vocal Booth, Artwork Lab, Branding Booth, Photoshoot,
// Unreleased Weapons, The Filter, Marketing and the new ninth door, Community) and every one of them
// opens its room — the v5 map drew eight portals and left seven of them dimmed with a SOON tag, which
// was honest while the rooms did not exist; the v6 builds the rooms, so the lobby now paints all nine
// cells at full opacity, gives every cell hover and a click, and hands the clicked index to the host
// through Host::enterRoom. No dimmed doors, no SOON tags, no fake buttons: what looks clickable opens.
//
// Mentor v1 (2026-12-29): the Mentor is part of the system, present from the start — so the lobby is
// also the guided arrival. Under the greeting, the pill "What are we producing today?" opens the
// arrival inside the lobby: the five genre cards (core/MentorTemplates.h), then the chosen genre's
// templates, then the Studio opens with the project already built — tempo set, channels on their own
// tracks, the structure drawn as markers — or empty, from scratch. Three pages in one overlay:
// world → genres → templates; Esc steps back one page (and closes from the world page, as before).

#include <functional>
#include <memory>

#include <juce_gui_basics/juce_gui_basics.h>

namespace lynx::lobbyui
{
struct Host
{
    juce::String userName;              // the orb's greeting ("Hey {name}"); empty: "Hey there"
    // SoundMentor v6: every portal cell calls this with its room index (0 = The Studio, 1 = Vocal Booth,
    // 2 = Artwork Lab, 3 = Branding Booth, 4 = Photoshoot, 5 = Unreleased Weapons, 6 = The Filter,
    // 7 = Marketing, 8 = Community); the host opens that room. When it is not set, cell 0 falls back to
    // enterStudio below, so an older host keeps working.
    std::function<void (int)> enterRoom;
    std::function<void()> enterStudio;  // The Studio: the lobby closes, the DAW behind stays
    std::function<void()> openProjects; // Projects: today's Start page over the DAW
    std::function<void()> close;        // Esc / × on the world page: the lobby closes, the DAW behind stays
    // The guided arrival (Mentor v1): start the project the arrival built. Indices into
    // lynx::mentortemplates::genres(); template < 0 = start from scratch (the empty Linear template).
    std::function<void (int genre, int templ)> startGuided;
    bool startAtArrival = false;        // open on the arrival (genres) page instead of the world page
    // SoundMentor v7 (2026-12-30): the account chip in the header — the door to the member's
    // session (sign in / create account / profile). accountLabel is read at paint time, so the
    // chip always shows the live state ("SIGN IN", or the member's artist name once signed in);
    // openAccount opens the account panel over the lobby. Both may be unset (the chip then hides).
    std::function<juce::String()> accountLabel;
    std::function<void()> openAccount;
};

// The lobby over the whole window (the caller adds it over its whole area); Esc = back / close
std::unique_ptr<juce::Component> makeOverlay (Host host);
} // namespace lynx::lobbyui
