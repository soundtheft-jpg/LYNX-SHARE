#include "ui/CloudClient.h"

#include <atomic>
#include <memory>

#include <juce_events/juce_events.h>

// CloudClient: see ui/CloudClient.h. Requests run on a launched thread (juce::URL does the
// platform's own HTTPS/HTTP); answers hop back to the message thread. The account record is read
// lazily from its file on first use and rewritten on every change; all state touches happen on
// the message thread except the raw HTTP itself, which snapshots what it needs (base, token,
// body) before leaving.

namespace lynx::cloudclient
{
namespace
{
const char* const kDefaultBase = "http://24.199.121.181:8642";

struct State
{
    smcloud::Account record;
    bool loaded = false;
};

State& state()
{
    static State s;
    return s;
}

juce::File accountFile()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("SoundMentor");
    dir.createDirectory();
    return dir.getChildFile ("account.txt");
}

void persist()
{
    auto& s = state();
    accountFile().replaceWithText (juce::String (smcloud::serializeAccount (s.record)));
}

void ensureLoaded()
{
    auto& s = state();
    if (s.loaded)
        return;
    s.loaded = true;
    const auto file = accountFile();
    if (file.existsAsFile())
        s.record = smcloud::parseAccount (file.loadFileAsString().toStdString());
}

smcloud::Profile profileFromJson (const juce::var& json, const smcloud::Profile& fallback)
{
    if (! json.isObject())
        return fallback;
    auto p = fallback;
    p.id = (int) json.getProperty ("id", p.id);
    p.email = json.getProperty ("email", juce::String (p.email)).toString().toStdString();
    p.displayName = json.getProperty ("display_name", juce::String (p.displayName)).toString().toStdString();
    p.artistName = json.getProperty ("artist_name", juce::String (p.artistName)).toString().toStdString();
    p.bio = json.getProperty ("bio", juce::String (p.bio)).toString().toStdString();
    p.city = json.getProperty ("city", juce::String (p.city)).toString().toStdString();
    p.genres = json.getProperty ("genres", juce::String (p.genres)).toString().toStdString();
    p.avatarColor = json.getProperty ("avatar_color", juce::String (p.avatarColor)).toString().toStdString();
    return p;
}

// One HTTP round-trip, off the message thread. method: "GET" or "POST" (the profile save rides
// POST by design — see the header). binaryBody, when non-empty, replaces jsonBody as the payload.
struct Request
{
    juce::String method = "GET";
    juce::String path;
    juce::String jsonBody;
    juce::MemoryBlock binaryBody;
    juce::String contentType = "application/json";
    bool withToken = true;
};

Answer perform (const Request& req, const juce::String& base, const juce::String& token)
{
    Answer answer;
    juce::URL url (base + req.path);
    if (req.method == "POST")
    {
        if (req.binaryBody.getSize() > 0)
            url = url.withPOSTData (req.binaryBody);
        else if (req.jsonBody.isNotEmpty())
            url = url.withPOSTData (req.jsonBody);
        else
            url = url.withPOSTData (juce::String ("{}"));
    }
    juce::String headers = "Content-Type: " + req.contentType;
    if (req.withToken && token.isNotEmpty())
        headers += "\r\nAuthorization: Bearer " + token;
    auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                       .withConnectionTimeoutMs (20000)
                       .withExtraHeaders (headers)
                       .withNumRedirectsToFollow (0);
    auto stream = url.createInputStream (options);
    if (stream == nullptr)
        return answer; // status 0: no connection
    if (auto* web = dynamic_cast<juce::WebInputStream*> (stream.get()))
        answer.status = web->getStatusCode();
    answer.body = stream->readEntireStreamAsString();
    answer.ok = answer.status >= 200 && answer.status < 300;
    if (answer.body.isNotEmpty())
        answer.json = juce::JSON::parse (answer.body);
    return answer;
}

void dispatch (Request req, Callback callback)
{
    ensureLoaded();
    const auto base = baseUrl();
    const auto token = juce::String (state().record.token);
    juce::Thread::launch ([req = std::move (req), base, token, callback = std::move (callback)]() mutable {
        auto answer = perform (req, base, token);
        if (answer.status == 401)
        {
            // The server no longer knows this session: forget it locally so every surface falls
            // back to its honest signed-out words instead of retrying a dead token forever.
            juce::MessageManager::callAsync ([] { signOutLocal(); });
        }
        if (callback != nullptr)
            juce::MessageManager::callAsync ([answer, callback = std::move (callback)]() mutable { callback (answer); });
    });
}
} // namespace

juce::String defaultBaseUrl() { return kDefaultBase; }

juce::String baseUrl()
{
    ensureLoaded();
    const auto& custom = state().record.baseUrl;
    return custom.empty() ? juce::String (kDefaultBase) : juce::String (custom);
}

bool signedIn()
{
    ensureLoaded();
    return state().record.signedIn();
}

smcloud::Account account()
{
    ensureLoaded();
    return state().record;
}

void signOutLocal()
{
    ensureLoaded();
    state().record.token.clear();
    state().record.profile = {};
    persist();
}

void signIn (const juce::String& email, const juce::String& password, Callback callback)
{
    Request req;
    req.method = "POST";
    req.path = "/auth/login";
    req.withToken = false;
    req.jsonBody = juce::String (smcloud::loginBody (email.toStdString(), password.toStdString()));
    dispatch (std::move (req), [callback = std::move (callback)] (Answer answer) {
        if (answer.ok)
        {
            auto& s = state();
            s.record.token = answer.json.getProperty ("token", {}).toString().toStdString();
            s.record.profile = profileFromJson (answer.json.getProperty ("profile", {}), s.record.profile);
            persist();
        }
        if (callback != nullptr)
            callback (answer);
    });
}

void registerAccount (const smcloud::Profile& profile, const juce::String& password, Callback callback)
{
    Request req;
    req.method = "POST";
    req.path = "/auth/register";
    req.withToken = false;
    req.jsonBody = juce::String (smcloud::registerBody (profile, password.toStdString()));
    dispatch (std::move (req), [callback = std::move (callback)] (Answer answer) {
        if (answer.ok)
        {
            auto& s = state();
            s.record.token = answer.json.getProperty ("token", {}).toString().toStdString();
            s.record.profile = profileFromJson (answer.json.getProperty ("profile", {}), s.record.profile);
            persist();
        }
        if (callback != nullptr)
            callback (answer);
    });
}

void signOut (Callback callback)
{
    Request req;
    req.method = "POST";
    req.path = "/auth/logout";
    dispatch (std::move (req), [callback = std::move (callback)] (Answer answer) {
        signOutLocal();
        if (callback != nullptr)
            callback (answer);
    });
}

void fetchProfile (Callback callback)
{
    Request req;
    req.path = "/me";
    dispatch (std::move (req), [callback = std::move (callback)] (Answer answer) {
        if (answer.ok)
        {
            auto& s = state();
            s.record.profile = profileFromJson (answer.json, s.record.profile);
            persist();
        }
        if (callback != nullptr)
            callback (answer);
    });
}

void saveProfile (const smcloud::Profile& profile, Callback callback)
{
    Request req;
    req.method = "POST";
    req.path = "/me/profile";
    req.jsonBody = juce::String (smcloud::profileBody (profile));
    dispatch (std::move (req), [callback = std::move (callback), profile] (Answer answer) {
        if (answer.ok)
        {
            auto& s = state();
            s.record.profile = profileFromJson (answer.json, profile);
            persist();
        }
        if (callback != nullptr)
            callback (answer);
    });
}

void fetchMembers (Callback callback)
{
    Request req;
    req.path = "/members";
    dispatch (std::move (req), std::move (callback));
}

void fetchFeed (Callback callback)
{
    Request req;
    req.path = "/feed";
    dispatch (std::move (req), std::move (callback));
}

void createPost (const juce::String& kind, const juce::String& text, const juce::String& wants, Callback callback)
{
    Request req;
    req.method = "POST";
    req.path = "/posts";
    req.jsonBody = juce::String (smcloud::postBody (kind.toStdString(), text.toStdString(), wants.toStdString()));
    dispatch (std::move (req), std::move (callback));
}

void toggleLike (int postId, Callback callback)
{
    Request req;
    req.method = "POST";
    req.path = "/posts/" + juce::String (postId) + "/like";
    dispatch (std::move (req), std::move (callback));
}

void fetchComments (int postId, Callback callback)
{
    Request req;
    req.path = "/posts/" + juce::String (postId) + "/comments";
    dispatch (std::move (req), std::move (callback));
}

void createComment (int postId, const juce::String& text, Callback callback)
{
    Request req;
    req.method = "POST";
    req.path = "/posts/" + juce::String (postId) + "/comments";
    req.jsonBody = juce::String (smcloud::commentBody (text.toStdString()));
    dispatch (std::move (req), std::move (callback));
}

void mintMentorSession (Callback callback)
{
    Request req;
    req.method = "POST";
    req.path = "/session";
    dispatch (std::move (req), std::move (callback));
}

void submitJob (const juce::String& type, const juce::String& filename, const juce::MemoryBlock& body, Callback callback,
                const juce::String& contentType)
{
    Request req;
    req.method = "POST";
    req.path = "/jobs?type=" + juce::URL::addEscapeChars (type, true)
             + "&filename=" + juce::URL::addEscapeChars (filename, true);
    req.binaryBody = body;
    req.contentType = contentType;
    dispatch (std::move (req), std::move (callback));
}

void fetchJob (const juce::String& jobId, Callback callback)
{
    Request req;
    req.path = "/jobs/" + jobId;
    dispatch (std::move (req), std::move (callback));
}

void downloadJobResult (const juce::String& jobId, const juce::File& target, std::function<void (bool, int)> callback)
{
    ensureLoaded();
    const auto base = baseUrl();
    const auto token = juce::String (state().record.token);
    juce::Thread::launch ([base, token, jobId, target, callback = std::move (callback)]() mutable {
        juce::URL url (base + "/jobs/" + jobId + "/result");
        juce::String headers = "Content-Type: application/octet-stream";
        if (token.isNotEmpty())
            headers += "\r\nAuthorization: Bearer " + token;
        auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                           .withConnectionTimeoutMs (60000)
                           .withExtraHeaders (headers)
                           .withNumRedirectsToFollow (0);
        auto stream = url.createInputStream (options);
        int status = 0;
        bool ok = false;
        if (stream != nullptr)
        {
            if (auto* web = dynamic_cast<juce::WebInputStream*> (stream.get()))
                status = web->getStatusCode();
            if (status >= 200 && status < 300)
            {
                target.getParentDirectory().createDirectory();
                juce::FileOutputStream out (target);
                if (out.openedOk())
                {
                    out.setPosition (0);
                    out.truncate();
                    const auto written = out.writeFromInputStream (*stream, -1);
                    out.flush();
                    ok = written > 0;
                }
            }
        }
        if (callback != nullptr)
            juce::MessageManager::callAsync ([ok, status, callback = std::move (callback)]() mutable { callback (ok, status); });
    });
}
} // namespace lynx::cloudclient
