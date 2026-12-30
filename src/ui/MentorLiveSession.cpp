#include "ui/MentorLiveSession.h"

#include "core/SoundMentorCloud.h"
#include "engine/LiveLink.h"
#include "ui/CloudClient.h"
#include "ui/I18n.h"

// Mentor v7: see ui/MentorLiveSession.h. One session = one minted secret + one WebSocket + one
// audio device opened for the conversation. The timer (10 Hz, message thread) is the session's
// heartbeat: it polls the socket's events, flushes the microphone buffer up, and re-sends the
// project context when it changes. The audio callback only moves samples (capture in, Mentor
// voice out through the fifo); it never allocates and never touches the network.

namespace lynx::mentorliveui
{
struct Session::WsState
{
    livelink::Connection conn;
    bool open = false;
};

Session::Session (Host hostIn) : host (std::move (hostIn)), ws (std::make_unique<WsState>())
{
}

Session::~Session()
{
    alive->store (false);
    stopTimer();
    if (ws != nullptr)
        ws->conn.close();
    stopAudio();
}

void Session::start()
{
    if (running.load() || minting.load())
        return;
    if (! cloudclient::signedIn())
    {
        if (host.onStatus != nullptr)
            host.onStatus (tr ("Live Mentor: sign in from the World lobby to talk"));
        return;
    }
    std::string why;
    if (! livelink::Connection::available (&why))
    {
        if (host.onStatus != nullptr)
            host.onStatus (tr ("Live Mentor: this computer cannot open the connection"));
        return;
    }
    minting = true;
    if (host.onStatus != nullptr)
        host.onStatus (tr ("Live Mentor: connecting..."));
    cloudclient::mintMentorSession ([aliveFlag = alive, this] (cloudclient::Answer answer) {
        // (delivered on the message thread by the cloud client)
        if (! aliveFlag->load())
            return;
        minting = false;
        if (! answer.ok)
        {
            if (host.onStatus != nullptr)
                host.onStatus (answer.status == 503
                                   ? tr ("Live Mentor: not configured on the SoundMentor server yet")
                                   : tr ("Live Mentor: could not reach the SoundMentor server"));
            return;
        }
        const auto secret = answer.json.getProperty ("client_secret", {}).toString();
        const auto wss = answer.json.getProperty ("wss", {}).toString();
        const auto model = answer.json.getProperty ("model", {}).toString();
        if (secret.isEmpty() || wss.isEmpty())
        {
            if (host.onStatus != nullptr)
                host.onStatus (tr ("Live Mentor: the server did not open a session"));
            return;
        }
        running = true;
        ws->open = false;
        ws->conn.open ((wss + "?model=" + model).toStdString(), secret.toStdString(), "SoundMentor/7");
        startTimerHz (10);
    });
}

void Session::stop()
{
    stopTimer();
    if (ws != nullptr)
    {
        ws->conn.close();
        ws->open = false;
    }
    stopAudio();
    running = false;
    if (host.onStatus != nullptr)
        host.onStatus (tr ("Live Mentor: off"));
}

void Session::timerCallback()
{
    ++ticks;
    pollSocket();
    if (running.load() && ws->open)
    {
        flushCapture();
        if (ticks % 20 == 0) // every ~2 s: the context, if it moved
            sendContext (false);
    }
}

void Session::pollSocket()
{
    if (ws == nullptr)
        return;
    for (auto& event : ws->conn.events())
    {
        using Type = livelink::Event::Type;
        if (event.type == Type::opened)
        {
            ws->open = true;
            ws->conn.sendText (mentorlive::sessionUpdateJson());
            sendContext (true);
            ws->conn.sendText ("{\"type\":\"response.create\"}"); // the Mentor speaks first
            startAudio();
            if (host.onStatus != nullptr)
                host.onStatus (tr ("Live Mentor: live - talk to me"));
        }
        else if (event.type == Type::text)
        {
            const auto parsed = juce::JSON::parse (juce::String (event.text));
            if (parsed.isObject())
                handleEvent (parsed);
        }
        else if (event.type == Type::closed)
        {
            ws->open = false;
            running = false;
            stopAudio();
            stopTimer();
            if (host.onStatus != nullptr)
                host.onStatus (tr ("Live Mentor: disconnected"));
        }
    }
}

void Session::handleEvent (const juce::var& event)
{
    const auto type = event.getProperty ("type", {}).toString();

    if (type == "response.output_audio.delta")
    {
        juce::MemoryBlock block;
        block.fromBase64Encoding (event.getProperty ("delta", {}).toString());
        const auto count = block.getSize() / 2;
        if (count == 0)
            return;
        std::vector<float> floats (count);
        mentorlive::pcm16ToFloats ((const std::int16_t*) block.getData(), count, floats.data());
        const auto atDevice = mentorlive::resampleMono (floats.data(), floats.size(), 24000.0, deviceRate);
        int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
        playFifo.prepareToWrite ((int) atDevice.size(), start1, size1, start2, size2);
        const auto written = size1 + size2;
        for (int i = 0; i < size1; ++i)
            playBuffer[(std::size_t) (start1 + i)] = atDevice[(std::size_t) i];
        for (int i = 0; i < size2; ++i)
            playBuffer[(std::size_t) (start2 + i)] = atDevice[(std::size_t) (size1 + i)];
        playFifo.finishedWrite (written);
        return;
    }

    if (type == "response.function_call_arguments.done")
    {
        if (event.getProperty ("name", {}).toString() != "point_at")
            return;
        const auto args = juce::JSON::parse (event.getProperty ("arguments", {}).toString());
        const auto target = args.getProperty ("target", {}).toString().toStdString();
        const auto hint = mentorlive::hintForPointTarget (target);
        const bool pointed = hint != mentorguide::Hint::none;
        if (pointed && host.onPoint != nullptr)
            host.onPoint (hint);
        ws->conn.sendText (mentorlive::functionOutputJson (event.getProperty ("call_id", {}).toString().toStdString(), pointed));
        ws->conn.sendText ("{\"type\":\"response.create\"}"); // and now say it, Mentor
        return;
    }

    if (type == "response.output_audio_transcript.done")
    {
        const auto line = event.getProperty ("transcript", {}).toString();
        if (line.isNotEmpty() && host.onLine != nullptr)
            host.onLine (line);
        return;
    }

    if (type == "error")
    {
        const auto error = event.getProperty ("error", {});
        const auto message = error.getProperty ("message", {}).toString();
        if (host.onStatus != nullptr)
            host.onStatus (tr ("Live Mentor error: ") + (message.isNotEmpty() ? message : tr ("unknown")));
        return;
    }
}

void Session::sendContext (bool force)
{
    if (host.context == nullptr || ws == nullptr || ! ws->open)
        return;
    const auto ctx = host.context();
    const auto text = juce::String (mentorlive::contextText (ctx));
    if (! force && text == lastContextText)
        return;
    lastContextText = text;
    ws->conn.sendText (mentorlive::contextItemJson (ctx));
}

void Session::flushCapture()
{
    std::vector<float> chunk;
    {
        const juce::ScopedLock lock (captureLock);
        if (capture.empty())
            return;
        chunk.swap (capture);
    }
    const auto at24 = mentorlive::resampleMono (chunk.data(), chunk.size(), deviceRate, 24000.0);
    if (at24.empty())
        return;
    const auto pcm = mentorlive::floatsToPcm16 (at24.data(), at24.size());
    juce::MemoryOutputStream b64Stream;
    juce::Base64::convertToBase64 (b64Stream, pcm.data(), pcm.size() * sizeof (std::int16_t));
    const auto b64 = b64Stream.toString();
    ws->conn.sendText (("{\"type\":\"input_audio_buffer.append\",\"audio\":\"" + b64 + "\"}").toStdString());
}

void Session::startAudio()
{
    if (audioStarted)
        return;
    const auto error = deviceManager.initialiseWithDefaultDevices (1, 2);
    if (error.isNotEmpty())
    {
        if (host.onStatus != nullptr)
            host.onStatus (tr ("Live Mentor: no microphone or speakers on this machine"));
        return;
    }
    deviceManager.addAudioCallback (this);
    audioStarted = true;
}

void Session::stopAudio()
{
    if (! audioStarted)
        return;
    deviceManager.removeAudioCallback (this);
    deviceManager.closeAudioDevice();
    audioStarted = false;
}

void Session::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    if (device != nullptr)
        deviceRate = device->getCurrentSampleRate();
    playFifo.reset();
    const juce::ScopedLock lock (captureLock);
    capture.clear();
}

void Session::audioDeviceStopped() {}

void Session::audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                                float* const* outputChannelData, int numOutputChannels,
                                                int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    if (numInputChannels > 0 && inputChannelData[0] != nullptr && numSamples > 0)
    {
        const juce::ScopedLock lock (captureLock);
        capture.insert (capture.end(), inputChannelData[0], inputChannelData[0] + numSamples);
        // never let a silent socket grow the buffer without bound (10 s of mic is plenty)
        const auto maxSamples = (std::size_t) (deviceRate * 10.0);
        if (capture.size() > maxSamples)
            capture.erase (capture.begin(), capture.begin() + (std::ptrdiff_t) (capture.size() - maxSamples));
    }

    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    playFifo.prepareToRead (numSamples, start1, size1, start2, size2);
    const auto available = size1 + size2;
    for (int ch = 0; ch < numOutputChannels; ++ch)
    {
        auto* out = outputChannelData[ch];
        if (out == nullptr)
            continue;
        for (int i = 0; i < size1; ++i)
            out[i] = playBuffer[(std::size_t) (start1 + i)];
        for (int i = 0; i < size2; ++i)
            out[size1 + i] = playBuffer[(std::size_t) (start2 + i)];
        for (int i = available; i < numSamples; ++i)
            out[i] = 0.0f;
    }
    playFifo.finishedRead (available);
}
} // namespace lynx::mentorliveui
