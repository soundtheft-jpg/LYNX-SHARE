#pragma once

// SoundMentor v7 (2026-12-30): the SoundMentor cloud's data shapes and wire builders — the pure
// half of the platform layer (accounts, profiles, the members-wide Community feed, cloud jobs).
// The transport (HTTP through juce::URL, WebSocket through engine/LiveLink) lives in
// ui/CloudClient; this header is plain data and string building, no JUCE, no network: unit-tested.
//
// The honest rule, unchanged from v6: the DAW works fully with no account and no network (the exit
// clause). The cloud is a layer the member signs into from the Lobby; when it is unreachable the
// rooms say "offline" in words and fall back to their local selves. Nothing here pretends a
// connection exists.

#include <string>
#include <vector>

namespace lynx::smcloud
{
// The member's public face inside the world (COLLAB-SPEC §4a: the profile is the member's card).
struct Profile
{
    int id = 0;
    std::string email;       // private: only ever the owner's own
    std::string displayName;
    std::string artistName;
    std::string bio;
    std::string city;
    std::string genres;      // free text, comma separated ("techno, house")
    std::string avatarColor; // "#ccff00"-style hex the app paints the member's disc with
};

// One post of the members-wide feed, in the server's shape. kind mirrors core/CommunityFeed.h's
// PostKind words on the wire: "track" | "looking" | "tip".
struct OnlinePost
{
    int id = 0;
    int authorId = 0;
    std::string author; // the author's artist name, as the server sends it
    std::string kind = "tip";
    std::string text;
    std::string wants; // lookingFor: who is wanted
    int likes = 0;
    bool likedByMe = false;
    int comments = 0;
};

struct OnlineComment
{
    int id = 0;
    std::string author;
    std::string text;
};

// A cloud job (Vocal Booth sung render, stem separation): submitted with a file, polled, and the
// result fetched when done. state is the server's word, shown to the member as-is.
struct JobInfo
{
    int id = 0;
    std::string type;  // "vocal" | "stems"
    std::string state; // "queued_local" | "submitted" | "running" | "completed" | "failed"
    std::string detail; // the server's honest note (e.g. "runpod_not_configured")
};

// --- JSON writing (the requests the app sends) -----------------------------------------------
// Minimal and exact: escape what JSON requires, nothing more. The app parses answers with
// juce::JSON on the UI side; building is string work and lives here so it is testable.

inline std::string jsonEscape (const std::string& s)
{
    std::string out;
    out.reserve (s.size() + 8);
    for (const char c : s)
    {
        switch (c)
        {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if ((unsigned char) c < 0x20)
                {
                    const char* hex = "0123456789abcdef";
                    out += "\\u00";
                    out += hex[((unsigned char) c >> 4) & 0xf];
                    out += hex[(unsigned char) c & 0xf];
                }
                else
                    out += c;
        }
    }
    return out;
}

inline std::string jsonString (const std::string& s) { return "\"" + jsonEscape (s) + "\""; }

// {"email":..,"password":..} for /auth/login; register adds the profile fields.
inline std::string loginBody (const std::string& email, const std::string& password)
{
    return "{\"email\":" + jsonString (email) + ",\"password\":" + jsonString (password) + "}";
}

inline std::string registerBody (const Profile& p, const std::string& password)
{
    return "{\"email\":" + jsonString (p.email)
         + ",\"password\":" + jsonString (password)
         + ",\"display_name\":" + jsonString (p.displayName)
         + ",\"artist_name\":" + jsonString (p.artistName) + "}";
}

inline std::string profileBody (const Profile& p)
{
    return "{\"display_name\":" + jsonString (p.displayName)
         + ",\"artist_name\":" + jsonString (p.artistName)
         + ",\"bio\":" + jsonString (p.bio)
         + ",\"city\":" + jsonString (p.city)
         + ",\"genres\":" + jsonString (p.genres)
         + ",\"avatar_color\":" + jsonString (p.avatarColor) + "}";
}

inline std::string postBody (const std::string& kind, const std::string& text, const std::string& wants)
{
    return "{\"kind\":" + jsonString (kind) + ",\"text\":" + jsonString (text)
         + ",\"wants\":" + jsonString (wants) + "}";
}

inline std::string commentBody (const std::string& text)
{
    return "{\"text\":" + jsonString (text) + "}";
}

// --- The account record kept on this machine ---------------------------------------------------
// One small file in the app's settings folder: base URL, session token, and the member's own
// profile (so the Lobby can greet them before any network round-trip). Lines, '|' separated with
// '\' escaping, in the local feed's own format law (core/CommunityFeed.h). The token is a session
// token the server can revoke (logout), never a password: the password is typed, sent once over
// the wire at login/register, and never written anywhere.

struct Account
{
    std::string baseUrl; // "" = the compiled-in default
    std::string token;
    Profile profile;
    bool signedIn() const noexcept { return ! token.empty(); }
};

inline std::string accountEscape (const std::string& s)
{
    std::string out;
    for (const char c : s)
    {
        if (c == '\\' || c == '|')
            out += '\\';
        if (c != '\n' && c != '\r')
            out += c;
    }
    return out;
}

inline std::string accountUnescape (const std::string& s)
{
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i)
    {
        if (s[i] == '\\' && i + 1 < s.size())
            out += s[++i];
        else
            out += s[i];
    }
    return out;
}

inline std::vector<std::string> accountSplit (const std::string& line)
{
    std::vector<std::string> out;
    std::string current;
    for (std::size_t i = 0; i < line.size(); ++i)
    {
        if (line[i] == '\\' && i + 1 < line.size())
            current += line[++i];
        else if (line[i] == '|')
        {
            out.push_back (current);
            current.clear();
        }
        else
            current += line[i];
    }
    out.push_back (current);
    return out;
}

inline std::string serializeAccount (const Account& a)
{
    const auto& p = a.profile;
    return accountEscape (a.baseUrl) + "|" + accountEscape (a.token) + "|"
         + std::to_string (p.id) + "|" + accountEscape (p.email) + "|"
         + accountEscape (p.displayName) + "|" + accountEscape (p.artistName) + "|"
         + accountEscape (p.bio) + "|" + accountEscape (p.city) + "|"
         + accountEscape (p.genres) + "|" + accountEscape (p.avatarColor) + "\n";
}

inline Account parseAccount (const std::string& text)
{
    Account a;
    const auto end = text.find ('\n');
    const auto line = text.substr (0, end == std::string::npos ? text.size() : end);
    if (line.empty())
        return a;
    const auto f = accountSplit (line);
    if (f.size() != 10)
        return a;
    a.baseUrl = f[0];
    a.token = f[1];
    a.profile.id = std::stoi (f[2]);
    a.profile.email = f[3];
    a.profile.displayName = f[4];
    a.profile.artistName = f[5];
    a.profile.bio = f[6];
    a.profile.city = f[7];
    a.profile.genres = f[8];
    a.profile.avatarColor = f[9];
    return a;
}
} // namespace lynx::smcloud
