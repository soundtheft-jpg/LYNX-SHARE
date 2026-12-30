#pragma once

// SoundMentor Mentor v1 (2026-12-29): the cloud boundary of the Mentor — the line between what the DAW
// does on the producer's machine and what only the SoundMentor cloud can do.
//
// What lives on the cloud side (by design, outside this AGPL fork): the live conversation with the
// Mentor — voice in and out, seeing the screen, the producing-friend brain. What lives here: only the
// contract and an honest stub. NO production endpoint exists yet, so the one session this build can
// create is UnavailableSession: it reports notConfigured, refuses to start and never pretends to talk.
// The app must never fake a live Mentor; the dock says so in words ("not connected in this build").
//
// The contract (docs/MENTOR_CLOUD.md says the same for the platform team):
//   POST   {base}/session            → create a session: { id, wss }   (the member's token in the header)
//   WSS    {base}/session/{id}       → audio up/down + context events both ways, while the session lives
//   DELETE {base}/session/{id}       → end the session
// Context events are small JSON documents (project snapshot, transport state, the guide's current
// hint); the Mentor's side answers with speech and pointing events. The DAW keeps working — fully —
// with no session, no network and no subscription: the cloud is the cherry, never the cake.

#include <memory>
#include <string>

namespace lynx::mentorcloud
{
enum class Status
{
    notConfigured, // no endpoint configured (this build, always)
    connecting,
    live,
    failed,
};

// One live-Mentor session. Speaking and context go through here and nowhere else, so the day the
// cloud ships, the real session lands behind this same interface and nothing else changes.
class Session
{
public:
    virtual ~Session() = default;

    virtual Status status() const = 0;
    virtual bool start() = 0;                              // false: the session did not start
    virtual bool say (const std::string& text) = 0;        // false: nothing was sent
    virtual bool sendContext (const std::string& json) = 0; // false: nothing was sent
    virtual std::string endpointBase() const = 0;          // "" when no endpoint is configured
};

// The honest stub: this build's only session. It exists so the UI can ask and be told the truth.
class UnavailableSession final : public Session
{
public:
    Status status() const override { return Status::notConfigured; }
    bool start() override { return false; }
    bool say (const std::string&) override { return false; }
    bool sendContext (const std::string&) override { return false; }
    std::string endpointBase() const override { return {}; }
};

// The factory the app calls. In this build it ALWAYS returns the unavailable session — even for a
// plausible-looking base — because no production endpoint exists yet; inventing a connection here
// would be faking the product. When the SoundMentor cloud ships its session service, this is the
// one place that learns to build the real session.
inline std::unique_ptr<Session> createSession (const std::string& /*endpointBase*/)
{
    return std::make_unique<UnavailableSession>();
}
} // namespace lynx::mentorcloud
