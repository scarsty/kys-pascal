#pragma once

#include "kys_state.h"
#include "kys_actions.h"
#include "kys_game.h"
#include "kys_observation.h"
#include "kys_view.h"
#include <memory>
#include "kys_save_payload.h"

namespace kysppc
{
struct GameState;
struct GameStateView;
struct ExplorationTransfer;
struct ExplorationExecution;
struct BattleExecution;
struct BattleTransfer;
struct ScriptExecution;
struct ScriptTransfer;
struct ScriptInvocation;

// Each instance owns its live campaign. Public state access is read-only.
class Game
{
public:
    Game();
    explicit Game(const std::filesystem::path& contentDirectory, const std::filesystem::path& commonDirectory = {});
    ~Game();
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;
    const GameStateView& state() const;
    GameView view() const;
    StateObservation observe() const;
    LegalActions legalActions() const;
    PendingDecision pendingDecision() const;
    ItemUseChoices itemChoices(int item) const;
    PartySkillChoices partySkillChoices(PartySkill skill) const;
    std::optional<BattleRosterDecision> battleRoster() const;
    ActionResult validateAction(const GameAction& action) const;
    ActionResult beginAction(const GameAction& action);
    AdvanceResult advanceAutomatic(WorkBudget budget = {});
    ActionResult submitAndDrain(const GameAction& action);
    ActionResult saveAvailability() const;
    GameSaveCapture captureSave() const;
    ActionResult restoreSave(const GameSavePayload& save);
    NavigationResult navigate(int x, int y);
    NavigationResult travel(int scene);
    StepReport step(int direction, int count = 1);
    InteractionReport interact(int slot = -1, int item = -1);
    DismissResult dismiss(int role);
    DebugResult debug(const DebugCommand& command);
private:
    ActionResult useItem(const UseItemAction& action);
    bool advanceOperation();
    ScriptExecution scriptExecution();
    void invokeScript(ScriptInvocation request);
    void applyScript(const ScriptTransfer& transfer);
    BattleExecution battleExecution();
    void applyBattle(const BattleTransfer& transfer);
    void beginBattle(int battle, int getexp, bool returnToScript = false, int winJump = 0, int lossJump = 0);
    ActionResult answerBattle(const SubmitBattleAction& action);
    ActionResult answerBattle(const AnswerBattleRoster& action);
    ExplorationExecution explorationExecution();
    void applyExploration(const ExplorationTransfer& transfer);
    bool resolveTransition();
    void beginSceneEntry(bool opening = false);
    StepResult stepOne(int direction, StepMode mode = StepMode::Keyboard);
    ActionResult teleport(const TeleportAction& action);
    InteractionReport finishInteraction(InteractionReport result, const ExplorationTransfer& transfer);
    InteractionReport interactOne(int item);
    void beginCreation(uint32_t seed);
    ActionResult answerCreation(const AnswerCharacterName& answer);
    ActionResult answerCreation(const AnswerStartingStats& answer);
    bool advanceCreation();
    struct Impl;
    std::unique_ptr<Impl> runtime_;
    void restoreSnapshot(const GameState& snapshot);
    void loadNativeRecords(int slot);
    friend struct GameFixtureAccess;
};

} // namespace kysppc
