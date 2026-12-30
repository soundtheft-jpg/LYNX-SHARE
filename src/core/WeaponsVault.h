#pragma once

// SoundMentor v6 (2026-12-29): Unreleased Weapons — the vault of the producer's unreleased tracks.
// The room's job is custody, done locally and for real: tracks are copied INTO the vault folder,
// listed from it, playable from it (the room hands the file to the Studio's own audio), and a track
// can be PROTECTED: its file is set read-only and the manifest keeps its size and an integrity hash,
// so any later change to a protected weapon is visible the moment the vault is opened again
// (verify()). The hash is FNV-1a — an integrity check against accidents and tampering hands, not a
// cryptographic signature, and the room says so. No network, no account: the vault is a folder on
// the producer's own machine, and it keeps working with no subscription (the exit clause).

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace lynx::weaponsvault
{
struct Track
{
    std::string fileName; // inside the vault folder
    bool protectedTrack = false;
    std::uint64_t sizeBytes = 0; // as recorded in the manifest (protected tracks)
    std::string hash;            // FNV-1a 64, hex; as recorded in the manifest (protected tracks)
};

// FNV-1a over the file's bytes; "" when the file cannot be read.
inline std::string hashFile (const std::filesystem::path& file)
{
    std::ifstream in (file, std::ios::binary);
    if (! in)
        return {};
    std::uint64_t h = 1469598103934665603ull;
    char buffer[8192];
    while (in)
    {
        in.read (buffer, sizeof (buffer));
        const auto got = (std::size_t) in.gcount();
        for (std::size_t i = 0; i < got; ++i)
        {
            h ^= (std::uint64_t) (unsigned char) buffer[i];
            h *= 1099511628211ull;
        }
    }
    static constexpr char digits[] = "0123456789abcdef";
    std::string out (16, '0');
    for (int i = 15; i >= 0; --i)
    {
        out[(std::size_t) i] = digits[h & 0xf];
        h >>= 4;
    }
    return out;
}

class Vault
{
public:
    explicit Vault (std::filesystem::path folder) : folder (std::move (folder)) {}

    const std::filesystem::path& vaultFolder() const noexcept { return folder; }
    std::filesystem::path manifestPath() const { return folder / ".weapons-manifest.txt"; }
    std::filesystem::path filePath (const std::string& fileName) const { return folder / fileName; }

    // Copy a track into the vault (same file name; a name already in the vault is kept unique with
    // " (2)", " (3)"...). Returns the vault file name, or "" when the copy failed.
    std::string addTrack (const std::filesystem::path& source)
    {
        std::error_code ec;
        std::filesystem::create_directories (folder, ec);
        if (! std::filesystem::exists (source))
            return {};
        auto name = source.filename().string();
        if (name.empty() || name[0] == '.')
            return {};
        auto target = folder / name;
        for (int n = 2; std::filesystem::exists (target); ++n)
        {
            const auto stem = source.stem().string(), ext = source.extension().string();
            name = stem + " (" + std::to_string (n) + ")" + ext;
            target = folder / name;
        }
        if (! std::filesystem::copy_file (source, target, ec))
            return {};
        load();
        return name;
    }

    // Take a track out of the vault (its file is deleted; a protected track must be unprotected
    // first — protection means something). False when the track is not there or is protected.
    bool removeTrack (const std::string& fileName)
    {
        load();
        for (const auto& t : tracks)
            if (t.fileName == fileName && t.protectedTrack)
                return false;
        std::error_code ec;
        if (! std::filesystem::remove (filePath (fileName), ec))
            return false;
        tracks.erase (std::remove_if (tracks.begin(), tracks.end(),
                                      [&] (const Track& t) { return t.fileName == fileName; }),
                      tracks.end());
        save();
        return true;
    }

    // Protect / unprotect a track. Protecting records size + hash in the manifest and sets the file
    // read-only; unprotecting restores write access and drops the record. False when not found.
    bool setProtected (const std::string& fileName, bool protect)
    {
        load();
        for (auto& t : tracks)
        {
            if (t.fileName != fileName)
                continue;
            const auto file = filePath (fileName);
            std::error_code ec;
            if (protect)
            {
                t.sizeBytes = std::filesystem::file_size (file, ec);
                if (ec)
                    return false;
                t.hash = hashFile (file);
                if (t.hash.empty())
                    return false;
                t.protectedTrack = true;
                std::filesystem::permissions (file, std::filesystem::perms::owner_read | std::filesystem::perms::group_read
                                                    | std::filesystem::perms::others_read,
                                              std::filesystem::perm_options::replace, ec);
            }
            else
            {
                t.protectedTrack = false;
                t.sizeBytes = 0;
                t.hash.clear();
                std::filesystem::permissions (file, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write
                                                    | std::filesystem::perms::group_read | std::filesystem::perms::others_read,
                                              std::filesystem::perm_options::replace, ec);
            }
            save();
            return true;
        }
        return false;
    }

    // The vault's contents: every audio file in the folder, with its manifest record where it has
    // one. Reloads from disk, so what the room shows is what is actually there.
    const std::vector<Track>& list()
    {
        load();
        return tracks;
    }

    // Check every protected track against its manifest record. Returns the file names whose size or
    // hash no longer matches (or whose file is gone): the vault's tamper alarm, in plain data.
    std::vector<std::string> verify()
    {
        load();
        std::vector<std::string> broken;
        for (const auto& t : tracks)
        {
            if (! t.protectedTrack)
                continue;
            const auto file = filePath (t.fileName);
            std::error_code ec;
            if (! std::filesystem::exists (file) || std::filesystem::file_size (file, ec) != t.sizeBytes || ec
                || hashFile (file) != t.hash)
                broken.push_back (t.fileName);
        }
        return broken;
    }

private:
    void load()
    {
        tracks.clear();
        // the manifest's records (protected tracks only)
        std::vector<Track> records;
        if (std::ifstream in { manifestPath() })
        {
            std::string line;
            while (std::getline (in, line))
            {
                // name \t size \t hash
                const auto a = line.find ('\t');
                const auto b = a == std::string::npos ? a : line.find ('\t', a + 1);
                if (a == std::string::npos || b == std::string::npos)
                    continue;
                Track t;
                t.fileName = line.substr (0, a);
                t.sizeBytes = std::stoull (line.substr (a + 1, b - a - 1));
                t.hash = line.substr (b + 1);
                t.protectedTrack = true;
                records.push_back (std::move (t));
            }
        }
        // the folder's audio files are the vault's truth; the manifest only annotates them
        std::error_code ec;
        if (! std::filesystem::exists (folder))
            return;
        for (const auto& entry : std::filesystem::directory_iterator (folder, ec))
        {
            if (! entry.is_regular_file())
                continue;
            const auto name = entry.path().filename().string();
            if (name.empty() || name[0] == '.')
                continue;
            Track t;
            t.fileName = name;
            for (const auto& r : records)
                if (r.fileName == name)
                    t = r;
            tracks.push_back (std::move (t));
        }
        std::sort (tracks.begin(), tracks.end(), [] (const Track& a, const Track& b) { return a.fileName < b.fileName; });
    }

    void save() const
    {
        std::error_code ec;
        std::filesystem::create_directories (folder, ec);
        std::ofstream out { manifestPath(), std::ios::trunc };
        for (const auto& t : tracks)
            if (t.protectedTrack)
                out << t.fileName << '\t' << t.sizeBytes << '\t' << t.hash << '\n';
    }

    std::filesystem::path folder;
    std::vector<Track> tracks;
};
} // namespace lynx::weaponsvault
