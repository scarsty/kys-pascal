#pragma once

#include "kys_observation.h"
#include <filesystem>
#include <memory>

namespace kysppc
{
struct GameRuntime;
class Game;

struct CheckpointReport
{
    std::string checkpoint, action;
    uint64_t checkpoint_format;
    bool legacy_checkpoint_lineage;
    StateObservation state;
    std::string persistence;
    ActionResult outcome;
};

// Named explicit saves; never used to undo a command or recover an exception.
class GameSaveStore
{
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    GameSaveStore(const std::filesystem::path& directory, bool allowLegacy);
    ~GameSaveStore();
    CheckpointReport checkpoint(Game& game, const std::string& label, bool load);
};

} // namespace kysppc
