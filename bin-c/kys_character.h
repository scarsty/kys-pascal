#pragma once

struct GameView;

#include "kys_continuation.h"
#include "kys_game.h"
struct GameState;

void BeginCharacterCreation(GameRuntime& game, uint32_t seed);
ActionResult ValidateCharacterName(const GameView& game, const AnswerCharacterName& answer);
ActionResult ValidateStartingStats(const GameView& game, const AnswerStartingStats& answer);
ActionResult SubmitCharacterName(GameRuntime& game, const AnswerCharacterName& answer);
ActionResult SubmitStartingStats(GameRuntime& game, const AnswerStartingStats& answer);
bool AdvanceCharacterCreation(GameRuntime& game);
void BeginSceneEntry(GameRuntime& game, bool opening = false);
bool AdvanceSceneEntry(GameRuntime& game);
bool HasAutomaticWork(const GameState& state);
bool NeedsGameInput(const GameState& state);
bool AdvanceGameOperation(GameRuntime& game);
