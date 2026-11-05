#pragma once

#include <array>

#include "kys_continuation.h"
#include "kys_actions.h"
#include "kys_game.h"

namespace kysppc
{
struct GameView;
// Instruction lengths in int16 words, shared by execution and inspection.
inline constexpr std::array eventWidths = { 1, 4, 3, 14, 4, 3, 5, 1, 2, 3, 2, 3, 1, 1, 1, 1, 4, 6, 4, 3, 3, 2, 1, 3, 1, 5, 6, 4, 6, 6, 5, 4, 3, 4, 3, 5, 4, 2, 5, 2, 2, 4, 3, 4, 7, 3, 3, 3, 3, 3, 8, 1, 1, 1, 1, 5, 2, 1, 1, 1, 6, 3, 7, 3, 1, 1, 2, 2 };

struct GameRuntime;
void pushScriptFrame(GameRuntime& game, int script);
bool advanceScriptInstruction(GameRuntime& game);
ActionResult validateScriptAnswer(const GameView& game, const AnswerScriptChoice& reply);
ActionResult submitScriptAnswer(GameRuntime& game, const AnswerScriptChoice& reply);
ActionResult validateScriptAnswer(const GameView& game, const AnswerScriptNumber& reply);
ActionResult validateScriptAnswer(const GameView& game, const AnswerScriptKey& reply);
ActionResult validateScriptAnswer(const GameView& game, const AnswerScriptText& reply);
ActionResult submitScriptAnswer(GameRuntime& game, const AnswerScriptNumber& reply);
ActionResult submitScriptAnswer(GameRuntime& game, const AnswerScriptKey& reply);
ActionResult submitScriptAnswer(GameRuntime& game, const AnswerScriptText& reply);
bool validScriptAimTarget(const GameView& game, const ScriptAimDecision& decision, int x, int y);
ActionResult validateScriptAnswer(const GameView& game, const AnswerScriptAim& reply);
ActionResult submitScriptAnswer(GameRuntime& game, const AnswerScriptAim& reply);

} // namespace kysppc
