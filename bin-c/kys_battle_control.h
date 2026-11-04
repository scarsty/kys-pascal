#pragma once

#include "kys_continuation.h"
struct GameState;

void BeginBattleControl(GameRuntime& game);
bool AdvanceBattleControl(GameRuntime& game);
ActionResult ValidateBattleCommand(const GameRuntime& game, const SubmitBattleAction& action);
ActionResult SubmitBattleCommand(GameRuntime& game, const SubmitBattleAction& action);
ActionResult InterruptBattleAuto(GameRuntime& game);
std::vector<BattleActorImage> CaptureBattleImages(const GameState& state);
