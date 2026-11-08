#include "kys_backend.h"
#include "kys_game_impl.h"
#include "kys_content_io.h"
#include "kys_save_slots.h"
#include "kys_script.h"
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
    runtime_->campaign.initialize();
}
Game::~Game() = default;
const GameStateView& Game::state() const { return runtime_->state; }
GameView Game::view() const { return *runtime_; }

void Game::applyExploration(const ExplorationTransfer& transfer)
{
    if (transfer.location) runtime_->control.location = *transfer.location;
    if (transfer.event) runtime_->control.currentEvent = *transfer.event;
    if (transfer.script) invokeScript(*transfer.script);
}
bool Game::resolveTransition()
{
    const bool result = runtime_->exploration.resolveTransition();
    applyExploration(runtime_->exploration.takeTransfer());
    return result;
}
void Game::beginSceneEntry(bool opening)
{
    runtime_->exploration.beginEntry(opening);
    applyExploration(runtime_->exploration.takeTransfer());
}
NavigationResult Game::navigate(int x, int y)
{
    auto result = runtime_->exploration.navigate(x, y);
    applyExploration(runtime_->exploration.takeTransfer());
    return result;
}
NavigationResult Game::travel(int scene)
{
    auto result = runtime_->exploration.travel(scene);
    applyExploration(runtime_->exploration.takeTransfer());
    return result;
}
StepReport Game::step(int direction, int count)
{
    auto result = runtime_->exploration.steps(direction, count);
    applyExploration(runtime_->exploration.takeTransfer());
    return result;
}
StepResult Game::stepOne(int direction, StepMode mode)
{
    auto result = runtime_->exploration.step(direction, mode);
    applyExploration(runtime_->exploration.takeTransfer());
    return result;
}
ActionResult Game::teleport(const TeleportAction& action)
{
    auto result = runtime_->exploration.teleport(action);
    applyExploration(runtime_->exploration.takeTransfer());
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
    auto result = runtime_->exploration.interact(item);
    return finishInteraction(std::move(result), runtime_->exploration.takeTransfer());
}
InteractionReport Game::interact(int slot, int item)
{
    auto result = runtime_->exploration.approachEvent(slot, item);
    return finishInteraction(std::move(result), runtime_->exploration.takeTransfer());
}
StateObservation Game::observe() const { return observeGame(*runtime_, state().control.campaignStarted || state().control.characterCreation.has_value(), false); }
ActionResult Game::saveAvailability() const { return evaluateGameSave(state()); }
std::optional<BattleRosterDecision> Game::battleRoster() const { return queryBattleRoster(*runtime_); }

PendingDecision Game::pendingDecision() const
{
    const auto& s = state();
    auto script = std::visit([](const auto& decision) -> PendingDecision { return decision; }, s.scripts.scriptContinuation.decision);
    if (!std::holds_alternative<std::monostate>(script)) return script;
    if (const auto& creation = s.control.characterCreation)
    {
        if (creation->stage == CharacterCreationStage::Name) return CharacterNameDecision{creation->decision, creation->name};
        if (creation->stage == CharacterCreationStage::Stats) return StartingStatsDecision{creation->decision, creation->fixedStats};
    }
    if (auto roster = battleRoster()) return *roster;
    if (s.battle.battleControl && s.battle.battleControl->stage == BattleControlStage::Command)
        return BattleCommandDecision{s.battle.battleControl->decision, s.battle.battleControl->actor};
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
        .answerChoice = std::holds_alternative<ScriptChoiceDecision>(s.scripts.scriptContinuation.decision),
        .newGame = idle && !s.control.campaignStarted,
        .answerName = s.control.characterCreation && s.control.characterCreation->stage == CharacterCreationStage::Name,
        .answerStats = s.control.characterCreation && s.control.characterCreation->stage == CharacterCreationStage::Stats,
        .answerNumber = std::holds_alternative<ScriptNumberDecision>(s.scripts.scriptContinuation.decision),
        .answerText = std::holds_alternative<ScriptTextDecision>(s.scripts.scriptContinuation.decision),
        .battleCommand = s.battle.battleControl && s.battle.battleControl->stage == BattleControlStage::Command,
        .beginBattle = idle,
        .answerBattleRoster = s.battle.battleOperation && s.battle.battleOperation->stage == BattleOperationStage::Roster,
        .answerAim = std::holds_alternative<ScriptAimDecision>(s.scripts.scriptContinuation.decision),
        .useItem = exploration,
        .partySkill = exploration,
        .step = exploration,
        .face = exploration,
        .interact = exploration && s.control.location == 1,
    };
}
ActionResult Game::validateAction(const GameAction& action) const
{
    return std::visit([&](const auto& value) -> ActionResult {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, AnswerScriptChoice> || std::is_same_v<T, AnswerScriptNumber> || std::is_same_v<T, AnswerScriptKey> || std::is_same_v<T, AnswerScriptText> || std::is_same_v<T, AnswerScriptAim>)
            return runtime_->scripts.validate(value);
        else if constexpr (std::is_same_v<T, TeleportAction>) return evaluateTeleport(*runtime_, value);
        else if constexpr (std::is_same_v<T, ChangeGameSettingAction>) return evaluateGameSetting(*runtime_, value);
        else if constexpr (std::is_same_v<T, ReturnToTitleAction>)
            return state().control.currentEvent >= 0 || hasAutomaticWork(state()) || needsGameInput(state()) ? rejectAction("Finish the active operation before returning to the title") : ActionResult{};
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
            return state().battle.battleControl ? ActionResult{} : rejectAction("No active battle controller");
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
    return std::visit([&](const auto& value) -> ActionResult {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, AnswerScriptChoice> || std::is_same_v<T, AnswerScriptNumber> || std::is_same_v<T, AnswerScriptKey> || std::is_same_v<T, AnswerScriptText> || std::is_same_v<T, AnswerScriptAim>)
        {
            auto result = runtime_->scripts.answer(value);
            applyScript(runtime_->scripts.takeTransfer());
            return result;
        }
        else if constexpr (std::is_same_v<T, TeleportAction>) return teleport(value);
        else if constexpr (std::is_same_v<T, ChangeGameSettingAction>) return runtime_->campaign.changeSetting(value);
        else if constexpr (std::is_same_v<T, ReturnToTitleAction>) { runtime_->control.location = 3; runtime_->control.campaignStarted = false; return {}; }
        else if constexpr (std::is_same_v<T, UseItemAction>) return useItem(value);
        else if constexpr (std::is_same_v<T, UsePartySkillAction>) return runtime_->campaign.usePartySkill(value);
        else if constexpr (std::is_same_v<T, StepAction>) return stepOne(value.direction, value.mode).outcome;
        else if constexpr (std::is_same_v<T, FaceAction>) return runtime_->exploration.face(value.direction);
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
    runtime_->battle.beginBattleOperation(battle, getexp, returnToScript, winJump, lossJump);
    applyBattle(runtime_->battle.takeTransfer());
}
ActionResult Game::answerBattle(const SubmitBattleAction& action)
{
    auto result = runtime_->battle.submitBattleCommand(action);
    applyBattle(runtime_->battle.takeTransfer());
    return result;
}
ActionResult Game::answerBattle(const AnswerBattleRoster& action)
{
    auto result = runtime_->battle.submitBattleRoster(action);
    applyBattle(runtime_->battle.takeTransfer());
    return result;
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
    auto& runtime = *runtime_;
    if (needsGameInput(runtime.state)) return false;
    const auto depth = runtime.scripts.view().scriptContinuation.frames.size();
    const bool scriptWaiting = runtime.battle.blocksScript(depth);
    if (!scriptWaiting)
    {
        auto result = runtime.scripts.advance();
        applyScript(runtime_->scripts.takeTransfer());
        if (result.advanced)
        {
            std::visit([&](const auto& control) {
                using T = std::decay_t<decltype(control)>;
                if constexpr (std::is_same_v<T, ScriptBattleRequest>)
                    beginBattle(control.battle, control.getexp, control.returnToScript, control.winJump, control.lossJump);
                else if constexpr (std::is_same_v<T, ScriptReturned>)
                {
                    if (control.returnEvent) runtime.control.currentEvent = *control.returnEvent;
                    runtime.exploration.setRefresh(1);
                    runtime.presentationEvents.emplace_back(SceneRefreshEvent{});
                    if (control.checkSceneTransition) resolveTransition();
                }
            }, result.control);
            return true;
        }
    }
    if (runtime.battle.advanceBattleAttack() || runtime.battle.advanceBattleOperation() || runtime.battle.advanceBattleControl())
    {
        applyBattle(runtime.battle.takeTransfer());
        return true;
    }
    if (runtime.exploration.advanceEntry(!runtime.scripts.view().scriptContinuation.frames.empty()))
    {
        applyExploration(runtime_->exploration.takeTransfer());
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
