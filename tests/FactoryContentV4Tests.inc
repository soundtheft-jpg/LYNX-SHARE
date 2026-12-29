// V4: the SoundMentor Starter Kit (core/FactoryContent.h, matrix row 211 vs Live 12) and the guarantee that every
// kit entry only re-points at content that already exists in the fork — a built-in sound (by index), a Loop Starter
// groove (by genre + preset name) or a factory chain (by index). Kit keys carry "/starter-kit/".

#include <map>
#include <set>
#include <string>

#include "core/ChainPresets.h"
#include "core/FactoryContent.h"
#include "core/LoopStarter.h"
#include "core/SoundLibrary.h"

namespace factoryv4
{
inline bool isKit (const lynx::factorycontent::Item& item) { return item.key.find ("/starter-kit/") != std::string::npos; }

inline std::vector<const lynx::factorycontent::Item*> kitOf (lynx::factorycontent::Kind kind)
{
    std::vector<const lynx::factorycontent::Item*> out;
    for (const auto& item : lynx::factorycontent::items())
        if (isKit (item) && item.kind == kind)
            out.push_back (&item);
    return out;
}
} // namespace factoryv4

TEST (factoryv4_starter_kit_items_present_and_findable)
{
    using namespace factoryv4;
    using lynx::factorycontent::Kind;
    // sounds (one per built-in preset the kit curates)
    for (const auto* key : { "lynx-content/sound/starter-kit/reese-bass", "lynx-content/sound/starter-kit/808-bass",
                             "lynx-content/sound/starter-kit/simple-saw", "lynx-content/sound/starter-kit/supersaw",
                             "lynx-content/sound/starter-kit/tine-epiano", "lynx-content/sound/starter-kit/pad",
                             "lynx-content/sound/starter-kit/warm-fm-pad", "lynx-content/sound/starter-kit/pluck",
                             "lynx-content/sound/starter-kit/bell", "lynx-content/sound/starter-kit/noise-riser" })
    {
        const auto* item = lynx::factorycontent::find (key);
        CHECK (item != nullptr);
        if (item != nullptr)
            CHECK (item->kind == Kind::sound);
    }
    // beats (one per Loop Starter genre)
    for (const auto* key : { "lynx-content/beat/starter-kit/boom bap/LYNX boom 1", "lynx-content/beat/starter-kit/drill/LYNX trap 2",
                             "lynx-content/beat/starter-kit/edm/LYNX four 1", "lynx-content/beat/starter-kit/hip hop/LYNX boom 2",
                             "lynx-content/beat/starter-kit/house/LYNX four 2", "lynx-content/beat/starter-kit/lo-fi/LYNX boom 1",
                             "lynx-content/beat/starter-kit/techno/LYNX four 3", "lynx-content/beat/starter-kit/trap/LYNX trap 1" })
    {
        const auto* item = lynx::factorycontent::find (key);
        CHECK (item != nullptr);
        if (item != nullptr)
            CHECK (item->kind == Kind::beat);
    }
    // chains (one per factory chain the kit curates)
    for (const auto* key : { "lynx-content/chain/starter-kit/Clear Voice", "lynx-content/chain/starter-kit/Tight Kit",
                             "lynx-content/chain/starter-kit/Sub Glue", "lynx-content/chain/starter-kit/Soft Felt",
                             "lynx-content/chain/starter-kit/Canyon", "lynx-content/chain/starter-kit/Old Tape",
                             "lynx-content/chain/starter-kit/Clean Shimmer" })
    {
        const auto* item = lynx::factorycontent::find (key);
        CHECK (item != nullptr);
        if (item != nullptr)
            CHECK (item->kind == Kind::chain);
    }
}

TEST (factoryv4_starter_kit_coverage_minimums)
{
    using namespace factoryv4;
    using lynx::factorycontent::Kind;
    const auto sounds = kitOf (Kind::sound);
    const auto beats = kitOf (Kind::beat);
    const auto chains = kitOf (Kind::chain);
    CHECK ((int) sounds.size() >= 10);
    CHECK ((int) beats.size() >= 8);
    CHECK ((int) chains.size() >= 7);
    // sounds span at least 6 categories (their folders), beats at least 6 genres, chains at least 3 categories
    std::set<std::string> soundFolders, beatGenres, chainFolders;
    for (const auto* item : sounds)
        soundFolders.insert (item->folder);
    for (const auto* item : beats)
        beatGenres.insert (item->genre);
    for (const auto* item : chains)
        chainFolders.insert (item->folder);
    CHECK ((int) soundFolders.size() >= 6);
    CHECK ((int) beatGenres.size() >= 6);
    CHECK ((int) chainFolders.size() >= 3);
    // every kit item is tagged and filed
    for (const auto* item : { &sounds, &beats, &chains })
        for (const auto* entry : *item)
        {
            CHECK (! entry->tags.empty());
            CHECK (! entry->folder.empty());
            CHECK (! entry->name.empty());
        }
}

TEST (factoryv4_starter_kit_references_exist)
{
    using namespace factoryv4;
    using lynx::factorycontent::Kind;
    const auto& builtIn = lynx::soundlib::builtIn();
    const auto& factory = lynx::chains::factory();
    for (const auto* item : kitOf (Kind::sound))
    {
        // the index plays a real built-in sound, and the folder is that sound's category
        CHECK (item->index >= 0 && item->index < (int) builtIn.size());
        if (item->index >= 0 && item->index < (int) builtIn.size())
            CHECK (item->folder == lynx::soundlib::categoryName (builtIn[(std::size_t) item->index].category));
    }
    for (const auto* item : kitOf (Kind::beat))
    {
        // the genre / groove pair is one loopstarter::builtinPresets (genre) really returns
        bool found = false;
        for (const auto& preset : lynx::loopstarter::builtinPresets (item->genre))
            found = found || preset.name == item->preset;
        CHECK (found);
    }
    for (const auto* item : kitOf (Kind::chain))
    {
        // the index applies a real factory chain
        CHECK (item->index >= 0 && item->index < (int) factory.size());
    }
}
