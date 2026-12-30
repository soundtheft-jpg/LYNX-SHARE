#pragma once

// SoundMentor v6 (2026-12-29): Community — the ninth door — as a local feed. Community is the
// members-only room of the world: a feed of tracks (posts that carry a project's audio), tips, and
// "looking for a singer / collaborator" posts. The shared, members-wide feed is the SoundMentor
// cloud's layer (accounts, sync, the remix battles' judging) and does not exist yet; what this
// header is, is the feed's local half, complete and working on the producer's own machine: posts
// are kept, listed, filtered and moderated HERE, in the exact shape the cloud feed will carry, so
// the room is a working surface today (your posts, your drafts, your moderation) and sync is a
// transport added later, not a redesign. Moderation is a launch requirement (COLLAB-SPEC §9), so
// it is here from the first version: report hides a post pending review, block hides an author
// entirely, and both are the member's own local law, kept with the feed.
//
// Plain data, no JUCE, no network: unit-tested.

#include <algorithm>
#include <string>
#include <vector>

namespace lynx::community
{
enum class PostKind { trackShare, lookingFor, tip };

struct Post
{
    int id = 0;
    std::string author;
    PostKind kind = PostKind::tip;
    std::string text;
    std::string audioPath; // trackShare: the project's audio file ("" = no audio attached)
    std::string wants;     // lookingFor: who is wanted ("a singer", "a remixer"...)
    bool reported = false; // reported: hidden from the feed until reviewed (local moderation)
};

class Feed
{
public:
    // Post to the feed. Returns the new post's id (ids climb from 1 and are never reused).
    int addPost (Post post)
    {
        post.id = nextId++;
        post.reported = false;
        posts.push_back (std::move (post));
        return posts.back().id;
    }

    // The feed as a member sees it: newest first, reported posts hidden, blocked authors hidden.
    std::vector<const Post*> visible() const
    {
        std::vector<const Post*> out;
        for (auto it = posts.rbegin(); it != posts.rend(); ++it)
            if (! it->reported && ! isBlocked (it->author))
                out.push_back (&*it);
        return out;
    }

    // Moderation, the member's own: report hides the post from the feed (pending review), block
    // hides everything that author posts, unblock restores them. Reporting a post that does not
    // exist changes nothing and says so.
    bool report (int id)
    {
        for (auto& p : posts)
            if (p.id == id)
            {
                p.reported = true;
                return true;
            }
        return false;
    }

    void block (const std::string& author)
    {
        if (! author.empty() && ! isBlocked (author))
            blocked.push_back (author);
    }

    void unblock (const std::string& author)
    {
        blocked.erase (std::remove (blocked.begin(), blocked.end(), author), blocked.end());
    }

    bool isBlocked (const std::string& author) const
    {
        return std::find (blocked.begin(), blocked.end(), author) != blocked.end();
    }

    const std::vector<Post>& all() const noexcept { return posts; }
    const std::vector<std::string>& blockedAuthors() const noexcept { return blocked; }

    // The feed kept on this machine, as lines (post lines, then "!" lines for blocked authors;
    // '|' separated, '\' escapes '|' and '\'). Round-trips exactly through parse().
    std::string serialize() const
    {
        std::string out;
        for (const auto& p : posts)
        {
            out += std::to_string (p.id) + "|" + escape (p.author) + "|"
                 + std::string (p.kind == PostKind::trackShare ? "track" : p.kind == PostKind::lookingFor ? "looking" : "tip")
                 + "|" + escape (p.text) + "|" + escape (p.audioPath) + "|" + escape (p.wants)
                 + (p.reported ? "|reported\n" : "|ok\n");
        }
        for (const auto& author : blocked)
            out += "!" + escape (author) + "\n";
        return out;
    }

    static Feed parse (const std::string& text)
    {
        Feed feed;
        std::size_t pos = 0;
        while (pos < text.size())
        {
            const auto end = text.find ('\n', pos);
            const auto line = text.substr (pos, end == std::string::npos ? std::string::npos : end - pos);
            pos = end == std::string::npos ? text.size() : end + 1;
            if (line.empty())
                continue;
            if (line[0] == '!')
            {
                feed.blocked.push_back (unescape (line.substr (1)));
                continue;
            }
            const auto fields = splitEscaped (line);
            if (fields.size() != 7)
                continue;
            Post p;
            p.id = std::stoi (fields[0]);
            p.author = fields[1];
            p.kind = fields[2] == "track" ? PostKind::trackShare : fields[2] == "looking" ? PostKind::lookingFor : PostKind::tip;
            p.text = fields[3];
            p.audioPath = fields[4];
            p.wants = fields[5];
            p.reported = fields[6] == "reported";
            feed.posts.push_back (std::move (p));
            feed.nextId = std::max (feed.nextId, feed.posts.back().id + 1);
        }
        return feed;
    }

private:
    static std::string escape (const std::string& s)
    {
        std::string out;
        for (const auto c : s)
        {
            if (c == '\\' || c == '|')
                out += '\\';
            if (c != '\n')
                out += c;
        }
        return out;
    }

    static std::string unescape (const std::string& s)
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

    static std::vector<std::string> splitEscaped (const std::string& line)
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

    std::vector<Post> posts;
    std::vector<std::string> blocked;
    int nextId = 1;
};
} // namespace lynx::community
