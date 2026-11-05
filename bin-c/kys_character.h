#pragma once

#include "kys_continuation.h"
#include "kys_actions.h"
#include "kys_game.h"

namespace kysppc
{
struct GameView;
struct GameState;

void beginCharacterCreation(GameRuntime& game, uint32_t seed);
ActionResult validateCharacterName(const GameView& game, const AnswerCharacterName& answer);
ActionResult validateStartingStats(const GameView& game, const AnswerStartingStats& answer);
ActionResult submitCharacterName(GameRuntime& game, const AnswerCharacterName& answer);
ActionResult submitStartingStats(GameRuntime& game, const AnswerStartingStats& answer);
bool advanceCharacterCreation(GameRuntime& game);
void beginSceneEntry(GameRuntime& game, bool opening = false);
bool advanceSceneEntry(GameRuntime& game);
bool advanceGameOperation(GameRuntime& game);

} // namespace kysppc
