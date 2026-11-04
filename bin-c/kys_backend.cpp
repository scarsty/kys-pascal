#include "kys_backend.h"
#include "kys_runtime.h"
#include "kys_script.h"
#include "kys_save_payload.h"
#include "kys_character.h"
#include "kys_battle_control.h"
#include <type_traits>

Game::Game() : runtime_(std::make_unique<GameRuntime>()) {}
Game::Game(const std::filesystem::path& contentDirectory, const std::filesystem::path& commonDirectory) : Game()
{
    InitializeGameFiles(*runtime_, contentDirectory);
    if (!commonDirectory.empty()) runtime_->content.AppPathCommon = std::filesystem::absolute(commonDirectory).generic_string() + "/";
}
Game::~Game() = default;
const GameState& Game::state() const { return runtime_->state; }
GameView Game::view() const { return *runtime_; }
NavigationResult Game::navigate(int x, int y) { return NavigateGame(*runtime_, x, y); }
NavigationResult Game::travel(int scene) { return TravelGame(*runtime_, scene); }
StepReport Game::step(int direction, int count) { return StepGame(*runtime_, direction, count); }
InteractionReport Game::interact(int slot, int item) { return InteractWithEvent(*runtime_, slot, item); }
DismissResult Game::dismiss(int role) { return DismissPartyMember(*runtime_, role); }
DebugResult Game::debug(const DebugCommand& command) { return ExecuteDebugCommand(*runtime_, command); }
StateObservation Game::observe() const { return ObserveGame(*runtime_, state().campaignStarted || state().characterCreation.has_value(), false, runtime_->legacySaveLineage); }
ActionResult Game::saveAvailability() const { return EvaluateGameSave(state()); }
GameSaveCapture Game::captureSave() const { return CaptureGameSave(*runtime_); }
ActionResult Game::restoreSave(const GameSavePayload& save) { return RestoreGameSave(*runtime_, save); }
std::optional<BattleRosterDecision> Game::battleRoster() const { return QueryBattleRoster(*runtime_); }

ItemUseChoices Game::itemChoices(int item) const { return QueryItemUse(*runtime_, item); }
PartySkillChoices Game::partySkillChoices(PartySkill skill) const { return QueryPartySkill(*runtime_, skill); }

LegalActions Game::legalActions() const
{
    const auto& s = state();
    const bool idle = !HasAutomaticWork(s) && !NeedsGameInput(s);
    const bool exploration = EvaluateExplorationAction(*runtime_).accepted;
    return {idle, s.scriptContinuation.decision.has_value(), idle && !s.campaignStarted,
        s.characterCreation && s.characterCreation->stage == CharacterCreationStage::Name,
        s.characterCreation && s.characterCreation->stage == CharacterCreationStage::Stats,
        s.scriptContinuation.number.has_value(), s.scriptContinuation.text.has_value(),
        s.battleControl && s.battleControl->stage == BattleControlStage::Command,
        idle, s.battleOperation && s.battleOperation->stage == BattleOperationStage::Roster, s.scriptContinuation.aim.has_value(),
        exploration, exploration, exploration, exploration, exploration && s.Where == 1};
}
ActionResult Game::validateAction(const GameAction& action) const
{
    return std::visit([&](const auto& value) -> ActionResult {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, AnswerScriptChoice> || std::is_same_v<T, AnswerScriptNumber> || std::is_same_v<T, AnswerScriptKey> || std::is_same_v<T, AnswerScriptText> || std::is_same_v<T, AnswerScriptAim>)
            return ValidateScriptAnswer(*runtime_, value);
        else if constexpr (std::is_same_v<T, TeleportAction>) return EvaluateTeleport(*runtime_, value);
        else if constexpr (std::is_same_v<T, ChangeGameSettingAction>) return EvaluateGameSetting(*runtime_, value);
        else if constexpr (std::is_same_v<T, ReturnToTitleAction>)
            return state().CurEvent >= 0 || HasAutomaticWork(state()) || NeedsGameInput(state()) ? RejectAction("Finish the active operation before returning to the title") : ActionResult{};
        else if constexpr (std::is_same_v<T, UseItemAction>) return EvaluateItemUse(*runtime_, value);
        else if constexpr (std::is_same_v<T, UsePartySkillAction>) return EvaluatePartySkill(*runtime_, value);
        else if constexpr (std::is_same_v<T, StepAction>) return EvaluateStep(*runtime_, value.direction, value.mode);
        else if constexpr (std::is_same_v<T, FaceAction>) return EvaluateFacing(*runtime_, value.direction);
        else if constexpr (std::is_same_v<T, InteractAction>) return EvaluateInteraction(*runtime_, value.item);
        else if constexpr (std::is_same_v<T, AnswerCharacterName>) return ValidateCharacterName(*runtime_, value);
        else if constexpr (std::is_same_v<T, AnswerStartingStats>) return ValidateStartingStats(*runtime_, value);
        else if constexpr (std::is_same_v<T, SubmitBattleAction>) return ValidateBattleCommand(*runtime_, value);
        else if constexpr (std::is_same_v<T, AnswerBattleRoster>) return ValidateBattleRoster(*runtime_, value);
        else if constexpr (std::is_same_v<T, BeginBattleAction>)
            return legalActions().beginBattle ? ValidateBattleEntry(*runtime_, value.battle) : RejectAction("Complete the pending game operation first");
        else if constexpr (std::is_same_v<T, InterruptBattleAutoAction>)
            return state().battleControl ? ActionResult{} : RejectAction("No active battle controller");
        else if constexpr (std::is_same_v<T, BeginNewGameAction>)
            return legalActions().newGame ? ActionResult{} : RejectAction("A game is already started or has pending work");
        else if constexpr (std::is_same_v<T, InvokeScriptAction>)
        {
            if (!legalActions().invokeScript) return RejectAction("Complete the pending game operation first");
            if (value.script < 0 || value.script >= static_cast<int>(runtime_->content.KIdx.size()))
                return RejectAction("Invalid script ID");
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
            return SubmitScriptAnswer(*runtime_, value);
        else if constexpr (std::is_same_v<T, TeleportAction>) return ExecuteTeleport(*runtime_, value);
        else if constexpr (std::is_same_v<T, ChangeGameSettingAction>) return ApplyGameSetting(*runtime_, value);
        else if constexpr (std::is_same_v<T, ReturnToTitleAction>) { runtime_->state.Where = 3; runtime_->state.campaignStarted = false; return {}; }
        else if constexpr (std::is_same_v<T, UseItemAction>) return ExecuteItemUse(*runtime_, value);
        else if constexpr (std::is_same_v<T, UsePartySkillAction>) return ExecutePartySkill(*runtime_, value);
        else if constexpr (std::is_same_v<T, StepAction>) return ExecuteStep(*runtime_, value.direction, value.mode).outcome;
        else if constexpr (std::is_same_v<T, FaceAction>) return ExecuteFacing(*runtime_, value.direction);
        else if constexpr (std::is_same_v<T, InteractAction>) return ExecuteInteraction(*runtime_, value.item).outcome;
        else if constexpr (std::is_same_v<T, AnswerCharacterName>) return SubmitCharacterName(*runtime_, value);
        else if constexpr (std::is_same_v<T, AnswerStartingStats>) return SubmitStartingStats(*runtime_, value);
        else if constexpr (std::is_same_v<T, SubmitBattleAction>) return SubmitBattleCommand(*runtime_, value);
        else if constexpr (std::is_same_v<T, AnswerBattleRoster>) return SubmitBattleRoster(*runtime_, value);
        else if constexpr (std::is_same_v<T, BeginBattleAction>) { BeginBattleOperation(*runtime_, value.battle, value.getexp); return {}; }
        else if constexpr (std::is_same_v<T, InterruptBattleAutoAction>) return InterruptBattleAuto(*runtime_);
        else if constexpr (std::is_same_v<T, BeginNewGameAction>) { BeginCharacterCreation(*runtime_, value.seed); return {}; }
        else if constexpr (std::is_same_v<T, InvokeScriptAction>) { PushScriptFrame(*runtime_, value.script); return {}; }
    }, action);
}
AdvanceResult Game::advanceAutomatic(WorkBudget budget)
{
    AdvanceResult result;
    while (result.work < budget.instructions && AdvanceGameOperation(*runtime_)) ++result.work;
    result.state = NeedsGameInput(state()) ? WorkState::NeedsInput : HasAutomaticWork(state()) ? WorkState::Automatic : WorkState::Idle;
    result.events = std::move(runtime_->presentationEvents);
    runtime_->presentationEvents.clear();
    return result;
}
ActionResult Game::submitAndDrain(const GameAction& action)
{
    auto result = beginAction(action);
    if (!result.accepted) return result;
    while (HasAutomaticWork(state()))
    {
        // Keep presentation output available to the caller after draining.
        for (unsigned work = 0; work < 256 && AdvanceGameOperation(*runtime_); ++work) {}
    }
    return result;
}
