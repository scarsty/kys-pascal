#pragma once

#include "kys_state.h"
#include "kys_game.h"
#include <filesystem>
#include <memory>

namespace kysppc
{
struct GameState;
struct GameStateView;
struct GameView;

// Snapshots assemble the live owners explicitly. Record-format compatibility
// remains a separate import/export concern; snapshots are never live mirrors.
inline constexpr uint64_t gameSaveVersion = 7;
struct GameSavePayload
{
    uint64_t version = gameSaveVersion;
    uint64_t contentIdentity = 0;
    bool legacyLineage = false;
    std::unique_ptr<GameState> state;
};

struct GameSaveCapture
{
    ActionResult outcome;
    std::optional<GameSavePayload> save;
};
ActionResult evaluateGameSave(const GameStateView& state);
GameSaveCapture captureGameSave(const GameView& game, bool legacyLineage = false);
// Internal full-state snapshot for import conversion and continuation regression
// fixtures. This does not grant a player save boundary.
GameSavePayload captureGameSnapshot(const GameView& game, bool legacyLineage = false);
ActionResult validateGameSave(const GameView& game, const GameSavePayload& save);
ActionResult restoreGameSave(GameRuntime& game, const GameSavePayload& save);
void writeGameSave(const GameSavePayload& save, const std::filesystem::path& path);
GameSavePayload readGameSave(const std::filesystem::path& path);
GameSavePayload readLegacyGameSave(const GameView& game, const std::filesystem::path& path,
    uint64_t legacyIdentity, bool allowLegacy);

} // namespace kysppc
