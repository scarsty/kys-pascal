#pragma once

struct GameView;

#include "kys_continuation.h"
struct GameState;

void BeginBattleControl(GameRuntime& game);
bool AdvanceBattleControl(GameRuntime& game);
bool AdvanceBattleAttack(GameRuntime& game);
ActionResult ValidateBattleCommand(const GameView& game, const SubmitBattleAction& action);
ActionResult SubmitBattleCommand(GameRuntime& game, const SubmitBattleAction& action);
ActionResult InterruptBattleAuto(GameRuntime& game);
std::vector<BattleActorImage> CaptureBattleImages(const GameState& state);
BattleSceneImage CaptureBattleScene(GameRuntime& game);
ActionResult ValidateBattleEntry(const GameView& game, int battle);
void BeginBattleOperation(GameRuntime& game, int battle, int getexp, bool returnToScript = false, int winJump = 0, int lossJump = 0);
bool AdvanceBattleOperation(GameRuntime& game);
std::optional<BattleRosterDecision> QueryBattleRoster(const GameView& game);
ActionResult ValidateBattleRoster(const GameView& game, const AnswerBattleRoster& answer);
ActionResult SubmitBattleRoster(GameRuntime& game, const AnswerBattleRoster& answer);
