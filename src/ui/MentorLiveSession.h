#pragma once

// SoundMentor v7 (2026-12-30): the live Mentor session — the real conversation, wired at last.
// The SoundMentor server mints an ephemeral OpenAI Realtime client secret for the signed-in
// member (POST {base}/session, the contract of core/MentorCloud.h); this class opens the
// WebSocket straight to OpenAI with that secret (engine/LiveLink: the OS's own TLS, and the
// Bearer header is the ephemeral secret — the member's real key never exists in the app),
// streams the producer's microphone up and the Mentor's voice down, hands the Mentor the
// project context, and turns its point_at calls into the dock's glow through the guide's own
// hints. The Mentor speaks first. It points; it never executes (gate G5): the only tool on the
// session is point_at (core/MentorLive.h), and a call lands as a hint, nothing more.
//
// Honest states, in words, through Host::onStatus: no account ("sign in from the World lobby"),
// the server without an OpenAI key ("not configured on the server"), no microphone, a dropped
// socket. Nothing here fakes a conversation that is not happening.

#include <atomic>
#include <functional>
#include <memory>

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "core/MentorGuide.h"
#include "core/MentorLive.h"

namespace lynx::mentorliveui
{
struct Host
{
    // The project context, read fresh at the start and whenever the dock notices a change.
    std::function<mentorlive::ProjectContext()> context;
    // A point_at landed: light this hint (mentorguide::Hint::none never arrives here).
    std::function<void (mentorguide::Hint)> onPoint;
    // The Mentor's spoken line, as text (the dock shows it under the orb).
    std::function<void (const juce::String&)> onLine;
    // Human status words for the dock's status line ("Live Mentor: listening", and the honest
    // failures). Called on the message thread.
    std::function<void (const juce::String&)> onStatus;
};

class Session final : private juce::Timer,
                      private juce::AudioIODeviceCallback
{
public:
    explicit Session (Host hostIn);
    ~Session() override;

    // Mint + connect (no-op if already running). Reports through Host::onStatus.
    void start();
    void stop();
    bool isRunning() const noexcept { return running.load(); }

private:
    void timerCallback() override;
    void pollSocket();
    void handleEvent (const juce::var& event);
    void sendContext (bool force);
    void startAudio();
    void stopAudio();
    void flushCapture();

    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                           float* const* outputChannelData, int numOutputChannels,
                                           int numSamples, const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

    Host host;
    std::atomic<bool> running { false };
    std::atomic<bool> minting { false };
    // The mint answer arrives asynchronously; this flag (cleared in the destructor) is how the
    // callback knows the session is still there to receive it.
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    struct WsState;
    std::unique_ptr<WsState> ws; // engine/LiveLink connection + its open flag (message thread)

    juce::AudioDeviceManager deviceManager;
    bool audioStarted = false;
    double deviceRate = 48000.0;

    // Capture: mic at the device rate, drained by the timer into 24 kHz appends.
    juce::CriticalSection captureLock;
    std::vector<float> capture;

    // Playback: the Mentor's voice at the device rate, pulled by the device callback.
    juce::AbstractFifo playFifo { 48000 * 8 };
    std::vector<float> playBuffer { (std::size_t) (48000 * 8), 0.0f };

    juce::String lastContextText;
    int ticks = 0;
};
} // namespace lynx::mentorliveui
