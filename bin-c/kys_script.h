#pragma once
#include <array>

// Instruction lengths in int16 words, shared by execution and inspection.
inline constexpr std::array EventWidths = { 1, 4, 3, 14, 4, 3, 5, 1, 2, 3, 2, 3, 1, 1, 1, 1, 4, 6, 4, 3, 3, 2, 1, 3, 1, 5, 6, 4, 6, 6, 5, 4, 3, 4, 3, 5, 4, 2, 5, 2, 2, 4, 3, 4, 7, 3, 3, 3, 3, 3, 8, 1, 1, 1, 1, 5, 2, 1, 1, 1, 6, 3, 7, 3, 1, 1, 2, 2 };

#include "kys_continuation.h"
#include "kys_game.h"
struct GameRuntime;
void PushScriptFrame(GameRuntime& game, int script);
bool AdvanceScriptInstruction(GameRuntime& game);
ActionResult ValidateScriptAnswer(const GameRuntime& game, const AnswerScriptChoice& reply);
ActionResult SubmitScriptAnswer(GameRuntime& game, const AnswerScriptChoice& reply);
ActionResult ValidateScriptAnswer(const GameRuntime& game, const AnswerScriptNumber& reply);
ActionResult ValidateScriptAnswer(const GameRuntime& game, const AnswerScriptKey& reply);
ActionResult ValidateScriptAnswer(const GameRuntime& game, const AnswerScriptText& reply);
ActionResult SubmitScriptAnswer(GameRuntime& game, const AnswerScriptNumber& reply);
ActionResult SubmitScriptAnswer(GameRuntime& game, const AnswerScriptKey& reply);
ActionResult SubmitScriptAnswer(GameRuntime& game, const AnswerScriptText& reply);
bool ValidScriptAimTarget(const GameRuntime& game, const ScriptAimDecision& decision, int x, int y);
ActionResult ValidateScriptAnswer(const GameRuntime& game, const AnswerScriptAim& reply);
ActionResult SubmitScriptAnswer(GameRuntime& game, const AnswerScriptAim& reply);
bool AnswerLegacyScriptInput(GameRuntime& game);
