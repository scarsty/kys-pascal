#pragma once

struct GameView;

#include "kys_game.h"

// Numeric player slots select storage names; the shared store and Game still
// own capture permission, validation and restore.
std::filesystem::path GuiGameSlotPath(const GameView& game, int slot);
std::filesystem::path GuiGameSlotDisplayPath(const GameView& game, int slot);
ActionResult SaveGuiGameSlot(GameRuntime& game, int slot);
ActionResult LoadGuiGameSlot(GameRuntime& game, int slot);
