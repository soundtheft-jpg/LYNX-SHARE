#pragma once

// SoundMentor v6 (2026-12-29): the rooms of the world — every door of the lobby except The Studio
// (room 0, the DAW itself, which is not a room). Each room is a full-screen overlay in the Lobby's
// language: black veil, the room's name in the header, and the World globe at the top right, ALWAYS
// visible — enter and leave with a button (Mauricio's law). Everything a room can do on this
// machine, it does for real (the cores in core/VocalBooth.h, ArtworkLab.h, BrandingBooth.h,
// PhotoshootRoom.h, WeaponsVault.h, FilterMatch.h, MarketingRoom.h, CommunityFeed.h); what belongs
// to the SoundMentor cloud (the sung render, the live label matching, the members-wide feed) is
// named as the cloud's, in words, inside the room — never faked.
//
// Room indices (the lobby's door order): 1 Vocal Booth · 2 Artwork Lab · 3 Branding Booth ·
// 4 Photoshoot · 5 Unreleased Weapons · 6 The Filter · 7 Marketing · 8 Community.

#include <functional>
#include <memory>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "core/FilterMatch.h"

namespace lynx::roomsui
{
// Everything a room needs from the app around it. The integrator implements this against the
// engine; a room calls nothing else. Any callback may be empty — rooms check before calling.
struct Host
{
    std::function<void()> backToWorld; // leave the room, back to the lobby (the globe)
    std::function<lynx::filtermatch::ProjectStats()> projectStats; // The Filter reads the project
    std::function<juce::String()> projectTitle;
    std::function<juce::String()> artistName;
    juce::File dataFolder; // the rooms' local files live here (takes, feed, kit, vault...)
    std::function<void (const std::vector<int>& notes, const juce::String& line)> sendMelodyToStudio; // Booth: the hum, into the Studio
    std::function<void (const juce::String& filePath)> importAudioToStudio; // Weapons: open this file in the Studio
};

// The room for a door (1..8), as a full-screen overlay component. Room 0 (The Studio) and any
// unknown index return nullptr — the Studio is the host's own surface, not a room.
std::unique_ptr<juce::Component> makeRoom (int roomIndex, Host host);
} // namespace lynx::roomsui
