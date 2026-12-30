#pragma once

// Reskin Pass 3 (the SoundMentor world, vistas/index-v7-lobby-portales2.html): the lobby, the app's first
// screen after the splash — the entrance hall of the SoundMentor world: the world plate, the mark, the
// Mentor's orb with its greeting, and the eight portals with their approved renders, each with its lime
// edge light. The DAW is one room of the world, not the whole app: "The Studio" enters it (the project
// behind stays, as with the Start page's Esc), "Projects" opens today's Start page (recent projects and
// templates keep living there), and the other six rooms stand in the map dimmed "soon" until each room
// exists (Pass 4+, one room per pass). Same Host pattern and overlay slot as the Start page
// (ui/StartPage.h): MainComponent hosts it in setupOverlay and tells them apart by component id.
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
    std::function<void()> enterStudio;  // The Studio: the lobby closes, the DAW behind stays
    std::function<void()> openProjects; // Projects: today's Start page over the DAW
    std::function<void()> close;        // Esc / × on the world page: the lobby closes, the DAW behind stays
    // The guided arrival (Mentor v1): start the project the arrival built. Indices into
    // lynx::mentortemplates::genres(); template < 0 = start from scratch (the empty Linear template).
    std::function<void (int genre, int templ)> startGuided;
    bool startAtArrival = false;        // open on the arrival (genres) page instead of the world page
};

// The lobby over the whole window (the caller adds it over its whole area); Esc = back / close
std::unique_ptr<juce::Component> makeOverlay (Host host);
} // namespace lynx::lobbyui
