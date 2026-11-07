#pragma once

#include "kys_continuation.h"
#include "kys_actions.h"

namespace kysppc
{
struct GameView;
struct GameState;
struct GameLiveState;
struct GameStateView;

void beginBattleControl(GameLiveState& state);
bool advanceBattleControl(GameRuntime& game);
bool advanceBattleAttack(GameRuntime& game);
ActionResult validateBattleCommand(const GameView& game, const SubmitBattleAction& action);
ActionResult submitBattleCommand(GameRuntime& game, const SubmitBattleAction& action);
ActionResult interruptBattleAuto(GameLiveState& state);
std::vector<BattleActorImage> captureBattleImages(const GameStateView& state);
BattleSceneImage captureBattleScene(GameRuntime& game);
ActionResult validateBattleEntry(const GameView& game, int battle);
void beginBattleOperation(GameRuntime& game, int battle, int getexp, bool returnToScript = false, int winJump = 0, int lossJump = 0);
bool advanceBattleOperation(GameRuntime& game);
std::optional<BattleRosterDecision> queryBattleRoster(const GameView& game);
ActionResult validateBattleRoster(const GameView& game, const AnswerBattleRoster& answer);
ActionResult submitBattleRoster(GameRuntime& game, const AnswerBattleRoster& answer);

} // namespace kysppc
