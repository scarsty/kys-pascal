#pragma once

#include "kys_game.h"

// Numeric player slots select storage names; the shared store and Game still
// own capture permission, validation and restore.
std::filesystem::path GuiGameSlotPath(const GameRuntime& game, int slot);
std::filesystem::path GuiGameSlotDisplayPath(const GameRuntime& game, int slot);
ActionResult SaveGuiGameSlot(GameRuntime& game, int slot);
ActionResult LoadGuiGameSlot(GameRuntime& game, int slot);
