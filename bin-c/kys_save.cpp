#include "kys_backend.h"
#include "kys_content.h"
#include "kys_save.h"
#include "kys_save_payload.h"
#include "kys_native_save.h"
#include "kys_content_io.h"
#include "kys_character.h"
#include <fstream>

namespace kysppc
{

namespace fs = std::filesystem;
struct GameSaveStore::Impl
{
    bool allowLegacyCheckpoints = false;
    fs::path saveDirectory;
    uint64_t legacyContentIdentity = 0;
    std::map<std::string, std::unique_ptr<GameSavePayload>> checkpoints;

};

GameSaveStore::GameSaveStore(const fs::path& directory, bool allowLegacy) : impl(std::make_unique<Impl>())
{
    impl->saveDirectory = directory;
    impl->allowLegacyCheckpoints = allowLegacy;
}
GameSaveStore::~GameSaveStore() = default;
CheckpointReport GameSaveStore::checkpoint(Game& owner, const std::string &label, bool load)
{
    const auto game = owner.view();
    auto &runtime = *impl;
    CheckpointReport rejected{label, load ? "load" : "save", 0, game.legacySaveLineage, {}, {}};
    if (!load)
    {
        rejected.outcome = owner.saveAvailability();
        if (!rejected.outcome.accepted) return rejected;
    }
    if (label.empty() || label.size() > 64 ||
        label.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos)
    {
        rejected.outcome = rejectAction("Checkpoint label must be 1..64 ASCII letters/digits/underscore/hyphen");
        return rejected;
    }
    if (!load)
    {
        if (runtime.checkpoints.size() >= 12 && !runtime.checkpoints.contains(label) && runtime.saveDirectory.empty())
        {
            rejected.outcome = rejectAction("At most 12 memory-only checkpoints; use --save-dir for campaign branches");
            return rejected;
        }
        auto captured = owner.captureSave();
        if (!captured.outcome.accepted) { rejected.outcome = captured.outcome; return rejected; }
        auto snapshot = std::make_unique<GameSavePayload>(std::move(*captured.save));
        if (!runtime.saveDirectory.empty())
        {
            fs::create_directories(runtime.saveDirectory);
            writeGameSave(*snapshot, runtime.saveDirectory / (label + ".kys-save"));
        }
        if (runtime.checkpoints.size() >= 12 && !runtime.checkpoints.contains(label))
            runtime.checkpoints.erase(runtime.checkpoints.begin());
        runtime.checkpoints[label] = std::move(snapshot);
    }
    else
    {
        if (!runtime.checkpoints.contains(label) && !runtime.saveDirectory.empty())
        {
            if (!fs::exists(runtime.saveDirectory / (label + ".kys-save")))
            {
                rejected.outcome = rejectAction("Unknown checkpoint");
                return rejected;
            }
            const auto path = runtime.saveDirectory / (label + ".kys-save");
            std::ifstream input(path, std::ios::binary);
            std::unique_ptr<GameSavePayload> snapshot;
            if (input.peek() == '{') snapshot = std::make_unique<GameSavePayload>(readGameSave(path));
            else
            {
                if (!runtime.legacyContentIdentity) runtime.legacyContentIdentity = fingerprintGameContent(game.content).legacy;
                // Import old checkpoint files in isolation, then apply the same
                // validation and restore contract as a current save.
                snapshot = std::make_unique<GameSavePayload>(readLegacyGameSave(game, path,
                    runtime.legacyContentIdentity, runtime.allowLegacyCheckpoints));
            }
            auto validation = validateGameSave(game, *snapshot);
            if (!validation.accepted) { rejected.outcome = validation; return rejected; }
            if (runtime.checkpoints.size() >= 12) runtime.checkpoints.erase(runtime.checkpoints.begin());
            runtime.checkpoints[label] = std::move(snapshot);
        }
        if (!runtime.checkpoints.contains(label))
        {
            rejected.outcome = rejectAction("Unknown checkpoint");
            return rejected;
        }
        auto restored = owner.restoreSave(*runtime.checkpoints.at(label));
        if (!restored.accepted) { rejected.outcome = restored; return rejected; }
    }
    return {label,
            load ? "load" : "save",
            runtime.checkpoints.at(label)->version,
            game.legacySaveLineage,
            observeGame(game, true, false, game.legacySaveLineage),
            runtime.saveDirectory.empty() ? "in memory; use --save-dir for durable checkpoints" : runtime.saveDirectory.generic_string()};
}

} // namespace kysppc
