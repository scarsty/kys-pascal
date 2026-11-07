#pragma once

#include "kys_continuation.h"
#include "kys_actions.h"

namespace kysppc
{
struct GameView;
struct GameState;
struct GameLiveState;
struct GameStateView;

ActionResult validateBattleCommand(const GameView& game, const SubmitBattleAction& action);
std::vector<BattleActorImage> captureBattleImages(const GameStateView& state);
ActionResult validateBattleEntry(const GameView& game, int battle);
std::optional<BattleRosterDecision> queryBattleRoster(const GameView& game);
ActionResult validateBattleRoster(const GameView& game, const AnswerBattleRoster& answer);

} // namespace kysppc
