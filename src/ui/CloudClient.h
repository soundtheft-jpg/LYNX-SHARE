#pragma once

// SoundMentor v7 (2026-12-30): the app's line to the SoundMentor server — accounts, profiles,
// the members-wide Community feed and the cloud jobs (Vocal Booth renders, stem separation),
// plus the Mentor session mint. One process-wide client holding the member's session (the
// account record of core/SoundMentorCloud.h, kept in the app's settings folder); every call is
// asynchronous, answers on the message thread, and tells the truth: unreachable is unreachable,
// a 401 clears the local session so the UI falls back to its honest signed-out state, and no
// call is ever retried silently or faked. The DAW itself never needs any of this (the exit
// clause): signed out, everything local keeps working exactly as it did in v6.

#include <functional>

#include <juce_core/juce_core.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "core/SoundMentorCloud.h"

namespace lynx::cloudclient
{
struct Answer
{
    bool ok = false;      // a 2xx answer with a body we could read
    int status = 0;       // the HTTP status (0: no connection at all)
    juce::String body;    // the raw body
    juce::var json;       // the parsed body when it is JSON
};

using Callback = std::function<void (Answer)>;

// The compiled-in server. The account record may carry another base (a future host); an empty
// record means this one.
juce::String defaultBaseUrl();
juce::String baseUrl();

bool signedIn();
smcloud::Account account(); // a copy of the current record (empty token when signed out)
void signOutLocal();        // forget the session on this machine (no server round-trip)

// Auth. On success the answer's json carries {token, profile} and the client keeps both.
void signIn (const juce::String& email, const juce::String& password, Callback);
void registerAccount (const smcloud::Profile& profile, const juce::String& password, Callback);
void signOut (Callback); // best-effort server logout, then the local session is forgotten either way

// Profile and members.
void fetchProfile (Callback);  // GET /me — refreshes the kept profile on success
void saveProfile (const smcloud::Profile& profile, Callback); // POST /me/profile
void fetchMembers (Callback);  // GET /members

// The Community feed, online.
void fetchFeed (Callback);     // GET /feed
void createPost (const juce::String& kind, const juce::String& text, const juce::String& wants, Callback);
void toggleLike (int postId, Callback);
void fetchComments (int postId, Callback);
void createComment (int postId, const juce::String& text, Callback);

// The Mentor's door: POST /session — the server mints the ephemeral secret (or answers 503
// mentor_not_configured, which the caller shows in words).
void mintMentorSession (Callback);

// Cloud jobs (Vocal Booth / stems): submit a file, poll, fetch the result.
void submitJob (const juce::String& type, const juce::String& filename, const juce::MemoryBlock& body, Callback,
                const juce::String& contentType = "audio/wav");
void fetchJob (const juce::String& jobId, Callback);
void downloadJobResult (const juce::String& jobId, const juce::File& target, std::function<void (bool ok, int status)>);
} // namespace lynx::cloudclient
