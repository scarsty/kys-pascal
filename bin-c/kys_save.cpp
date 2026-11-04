#include "kys_runtime.h"
#include "kys_save.h"
#include "kys_save_payload.h"
#include "kys_native_save.h"
#include "kys_content_io.h"
#include "kys_character.h"
#include <fstream>

namespace fs = std::filesystem;
struct GameSaveStore::Impl
{
    bool allowLegacyCheckpoints = false, legacyCheckpointLineage = false;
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
bool GameSaveStore::legacyLineage() const { return impl->legacyCheckpointLineage; }

CheckpointReport GameSaveStore::checkpoint(GameRuntime& game, const std::string &label, bool load)
{
    auto &runtime = *impl;
    CheckpointReport rejected{label, load ? "load" : "save", 0, runtime.legacyCheckpointLineage, {}, {}};
    if (!load)
    {
        rejected.outcome = EvaluateGameSave(game.state);
        if (!rejected.outcome.accepted) return rejected;
    }
    if (label.empty() || label.size() > 64 ||
        label.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos)
    {
        rejected.outcome = RejectAction("Checkpoint label must be 1..64 ASCII letters/digits/underscore/hyphen");
        return rejected;
    }
    if (!load)
    {
        if (runtime.checkpoints.size() >= 12 && !runtime.checkpoints.contains(label) && runtime.saveDirectory.empty())
        {
            rejected.outcome = RejectAction("At most 12 memory-only checkpoints; use --save-dir for campaign branches");
            return rejected;
        }
        auto captured = CaptureGameSave(game, runtime.legacyCheckpointLineage);
        if (!captured.outcome.accepted) { rejected.outcome = captured.outcome; return rejected; }
        auto snapshot = std::make_unique<GameSavePayload>(std::move(*captured.save));
        if (!runtime.saveDirectory.empty())
        {
            fs::create_directories(runtime.saveDirectory);
            WriteGameSave(*snapshot, runtime.saveDirectory / (label + ".kys-save"));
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
                rejected.outcome = RejectAction("Unknown checkpoint");
                return rejected;
            }
            const auto path = runtime.saveDirectory / (label + ".kys-save");
            std::ifstream input(path, std::ios::binary);
            std::unique_ptr<GameSavePayload> snapshot;
            if (input.peek() == '{') snapshot = std::make_unique<GameSavePayload>(ReadGameSave(path));
            else
            {
                if (!runtime.legacyContentIdentity) runtime.legacyContentIdentity = FingerprintGameContent(game).legacy;
                // Import old checkpoint files in isolation, then apply the same
                // validation and restore contract as a current save.
                snapshot = std::make_unique<GameSavePayload>(ReadLegacyGameSave(game, path,
                    runtime.legacyContentIdentity, runtime.allowLegacyCheckpoints));
            }
            auto validation = ValidateGameSave(game, *snapshot);
            if (!validation.accepted) { rejected.outcome = validation; return rejected; }
            if (runtime.checkpoints.size() >= 12) runtime.checkpoints.erase(runtime.checkpoints.begin());
            runtime.checkpoints[label] = std::move(snapshot);
        }
        if (!runtime.checkpoints.contains(label))
        {
            rejected.outcome = RejectAction("Unknown checkpoint");
            return rejected;
        }
        auto restored = RestoreGameSave(game, *runtime.checkpoints.at(label));
        if (!restored.accepted) { rejected.outcome = restored; return rejected; }
        runtime.legacyCheckpointLineage = runtime.checkpoints.at(label)->legacyLineage;
    }
    return {label,
            load ? "load" : "save",
            runtime.checkpoints.at(label)->version,
            runtime.legacyCheckpointLineage,
            ObserveGame(game, true, false, runtime.legacyCheckpointLineage),
            runtime.saveDirectory.empty() ? "in memory; use --save-dir for durable checkpoints" : runtime.saveDirectory.generic_string()};
}
