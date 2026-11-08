#pragma once

#include "kys_continuation.h"
#include "kys_actions.h"

namespace kysppc
{
struct BattleView;
struct BattleStateView;


ActionResult validateBattleCommand(const BattleView& game, const SubmitBattleAction& action);
std::vector<BattleActorImage> captureBattleImages(BattleStateView state);
ActionResult validateBattleEntry(const BattleView& game, int battle);
std::optional<BattleRosterDecision> queryBattleRoster(const BattleView& game);
ActionResult validateBattleRoster(const BattleView& game, const AnswerBattleRoster& answer);

} // namespace kysppc
