#pragma once

#include "kys_continuation.h"
#include "kys_actions.h"
#include "kys_game.h"

namespace kysppc
{
struct GameView;
struct GameState;

ActionResult validateCharacterName(const GameView& game, const AnswerCharacterName& answer);
ActionResult validateStartingStats(const GameView& game, const AnswerStartingStats& answer);

} // namespace kysppc
