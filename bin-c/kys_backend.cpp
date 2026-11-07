#include "kys_backend.h"
#include "kys_game_impl.h"
#include "kys_content_io.h"
#include "kys_script.h"
#include "kys_save_payload.h"
#include "kys_character.h"
#include "kys_battle_control.h"
#include "kys_battle.h"
#include <type_traits>

namespace kysppc
{

Game::Game() : runtime_(std::make_unique<Impl>()) {}
Game::Game(const std::filesystem::path& contentDirectory, const std::filesystem::path& commonDirectory) : Game()
{
    auto& content = runtime_->contentStorage_;
    content.appPath = std::filesystem::absolute(contentDirectory).generic_string() + "/";
    content.appPathCommon = commonDirectory.empty() ? content.appPath : std::filesystem::absolute(commonDirectory).generic_string() + "/";
    readGameplayContent(content);
    auto initial = std::make_unique<GameState>();
    initializeCampaignState(*initial, content);
    restoreSnapshot(*initial);
}
Game::~Game() = default;
const GameStateView& Game::state() const { return runtime_->stateView; }
GameView Game::view() const { return *runtime_; }
ExplorationExecution Game::explorationExecution() { return {view(), runtime_->presentationEvents}; }
void Game::applyExploration(const ExplorationTransfer& transfer)
{
    if (transfer.location) runtime_->control.location = *transfer.location;
    if (transfer.event) runtime_->control.currentEvent = *transfer.event;
    if (transfer.script) invokeScript(*transfer.script);
}
bool Game::resolveTransition()
{
    auto execution = explorationExecution();
    const bool result = runtime_->exploration.resolveTransition(execution);
    applyExploration(execution.transfer);
    return result;
}
void Game::beginSceneEntry(bool opening)
{
    auto execution = explorationExecution();
    runtime_->exploration.beginEntry(execution, opening);
    applyExploration(execution.transfer);
}
NavigationResult Game::navigate(int x, int y)
{
    auto execution = explorationExecution();
    auto result = runtime_->exploration.navigate(execution, x, y);
    applyExploration(execution.transfer);
    return result;
}
NavigationResult Game::travel(int scene)
{
    auto execution = explorationExecution();
    auto result = runtime_->exploration.travel(execution, scene);
    applyExploration(execution.transfer);
    return result;
}
StepReport Game::step(int direction, int count)
{
    auto execution = explorationExecution();
    auto result = runtime_->exploration.steps(execution, direction, count);
    applyExploration(execution.transfer);
    return result;
}
StepResult Game::stepOne(int direction, StepMode mode)
{
    auto execution = explorationExecution();
    auto result = runtime_->exploration.step(execution, direction, mode);
    applyExploration(execution.transfer);
    return result;
}
ActionResult Game::teleport(const TeleportAction& action)
{
    auto execution = explorationExecution();
    auto result = runtime_->exploration.teleport(execution, action);
    applyExploration(execution.transfer);
    return result;
}
InteractionReport Game::finishInteraction(InteractionReport result, const ExplorationTransfer& transfer)
{
    applyExploration(transfer);
    if (!result.outcome.accepted) return result;
    if (transfer.item)
    {
        result.outcome = useItem(*transfer.item);
        result.interacted = result.outcome.accepted && result.outcome.status == ActionStatus::Completed;
    }
    if (!result.interacted && result.outcome.status == ActionStatus::Completed)
        result.outcome = {true, ActionStatus::NoEffect, "Facing tile has no talk trigger"};
    if (!hasAutomaticWork(state()) && !needsGameInput(state()) && resolveTransition())
        result.outcome.status = ActionStatus::Interrupted;
    return result;
}
InteractionReport Game::interactOne(int item)
{
    auto execution = explorationExecution();
    auto result = runtime_->exploration.interact(execution, item);
    return finishInteraction(std::move(result), execution.transfer);
}
InteractionReport Game::interact(int slot, int item)
{
    auto execution = explorationExecution();
    auto result = runtime_->exploration.approachEvent(execution, slot, item);
    return finishInteraction(std::move(result), execution.transfer);
}
StateObservation Game::observe() const { return observeGame(*runtime_, state().campaignStarted || state().characterCreation.has_value(), false, runtime_->legacySaveLineage); }
ActionResult Game::saveAvailability() const { return evaluateGameSave(state()); }
GameSaveCapture Game::captureSave() const { return captureGameSave(*runtime_); }
std::optional<BattleRosterDecision> Game::battleRoster() const { return queryBattleRoster(*runtime_); }

PendingDecision Game::pendingDecision() const
{
    const auto& s = state();
    auto script = std::visit([](const auto& decision) -> PendingDecision { return decision; }, s.scriptContinuation.decision);
    if (!std::holds_alternative<std::monostate>(script)) return script;
    if (const auto& creation = s.characterCreation)
    {
        if (creation->stage == CharacterCreationStage::Name) return CharacterNameDecision{creation->decision, creation->name};
        if (creation->stage == CharacterCreationStage::Stats) return StartingStatsDecision{creation->decision, creation->fixedStats};
    }
    if (auto roster = battleRoster()) return *roster;
    if (s.battleControl && s.battleControl->stage == BattleControlStage::Command)
        return BattleCommandDecision{s.battleControl->decision, s.battleControl->actor};
    return std::monostate{};
}

ItemUseChoices Game::itemChoices(int item) const { return queryItemUse(*runtime_, item); }
PartySkillChoices Game::partySkillChoices(PartySkill skill) const { return queryPartySkill(*runtime_, skill); }

LegalActions Game::legalActions() const
{
    const auto& s = state();
    const bool idle = !hasAutomaticWork(s) && !needsGameInput(s);
    const bool exploration = evaluateExplorationAction(*runtime_).accepted;
    return {
        .invokeScript = idle,
        .answerChoice = std::holds_alternative<ScriptChoiceDecision>(s.scriptContinuation.decision),
        .newGame = idle && !s.campaignStarted,
        .answerName = s.characterCreation && s.characterCreation->stage == CharacterCreationStage::Name,
        .answerStats = s.characterCreation && s.characterCreation->stage == CharacterCreationStage::Stats,
        .answerNumber = std::holds_alternative<ScriptNumberDecision>(s.scriptContinuation.decision),
        .answerText = std::holds_alternative<ScriptTextDecision>(s.scriptContinuation.decision),
        .battleCommand = s.battleControl && s.battleControl->stage == BattleControlStage::Command,
        .beginBattle = idle,
        .answerBattleRoster = s.battleOperation && s.battleOperation->stage == BattleOperationStage::Roster,
        .answerAim = std::holds_alternative<ScriptAimDecision>(s.scriptContinuation.decision),
        .useItem = exploration,
        .partySkill = exploration,
        .step = exploration,
        .face = exploration,
        .interact = exploration && s.location == 1,
    };
}
ActionResult Game::validateAction(const GameAction& action) const
{
    return std::visit([&](const auto& value) -> ActionResult {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, AnswerScriptChoice> || std::is_same_v<T, AnswerScriptNumber> || std::is_same_v<T, AnswerScriptKey> || std::is_same_v<T, AnswerScriptText> || std::is_same_v<T, AnswerScriptAim>)
            return runtime_->scripts.validate(*runtime_, value);
        else if constexpr (std::is_same_v<T, TeleportAction>) return evaluateTeleport(*runtime_, value);
        else if constexpr (std::is_same_v<T, ChangeGameSettingAction>) return evaluateGameSetting(*runtime_, value);
        else if constexpr (std::is_same_v<T, ReturnToTitleAction>)
            return state().currentEvent >= 0 || hasAutomaticWork(state()) || needsGameInput(state()) ? rejectAction("Finish the active operation before returning to the title") : ActionResult{};
        else if constexpr (std::is_same_v<T, UseItemAction>) return evaluateItemUse(*runtime_, value);
        else if constexpr (std::is_same_v<T, UsePartySkillAction>) return evaluatePartySkill(*runtime_, value);
        else if constexpr (std::is_same_v<T, StepAction>) return evaluateStep(*runtime_, value.direction, value.mode);
        else if constexpr (std::is_same_v<T, FaceAction>) return evaluateFacing(*runtime_, value.direction);
        else if constexpr (std::is_same_v<T, InteractAction>) return evaluateInteraction(*runtime_, value.item);
        else if constexpr (std::is_same_v<T, AnswerCharacterName>) return validateCharacterName(*runtime_, value);
        else if constexpr (std::is_same_v<T, AnswerStartingStats>) return validateStartingStats(*runtime_, value);
        else if constexpr (std::is_same_v<T, SubmitBattleAction>) return validateBattleCommand(*runtime_, value);
        else if constexpr (std::is_same_v<T, AnswerBattleRoster>) return validateBattleRoster(*runtime_, value);
        else if constexpr (std::is_same_v<T, BeginBattleAction>)
            return legalActions().beginBattle ? validateBattleEntry(*runtime_, value.battle) : rejectAction("Complete the pending game operation first");
        else if constexpr (std::is_same_v<T, InterruptBattleAutoAction>)
            return state().battleControl ? ActionResult{} : rejectAction("No active battle controller");
        else if constexpr (std::is_same_v<T, BeginNewGameAction>)
            return legalActions().newGame ? ActionResult{} : rejectAction("A game is already started or has pending work");
        else if constexpr (std::is_same_v<T, InvokeScriptAction>)
        {
            if (!legalActions().invokeScript) return rejectAction("Complete the pending game operation first");
            if (value.script < 0 || value.script >= static_cast<int>(runtime_->content.scriptOffsets.size()))
                return rejectAction("Invalid script ID");
            return {};
        }
    }, action);
}
ActionResult Game::beginAction(const GameAction& action)
{
    auto validation = validateAction(action);
    if (!validation.accepted) return validation;
    auto explorationInput = explorationExecution();
    auto scriptInput = scriptExecution();
    return std::visit([&](const auto& value) -> ActionResult {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, AnswerScriptChoice> || std::is_same_v<T, AnswerScriptNumber> || std::is_same_v<T, AnswerScriptKey> || std::is_same_v<T, AnswerScriptText> || std::is_same_v<T, AnswerScriptAim>)
        {
            auto result = runtime_->scripts.answer(scriptInput, value);
            applyScript(scriptInput.transfer);
            return result;
        }
        else if constexpr (std::is_same_v<T, TeleportAction>) return teleport(value);
        else if constexpr (std::is_same_v<T, ChangeGameSettingAction>) return applyGameSetting(*runtime_, value);
        else if constexpr (std::is_same_v<T, ReturnToTitleAction>) { runtime_->control.location = 3; runtime_->control.campaignStarted = false; return {}; }
        else if constexpr (std::is_same_v<T, UseItemAction>) return useItem(value);
        else if constexpr (std::is_same_v<T, UsePartySkillAction>) return executePartySkill(*runtime_, value);
        else if constexpr (std::is_same_v<T, StepAction>) return stepOne(value.direction, value.mode).outcome;
        else if constexpr (std::is_same_v<T, FaceAction>) return runtime_->exploration.face(explorationInput, value.direction);
        else if constexpr (std::is_same_v<T, InteractAction>) return interactOne(value.item).outcome;
        else if constexpr (std::is_same_v<T, AnswerCharacterName>) return answerCreation(value);
        else if constexpr (std::is_same_v<T, AnswerStartingStats>) return answerCreation(value);
        else if constexpr (std::is_same_v<T, SubmitBattleAction>) return answerBattle(value);
        else if constexpr (std::is_same_v<T, AnswerBattleRoster>) return answerBattle(value);
        else if constexpr (std::is_same_v<T, BeginBattleAction>) { beginBattle(value.battle, value.getexp); return {}; }
        else if constexpr (std::is_same_v<T, InterruptBattleAutoAction>) return runtime_->battle.interruptBattleAuto();
        else if constexpr (std::is_same_v<T, BeginNewGameAction>) { beginCreation(value.seed); return {}; }
        else if constexpr (std::is_same_v<T, InvokeScriptAction>) { invokeScript({value.script}); return {}; }
    }, action);
}
BattleExecution Game::battleExecution()
{
    return runtime_->battle.execution(view(), runtime_->scripts.view().scriptContinuation.frames.size());
}
void Game::applyBattle(const BattleTransfer& transfer)
{
    if (transfer.location) runtime_->control.location = *transfer.location;
    if (transfer.item) runtime_->control.currentItem = *transfer.item;
    if (transfer.actor) runtime_->scripts.setBattleActor(*transfer.actor);
    if (transfer.returned)
    {
        const auto& returned = *transfer.returned;
        runtime_->scripts.resumeBattle(returned.depth, returned.victory, returned.winJump, returned.lossJump);
    }
    if (transfer.script) invokeScript(*transfer.script);
}
void Game::beginBattle(int battle, int getexp, bool returnToScript, int winJump, int lossJump)
{
    auto execution = battleExecution();
    runtime_->battle.beginBattleOperation(execution, battle, getexp, returnToScript, winJump, lossJump);
    applyBattle(execution.transfer);
}
ActionResult Game::answerBattle(const SubmitBattleAction& action)
{
    auto execution = battleExecution();
    auto result = runtime_->battle.submitBattleCommand(execution, action);
    applyBattle(execution.transfer);
    return result;
}
ActionResult Game::answerBattle(const AnswerBattleRoster& action)
{
    auto execution = battleExecution();
    auto result = runtime_->battle.submitBattleRoster(execution, action);
    applyBattle(execution.transfer);
    return result;
}
ScriptExecution Game::scriptExecution()
{
    return {view(), runtime_->campaign, runtime_->random, runtime_->presentationEvents,
        runtime_->scripts, runtime_->exploration, runtime_->battle, runtime_->clockOrigin};
}
void Game::invokeScript(ScriptInvocation request)
{
    runtime_->scripts.invoke(request);
    runtime_->exploration.prepareScript();
}
void Game::applyScript(const ScriptTransfer& transfer)
{
    if (transfer.location) runtime_->control.location = *transfer.location;
    if (transfer.invocation) invokeScript(*transfer.invocation);
}

bool Game::advanceOperation()
{
    auto& game = *runtime_;
    if (needsGameInput(game.state)) return false;
    const auto depth = game.scripts.view().scriptContinuation.frames.size();
    const bool scriptWaiting = game.battle.blocksScript(depth);
    if (!scriptWaiting)
    {
        auto scriptInput = scriptExecution();
        auto result = game.scripts.advance(scriptInput);
        applyScript(scriptInput.transfer);
        if (result.advanced)
        {
            std::visit([&](const auto& control) {
                using T = std::decay_t<decltype(control)>;
                if constexpr (std::is_same_v<T, ScriptBattleRequest>)
                    beginBattle(control.battle, control.getexp, control.returnToScript, control.winJump, control.lossJump);
                else if constexpr (std::is_same_v<T, ScriptReturned>)
                {
                    if (control.returnEvent) game.control.currentEvent = *control.returnEvent;
                    game.exploration.setRefresh(1);
                    game.presentationEvents.emplace_back(SceneRefreshEvent{});
                    if (control.checkSceneTransition) resolveTransition();
                }
            }, result.control);
            return true;
        }
    }
    {
        auto execution = battleExecution();
        if (game.battle.advanceBattleAttack(execution)) { applyBattle(execution.transfer); return true; }
    }
    {
        auto execution = battleExecution();
        if (game.battle.advanceBattleOperation(execution)) { applyBattle(execution.transfer); return true; }
    }
    {
        auto execution = battleExecution();
        if (game.battle.advanceBattleControl(execution)) { applyBattle(execution.transfer); return true; }
    }
    auto explorationInput = explorationExecution();
    if (game.exploration.advanceEntry(explorationInput, !game.scripts.view().scriptContinuation.frames.empty()))
    {
        applyExploration(explorationInput.transfer);
        return true;
    }
    return advanceCreation();
}

AdvanceResult Game::advanceAutomatic(WorkBudget budget)
{
    AdvanceResult result;
    while (result.work < budget.instructions && advanceOperation()) ++result.work;
    result.state = needsGameInput(state()) ? WorkState::NeedsInput : hasAutomaticWork(state()) ? WorkState::Automatic : WorkState::Idle;
    result.events = std::move(runtime_->presentationEvents);
    runtime_->presentationEvents.clear();
    return result;
}
ActionResult Game::submitAndDrain(const GameAction& action)
{
    auto result = beginAction(action);
    if (!result.accepted) return result;
    while (hasAutomaticWork(state()))
    {
        // Keep presentation output available to the caller after draining.
        for (unsigned work = 0; work < 256 && advanceOperation(); ++work) {}
    }
    return result;
}

} // namespace kysppc
