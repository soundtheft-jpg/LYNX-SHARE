#pragma once

// SoundMentor v7 (2026-12-30): the account panel — sign in, create an account, and the member's
// profile, in one card over the World. The Lobby's account chip opens it (MainComponent hosts it
// over the lobby); signing in is what lights up the members-wide Community, the live Mentor and
// the cloud jobs. Everything it does goes through ui/CloudClient and tells the truth in its
// status line: wrong password, taken email, unreachable server — in words, never a spinner that
// lies. The password is typed here and sent once; it is never stored (core/SoundMentorCloud.h).

#include <functional>
#include <memory>

#include <juce_gui_basics/juce_gui_basics.h>

namespace lynx::accountui
{
struct Host
{
    std::function<void()> close; // the panel is done (the host removes it)
};

std::unique_ptr<juce::Component> makePanel (Host host);
} // namespace lynx::accountui
