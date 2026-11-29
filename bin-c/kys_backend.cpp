#include "kys_backend.h"
#include "kys_battle_control.h"
#include "kys_campaign.h"
#include "kys_character.h"
#include "kys_content_io.h"
#include "kys_control.h"
#include "kys_packed_save.h"
#include "kys_rule_execution.h"
#include "kys_save_slots.h"
#include "kys_script_campaign.h"
#include "kys_text.h"
#include "kys_view.h"
#include "mods/mod.h"
#include "filefunc.h"

#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <type_traits>

namespace kysppc
{

// Private Game composition. No gameplay helper accepts or retrieves this type.

struct Game::Impl
{
private:
    GameContent contentStorage_;
    friend class Game;
public:
    const GameContent& content = contentStorage_;
    Campaign campaign{contentStorage_};
    ScriptMachine scripts{contentStorage_};
    Exploration exploration{contentStorage_, campaign};
    GameplayRandom random;
    std::vector<PresentationEvent> presentationEvents;
    BattleSystem battle{campaign, random, presentationEvents};
    GameControlData control;
    GameStateView state{control, campaign.view(), scripts.view(), exploration.view(), battle.view(), random.state()};
    ChineseConversion conversion;
    std::chrono::steady_clock::time_point clockOrigin = std::chrono::steady_clock::now();
    Impl()
    {
        campaign.bind(random, presentationEvents);
        scripts.bind(view(), campaign, random, presentationEvents, exploration, battle, clockOrigin);
        battle.bind(view(), scripts);
        exploration.bind(view(), presentationEvents);
    }
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    CampaignDerivedData derived{exploration.entrances()};
    operator RuleExecution() { return {view(), random}; }
    operator RuleView() const { return {campaign.view(), content}; }
    operator ScriptView() const { return {state, content}; }
    operator BattleView() const { return {state, campaign, content}; }
    operator ExplorationView() const { return {state, campaign, content, derived}; }
    operator GameView() const { return view(); }
    GameView view() const { return {state, campaign, content, derived}; }
};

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

void Game::beginCreation(std::optional<uint32_t> seed)
{
    auto& runtime = *runtime_;
    loadInitialCampaign();
    runtime.random.seed(seed.value_or(systemRandomSeed()));
    runtime.control.location = 3;
    runtime.control.campaignStarted = false;
    runtime.exploration.resetEntry();
    runtime.control.characterCreation = CharacterCreationContinuation{};
    runtime.control.characterCreation->name = mods::active(runtime).defaultPlayerName(cp950toutf8(runtime.state.campaign.roles[0].Name, sizeof(runtime.state.campaign.roles[0].Name)));
}

ActionResult Game::answerCreation(const AnswerCharacterName& answer)
{
    auto& runtime = *runtime_;
    auto validation = validateCharacterName(runtime, answer);
    if (!validation.accepted) return validation;
    if (answer.cancel)
    {
        runtime.control.characterCreation.reset();
        return {true, ActionStatus::Canceled, "Character creation canceled"};
    }
    auto& creation = *runtime.control.characterCreation;
    if (!answer.text.empty()) creation.name = answer.text;
    creation.name = runtime.conversion.toTraditional(runtime, creation.name);
    const auto name = utf8tocp950(creation.name);
    const auto home = utf8tocp950(name.size() >= 1 && name.size() <= 7 && creation.name != " " ? creation.name + "居" : "主角的家");
    runtime.campaign.nameCharacter(name, home, mods::active(runtime).renameHomeScene());
    creation.stage = CharacterCreationStage::Roll;
    return {};
}
ActionResult Game::answerCreation(const AnswerStartingStats& answer)
{
    auto& runtime = *runtime_;
    auto validation = validateStartingStats(runtime, answer);
    if (!validation.accepted) return validation;
    runtime.control.characterCreation->stage = answer.accept ? CharacterCreationStage::Finish : CharacterCreationStage::Roll;
    return {};
}

bool Game::advanceCreation()
{
    auto& runtime = *runtime_;
    if (!runtime.control.characterCreation) return false;
    auto& creation = *runtime.control.characterCreation;
    switch (creation.stage)
    {
    case CharacterCreationStage::Roll:
    {
        creation.fixedStats = runtime.campaign.rollStartingStats(creation.name);
        creation.decision = creation.nextDecision++;
        creation.stage = CharacterCreationStage::Stats;
        return true;
    }
    case CharacterCreationStage::Finish:
        runtime.campaign.finishCharacterCreation(creation.name);
        runtime.presentationEvents.emplace_back(IntroductionEvent{filefunc::readFileToString(runtime.content.appPath + "list/start.txt")});
        creation.stage = CharacterCreationStage::EnterScene;
        return true;
    case CharacterCreationStage::EnterScene:
        runtime.exploration.setScene(runtime.content.beginScene);
        runtime.control.currentEvent = -1;
        runtime.exploration.resetJumpGuard();
        creation.stage = CharacterCreationStage::Opening;
        if (runtime.state.exploration.currentScene >= 0) beginSceneEntry(true);
        else runtime.control.location = 0;
        return true;
    case CharacterCreationStage::Opening:
        if (!runtime.state.exploration.sceneEntry && runtime.state.scripts.scriptContinuation.frames.empty())
        {
            runtime.control.campaignStarted = true;
            runtime.control.characterCreation.reset();
            return true;
        }
        return false;
    default: return false;
    }
}

DismissResult Game::dismiss(int role)
{
    auto& runtime = *runtime_;
    DismissResult result{role};
    result.outcome = evaluateExplorationAction(runtime);
    if (!result.outcome.accepted) return result;
    if ((runtime.control.location != 0 && runtime.control.location != 1) || role <= 0 || role >= runtime.state.campaign.roleCount || !runtime.campaign.isPartyMember(role))
    {
        result.outcome = rejectAction("Choose a non-protagonist party member outside battle");
        return result;
    }
    auto leave = std::find(std::begin(runtime.content.leaveList), std::end(runtime.content.leaveList), role);
    if (leave == std::end(runtime.content.leaveList)) result.outcome = rejectAction("Role has no native leave event");
    else
    {
        invokeScript({runtime.content.beginLeaveEvent + static_cast<int>(leave - std::begin(runtime.content.leaveList)) * 2, -1, true});

    }
    return result;
}
DebugResult Game::debug(const DebugCommand &command)
{
    auto& runtime = *runtime_;
    const auto availability = evaluateExplorationAction(runtime);
    if (!availability.accepted) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", availability};
    int scene = command.scene == -1 ? runtime.state.exploration.currentScene : command.scene;
    if (!(scene >= 0 && scene < runtime.state.campaign.sceneAmount)) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", rejectAction("Invalid scene")};
    int x = command.x == -1 ? runtime.state.campaign.scenes[scene].EntranceX : command.x;
    int y = command.y == -1 ? runtime.state.campaign.scenes[scene].EntranceY : command.y;
    if (!(x >= 0 && x < 64 && y >= 0 && y < 64)) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", rejectAction("Invalid coordinates")};
    if (!(command.role >= 0 && command.role < runtime.state.campaign.roleCount)) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", rejectAction("Invalid role")};
    if (!(command.field >= -1 && command.field < static_cast<int>(std::size(runtime.state.campaign.roles[0].Data)) && command.value >= -32768 &&
                command.value <= 32767)) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", rejectAction("Invalid role field/value")};
    if (!(command.script >= -1 && command.script < static_cast<int>(runtime.content.scriptOffsets.size()))) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", rejectAction("Invalid script")};
    runtime.exploration.setScene(scene);
    runtime.control.location = 1;
    runtime.exploration.setScenePosition(x, y);
    runtime.exploration.setCamera(x, y);
    runtime.exploration.resetJumpGuard();
    if (command.field >= 0) ScriptCampaignAccess(runtime.campaign).role(command.role).Data[command.field] = command.value;
    if (command.script >= 0) invokeScript({command.script});
    return {};
}

ActionResult Game::useItem(const UseItemAction& action)
{
    auto& runtime = *runtime_;
    auto evaluation = evaluateItemUse(runtime, action);
    if (!evaluation.accepted) return evaluation;
    const auto choices = queryItemUse(runtime, action.item);
    auto& item = runtime.state.campaign.items[action.item];
    runtime.control.currentItem = action.item;
    if (choices.type == 0)
    {
        if (choices.script >= 0)
        {
            if (choices.event >= 0) { runtime.control.currentEvent = choices.event; runtime.exploration.setCamera(runtime.state.exploration.sceneX, runtime.state.exploration.sceneY); }
            invokeScript({choices.script, -1, true});

        }
        return {};
    }
    if (choices.type == 4) return {true, ActionStatus::NoEffect, "Hidden weapons require battle"};
    auto& recipient = runtime.state.campaign.roles[action.recipient];
    if (choices.type == 3)
    {
        const auto before = recipient;
        runtime.campaign.applyItem(action.recipient, action.item);
        runtime.campaign.changeItemQuantity(action.item, -1);
        runtime.presentationEvents.emplace_back(RoleProgressEvent{RoleProgressKind::Consumed, action.recipient, recipient, 1,
            cp950toutf8(item.Name, sizeof(item.Name)), before});
        return {};
    }
    return runtime.campaign.equip(action);
}

void Game::restorePackedCampaign(PackedCampaign loaded, bool started)
{
    auto& runtime = *runtime_;
    // Prepare allocations and entropy before committing any live state.
    auto empty = std::make_unique<ExplorationData>();
    std::vector<PresentationEvent> events;
    events.emplace_back(SceneRefreshEvent{});
    const auto seed = systemRandomSeed();
    // Assign in place so borrowed field references keep their bindings.
    *runtime.campaign.state_ = std::move(*loaded.records);
    auto& e = *runtime.exploration.data_;
    e = std::move(*empty);
    runtime.exploration.transfer_ = {};
    const auto& p = loaded.position;
    e.inShip = p.inShip;
    e.worldX = p.worldX; e.worldY = p.worldY; e.sceneX = p.sceneX; e.sceneY = p.sceneY;
    e.worldFacing = p.worldFacing; e.shipX = p.shipX; e.shipY = p.shipY;
    e.shipX1 = p.shipX1; e.shipY1 = p.shipY1; e.shipFace = p.shipFace;
    runtime.exploration.setScene(p.savedSceneIndex - 1);
    e.cameraX = p.sceneX; e.cameraY = p.sceneY; e.sceneRolePic = runtime.content.beginWalkPic;
    *runtime.scripts.data_ = {};
    runtime.scripts.transfer_ = {};
    runtime.battle.reset();
    runtime.control = {};
    runtime.control.location = p.savedSceneIndex ? 1 : 0;
    runtime.control.campaignStarted = started;
    runtime.random.seed(seed);
    runtime.exploration.rebuildEntrances();
    runtime.presentationEvents = std::move(events);
}
void Game::loadInitialCampaign()
{
    auto& runtime = *runtime_;
    auto loaded = readPackedCampaign(runtime.content, runtime.campaign.view(), std::filesystem::path(runtime.content.appPath) / "save", 0);
    restorePackedCampaign(std::move(loaded), false);
}
ActionResult Game::saveSlot(const std::filesystem::path& directory, int slot) const
{
    const auto availability = saveAvailability();
    if (!availability.accepted) return availability;
    try { packedSlotPaths(directory, slot); writePackedCampaign(view(), directory, slot); return {}; }
    catch (const std::exception& error) { return rejectAction(error.what()); }
}
ActionResult Game::loadSlot(const std::filesystem::path& directory, int slot)
{
    try
    {
        packedSlotPaths(directory, slot);
        auto loaded = readPackedCampaign(runtime_->content, runtime_->campaign.view(), directory, slot);
        restorePackedCampaign(std::move(loaded), true);
        return {};
    }
    catch (const std::exception& error) { return rejectAction(error.what()); }
}

} // namespace kysppc
