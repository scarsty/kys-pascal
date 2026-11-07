#include "kys_backend.h"
#include "kys_runtime.h"
#include "kys_content_io.h"
#include "kys_script.h"
#include "kys_save_payload.h"
#include "kys_character.h"
#include "kys_battle_control.h"
#include <type_traits>

namespace kysppc
{

Game::Game() : runtime_(std::make_unique<GameRuntime>()) {}
Game::Game(const std::filesystem::path& contentDirectory, const std::filesystem::path& commonDirectory) : Game()
{
    auto& content = runtime_->contentStorage_;
    content.appPath = std::filesystem::absolute(contentDirectory).generic_string() + "/";
    content.appPathCommon = commonDirectory.empty() ? content.appPath : std::filesystem::absolute(commonDirectory).generic_string() + "/";
    readGameplayContent(content);
    auto initial = std::make_unique<GameState>();
    initializeCampaignState(*initial, content);
    runtime_->restoreSnapshot(*initial);
}
Game::~Game() = default;
const GameStateView& Game::state() const { return runtime_->stateView; }
GameView Game::view() const { return *runtime_; }
NavigationResult Game::navigate(int x, int y) { return navigateGame(*runtime_, x, y); }
NavigationResult Game::travel(int scene) { return travelGame(*runtime_, scene); }
StepReport Game::step(int direction, int count) { return stepGame(*runtime_, direction, count); }
InteractionReport Game::interact(int slot, int item) { return interactWithEvent(*runtime_, slot, item); }
DismissResult Game::dismiss(int role) { return dismissPartyMember(*runtime_, role); }
DebugResult Game::debug(const DebugCommand& command) { return executeDebugCommand(*runtime_, command); }
StateObservation Game::observe() const { return observeGame(*runtime_, state().campaignStarted || state().characterCreation.has_value(), false, runtime_->legacySaveLineage); }
ActionResult Game::saveAvailability() const { return evaluateGameSave(state()); }
GameSaveCapture Game::captureSave() const { return captureGameSave(*runtime_); }
ActionResult Game::restoreSave(const GameSavePayload& save) { return restoreGameSave(*runtime_, save); }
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
            return validateScriptAnswer(*runtime_, value);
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
    return std::visit([&](const auto& value) -> ActionResult {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, AnswerScriptChoice> || std::is_same_v<T, AnswerScriptNumber> || std::is_same_v<T, AnswerScriptKey> || std::is_same_v<T, AnswerScriptText> || std::is_same_v<T, AnswerScriptAim>)
            return submitScriptAnswer(*runtime_, value);
        else if constexpr (std::is_same_v<T, TeleportAction>) return executeTeleport(*runtime_, value);
        else if constexpr (std::is_same_v<T, ChangeGameSettingAction>) return applyGameSetting(*runtime_, value);
        else if constexpr (std::is_same_v<T, ReturnToTitleAction>) { runtime_->state.location = 3; runtime_->state.campaignStarted = false; return {}; }
        else if constexpr (std::is_same_v<T, UseItemAction>) return executeItemUse(*runtime_, value);
        else if constexpr (std::is_same_v<T, UsePartySkillAction>) return executePartySkill(*runtime_, value);
        else if constexpr (std::is_same_v<T, StepAction>) return executeStep(*runtime_, value.direction, value.mode).outcome;
        else if constexpr (std::is_same_v<T, FaceAction>) return executeFacing(*runtime_, value.direction);
        else if constexpr (std::is_same_v<T, InteractAction>) return executeInteraction(*runtime_, value.item).outcome;
        else if constexpr (std::is_same_v<T, AnswerCharacterName>) return submitCharacterName(*runtime_, value);
        else if constexpr (std::is_same_v<T, AnswerStartingStats>) return submitStartingStats(*runtime_, value);
        else if constexpr (std::is_same_v<T, SubmitBattleAction>) return submitBattleCommand(*runtime_, value);
        else if constexpr (std::is_same_v<T, AnswerBattleRoster>) return submitBattleRoster(*runtime_, value);
        else if constexpr (std::is_same_v<T, BeginBattleAction>) { beginBattleOperation(*runtime_, value.battle, value.getexp); return {}; }
        else if constexpr (std::is_same_v<T, InterruptBattleAutoAction>) return interruptBattleAuto(runtime_->state);
        else if constexpr (std::is_same_v<T, BeginNewGameAction>) { beginCharacterCreation(*runtime_, value.seed); return {}; }
        else if constexpr (std::is_same_v<T, InvokeScriptAction>) { pushScriptFrame(*runtime_, value.script); return {}; }
    }, action);
}
AdvanceResult Game::advanceAutomatic(WorkBudget budget)
{
    AdvanceResult result;
    while (result.work < budget.instructions && advanceGameOperation(*runtime_)) ++result.work;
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
        for (unsigned work = 0; work < 256 && advanceGameOperation(*runtime_); ++work) {}
    }
    return result;
}

} // namespace kysppc
