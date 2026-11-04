#pragma once

struct GameView;

#include "kys_state.h"
#include "kys_game.h"
#include <filesystem>
#include <memory>

// New saves capture the live owner directly. Record-format compatibility is a
// separate import/export concern, never a second list of authoritative fields.
inline constexpr uint64_t GameSaveVersion = 7;
struct GameSavePayload
{
    uint64_t version = GameSaveVersion;
    uint64_t contentIdentity = 0;
    bool legacyLineage = false;
    std::unique_ptr<GameState> state;
};

struct GameSaveCapture
{
    ActionResult outcome;
    std::optional<GameSavePayload> save;
};
ActionResult EvaluateGameSave(const GameState& state);
GameSaveCapture CaptureGameSave(const GameView& game, bool legacyLineage = false);
// Internal full-state snapshot for import conversion and continuation regression
// fixtures. This does not grant a player save boundary.
GameSavePayload CaptureGameSnapshot(const GameView& game, bool legacyLineage = false);
ActionResult ValidateGameSave(const GameView& game, const GameSavePayload& save);
ActionResult RestoreGameSave(GameRuntime& game, const GameSavePayload& save);
void WriteGameSave(const GameSavePayload& save, const std::filesystem::path& path);
GameSavePayload ReadGameSave(const std::filesystem::path& path);
GameSavePayload ReadLegacyGameSave(const GameView& game, const std::filesystem::path& path,
    uint64_t legacyIdentity, bool allowLegacy);
