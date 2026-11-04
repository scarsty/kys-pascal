#pragma once

#include "kys_continuation.h"
struct GameState;

void BeginBattleControl(GameRuntime& game);
bool AdvanceBattleControl(GameRuntime& game);
bool AdvanceBattleAttack(GameRuntime& game);
ActionResult ValidateBattleCommand(const GameRuntime& game, const SubmitBattleAction& action);
ActionResult SubmitBattleCommand(GameRuntime& game, const SubmitBattleAction& action);
ActionResult InterruptBattleAuto(GameRuntime& game);
std::vector<BattleActorImage> CaptureBattleImages(const GameState& state);
BattleSceneImage CaptureBattleScene(const GameState& state);
ActionResult ValidateBattleEntry(const GameRuntime& game, int battle);
void BeginBattleOperation(GameRuntime& game, int battle, int getexp, bool returnToScript = false, int winJump = 0, int lossJump = 0);
bool AdvanceBattleOperation(GameRuntime& game);
std::optional<BattleRosterDecision> QueryBattleRoster(const GameRuntime& game);
ActionResult ValidateBattleRoster(const GameRuntime& game, const AnswerBattleRoster& answer);
ActionResult SubmitBattleRoster(GameRuntime& game, const AnswerBattleRoster& answer);
