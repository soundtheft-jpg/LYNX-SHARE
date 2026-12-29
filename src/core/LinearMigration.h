#pragma once

// SoundMentor's Linear mode, profile migration (2026-12-28, the owner's hands-on test of build v2): the
// first Fase 1 builds wrote their defaults into a fresh profile only — a profile carried over from v1
// kept its saved key map and its saved FL workspace, and those won over the Linear defaults (Cmd+D did
// nothing; the Studio opened with the FL desktop). This migration runs once per profile, before any of
// the state it touches is read: the saved key map and the saved workspaces are set aside (backed up,
// never deleted outright) so the Linear key map and the arrangement-first layout rule, and Linear mode
// itself is switched on in the UI options. The plug-in database, the presets and the user's projects
// are NOT touched: only the five files named in run()'s comment change.
//
// Platform-neutral (no JUCE), like the rest of the core: the UI passes the settings folder's path.

#include <string>
#include <vector>

namespace lynx::linearmigration
{
// The migration's version. A profile whose marker file already names this version (or a newer one) is
// left exactly as it is, so a choice the user makes after the migration (Linear mode off, a layout of
// their own, their own keys) is never undone by a later start.
inline constexpr int currentVersion = 3;

struct Report
{
    bool ran = false;                      // false: the profile already carried the marker
    std::vector<std::string> backedUp;     // file names copied into the backup folder
    std::vector<std::string> removed;      // file names removed from the settings folder
};

// Runs the migration over the profile in `settingsFolder` (the folder holding keys.json, ui-options.txt
// and workspace.txt). What it does, in order:
//   1. reads the marker file "linear-migration.txt"; at currentVersion or newer, nothing happens.
//   2. backs up keys.json, workspace.txt and the per-layout workspace files (workspace-pattern.txt,
//      workspace-cliplaunch.txt, workspace-simple.txt) into "pre-linear-v3/" inside the folder
//      (a file already backed up there is kept as it is), then removes the originals, so the next
//      start builds the key map and the workspace from the Linear defaults.
//   3. rewrites ui-options.txt with "trackOnly=1" (Linear mode on), every other line kept as it was;
//      a missing file is created with just that line.
//   4. writes the marker file, so this never runs on the profile again.
// Nothing else in the folder is read or changed. Never throws: a step that fails is skipped and the
// rest still runs (a start must never stop on a migration).
Report run (const std::string& settingsFolder);
} // namespace lynx::linearmigration
