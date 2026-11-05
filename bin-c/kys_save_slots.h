#pragma once

#include "kys_game.h"

namespace kysppc
{
struct GameView;
class Game;

// Numeric player slots select storage names; the shared store and Game still
// own capture permission, validation and restore.
std::filesystem::path guiGameSlotPath(const GameView& game, int slot);
std::filesystem::path guiGameSlotDisplayPath(const GameView& game, int slot);
ActionResult saveGuiGameSlot(Game& game, int slot);
ActionResult loadGuiGameSlot(Game& game, int slot);

} // namespace kysppc
