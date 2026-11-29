#pragma once
#include "kys_observation.h"
#include <filesystem>
namespace kysppc
{
class Game;
struct CheckpointReport
{
    int slot;
    std::string action;
    StateObservation state;
    std::string persistence;
    ActionResult outcome;
};
class GameSaveStore
{
    std::filesystem::path directory_;
public:
    explicit GameSaveStore(std::filesystem::path directory = {}) : directory_(std::move(directory)) {}
    CheckpointReport checkpoint(Game& game, int slot, bool load);
};
} // namespace kysppc
