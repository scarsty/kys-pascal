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

struct ScriptExecution;
struct GameContent;
struct GameState;
class ScriptMemoryView;
struct ScriptInvocation
{
    int script = -1;
    std::optional<int> returnEvent;
    bool checkSceneTransition = false;
};
struct ScriptBattleRequest
{
    int battle = 0, getexp = 0;
    bool returnToScript = false;
    int winJump = 0, lossJump = 0;
};
struct ScriptReturned
{
    std::optional<int> returnEvent;
    bool checkSceneTransition = false;
};
using ScriptControl = std::variant<std::monostate, ScriptBattleRequest, ScriptReturned>;
struct ScriptAdvanceResult { bool advanced = false; ScriptControl control; };
struct ScriptData
{
    int16_t x50[0x8000]{};
    ScriptContinuation scriptContinuation;
};
class ScriptMachine
{
public:
    explicit ScriptMachine(const GameContent& content);
    ~ScriptMachine();
    const ScriptData& view() const { return *data_; }
    void invoke(ScriptInvocation request);
    ScriptAdvanceResult advance(ScriptExecution& game);
    void resumeBattle(size_t depth, bool victory, int winJump, int lossJump);
    void setBattleActor(int actor);
    ActionResult validate(const GameView& game, const AnswerScriptChoice& reply) const;
    ActionResult answer(ScriptExecution& game, const AnswerScriptChoice& reply);
    ActionResult validate(const GameView& game, const AnswerScriptNumber& reply) const;
    ActionResult answer(ScriptExecution& game, const AnswerScriptNumber& reply);
    ActionResult validate(const GameView& game, const AnswerScriptKey& reply) const;
    ActionResult answer(ScriptExecution& game, const AnswerScriptKey& reply);
    ActionResult validate(const GameView& game, const AnswerScriptText& reply) const;
    ActionResult answer(ScriptExecution& game, const AnswerScriptText& reply);
    ActionResult validate(const GameView& game, const AnswerScriptAim& reply) const;
    ActionResult answer(ScriptExecution& game, const AnswerScriptAim& reply);
private:
    const GameContent& content_;
    std::unique_ptr<ScriptData> data_;
    void restore(const GameState& snapshot);
    ScriptAdvanceResult advanceTournament(ScriptExecution& game, ScriptFrame& frame);
    void beginScriptShop(ScriptExecution& game);
    ScriptReturned finishScriptFrame();
    bool yieldExtendedScriptInput(ScriptExecution& game, const std::vector<int>& args);
    friend class Game;
    friend struct GameFixtureAccess;
    friend class ScriptMemoryView;
};
bool validScriptAimTarget(const GameView& game, const ScriptAimDecision& decision, int x, int y);

} // namespace kysppc
