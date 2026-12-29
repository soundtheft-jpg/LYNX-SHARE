#include "core/LinearMigration.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace lynx::linearmigration
{
namespace
{
namespace fs = std::filesystem;

std::string readText (const fs::path& file)
{
    std::ifstream in (file, std::ios::binary);
    if (! in)
        return {};
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

bool writeText (const fs::path& file, const std::string& text)
{
    std::ofstream out (file, std::ios::binary | std::ios::trunc);
    if (! out)
        return false;
    out << text;
    return (bool) out;
}

int markerVersion (const fs::path& folder)
{
    const auto text = readText (folder / "linear-migration.txt");
    try
    {
        return text.empty() ? 0 : std::stoi (text);
    }
    catch (...)
    {
        return 0;
    }
}
} // namespace

Report run (const std::string& settingsFolder)
{
    Report report;
    std::error_code ec;
    const fs::path folder (settingsFolder);
    if (settingsFolder.empty() || ! fs::is_directory (folder, ec))
        return report;
    if (markerVersion (folder) >= currentVersion)
        return report;
    report.ran = true;

    // the saved key map and the saved workspaces: backed up first, then removed (never the plug-in
    // database, the presets or anything else in the folder)
    static const char* const stateFiles[] = {
        "keys.json",
        "workspace.txt",
        "workspace-pattern.txt",
        "workspace-cliplaunch.txt",
        "workspace-simple.txt",
    };
    const auto backup = folder / "pre-linear-v3";
    for (const auto* name : stateFiles)
    {
        const auto file = folder / name;
        if (! fs::is_regular_file (file, ec))
            continue;
        fs::create_directories (backup, ec);
        const auto copy = backup / name;
        if (! fs::exists (copy, ec) && fs::copy_file (file, copy, fs::copy_options::none, ec))
            report.backedUp.emplace_back (name);
        if (fs::remove (file, ec))
            report.removed.emplace_back (name);
    }

    // Linear mode on: ui-options.txt keeps every line but its trackOnly one, which becomes 1 (a file
    // that is not there yet is created holding just it)
    {
        const auto file = folder / "ui-options.txt";
        std::string out;
        bool wroteTrackOnly = false;
        std::istringstream lines (readText (file));
        std::string line;
        while (std::getline (lines, line))
        {
            if (! line.empty() && line.back() == '\r')
                line.pop_back();
            const auto key = line.substr (0, line.find ('='));
            if (key == "trackOnly")
            {
                if (! wroteTrackOnly)
                {
                    out += "trackOnly=1\n";
                    wroteTrackOnly = true;
                }
                continue; // (a second trackOnly line would only confuse the reader; the first one rules)
            }
            out += line + "\n";
        }
        if (! wroteTrackOnly)
            out += "trackOnly=1\n";
        writeText (file, out);
    }

    writeText (folder / "linear-migration.txt", std::to_string (currentVersion) + "\n");
    return report;
}
} // namespace lynx::linearmigration
