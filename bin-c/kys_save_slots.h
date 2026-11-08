#pragma once
#include "kys_game.h"
namespace kysppc
{
struct GameView;
struct GameStateView;
class Game;
ActionResult evaluateGameSave(const GameStateView& state);
std::filesystem::path gameSlotDirectory(const GameView& game);
std::filesystem::path gameSlotPath(const GameView& game, int slot);
ActionResult saveGameSlot(Game& game, int slot);
ActionResult loadGameSlot(Game& game, int slot);
} // namespace kysppc
