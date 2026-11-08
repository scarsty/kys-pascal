#ifdef KYS_GUI_TESTS
#include "kys_gui_resources.h"
#endif
#include "kys_backend.h"
#include "kys_failure_reporting.h"
#include "kys_game_impl.h"
#include "kys_content_io.h"
#include "kys_queries.h"
#include "kys_observation.h"
#include "kys_rules.h"
#include "rules/dragon_dos12.h"
#include "rules/growth_state.h"
#include "rules/rules_internal.h"
#include "kys_event.h"
#include "kys_operations.h"
#ifdef KYS_GUI_TESTS
#include "kys_gui_context.h"
#include "kys_main.h"
#include "kys_gui_travel.h"
#include "kys_frontend.h"
#endif
#include "kys_save_slots.h"
#include "kys_battle.h"
#ifdef KYS_GUI_TESTS
#include "kys_battle_gui.h"
#endif
#include "kys_battle_control.h"
#include "kys_script.h"
#include "kys_character.h"
#include "kys_save.h"
#include "kys_packed_save.h"
#include "kys_game.h"
#include "mods/mod.h"
#include <array>
#include <map>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <tuple>
#include <type_traits>

namespace kysppc
{

// Tests construct synthetic campaigns directly; frontends have no mutable access.
template<class T> void copyFixtureField(T& destination, const T& source)
{
    if constexpr (std::is_array_v<T>) std::memcpy(destination, source, sizeof(T));
    else destination = source;
}
struct FixtureSnapshot : CampaignData, ScriptData, ExplorationData, BattleData, GameControlData
{
    uint32_t gameRandomState = 0;
};
struct FixtureCapture { std::unique_ptr<FixtureSnapshot> state; };
struct FixtureState
{
    const GameStateView& projection;
    GameControlData& live;
    decltype(ExplorationData::inShip)& inShip;
    decltype(ExplorationData::worldX)& worldX;
    decltype(ExplorationData::worldY)& worldY;
    decltype(ExplorationData::sceneX)& sceneX;
    decltype(ExplorationData::sceneY)& sceneY;
    decltype(ExplorationData::worldFacing)& worldFacing;
    decltype(ExplorationData::shipX)& shipX;
    decltype(ExplorationData::shipY)& shipY;
    decltype(ExplorationData::shipX1)& shipX1;
    decltype(ExplorationData::shipY1)& shipY1;
    decltype(ExplorationData::shipFace)& shipFace;
    decltype(CampaignData::teamList)& teamList;
    decltype(CampaignData::inventory)& inventory;
    decltype(CampaignData::roles)& roles;
    decltype(CampaignData::items)& items;
    decltype(CampaignData::scenes)& scenes;
    decltype(CampaignData::magics)& magics;
    decltype(CampaignData::shops)& shops;
    decltype(CampaignData::sceneAmount)& sceneAmount;
    decltype(CampaignData::roleCount)& roleCount;
    decltype(CampaignData::itemCount)& itemCount;
    decltype(CampaignData::magicCount)& magicCount;
    decltype(CampaignData::sceneTiles)& sceneTiles;
    decltype(CampaignData::sceneEvents)& sceneEvents;
    decltype(BattleData::battleField)& battleField;
    decltype(BattleData::battleRecord)& battleRecord;
    decltype(ExplorationData::exitSceneMusicNum)& exitSceneMusicNum;
    decltype(ScriptData::x50)& x50;
    decltype(ExplorationData::sceneRolePic)& sceneRolePic;
    decltype(CampaignData::semiRealTime)& semiRealTime;
    decltype(ExplorationData::cameraX)& cameraX;
    decltype(ExplorationData::cameraY)& cameraY;
    decltype(ExplorationData::sceneFacing)& sceneFacing;
    decltype(ExplorationData::sceneStep)& sceneStep;
    decltype(ExplorationData::currentScene)& currentScene;
    decltype(GameControlData::currentEvent)& currentEvent;
    decltype(GameControlData::currentItem)& currentItem;
    decltype(BattleData::currentBattle)& currentBattle;
    decltype(GameControlData::location)& location;
    decltype(BattleData::battleRoles)& battleRoles;
    decltype(BattleData::battleRoleCount)& battleRoleCount;
    decltype(BattleData::battleCursorX)& battleCursorX;
    decltype(BattleData::battleCursorY)& battleCursorY;
    decltype(BattleData::battleAimX)& battleAimX;
    decltype(BattleData::battleAimY)& battleAimY;
    decltype(BattleData::battleResult)& battleResult;
    decltype(BattleData::battleRound)& battleRound;
    decltype(CampaignData::maxAddPro)& maxAddPro;
    uint32_t& gameRandomState;
    decltype(ExplorationData::sceneJumpGuardX)& sceneJumpGuardX;
    decltype(ExplorationData::sceneJumpGuardY)& sceneJumpGuardY;
    decltype(CampaignData::expRate)& expRate;
    decltype(ScriptData::scriptContinuation)& scriptContinuation;
    decltype(GameControlData::characterCreation)& characterCreation;
    decltype(ExplorationData::sceneEntry)& sceneEntry;
    decltype(GameControlData::campaignStarted)& campaignStarted;
    decltype(BattleData::battleControl)& battleControl;
    decltype(BattleData::battleOperation)& battleOperation;
    decltype(BattleData::battleAttack)& battleAttack;
    decltype(BattleData::nextBattleDecision)& nextBattleDecision;
    decltype(CampaignData::ruleConfig)& ruleConfig;
    FixtureState(const GameStateView& view, GameControlData& simulation, CampaignData& records, ScriptData& scripts, ExplorationData& exploration, BattleData& battle, uint32_t& randomState) : projection(view), live(simulation),
        inShip(exploration.inShip),
        worldX(exploration.worldX),
        worldY(exploration.worldY),
        sceneX(exploration.sceneX),
        sceneY(exploration.sceneY),
        worldFacing(exploration.worldFacing),
        shipX(exploration.shipX),
        shipY(exploration.shipY),
        shipX1(exploration.shipX1),
        shipY1(exploration.shipY1),
        shipFace(exploration.shipFace),
        teamList(records.teamList),
        inventory(records.inventory),
        roles(records.roles),
        items(records.items),
        scenes(records.scenes),
        magics(records.magics),
        shops(records.shops),
        sceneAmount(records.sceneAmount),
        roleCount(records.roleCount),
        itemCount(records.itemCount),
        magicCount(records.magicCount),
        sceneTiles(records.sceneTiles),
        sceneEvents(records.sceneEvents),
        battleField(battle.battleField),
        battleRecord(battle.battleRecord),
        exitSceneMusicNum(exploration.exitSceneMusicNum),
        x50(scripts.x50),
        sceneRolePic(exploration.sceneRolePic),
        semiRealTime(records.semiRealTime),
        cameraX(exploration.cameraX),
        cameraY(exploration.cameraY),
        sceneFacing(exploration.sceneFacing),
        sceneStep(exploration.sceneStep),
        currentScene(exploration.currentScene),
        currentEvent(simulation.currentEvent),
        currentItem(simulation.currentItem),
        currentBattle(battle.currentBattle),
        location(simulation.location),
        battleRoles(battle.battleRoles),
        battleRoleCount(battle.battleRoleCount),
        battleCursorX(battle.battleCursorX),
        battleCursorY(battle.battleCursorY),
        battleAimX(battle.battleAimX),
        battleAimY(battle.battleAimY),
        battleResult(battle.battleResult),
        battleRound(battle.battleRound),
        maxAddPro(records.maxAddPro),
        gameRandomState(randomState),
        sceneJumpGuardX(exploration.sceneJumpGuardX),
        sceneJumpGuardY(exploration.sceneJumpGuardY),
        expRate(records.expRate),
        scriptContinuation(scripts.scriptContinuation),
        characterCreation(simulation.characterCreation),
        sceneEntry(exploration.sceneEntry),
        campaignStarted(simulation.campaignStarted),
        battleControl(battle.battleControl),
        battleOperation(battle.battleOperation),
        battleAttack(battle.battleAttack),
        nextBattleDecision(battle.nextBattleDecision),
        ruleConfig(records.ruleConfig) {}
    operator const GameStateView&() const { return projection; }
    operator ScriptStateView() const { return projection; }
    operator BattleStateView() const { return projection; }
    operator SceneStateView() const { return projection; }
    operator GameControlData&() const { return live; }
    FixtureState& operator=(const FixtureState& source)
    {
        copyFixtureField(inShip, source.inShip);
        copyFixtureField(worldX, source.worldX);
        copyFixtureField(worldY, source.worldY);
        copyFixtureField(sceneX, source.sceneX);
        copyFixtureField(sceneY, source.sceneY);
        copyFixtureField(worldFacing, source.worldFacing);
        copyFixtureField(shipX, source.shipX);
        copyFixtureField(shipY, source.shipY);
        copyFixtureField(shipX1, source.shipX1);
        copyFixtureField(shipY1, source.shipY1);
        copyFixtureField(shipFace, source.shipFace);
        copyFixtureField(teamList, source.teamList);
        copyFixtureField(inventory, source.inventory);
        copyFixtureField(roles, source.roles);
        copyFixtureField(items, source.items);
        copyFixtureField(scenes, source.scenes);
        copyFixtureField(magics, source.magics);
        copyFixtureField(shops, source.shops);
        copyFixtureField(sceneAmount, source.sceneAmount);
        copyFixtureField(roleCount, source.roleCount);
        copyFixtureField(itemCount, source.itemCount);
        copyFixtureField(magicCount, source.magicCount);
        copyFixtureField(sceneTiles, source.sceneTiles);
        copyFixtureField(sceneEvents, source.sceneEvents);
        copyFixtureField(battleField, source.battleField);
        copyFixtureField(battleRecord, source.battleRecord);
        copyFixtureField(exitSceneMusicNum, source.exitSceneMusicNum);
        copyFixtureField(x50, source.x50);
        copyFixtureField(sceneRolePic, source.sceneRolePic);
        copyFixtureField(semiRealTime, source.semiRealTime);
        copyFixtureField(cameraX, source.cameraX);
        copyFixtureField(cameraY, source.cameraY);
        copyFixtureField(sceneFacing, source.sceneFacing);
        copyFixtureField(sceneStep, source.sceneStep);
        copyFixtureField(currentScene, source.currentScene);
        copyFixtureField(currentEvent, source.currentEvent);
        copyFixtureField(currentItem, source.currentItem);
        copyFixtureField(currentBattle, source.currentBattle);
        copyFixtureField(location, source.location);
        copyFixtureField(battleRoles, source.battleRoles);
        copyFixtureField(battleRoleCount, source.battleRoleCount);
        copyFixtureField(battleCursorX, source.battleCursorX);
        copyFixtureField(battleCursorY, source.battleCursorY);
        copyFixtureField(battleAimX, source.battleAimX);
        copyFixtureField(battleAimY, source.battleAimY);
        copyFixtureField(battleResult, source.battleResult);
        copyFixtureField(battleRound, source.battleRound);
        copyFixtureField(maxAddPro, source.maxAddPro);
        copyFixtureField(gameRandomState, source.gameRandomState);
        copyFixtureField(sceneJumpGuardX, source.sceneJumpGuardX);
        copyFixtureField(sceneJumpGuardY, source.sceneJumpGuardY);
        copyFixtureField(expRate, source.expRate);
        copyFixtureField(scriptContinuation, source.scriptContinuation);
        copyFixtureField(characterCreation, source.characterCreation);
        copyFixtureField(sceneEntry, source.sceneEntry);
        copyFixtureField(campaignStarted, source.campaignStarted);
        copyFixtureField(battleControl, source.battleControl);
        copyFixtureField(battleOperation, source.battleOperation);
        copyFixtureField(battleAttack, source.battleAttack);
        copyFixtureField(nextBattleDecision, source.nextBattleDecision);
        copyFixtureField(ruleConfig, source.ruleConfig);
        return *this;
    }
};

struct GameFixtureAccess
{
    using FixtureRuntime = Game::Impl;
#ifdef KYS_GUI_TESTS
    using RenderData = GuiRenderer::Data;
    static RenderData& renderData(GuiSession& game) { return *game.render.gui; }
    static GuiInput& input(GuiSession& game) { return game.input; }
    static GuiMenus& menus(GuiSession& game) { return game.menus; }
    static GuiAnimationState& animation(GuiSession& game) { return game.animation; }
    static auto& navigation(GuiSession& game) { return *game.exploration.navigation; }
    static SceneImage sceneImage(GuiSession& game) { return game.render.sceneImage(); }
    static void resetPresentation(GuiSession& game) { game.resetPresentation(); }
    static ActionResult useGuiItem(GuiSession& game, int item) { return game.useGuiItem(item); }
    static ActionResult useGuiPartySkill(GuiSession& game, PartySkill skill) { return game.useGuiPartySkill(skill); }
#endif
    static FixtureState& state(FixtureRuntime& game)
    {
        // Test-only borrowed projections. Rebind when a later fixture reuses a
        // destroyed Game's address; no mutable fixture API exists in production.
        static std::map<FixtureRuntime*, std::unique_ptr<FixtureState>> fixtures;
        auto& fixture = fixtures[&game];
        if (!fixture || &fixture->roles != &game.campaign.state_->roles ||
            &fixture->x50 != &game.scripts.data_->x50 || &fixture->sceneX != &game.exploration.data_->sceneX || &fixture->battleRoles != &game.battle.data_->battleRoles)
            fixture = std::make_unique<FixtureState>(game.state, game.control, *game.campaign.state_, *game.scripts.data_, *game.exploration.data_, *game.battle.data_, game.random.state_);
        return *fixture;
    }
    template<class... A> static auto instruct_21(FixtureRuntime& game, A&&... args) { auto result = [&]() { return game.scripts.instruct_21(std::forward<A>(args)...); };
        if constexpr (std::is_void_v<decltype(result())>) { result(); owner(game).applyScript(game.scripts.takeTransfer()); }
        else { auto value = result(); owner(game).applyScript(game.scripts.takeTransfer()); return value; } }
    template<class... A> static auto instruct_3(FixtureRuntime& game, A&&... args) { auto result = [&]() { return game.scripts.instruct_3(std::forward<A>(args)...); };
        if constexpr (std::is_void_v<decltype(result())>) { result(); owner(game).applyScript(game.scripts.takeTransfer()); }
        else { auto value = result(); owner(game).applyScript(game.scripts.takeTransfer()); return value; } }
    template<class... A> static auto instruct_32(FixtureRuntime& game, A&&... args) { auto result = [&]() { return game.scripts.instruct_32(std::forward<A>(args)...); };
        if constexpr (std::is_void_v<decltype(result())>) { result(); owner(game).applyScript(game.scripts.takeTransfer()); }
        else { auto value = result(); owner(game).applyScript(game.scripts.takeTransfer()); return value; } }
    template<class... A> static auto instruct_33(FixtureRuntime& game, A&&... args) { auto result = [&]() { return game.scripts.instruct_33(std::forward<A>(args)...); };
        if constexpr (std::is_void_v<decltype(result())>) { result(); owner(game).applyScript(game.scripts.takeTransfer()); }
        else { auto value = result(); owner(game).applyScript(game.scripts.takeTransfer()); return value; } }
    template<class... A> static auto instruct_41(FixtureRuntime& game, A&&... args) { auto result = [&]() { return game.scripts.instruct_41(std::forward<A>(args)...); };
        if constexpr (std::is_void_v<decltype(result())>) { result(); owner(game).applyScript(game.scripts.takeTransfer()); }
        else { auto value = result(); owner(game).applyScript(game.scripts.takeTransfer()); return value; } }
    template<class... A> static auto instruct_50e(FixtureRuntime& game, A&&... args) { auto result = [&]() { return game.scripts.instruct_50e(std::forward<A>(args)...); };
        if constexpr (std::is_void_v<decltype(result())>) { result(); owner(game).applyScript(game.scripts.takeTransfer()); }
        else { auto value = result(); owner(game).applyScript(game.scripts.takeTransfer()); return value; } }
    template<class... A> static auto instruct_27(FixtureRuntime& game, A&&... args) { auto result = [&]() { return game.scripts.instruct_27(std::forward<A>(args)...); };
        if constexpr (std::is_void_v<decltype(result())>) { result(); owner(game).applyScript(game.scripts.takeTransfer()); }
        else { auto value = result(); owner(game).applyScript(game.scripts.takeTransfer()); return value; } }
    template<class... A> static auto instruct_30(FixtureRuntime& game, A&&... args) { auto result = [&]() { return game.scripts.instruct_30(std::forward<A>(args)...); };
        if constexpr (std::is_void_v<decltype(result())>) { result(); owner(game).applyScript(game.scripts.takeTransfer()); }
        else { auto value = result(); owner(game).applyScript(game.scripts.takeTransfer()); return value; } }
    template<class... A> static auto newTalk(FixtureRuntime& game, A&&... args) { auto result = [&]() { return game.scripts.newTalk(std::forward<A>(args)...); };
        if constexpr (std::is_void_v<decltype(result())>) { result(); owner(game).applyScript(game.scripts.takeTransfer()); }
        else { auto value = result(); owner(game).applyScript(game.scripts.takeTransfer()); return value; } }
    static FixtureCapture capture(const FixtureRuntime& game)
    {
        auto snapshot = std::make_unique<FixtureSnapshot>();
        static_cast<CampaignData&>(*snapshot) = *game.campaign.state_;
        static_cast<ScriptData&>(*snapshot) = *game.scripts.data_;
        static_cast<ExplorationData&>(*snapshot) = *game.exploration.data_;
        static_cast<BattleData&>(*snapshot) = *game.battle.data_;
        static_cast<GameControlData&>(*snapshot) = game.control;
        snapshot->gameRandomState = game.random.state();
        return {std::move(snapshot)};
    }
    static ActionResult restore(Game& owner, const FixtureCapture& captured)
    {
        auto& game = runtime(owner);
        const auto& snapshot = *captured.state;
        *game.campaign.state_ = snapshot;
        *game.scripts.data_ = snapshot;
        *game.exploration.data_ = snapshot;
        *game.battle.data_ = snapshot;
        game.control = snapshot;
        game.random.seed(snapshot.gameRandomState);
        game.scripts.transfer_ = {};
        game.exploration.transfer_ = {};
        game.battle.transfer_ = {};
        game.exploration.rebuildEntrances();
        game.presentationEvents.clear();
        return {};
    }
    static ActionResult submitBattle(FixtureRuntime& game, const SubmitBattleAction& action) { return owner(game).answerBattle(action); }
    static void beginBattleControl(FixtureRuntime& game) { game.battle.beginBattleControl(); }
    static auto nearestMoveByPro(FixtureRuntime& game, const MovementSearch& search) { auto result = game.battle.nearestMoveByPro(search); owner(game).applyBattle(game.battle.takeTransfer()); return result; }
    static auto tryMoveAttack(FixtureRuntime& game, const AttackSearch& search) { auto result = game.battle.tryMoveAttack(search); owner(game).applyBattle(game.battle.takeTransfer()); return result; }
    static auto executeBattleCommand(FixtureRuntime& game, int actor, const BattleCommand& command) { auto result = game.battle.executeBattleCommand(actor, command); owner(game).applyBattle(game.battle.takeTransfer()); return result; }
    static auto& owners() { static std::map<FixtureRuntime*, Game*> games; return games; }
    static Game& owner(FixtureRuntime& game) { return *owners().at(&game); }
    static StepResult step(FixtureRuntime& game, int direction, StepMode mode = StepMode::Keyboard) { return owner(game).stepOne(direction, mode); }
    static bool advance(FixtureRuntime& game) { return owners().at(&game)->advanceOperation(); }
    static FixtureRuntime& runtime(Game& game) { owners()[game.runtime_.get()] = &game; return *game.runtime_; }
    static GameContent& content(FixtureRuntime& game) { return game.contentStorage_; }
};

using FixtureRuntime = GameFixtureAccess::FixtureRuntime;

namespace dos = rules::dragon_dos12;

namespace
{
void check(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

#ifdef KYS_GUI_TESTS
struct GuiTestSurface
{
    explicit GuiTestSurface(GuiSession& game)
    {
        check(SDL_Init(SDL_INIT_EVENTS), "Native input events must initialize");
        GameFixtureAccess::renderData(game).surfaces().screen = SDL_CreateSurface(800, 450, SDL_PIXELFORMAT_ARGB8888);
        check(GameFixtureAccess::renderData(game).surfaces().screen != nullptr, "GUI translation needs an offscreen surface");
    }
    ~GuiTestSurface() { SDL_QuitSubSystem(SDL_INIT_EVENTS); }
};
#endif

void dialogueInputLifetime(FixtureRuntime&)
{
#ifdef KYS_GUI_TESTS
    static_assert(!std::is_base_of_v<GameView, GuiSession>);
    static_assert(!std::is_copy_constructible_v<GuiSession>);
    static_assert(!std::is_copy_constructible_v<GuiInput>);
    static_assert(std::is_const_v<std::remove_reference_t<decltype(std::declval<GuiInput&>().event())>>);
    Game firstGame, secondGame;
    GuiSession first(firstGame), second(secondGame);
    auto& a = GameFixtureAccess::input(first);
    auto& b = GameFixtureAccess::input(second);
    check(!a.dialogueHeld(true, 100) && !a.dialogueHeld(true, 749), "Dialogue repeat waits for the initial delay");
    check(a.dialogueHeld(true, 750), "Dialogue repeat starts after 650 ms");
    check(!a.dialogueHeld(true, 1099) && a.dialogueHeld(true, 1100), "Dialogue repeat uses 350 ms intervals across pages");
    check(!b.dialogueHeld(true, 1100) && !b.dialogueHeld(true, 1749) && b.dialogueHeld(true, 1750), "Dialogue sessions keep independent repeat clocks");
    check(a.dialogueRelease(true), "Confirm release after a repeat must be consumed");
    check(!a.dialogueRelease(true), "A new confirm release must advance");
    check(b.dialogueRelease(false) == false, "A non-confirm release still advances and clears the timer");
    check(!b.dialogueHeld(true, 1800) && !b.dialogueHeld(true, 2449) && b.dialogueHeld(true, 2450), "Release starts a fresh initial delay");
    b.resetDialogue();
    check(!b.dialogueRelease(true), "Focus loss clears the repeated flag");
    check(!a.dialogueHeld(true, 3000) && !a.dialogueHeld(false, 3200) && !a.dialogueHeld(true, 3300) && !a.dialogueHeld(true, 3949) && a.dialogueHeld(true, 3950), "No held input resets the repeat clock");
#endif
}

void guiResourceOwnership(FixtureRuntime&)
{
    static_assert(!std::is_convertible_v<RoleId, BattleActorIndex>);
    static_assert(!std::is_convertible_v<ItemId, MagicSlot>);
    static_assert(!std::is_base_of_v<GameView, RuleExecution>);
    static_assert(std::is_const_v<std::remove_reference_t<decltype(std::declval<RuleView>().campaign)>>);
    static_assert(!std::is_convertible_v<int, BattleActorIndex>);
#ifdef KYS_GUI_TESTS
    static_assert(!std::is_copy_constructible_v<SurfaceHandle> && std::is_move_constructible_v<SurfaceHandle>);
    static_assert(!std::is_copy_constructible_v<AudioPlayer>);
    {
        check(SDL_Init(SDL_INIT_EVENTS), "Event watch lifetime fixture must initialize");
        struct Events { ~Events() { SDL_QuitSubSystem(SDL_INIT_EVENTS); } } events;
        Game firstGame, secondGame;
        auto first = std::make_unique<GuiSession>(firstGame);
        GuiSession second(secondGame);
        auto& a = GameFixtureAccess::input(*first);
        auto& b = GameFixtureAccess::input(second);
        a.watchEvents();
        a.watchEvents();
        b.watchEvents();
        a.setKey(SDLK_LEFT);
        b.setKey(SDLK_RIGHT);
        check(a.event().key.key == SDLK_LEFT && b.event().key.key == SDLK_RIGHT,
            "Event storage must belong to each input owner");
        first.reset();
        SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
        SDL_Event key{}; key.type = SDL_EVENT_KEY_UP; key.key.key = SDLK_RETURN;
        check(SDL_PushEvent(&key) && b.poll() && b.event().key.key == SDLK_RETURN,
            "Removing a repeated event watch must leave the other session's input usable");
    }
    auto surface = [] { return SDL_CreateSurface(8, 8, SDL_PIXELFORMAT_ARGB8888); };
    // Warm SDL's allocation bookkeeping before checking repeated lifetimes.
    SDL_DestroySurface(surface());
    const int baseline = SDL_GetNumAllocations();
    for (int attempt = 0; attempt < 3; ++attempt)
    {
        try
        {
            auto first = std::make_unique<GameFixtureAccess::RenderData>();
            auto second = std::make_unique<GameFixtureAccess::RenderData>();
            first->surfaces().screen = surface();
            first->surfaces().titleLabels = surface();
            first->surfaces().headSurface.push_back(surface());
            first->bHead.push_back(first->surfaces().headSurface[0]);
            first->surfaces().images["test"] = surface();
            first->surfaces().images["test"] = surface();    // Replacing a cache entry releases its old surface.
            first->surfaces().virtualKeyA = surface();
            first->surfaces().virtualKeyA = surface();
            AudioPlayer audio;
            audio.configure(3, 2, 1);
            audio.reset();
            audio.reset();
            check(audio.musicCount() == 3 && audio.soundCount() == 2,
                "Resetting audio retains its configured cache sizes");
            check(first->surfaces().screen && first->surfaces().headSurface[0], "Offscreen resources must allocate");
            check(!second->surfaces().screen && second->surfaces().images.empty() && second->bHead.empty(),
                "GUI sessions must not share resources or presentation caches");
            GuiPreferences firstSettings, secondSettings;
            secondSettings.volume = 7;
            check(firstSettings.volume == 30, "GUI settings must belong to their session");
            if (attempt == 0)
            {
                first->releaseSurfaces();
                first->releaseSurfaces();
                check(!first->surfaces().screen && !first->surfaces().titleLabels && first->surfaces().images.empty() && first->surfaces().headSurface.empty() && first->bHead.empty(),
                    "Resource cleanup must clear owners and borrowed portrait references and be repeatable");
            }
            // Exercise the same unwinding used by a nested quit or failed startup.
            if (attempt == 2) throw std::runtime_error("Synthetic startup failure");
            throw GuiExit{};
        }
        catch (const GuiExit&) {}
        catch (const std::runtime_error& error)
        {
            check(attempt == 2 && std::string(error.what()) == "Synthetic startup failure",
                "Only the expected startup failure may be consumed");
        }
        check(SDL_GetNumAllocations() == baseline,
            "Partial startup and repeated GUI lifetimes must release all offscreen SDL allocations");
    }
    {
        struct TemporaryAudio
        {
            std::filesystem::path path = std::filesystem::temp_directory_path() /
                ("kys-audio-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
            ~TemporaryAudio() { std::filesystem::remove_all(path); }
        } assets;
        std::filesystem::create_directories(assets.path / "music");
        // SDL detects the WAV header even with the numbered music filename.
        const unsigned char wave[] = {
            'R','I','F','F',52,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,
            1,0,1,0,34,86,0,0,68,172,0,0,2,0,16,0,'d','a','t','a',16,0,0,0,
            0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
        const auto music = assets.path / "music/0.mp3";
        { std::ofstream output(music, std::ios::binary); output.write(reinterpret_cast<const char*>(wave), sizeof(wave)); }
        AudioPlayer audio;
        // Exercise real tracks through the public lifecycle on a dummy device.
        SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
        audio.configure(2, 2, 1);
        const auto path = assets.path.generic_string() + "/";
        audio.initialize(path, path);
        check(audio.available(), "Dummy mixer device must initialize");
        audio.setVolume(7, 11);
        audio.playMusic(0, -1);
        check(audio.currentMusic() == 0, "Loaded music must play through the owning track");
        audio.playMusic(1, -1);
        audio.playMusic(-1, -1);
        audio.playSound(0);
        audio.playAttackSound(0, 0);
        check(audio.currentMusic() == 0, "Missing music must not replace current playback");
        AudioPlayer second;
        second.configure(2, 2, 1);
        second.initialize(path, path);
        check(second.currentMusic() == -1, "Audio sessions keep independent playback state");
        second.playMusic(0, -1);
        audio.stopMusic();
        audio.reset();
        audio.reset();
        check(second.available() && second.currentMusic() == 0, "Resetting one audio session must preserve the other");
        check(!audio.available() && audio.musicCount() == 2 && audio.soundCount() == 2,
            "Resetting audio releases the mixer and retains configured cache sizes");
    }
#endif
}

const RulesRandom zero = [](int) { return 0; };
const RulesRandom maximum = [](int bound) { return bound - 1; };

TRole role()
{
    TRole r{ };
    r.Level = 1;
    r.IncLife = 3;
    r.Aptitude = 70;
    r.CurrentHP = r.MaxHP = 100;
    r.CurrentMP = r.MaxMP = 100;
    r.Attack = r.Speed = r.Defence = 30;
    r.PhyPower = 100;
    r.Equip[0] = r.Equip[1] = -1;
    for (int index : { 46, 47, 48, 50, 51, 52, 54 })
    {
        r.Data[index] = 30;
    }
    return r;
}

RulesRandom sequence(unsigned& state)
{
    return [&state](int bound)
    {
        state = state * 1664525u + 1013904223u;
        return static_cast<int>((state >> 1) % bound);
    };
}

struct TemporaryIni
{
    std::filesystem::path path = std::filesystem::temp_directory_path() /
        ("kys-mod-config-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".ini");
    ~TemporaryIni() {  }
    void write(const std::string& text) const { std::ofstream out(path); out << text; }
    void load(FixtureRuntime& game, const std::string& text) const { write(text); loadGameRules(GameFixtureAccess::content(game), path.string()); GameFixtureAccess::state(game).ruleConfig = game.content.initialRuleConfig; }
};

void selectMod(FixtureRuntime& game, int version)
{
    TemporaryIni ini;
    ini.write("[system]\nMODVersion=" + std::to_string(version) + "\n");
    mods::loadDefinition(GameFixtureAccess::content(game), ini.path.string());
}

void specialStartingStats(FixtureRuntime& game)
{
    selectMod(game, 12);
    for (auto random : { zero, maximum })
    {
        auto ordinary = role();
        auto expected = ordinary;
        dos::rollStartingStats(expected, random);
        auto result = mods::active(game).createStartingStats(ordinary, "ordinary", random);
        check(!result.fixed && std::memcmp(&ordinary, &expected, sizeof(ordinary)) == 0,
            "Ordinary names must use the complete DOS starting roll and allow rerolls");
        for (auto [name, attack, aptitude] : { std::tuple{ "\xe5\xb0\x8f\xe5\xb0\x8f\xe8\xb1\xac", 30, 100 }, { "\xe8\xa6\x8b\xe8\xb3\xa2\xe6\x80\x9d\xe9\xbd\x8a", 60, 45 } })
        {
            auto hero = role();
            hero.DefPoi = 99;
            int draws = 0;
            result = mods::active(game).createStartingStats(hero, name, [&](int bound) { ++draws; return random(bound); });
            check(!result.fixed && draws == 17 && mods::active(game).applySpecialStartingStats(hero, name),
                "Special names must initialize DOS stats exactly once before selecting fixed stats");
            check(hero.CurrentHP == 50 && hero.MaxHP == 50 && hero.CurrentMP == 50 && hero.MaxMP == 50 && hero.MPType == 2 && hero.IncLife == 10,
                "Special names must set the original preset HP and MP");
            check(hero.Attack == attack && hero.Defence == attack && hero.Speed == 30 && hero.Aptitude == aptitude,
                "Special name preset must use the expected attributes");
            check(hero.Medicine == 30 && hero.UsePoi == 30 && hero.MedPoi == 30 && hero.Fist == 30 && hero.Sword == 30 && hero.Knife == 30 && hero.Unusual == 30 && hero.HidWeapon == 30 && hero.DefPoi == expected.DefPoi,
                "Special names must retain DOS initialization for attributes outside their presets");
        }
    }
    selectMod(game, 11);
    auto hero = role();
    auto result = mods::active(game).createStartingStats(hero, "\xe5\xb0\x8f\xe5\xb0\x8f\xe8\xb1\xac", zero);
    check(!result.fixed && hero.MaxHP == 25 && hero.MaxMP == 25 && hero.Aptitude == 1,
        "Other mods must retain their own character creation");
    selectMod(game, 23);
    for (const char* name : { "遊客", "游客" })
    {
        hero = role();
        check(mods::active(game).applySpecialStartingStats(hero, name), "Xiaomeng must recognize both visitor spellings");
        check(hero.MaxHP == 50 && hero.MaxMP == 50 && hero.Aptitude == 100
                && hero.Magic[0] == 94 && hero.MagLevel[0] == 850 && hero.AttTwice == 1,
            "The visitor preset must include its starting stats, magic and double attacks");
    }
    selectMod(game, 12);
}

void startingStats(FixtureRuntime& game)
{
    const std::array<int, 17> bounds = { 2, 20, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 5, 10, 35 };
    for (int tier : { 0, 1, 2, 7, 8, 9 })
    {
        for (bool high : { false, true })
        {
            auto r = role();
            r.Ethics = 77;
            int drawIndex = 0;
            dos::rollStartingStats(r, [&](int bound)
            {
                check(drawIndex < static_cast<int>(bounds.size()), "Starting rolls must not draw extra values");
                int expected = drawIndex == 16 && tier >= 2 ? 20 : bounds[drawIndex];
                check(bound == expected, "Starting roll order and bounds must match DOS");
                int value = drawIndex == 15 ? tier : high ? bound - 1 : 0;
                ++drawIndex;
                return value;
            });
            check(drawIndex == 17, "Starting rolls must consume every DOS draw");
            int aptitudeBase = tier < 2 ? 30 : tier < 8 ? 60 : 75;
            int aptitudeSpread = tier < 2 ? 35 : 20;
            check(r.Aptitude == aptitudeBase + (high ? aptitudeSpread - 1 : 0), "Aptitude bands must match DOS");
            check(r.MPType == int(high) && r.MaxMP == (high ? 40 : 21) && r.CurrentMP == r.MaxMP,
                "Starting MP must match DOS and be full");
            for (int i = 43; i <= 54; ++i)
                check(r.Data[i] == (high ? 30 : 21), "All twelve DOS starting stats, including poison resistance, must be rolled");
            check(r.IncLife == (high ? 7 : 3) && r.MaxHP == (high ? 50 : 38) && r.CurrentHP == r.MaxHP,
                "Starting HP must be tied to the DOS growth base");
            check(r.Ethics == 77 && r.Level == 1, "Starting rolls must preserve unrelated role data");
        }
    }
    auto r = role();
    r.Level = 2;
    dos::rollStartingStats(r, zero);
    check(r.MaxHP == 47, "Starting HP must account for the template's level");
    mods::active(game).createStartingStats(r, "ordinary", zero);
    check(r.MaxHP == 47 && r.MaxMP == 21, "Dragon must select DOS starting rolls");
}

void levelGrowth(FixtureRuntime& game)
{
    game.campaign.setGrowthMode(GrowthMode::FixedRandom);
    GameFixtureAccess::state(game).roles[0] = role();
    std::fill(std::begin(GameFixtureAccess::state(game).roles[0].TakingItem), std::end(GameFixtureAccess::state(game).roles[0].TakingItem), -1);
    rules::growth::writeSeed(GameFixtureAccess::state(game).roles[0], 0x12345678);
    for (int aptitude : { 0, 29, 30, 49, 50, 69, 70, 89, 90, 100 })
    {
        auto batch = role(), separate = batch;
        batch.Aptitude = separate.Aptitude = aptitude;
        unsigned batchSeed = 12345, separateSeed = batchSeed;
        auto batchRandom = sequence(batchSeed), separateRandom = sequence(separateSeed);
        batch.Exp = 750;
        check(dos::levelUp(game, batch, batchRandom, 15) == 5, "Batch must gain five levels");
        for (int xp : { 50, 150, 300, 500, 750 })
        {
            separate.Exp = xp;
            check(dos::levelUp(game, separate, separateRandom, 15) == 1, "Separate settlement must gain one level");
        }
        check(std::memcmp(&batch, &separate, sizeof(batch)) == 0,
            "Batch and separate growth must match for the same random sequence");
        check(batchSeed == 12345 && separateSeed == 12345, "Fixed growth must not consume the supplied ordinary RNG");
    }
    game.campaign.setGrowthMode(GrowthMode::Average);
    auto r = role();
    r.Exp = 750;
    dos::levelUp(game, r, [](int bound) { return std::min(1, bound - 1); });
    check(r.Medicine == 35 && r.UsePoi == 35 && r.MedPoi == 35 && r.Fist == 35
            && r.Sword == 35 && r.Knife == 35 && r.HidWeapon == 35,
        "All seven eligible abilities must grow five times");
    r = role();
    r.Exp = 750;
    r.Medicine = r.UsePoi = r.MedPoi = 99;
    r.Fist = 20;
    r.Sword = 21;
    r.HidWeapon = 0;
    r.Hurt = r.Poison = 50;
    game.campaign.setGrowthMode(GrowthMode::Maximum);
    dos::levelUp(game, r, maximum);
    check(r.Medicine == 100 && r.UsePoi == 100 && r.MedPoi == 100, "Medical caps must apply per level");
    check(r.Fist == 20 && r.Sword == 31 && r.HidWeapon == 10, "Growth eligibility must remain intact");
    check(r.CurrentHP == r.MaxHP && r.CurrentMP == r.MaxMP && r.PhyPower == 100
            && r.Hurt == 0 && r.Poison == 0,
        "Level-up must restore resources and clear status");
    r.Exp = 52000;
    check(dos::levelUp(game, r, maximum) == 24 && r.Level == 30, "Cumulative XP must reach level 30");
    check(dos::levelUp(game, r, maximum) == 0, "Level cap must prevent further growth");
    check(!describeGameRules(game).batchGrowth, "Rule metadata must describe per-level rolls");
    game.campaign.setGrowthMode(GrowthMode::Original);
}

template<class F> void rejects(F fn, const char* message)
{
    bool rejected = false;
    try { fn(); } catch (const std::runtime_error&) { rejected = true; }
    check(rejected, message);
}

void scriptMutationBounds(FixtureRuntime& game)
{
    struct Restore
    {
        FixtureRuntime& game;
        decltype(GameFixtureAccess::content(game).scriptOffsets) idx = std::move(GameFixtureAccess::content(game).scriptOffsets);
        decltype(GameFixtureAccess::content(game).scriptBytes) def = std::move(GameFixtureAccess::content(game).scriptBytes);
        int16_t value = GameFixtureAccess::state(game).x50[0];
        ~Restore() { GameFixtureAccess::content(game).scriptOffsets = std::move(idx); GameFixtureAccess::content(game).scriptBytes = std::move(def); GameFixtureAccess::state(game).x50[0] = value; }
    } restore{game};
    GameFixtureAccess::state(game).x50[0] = 7;
    auto run = [&game](int16_t target)
    {
        GameFixtureAccess::state(game).scriptContinuation = {};
        const std::array<int16_t, 9> script = { 50, 32, 0, 0, target, 0, 0, 0, 99 };
        GameFixtureAccess::content(game).scriptOffsets = { sizeof(script) };
        GameFixtureAccess::content(game).scriptBytes.resize(sizeof(script));
        std::memcpy(GameFixtureAccess::content(game).scriptBytes.data(), script.data(), sizeof(script));
        GameFixtureAccess::owner(game).beginAction(InvokeScriptAction{0});
        while (GameFixtureAccess::advance(game)) {}
    };
    rejects([&] { run(100); }, "Script mutation must reject targets beyond the script");
    rejects([&] { run(1); }, "Script mutation must not write into the synthetic terminator");
    run(0);
    check(!game.presentationEvents.empty() && std::get<ScriptInstructionEvent>(game.presentationEvents[game.presentationEvents.size() - 2]).opcode == 7, "A valid mutation must replace and execute the next opcode");
}

// Exercise the shared execution boundary, using native menu events for translation.
void sharedCommands(FixtureRuntime& source)
{
    Game owned;
    auto& game = GameFixtureAccess::runtime(owned); game.random.seed(1);
    GameFixtureAccess::content(game) = GameFixtureAccess::content(source);
    GameFixtureAccess::state(game) = GameFixtureAccess::state(source);
    auto original = GameFixtureAccess::capture(game);
    struct Restore
    {
        FixtureRuntime& game;
        const FixtureCapture& state;
        int maximumSpeed = GameFixtureAccess::content(game).maxProList[1];
        ~Restore() { GameFixtureAccess::restore(GameFixtureAccess::owner(game), state); GameFixtureAccess::content(game).maxProList[1] = maximumSpeed; }
    } restore{game, original};
    selectMod(game, 12);
    GameFixtureAccess::state(game).roleCount = 2; GameFixtureAccess::state(game).magicCount = 2; GameFixtureAccess::state(game).itemCount = 1; GameFixtureAccess::content(game).maxProList[1] = 200;
    auto setup = [&]
    {
        GameFixtureAccess::state(game).location = 2; GameFixtureAccess::state(game).battleResult = 0; GameFixtureAccess::state(game).battleRound = 1; GameFixtureAccess::state(game).battleRoleCount = 2;
        std::memset(GameFixtureAccess::state(game).battleField, 0, sizeof(GameFixtureAccess::state(game).battleField));
        std::fill(&GameFixtureAccess::state(game).battleField[2][0][0], &GameFixtureAccess::state(game).battleField[2][0][0] + 4096, -1);
        for (int i = 0; i < 2; ++i)
        {
            GameFixtureAccess::state(game).roles[i] = role(); GameFixtureAccess::state(game).roles[i].Speed = i == 0 ? 90 : 15;
            GameFixtureAccess::state(game).battleRoles[i] = {}; GameFixtureAccess::state(game).battleRoles[i].rnum = i; GameFixtureAccess::state(game).battleRoles[i].Team = i;
            GameFixtureAccess::state(game).battleRoles[i].X = 10 + i * 10; GameFixtureAccess::state(game).battleRoles[i].Y = 10;
            GameFixtureAccess::state(game).battleRoles[i].Step = i == 0 ? 6 : 1;
            GameFixtureAccess::state(game).battleRoles[i].RealSpeed = i == 0 ? 10000 : 1;
            GameFixtureAccess::state(game).battleField[2][GameFixtureAccess::state(game).battleRoles[i].X][10] = i;
        }
        game.random.seed(123);
    };
    setup();
    GameFixtureAccess::state(game).battleCursorX = 10; GameFixtureAccess::state(game).battleCursorY = 10;
    const auto enemy = GameFixtureAccess::nearestMoveByPro(game, {{0}, TargetTeam::Enemy, 1, 0, PropertyPreference::Nearest, TargetCondition::Any});
    check(enemy.target.x == 20 && enemy.target.y == 10 && enemy.move.x >= 10 && enemy.move.x < 20,
        "AI movement search must return a reachable move and its enemy target");
    const auto healthy = GameFixtureAccess::nearestMoveByPro(game, {{0}, TargetTeam::Ally, 0, 17, PropertyPreference::Lowest, TargetCondition::NeedsHealing});
    check(healthy.target.x == -1 && healthy.target.y == -1 && healthy.move.x == 10 && healthy.move.y == 10,
        "AI healing search must leave the target empty when no ally needs healing");
    std::fill(&GameFixtureAccess::state(game).battleField[3][0][0], &GameFixtureAccess::state(game).battleField[3][0][0] + 4096, -1);
    const auto noAttack = GameFixtureAccess::tryMoveAttack(game, {{0}, 1, 1});
    check(noAttack.damage == -1 && noAttack.move.x == -1 && noAttack.target.x == -1,
        "AI attack search must report no candidate when no movement tile is selectable");
    for (int scheduler : {0, 1})
    {
        setup(); GameFixtureAccess::state(game).semiRealTime = scheduler;
        check(evaluateBattleAction(game, 0, {BattleAction::Wait}).available == (scheduler == 0),
            "Waiting must be enabled only by the round scheduler");
        for (auto [action, minimum] : {std::pair{BattleAction::Poison, 30}, {BattleAction::Medicine, 50}, {BattleAction::Detox, 50}})
        {
            GameFixtureAccess::state(game).roles[0].UsePoi = GameFixtureAccess::state(game).roles[0].Medicine = GameFixtureAccess::state(game).roles[0].MedPoi = 30;
            GameFixtureAccess::state(game).roles[0].PhyPower = minimum - 1;
            check(!evaluateBattleAction(game, 0, {action}, false).available, "Skill must reject stamina below its boundary");
            GameFixtureAccess::state(game).roles[0].PhyPower = minimum;
            check(evaluateBattleAction(game, 0, {action}, false).available, "Skill must accept stamina at its boundary");
        }
        GameFixtureAccess::state(game).roles[0].PhyPower = 100;
        const auto field = std::vector<int16_t>(&GameFixtureAccess::state(game).battleField[0][0][0], &GameFixtureAccess::state(game).battleField[0][0][0] + sizeof(GameFixtureAccess::state(game).battleField) / sizeof(int16_t));
        auto tiles = reachableBattleTiles(game, 0);
        check(!tiles.empty() && GameFixtureAccess::state(game).gameRandomState == 123 && !std::memcmp(field.data(), GameFixtureAccess::state(game).battleField, sizeof(GameFixtureAccess::state(game).battleField)),
            "Reachability inspection must preserve scratch fields and RNG");
        GameFixtureAccess::beginBattleControl(game);
        while (hasAutomaticWork(GameFixtureAccess::state(game))) GameFixtureAccess::advance(game);
        check(GameFixtureAccess::state(game).battleControl && GameFixtureAccess::state(game).battleControl->actor == 0,
            "Both schedulers must return the ready player's turn");
        const auto turnRng = GameFixtureAccess::state(game).gameRandomState;
        auto submit = [&](BattleCommand command) {
            auto result = GameFixtureAccess::submitBattle(game, {GameFixtureAccess::state(game).battleControl->decision, command});
            while (hasAutomaticWork(GameFixtureAccess::state(game))) GameFixtureAccess::advance(game);
            return result;
        };
        check(!submit({BattleAction::Move, 20, 10}).accepted && GameFixtureAccess::state(game).battleRoles[0].X == 10 &&
                GameFixtureAccess::state(game).battleRoles[0].Step == 6 && GameFixtureAccess::state(game).gameRandomState == turnRng,
            "Rejected commands must preserve the current turn and RNG");
        check(submit({BattleAction::Move, 11, 10}).accepted && GameFixtureAccess::state(game).battleRoles[0].X == 11 && GameFixtureAccess::state(game).battleRoles[0].Step == 5,
            "Partial movement must preserve the remaining turn");
        check(submit({BattleAction::Cancel}).accepted && GameFixtureAccess::state(game).battleRoles[0].X == 10 && GameFixtureAccess::state(game).battleRoles[0].Y == 10 && GameFixtureAccess::state(game).battleRoles[0].Step == 6,
            "Cancel must restore turn-start position and movement in both schedulers");
        GameFixtureAccess::state(game).battleControl.reset();
    }
#ifdef KYS_GUI_TESTS
    {
    GuiSession gui(owned);
    GuiTestSurface surface(gui);
    setup(); GameFixtureAccess::state(game).semiRealTime = 0;
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    SDL_Event input{}; input.type = SDL_EVENT_KEY_UP; input.key.key = SDLK_RETURN;
    check(SDL_PushEvent(&input), "Native menu event must be queued");
    input.type = SDL_EVENT_KEY_DOWN; input.key.key = SDLK_DOWN;
    check(SDL_PushEvent(&input), "Native cursor movement must be queued");
    input.type = SDL_EVENT_KEY_UP; input.key.key = SDLK_RETURN;
    check(SDL_PushEvent(&input), "Native target confirmation must be queued");
    const auto cursorField = std::vector<int16_t>(&GameFixtureAccess::state(game).battleField[0][0][0],
        &GameFixtureAccess::state(game).battleField[0][0][0] + sizeof(GameFixtureAccess::state(game).battleField) / sizeof(int16_t));
    const int aimX = GameFixtureAccess::state(game).battleAimX, aimY = GameFixtureAccess::state(game).battleAimY, aimFlag = GameFixtureAccess::state(game).x50[28927];
    const auto cursorRng = GameFixtureAccess::state(game).gameRandomState;
    auto command = GameFixtureAccess::menus(gui).selectGuiBattleCommand(0);
    check(!std::memcmp(cursorField.data(), GameFixtureAccess::state(game).battleField, sizeof(GameFixtureAccess::state(game).battleField)) &&
            GameFixtureAccess::state(game).battleAimX == aimX && GameFixtureAccess::state(game).battleAimY == aimY && GameFixtureAccess::state(game).x50[28927] == aimFlag && GameFixtureAccess::state(game).gameRandomState == cursorRng,
        "GUI target browsing must preserve gameplay selection, coordinates, script flags and RNG");
    check(command.action == BattleAction::Move && command.x == 11 && command.y == 10,
        "GUI menu and target translation must produce the same shared move command");
    GameFixtureAccess::executeBattleCommand(game, 0, command);
    check(GameFixtureAccess::state(game).battleRoles[0].X == 11 && GameFixtureAccess::state(game).battleRoles[0].Step == 5, "Translated GUI command must execute through the shared move path");

    }
#endif

    GameFixtureAccess::state(game).location = 1; GameFixtureAccess::state(game).currentScene = 0; GameFixtureAccess::state(game).sceneAmount = 2; GameFixtureAccess::state(game).currentEvent = -1;
    std::memset(&GameFixtureAccess::state(game).scenes[0], -1, sizeof(TScene) * 2);
    std::memset(&GameFixtureAccess::state(game).sceneTiles[0], 0, sizeof(GameFixtureAccess::state(game).sceneTiles[0]) * 2);
    for (int scene = 0; scene < 2; ++scene)
        std::fill(&GameFixtureAccess::state(game).sceneTiles[scene][3][0][0], &GameFixtureAccess::state(game).sceneTiles[scene][3][0][0] + 4096, -1);
    GameFixtureAccess::state(game).sceneX = GameFixtureAccess::state(game).sceneY = 10; GameFixtureAccess::state(game).sceneStep = 0;
    int face = GameFixtureAccess::state(game).sceneFacing;
    check(!GameFixtureAccess::step(game, 99).outcome.accepted && GameFixtureAccess::state(game).sceneFacing == face && GameFixtureAccess::state(game).sceneStep == 0,
        "Invalid direction must be rejected before any movement fields change");
    auto empty = GameFixtureAccess::owner(game).interact();
    check(!empty.interacted && empty.outcome.accepted && empty.outcome.status == ActionStatus::NoEffect,
        "Talking to an empty tile must be an ordinary no-effect result");
    auto unreachable = GameFixtureAccess::owner(game).navigate( -1, 10);
    check(!unreachable.outcome.accepted && GameFixtureAccess::state(game).sceneX == 10 && GameFixtureAccess::state(game).sceneY == 10,
        "Unreachable navigation must reject before moving");
    GameFixtureAccess::state(game).sceneTiles[0][4][11][10] = 20;
    auto blocked = GameFixtureAccess::step(game, 3, StepMode::Path);
    check(!blocked.moved && blocked.outcome.status == ActionStatus::Blocked && GameFixtureAccess::state(game).sceneX == 10, "Path movement must enforce native height restrictions");
    check(GameFixtureAccess::step(game, 3).moved && GameFixtureAccess::state(game).sceneX == 11, "Keyboard movement must retain its distinct native height semantics");
    GameFixtureAccess::state(game).sceneX = 0;
    check(!GameFixtureAccess::step(game, 0, StepMode::Path).moved, "Path movement at the map edge must remain in bounds");
    GameFixtureAccess::state(game).sceneX = 11; GameFixtureAccess::state(game).scenes[0].MainEntranceX1 = 1; GameFixtureAccess::state(game).scenes[0].JumpScene = 1;
    GameFixtureAccess::state(game).scenes[0].JumpX1 = 12; GameFixtureAccess::state(game).scenes[0].JumpY1 = 10;
    GameFixtureAccess::state(game).scenes[1].EntranceX = 20; GameFixtureAccess::state(game).scenes[1].EntranceY = 21;
    auto jumped = GameFixtureAccess::step(game, 3);
    while (hasAutomaticWork(GameFixtureAccess::state(game))) GameFixtureAccess::advance(game);
    check(jumped.transition && GameFixtureAccess::state(game).currentScene == 1 && GameFixtureAccess::state(game).sceneX == 20 && GameFixtureAccess::state(game).sceneY == 21 && GameFixtureAccess::state(game).sceneJumpGuardX == 20,
        "Shared stepping must resolve jumps and initialize the destination before returning");
    GameFixtureAccess::state(game).scenes[1].ExitX[0] = 21; GameFixtureAccess::state(game).scenes[1].ExitY[0] = 21;
    check(GameFixtureAccess::step(game, 3).transition && GameFixtureAccess::state(game).location == 0, "Shared stepping must resolve scene exits");
    auto checkpoint = GameFixtureAccess::capture(game);
    auto expected = game.random.next();
    GameFixtureAccess::state(game).roles[0].CurrentHP = 1; GameFixtureAccess::state(game).sceneX = 1;
    GameFixtureAccess::restore(GameFixtureAccess::owner(game), checkpoint);
    check(game.random.next() == expected && GameFixtureAccess::state(game).roles[0].CurrentHP == checkpoint.state->roles[0].CurrentHP && GameFixtureAccess::state(game).sceneX == checkpoint.state->sceneX,
        "State restoration must restore native records, location and deterministic RNG continuation");
}

void originalGrowth(FixtureRuntime& game)
{
    game.campaign.setGrowthMode(GrowthMode::Original);
    for (int roll : { 0, 5 })
    {
        auto r = role();
        r.Aptitude = 90;
        r.Exp = 750;
        int calls = 0;
        dos::levelUp(game, r, [&](int bound)
        {
            check(bound == (calls == 0 ? 6 : 3), "DOS batch random bounds must match Z.dat");
            return calls++ == 0 ? roll : calls == 2 ? (roll ? 2 : 0) : 1;
        });
        check(calls == 9 && r.Level == 6, "Original mode must roll once per batch, including abilities");
        check(r.Attack == (roll ? 60 : 35) && r.Speed == r.Attack && r.Defence == r.Attack,
            "Original linked stat extremes must match Z.dat");
        check(r.MaxHP == (roll ? 175 : 145) && r.MaxMP == (roll ? 160 : 260),
            "Original HP and inverse MP batch growth must match Z.dat");
        check(r.Medicine == 31 && r.HidWeapon == 31, "Original batch must preserve one ability settlement");
        check(r.UnUse == 0, "Original mode must not touch fractional carry");
    }
    check(describeGameRules(game).batchGrowth && describeGameRules(game).growthMode == "original", "Original metadata must describe batch rolls");
}

void averageAndMaximum(FixtureRuntime& game)
{
    game.campaign.setGrowthMode(GrowthMode::Average);
    for (auto [aptitude, twice] : { std::pair{ 0, 3 }, { 30, 4 }, { 50, 5 }, { 70, 6 }, { 90, 7 } })
    {
        auto r = role();
        r.Aptitude = aptitude;
        r.Exp = 150;
        dos::levelUp(game, r, [](int) -> int { throw std::runtime_error("Average must not draw randomness"); });
        check(r.Attack == 30 + twice && r.Speed == r.Attack && r.Defence == r.Attack, "Two average levels must equal the exact stat mean");
        check(r.MaxMP == 100 + 4 * (18 - twice) && r.MaxHP == 124, "Average HP and MP must use their own mathematical means");
        check(r.Sword == 32 && !rules::growth::hasHalf(r), "Average weapon growth must be +1 per eligible level");
    }
    auto r = role();
    r.Aptitude = 90;
    r.Exp = 50;
    dos::levelUp(game, r, [&game](int bound) { return rulesRandomDraw(game, bound); });
    check(r.Attack == 33 && r.MaxMP == 122 && rules::growth::hasHalf(r), "First 3.5 growth must carry a half");
    auto carry = r.UnUse;
    auto seed = rules::growth::readSeed(GameFixtureAccess::state(game).roles[0]);
    game.campaign.setGrowthMode(GrowthMode::Maximum);
    game.campaign.setGrowthMaxPriority(GrowthMaxPriority::Stats);
    r.Exp = 150;
    dos::levelUp(game, r, [&game](int bound) { return rulesRandomDraw(game, bound); });
    check(r.Attack == 39 && r.MaxMP == 134 && r.UnUse == carry, "Maximum must preserve average carry and honor linked stats");
    game.campaign.setGrowthMode(GrowthMode::Average);
    r.Aptitude = 70;  // integer mean must not discard the old half
    r.Exp = 300;
    dos::levelUp(game, r, [&game](int bound) { return rulesRandomDraw(game, bound); });
    check(r.Attack == 42 && r.UnUse == carry, "Integer mean at another aptitude must preserve carry");
    r.Aptitude = 50;  // another fractional tier consumes the same carry
    r.Exp = 500;
    dos::levelUp(game, r, [&game](int bound) { return rulesRandomDraw(game, bound); });
    check(r.Attack == 45 && !rules::growth::hasHalf(r), "Aptitude changes must share the same half-bit");
    check(seed == rules::growth::readSeed(GameFixtureAccess::state(game).roles[0]), "Switching modes must never reseed growth");
    game.campaign.setGrowthMode(GrowthMode::Maximum);
    for (auto priority : { GrowthMaxPriority::Stats, GrowthMaxPriority::Mp })
    {
        game.campaign.setGrowthMaxPriority(priority);
        auto m = role();
        m.Aptitude = 90;
        m.Exp = 750;
        m.Fist = 20;
        m.Unusual = 40;
        dos::levelUp(game, m, [](int) -> int { throw std::runtime_error("Maximum must not draw randomness"); });
        check(m.Attack == (priority == GrowthMaxPriority::Stats ? 60 : 35) && m.Speed == m.Attack && m.Defence == m.Attack,
            "Maximum preference must choose a single attainable joint roll");
        check(m.MaxMP == (priority == GrowthMaxPriority::Stats ? 160 : 260) && m.MaxHP == 175,
            "Maximum independent HP must coexist with the chosen MP/stat tradeoff");
        check(m.Sword == 40 && m.Fist == 20 && m.Unusual == 40 && m.HidWeapon == 40,
            "Maximum must grow only eligible DOS abilities every level");
    }
    // Multiplication precedes rounding for custom factors (3.5*2=7).
    auto factors = GameFixtureAccess::state(game).ruleConfig.growth;
    GameFixtureAccess::state(game).ruleConfig.growth = { 3, 1, 2, 3, 0 };
    game.campaign.setGrowthMode(GrowthMode::Average);
    r = role(); r.Aptitude = 90; r.Exp = 50;
    dos::levelUp(game, r, [&game](int bound) { return rulesRandomDraw(game, bound); });
    check(r.Attack == 37 && r.Speed == 40 && r.Defence == 30 && r.MaxMP == 106, "Custom average factors must round after multiplication with complementary MP rounding");
    r.Exp = 150;
    dos::levelUp(game, r, [&game](int bound) { return rulesRandomDraw(game, bound); });
    check(r.Attack == 44 && r.Speed == 51 && r.MaxMP == 111, "Two average levels must exactly preserve custom-factor means");
    GameFixtureAccess::state(game).ruleConfig.growth = factors;
    game.campaign.setGrowthMaxPriority(GrowthMaxPriority::Stats);
    game.campaign.setGrowthMode(GrowthMode::Original);
}

void fixedGrowth(FixtureRuntime& game)
{
    game.campaign.setGrowthMode(GrowthMode::FixedRandom);
    auto savedHero = GameFixtureAccess::state(game).roles[0];
    auto initial = role();
    initial.Aptitude = 90; initial.Exp = 750;
    GameFixtureAccess::state(game).roles[17] = GameFixtureAccess::state(game).roles[18] = initial;
    advanceRoleLevels(game, GameFixtureAccess::state(game).roles[17]);
    auto result17 = GameFixtureAccess::state(game).roles[17];
    advanceRoleLevels(game, GameFixtureAccess::state(game).roles[18]);
    auto result18 = GameFixtureAccess::state(game).roles[18];
    GameFixtureAccess::state(game).roles[0] = savedHero;
    GameFixtureAccess::state(game).roles[17] = GameFixtureAccess::state(game).roles[18] = initial;
    for (int i = 0; i < 100; ++i) game.random.next();
    advanceRoleLevels(game, GameFixtureAccess::state(game).roles[18]);
    advanceRoleLevels(game, GameFixtureAccess::state(game).roles[17]);
    check(std::memcmp(&result17, &GameFixtureAccess::state(game).roles[17], sizeof(TRole)) == 0 && std::memcmp(&result18, &GameFixtureAccess::state(game).roles[18], sizeof(TRole)) == 0,
        "Reload, battle RNG consumption and other characters' leveling order must not reroll fixed growth");
    check(std::memcmp(&savedHero, &GameFixtureAccess::state(game).roles[0], sizeof(TRole)) == 0, "Fixed draws must leave the persisted seed unchanged");
    auto changed = initial;
    changed.Medicine = 0;
    dos::levelUp(game, changed, zero, 17);
    check(changed.Attack == result17.Attack && changed.MaxHP == result17.MaxHP && changed.Sword == result17.Sword,
        "Changing one ability's eligibility must not shift other fixed draws");
    unsigned seen = 0;
    check(rules::growth::fixedDraw(0x12345678, 17, 2, 0, 6) == 2
            && rules::growth::fixedDraw(0x12345678, 17, 2, 1, 3) == 0
            && rules::growth::fixedDraw(0x12345678, 18, 2, 0, 6) == 0
            && rules::growth::fixedDraw(0x12345678, 17, 3, 0, 6) == 3
            && rules::growth::fixedDraw(0x12345678, 17, 2, 50, 3) == 1,
        "V1 fixed draws must remain stable for existing campaigns");
    for (uint32_t seed = 0; seed < 300; ++seed)
        for (int group : { 0, 1, 46, 47, 48, 50, 51, 52, 54 })
        {
            int bound = group == 0 ? 6 : 3;
            int draw = rules::growth::fixedDraw(seed, 17, 2, group, bound);
            check(draw >= 0 && draw < bound, "Fixed growth draws must stay in original ranges");
            if (group == 0) seen |= 1u << draw;
        }
    check(seen == 63, "Fixed growth must allow every original stat outcome");
    game.campaign.setGrowthMode(GrowthMode::Original);
}

void growthStorage(FixtureRuntime& game)
{
    namespace g = rules::growth;
    std::array<TRole, 3> old{ role(), role(), role() };
    std::fill(std::begin(old[0].TakingItem), std::end(old[0].TakingItem), -1);
    std::fill(std::begin(old[0].TakingItemAmount), std::end(old[0].TakingItemAmount), 3);
    std::memcpy(old[0].Nick, "nickname", 9);
    old[0].UnUse = 1;
    old[1].UnUse = 80;
    auto migrated = old, again = old;
    g::prepareLoadedRoles(game, migrated);
    for (int i = 0; i < 50; ++i) game.random.next();
    g::prepareLoadedRoles(game, again);
    check(std::memcmp(migrated.data(), again.data(), sizeof(old)) == 0, "Importing the same old save must deterministically reproduce the seed");
    check(g::hasSeed(migrated[0]) && !g::hasHalf(migrated[0]) && !g::hasHalf(migrated[1]), "Untagged packed fields must not be mistaken for metadata");
    auto once = migrated;
    g::prepareLoadedRoles(game, migrated);
    check(std::memcmp(migrated.data(), once.data(), sizeof(old)) == 0, "Loading recognized metadata must be idempotent");
    for (uint32_t seed : { 0u, 1u, 0x12345678u, 0xffffffffu })
    {
        auto hero = old[0];
        g::writeSeed(hero, seed);
        check(g::readSeed(hero) == seed, "All 32 seed bits must survive packing");
        std::array<int16_t, 4> expected = seed == 0 ? std::array<int16_t, 4>{ 0, 0, 21852, 9128 } :
            seed == 1 ? std::array<int16_t, 4>{ 1, 0, 19124, 9128 } :
            seed == 0x12345678 ? std::array<int16_t, 4>{ 22136, 9320, 21896, 9128 } :
            std::array<int16_t, 4>{ 32767, 32767, 24795, 9128 };
        check(std::equal(expected.begin(), expected.end(), hero.TakingItemAmount), "V1 seed storage must match DOS round-trip fixtures exactly");
        for (int i = 0; i < 4; ++i) check(hero.TakingItem[i] == -1 && hero.TakingItemAmount[i] >= 0, "Editor-facing item IDs and signed quantity ranges must remain valid");
        for (int i = 0; i < 174; ++i)
            check(reinterpret_cast<unsigned char*>(&hero)[i] == reinterpret_cast<unsigned char*>(&old[0])[i], "Seed writes must not touch nickname or any preceding role field");
        hero.TakingItemAmount[0] ^= 1;
        check(!g::hasSeed(hero), "A changed seed word must fail checksum validation");
        rejects([&] { g::readSeed(hero); }, "A damaged seed must never be silently accepted");
        auto damaged = migrated;
        damaged[0] = hero;
        rejects([&] { g::prepareLoadedRoles(game, damaged); }, "Recognizable damaged metadata must not silently reseed");
    }
    auto conflict = old;
    conflict[0].TakingItem[2] = 10;
    game.campaign.setGrowthMode(GrowthMode::FixedRandom);
    rejects([&] { g::prepareLoadedRoles(game, conflict); }, "Occupied hero personal items must reject fixed RNG storage");
    check(conflict[0].TakingItem[2] == 10 && conflict[0].TakingItemAmount[2] == 3, "A storage conflict must preserve real personal items");
    GameFixtureAccess::state(game).roles[0] = migrated[0];
    auto reserved = GameFixtureAccess::state(game).roles[0];
    rejects([&] { GameFixtureAccess::instruct_41(game, 0, 5, 1); }, "Instruction 41 must reject conflicting metadata writes before mutation");
    check(std::memcmp(&reserved, &GameFixtureAccess::state(game).roles[0], sizeof(TRole)) == 0, "Rejected event writes must preserve the seed");
    g::storeHalf(migrated[1], true);
    g::startCampaign(game, migrated, 123);
    check(g::readSeed(migrated[0]) == 123 && !g::hasHalf(migrated[1]), "A new campaign must get its seed and reset recognized carry");
    game.campaign.setGrowthMode(GrowthMode::Original);
}

void saveRoundTrip(FixtureRuntime&)
{
    namespace fs = std::filesystem;
    const auto directory = fs::temp_directory_path() / ("kys-packed-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(directory / "save");
    struct Cleanup { fs::path path; ~Cleanup() { fs::remove_all(path); } } cleanup{directory};
    Game owned;
    auto& runtime = GameFixtureAccess::runtime(owned);
    auto& content = GameFixtureAccess::content(runtime);
    auto& state = GameFixtureAccess::state(runtime);
    content.appPath = directory.generic_string() + "/";
    TemporaryIni ini; ini.load(runtime, "[system]\nMODVersion=12\n");
    content.maxItemAmount = 2;
    runtime.campaign.initialize();
    state.roleCount = 3; state.itemCount = 2; state.sceneAmount = 2; state.magicCount = 2;
    const std::array<int, 6> offsets{44, 44 + 3 * int(sizeof(TRole)), 44 + 3 * int(sizeof(TRole)) + 2 * int(sizeof(TItem)),
        44 + 3 * int(sizeof(TRole)) + 2 * int(sizeof(TItem)) + 2 * int(sizeof(TScene)),
        44 + 3 * int(sizeof(TRole)) + 2 * int(sizeof(TItem)) + 2 * int(sizeof(TScene)) + 2 * int(sizeof(TMagic)),
        44 + 3 * int(sizeof(TRole)) + 2 * int(sizeof(TItem)) + 2 * int(sizeof(TScene)) + 2 * int(sizeof(TMagic)) + int(sizeof(TShop))};
    { std::ofstream idx(directory / "save/ranger.idx", std::ios::binary); idx.write(reinterpret_cast<const char*>(offsets.data()), sizeof(offsets)); }
    for (int i=0; i<3; ++i) state.roles[i] = role();
    std::fill(std::begin(state.roles[0].TakingItem), std::end(state.roles[0].TakingItem), -1);
    rules::growth::writeSeed(state.roles[0], 0xffffffffu);
    rules::growth::storeHalf(state.roles[1], true);
    state.roles[2].TakingItem[0] = 1; state.roles[2].TakingItemAmount[0] = 7;
    state.inventory = {{1, 23}, {-1, 0}};
    state.worldX = 13; state.worldY = 14; state.worldFacing = 3;
    state.sceneX = 22; state.sceneY = 33; state.location = 1; state.currentScene = 1;
    state.scenes[1].ExitMusic = 17;
    state.shipX = 2; state.shipY = 3; state.shipX1 = 4; state.shipY1 = 5; state.shipFace = 2;
    state.campaignStarted = true;
    for (int scene=0; scene<2; ++scene)
    {
        for (int layer=0; layer<6; ++layer) for (int x=0; x<64; ++x) for (int y=0; y<64; ++y)
            state.sceneTiles[scene][layer][x][y] = int16_t(scene * 9000 + layer * 1000 + x * 64 + y);
        for (int event=0; event<200; ++event) for (int word=0; word<11; ++word)
            state.sceneEvents[scene][event][word] = int16_t(scene * 4000 + event * 11 + word);
    }
    check(saveGameSlot(owned, 1).accepted, "GUI must save a complete packed slot");
    auto bytes = [](const fs::path& path) { std::ifstream in(path, std::ios::binary); return std::vector<char>(std::istreambuf_iterator<char>(in), {}); };
    const auto paths1 = packedSlotPaths(directory / "save", 1);
    const std::array<std::vector<char>,3> original{bytes(paths1[0]),bytes(paths1[1]),bytes(paths1[2])};
    check(original[0].size()==offsets.back() && original[1].size()==2*49152 && original[2].size()==2*4400,
        "Packed record sizes and section offsets must remain unchanged");
    // A later install failure must roll back files already replaced.
    const auto blockedBackup = fs::path(paths1[1].string() + ".bak");
    { std::ofstream backup(blockedBackup); backup << "preserve recovery data"; }
    state.roles[0].CurrentHP = 8;
    check(!saveGameSlot(owned, 1).accepted, "An existing recovery backup must refuse replacement");
    for (size_t i = 0; i < 3; ++i)
        check(bytes(paths1[i]) == original[i], "A failed multi-file write must restore every previous member");
    check(fs::exists(blockedBackup), "Failed replacement must preserve existing recovery data");
    fs::remove(blockedBackup);
    GameSaveStore protocol(directory / "save");
    state.roles[0].CurrentHP = 1; state.sceneTiles[1][5][63][63] = -1;
    state.sceneEvents[1][199][10] = -1; state.x50[123] = 456; runtime.random.seed(12345);
    state.currentItem = 1; state.battleRoles[0].X = 42;
    state.exitSceneMusicNum = 99;
    check(protocol.checkpoint(owned, 1, true).outcome.accepted && state.roles[0].CurrentHP == 100 &&
        state.x50[123] == 0 && state.currentItem == -1 && state.currentEvent == -1 &&
        state.battleRoleCount == 0 && state.battleRoles[0].X == 0 && state.sceneX == 22 && state.sceneY == 33 && state.currentScene == 1 &&
        state.cameraX == 22 && state.cameraY == 33 && runtime.random.state()!=12345 && runtime.random.state()!=1 &&
        rules::growth::readSeed(state.roles[0]) == 0xffffffffu && rules::growth::hasHalf(state.roles[1]) &&
        state.roles[2].TakingItem[0] == 1 && state.roles[2].TakingItemAmount[0] == 7,
        "MCP loads must reset runtime state and RNG while retaining packed growth and real inventory");
    check(state.exitSceneMusicNum == 17, "Loading a scene must initialize its active exit music from the restored record");
    check(protocol.checkpoint(owned, 2, false).outcome.accepted, "MCP must save a slot loadable by the GUI");
    const auto paths2=packedSlotPaths(directory / "save",2);
    for(size_t i=0;i<3;++i) check(bytes(paths2[i])==original[i], "Complete r/s/d round trip must preserve every packed byte");
    const auto firstSeed=runtime.random.state();
    check(loadGameSlot(owned,2).accepted && runtime.random.state()!=firstSeed, "Each packed load must initialize a fresh runtime RNG");
    // A malformed member must reject before replacing any live object or RNG.
    for(size_t file=0;file<3;++file)
    {
        fs::resize_file(paths2[file], original[file].size()-1);
        const auto rng=runtime.random.state(); state.roles[0].CurrentHP=37;
        check(!loadGameSlot(owned,2).accepted && state.roles[0].CurrentHP==37 && runtime.random.state()==rng,
            "An incomplete packed member must leave all live state untouched");
        { std::ofstream out(paths2[file],std::ios::binary);out.write(original[file].data(),original[file].size()); }
    }
    { std::ofstream extra(paths2[2], std::ios::binary | std::ios::app); extra.put(0); }
    check(!loadGameSlot(owned, 2).accepted, "Extra trailing packed data must reject");
    fs::resize_file(paths2[2], original[2].size());
    auto badOffsets = offsets; ++badOffsets[1];
    { std::ofstream idx(directory / "save/ranger.idx", std::ios::binary); idx.write(reinterpret_cast<const char*>(badOffsets.data()), sizeof(badOffsets)); }
    check(!loadGameSlot(owned, 2).accepted, "Misaligned packed record layout must reject");
    { std::ofstream idx(directory / "save/ranger.idx", std::ios::binary); idx.write(reinterpret_cast<const char*>(offsets.data()), sizeof(offsets)); }
    // Record values are trusted; loading does not scan their gameplay meaning.
    auto corrupt = original[0];
    PackedPosition editedPosition;
    std::memcpy(&editedPosition, corrupt.data(), sizeof(editedPosition));
    editedPosition.worldX = 512; editedPosition.sceneX = 80; editedPosition.worldFacing = 7;
    std::memcpy(corrupt.data(), &editedPosition, sizeof(editedPosition));
    const int16_t editedParty = 3000;
    const TItemList editedItem{3000, -7};
    std::memcpy(corrupt.data() + sizeof(PackedPosition), &editedParty, sizeof(editedParty));
    std::memcpy(corrupt.data() + 36, &editedItem, sizeof(editedItem));
    { std::ofstream out(paths2[0],std::ios::binary);out.write(corrupt.data(),corrupt.size()); }
    check(loadGameSlot(owned, 2).accepted && state.worldX == 512 && state.sceneX == 80 && state.worldFacing == 7 &&
        state.teamList[0] == 3000 && state.inventory[0].Number == 3000 && state.inventory[0].Amount == -7,
        "Packed positions, party IDs and inventory values must load unchanged without content validation");
    { std::ofstream out(paths2[0],std::ios::binary);out.write(original[0].data(),original[0].size()); }
    check(loadGameSlot(owned, 2).accepted, "Restore the playable packed fixture after testing trusted values");
    state.roles[0].CurrentHP = 37;
    // Growth tags still identify and interpret the metadata in reserved words.
    corrupt=original[0]; corrupt[offsets[0]+offsetof(TRole,TakingItemAmount)]^=1;
    { std::ofstream out(paths2[0],std::ios::binary);out.write(corrupt.data(),corrupt.size()); }
    check(!loadGameSlot(owned,2).accepted && state.roles[0].CurrentHP==37, "Damaged growth metadata must reject");
    // Original saves without metadata initialize growth deterministically.
    auto hero=state.roles[0]; std::fill(std::begin(hero.TakingItemAmount),std::end(hero.TakingItemAmount),0);
    corrupt=original[0]; std::memcpy(corrupt.data()+offsets[0],&hero,sizeof(hero));
    { std::ofstream out(paths2[0],std::ios::binary);out.write(corrupt.data(),corrupt.size()); }
    check(loadGameSlot(owned,2).accepted, "Unmarked original packed saves must load");
    const auto growth=rules::growth::readSeed(state.roles[0]);
    check(loadGameSlot(owned,2).accepted && rules::growth::readSeed(state.roles[0])==growth, "Original-save growth initialization must be deterministic");
    hero.TakingItem[0]=1; hero.TakingItemAmount[0]=8;
    std::memcpy(corrupt.data()+offsets[0],&hero,sizeof(hero));
    { std::ofstream out(paths2[0],std::ios::binary);out.write(corrupt.data(),corrupt.size()); }
    runtime.campaign.setGrowthMode(GrowthMode::FixedRandom);
    check(!loadGameSlot(owned,2).accepted, "A real hero inventory must conflict with fixed growth storage");
    runtime.campaign.setGrowthMode(GrowthMode::Original);
    check(loadGameSlot(owned,2).accepted && state.roles[0].TakingItem[0]==1 && state.roles[0].TakingItemAmount[0]==8,
        "Original growth must preserve actual hero items");
    const std::vector<int16_t> script{11,0,0,7}; content.scriptOffsets={int(script.size()*2)}; content.scriptBytes.resize(script.size()*2);
    std::memcpy(content.scriptBytes.data(),script.data(),script.size()*2);
    check(owned.submitAndDrain(InvokeScriptAction{0}).accepted && needsGameInput(state), "Fixture must yield an actual script choice");
    check(!saveGameSlot(owned,1).accepted && !protocol.checkpoint(owned,11,false).outcome.accepted && !fs::exists(directory/"save/r11.grp"),
        "Pending interpreters must reject manual and automatic saves");
    for(size_t i=0;i<3;++i)check(bytes(paths1[i])==original[i], "A refused pending save must preserve all previous files");
    check(loadGameSlot(owned,1).accepted && !needsGameInput(state) && owned.saveAvailability().accepted,
        "Loading an idle packed slot must discard an active interpreter");
    state.sceneEntry=SceneEntryContinuation{};
    check(!saveGameSlot(owned,3).accepted, "Scene-entry continuation blocks saving");
    state.sceneEntry.reset();state.location=2;
    check(!saveGameSlot(owned,3).accepted, "Battle state blocks saving");
    state.location=0;state.currentScene=-1;
    check(saveGameSlot(owned,3).accepted && loadGameSlot(owned,3).accepted && state.location==0 && state.currentScene==-1,
        "Idle world slots must round trip through the same codec");
    check(!saveGameSlot(owned,0).accepted && !loadGameSlot(owned,12).accepted, "Every entry point shares numeric slot bounds");
    Game first,second;
    check(first.state().random!=1 && first.state().random!=second.state().random,
        "Unseeded game instances must initialize RNG from system entropy");
}

template<class F> void rejectsWith(F fn, const std::string& expected)
{
    try { fn(); }
    catch (const std::runtime_error& error)
    {
        check(std::string(error.what()).find(expected) != std::string::npos, "Configuration error must explain the conflicting setting");
        return;
    }
    throw std::runtime_error("Expected invalid mod configuration to be rejected");
}

void modConfiguration(FixtureRuntime& game)
{
    TemporaryIni ini;
    for (const char* text : { "[system]\nMODVersion=12\n", "[system]\nMODVersion=0x0c\n", "[system]\nMODVersion=014\n", "[system]\nMODVersion=+12\n", "[rules]\nprofile=dragon_dos12\n",
             "[system]\nMODVersion=12\n[rules]\nprofile=dragon_dos12\nprogression=dragon_dos12\ncombat=dragon_dos12\n",
             "[rules]\nprogression=dragon_dos12\n", "[rules]\ncombat=dragon_dos12\n" })
    {
        ini.load(game, text);
        auto info = describeGameRules(game);
        check(GameFixtureAccess::content(game).modVersion == 12 && mods::active(game).version() == 12 && hasConfigurableGrowth(game), "Every Dragon selector must resolve one complete mod");
        check(info.profile == "dragon_dos12" && info.progression == info.profile && info.combat == info.profile,
            "Dragon must always report DOS combat and progression together");
        check(GameFixtureAccess::content(game).maxLevel == 30 && GameFixtureAccess::content(game).maxHp == 999 && GameFixtureAccess::content(game).maxMp == 9999 && GameFixtureAccess::content(game).maxPhysicalPower == 100,
            "MODVersion alone must select all DOS defaults");
    }
    for (const char* key : { "profile", "progression", "combat" })
    {
        rejectsWith([&] { ini.load(game, std::string("[system]\nMODVersion=12\n[rules]\n") + key + "=remake\n"); }, "DOS 1.2 rules only");
        for (const char* prefix : { "", "[system]\nMODVersion=12\n" })
            rejectsWith([&] { ini.load(game, std::string(prefix) + "[rules]\n" + key + "=legacy\n"); }, std::string("Unknown [rules] ") + key);
    }
    for (int version : { 0, 11, 31 })
        rejectsWith([&] { ini.load(game, "[system]\nMODVersion=" + std::to_string(version) + "\n[rules]\nprofile=dragon_dos12\n"); }, "conflicting MODVersion");
    rejectsWith([&] { ini.load(game, "[rules]\nprofile=dragon_dos12\ncombat=remake\n"); }, "combat=remake");
    rejectsWith([&] { ini.load(game, "[rules]\nprofile=remake\nprogression=dragon_dos12\n"); }, "profile=remake");
    for (const char* key : { "profile", "progression", "combat" })
        rejectsWith([&] { ini.load(game, std::string("[rules]\n") + key + "=typo\n"); }, "Unknown [rules]");
    for (const char* value : { "", "typo", "12oops", "-1" })
        rejectsWith([&] { ini.load(game, std::string("[system]\nMODVersion=") + value + "\n"); }, "Invalid [system] MODVersion");
    for (const char* text : { "", "[rules]\nprofile=remake\n",
             "[system]\nMODVersion=31\n[rules]\nprofile=remake\nprogression=remake\ncombat=remake\n" })
    {
        ini.load(game, text);
        auto info = describeGameRules(game);
        check(info.profile == "remake" && info.progression == info.profile && info.combat == info.profile && !hasConfigurableGrowth(game),
            "Other mods must retain remake rules and clear previous Dragon selection");
    }
    ini.load(game, "[system]\nMODVersion=12\n");
}

void modCompatibility(FixtureRuntime& game)
{
    selectMod(game, 12);
    const auto defaults = mods::active(game).presentationDefaults();
    check(defaults.title == "All Heros in Kam Yung's Stories - We Are Dragons" && defaults.titleX == 200 && defaults.titleY == 250,
        "Dragon definition must own its presentation defaults");
    check(mods::active(game).defaultPlayerName("\xe8\xb3\x87") == "\xe5\xb0\x8f\xe8\x99\xbe\xe7\xb1\xb3" && mods::active(game).defaultPlayerName("custom") == "custom" && !mods::active(game).renameHomeScene(),
        "Dragon must repair only the known broken default name and preserve its starting scene name");
    int previousScene = GameFixtureAccess::state(game).currentScene;
    for (int version : { 0, 12, 31 })
    {
        selectMod(game, version);
        for (bool current : { false, true })
        {
            GameFixtureAccess::state(game).currentScene = current ? 4 : 3;
            GameFixtureAccess::state(game).sceneEvents[4][0][9] = GameFixtureAccess::state(game).sceneEvents[4][0][10] = 1;
            GameFixtureAccess::state(game).sceneTiles[4][3][1][1] = 77;
            std::vector<int> event(13, -2);
            event[0] = 4; event[1] = 0; event[11] = event[12] = 2;
            GameFixtureAccess::instruct_3(game, event);
            check(GameFixtureAccess::state(game).sceneTiles[4][3][1][1] == (current || version == 0 ? -1 : 77) && GameFixtureAccess::state(game).sceneTiles[4][3][2][2] == 0,
                "Event compatibility must preserve remote tiles for Dragon and mod 31 while updating the new event position");
        }
    }
    GameFixtureAccess::state(game).currentScene = previousScene;
    selectMod(game, 12);
}

void configOptions(FixtureRuntime& game)
{
    namespace fs = std::filesystem;
    auto path = fs::temp_directory_path() / ("kys-growth-config-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".ini");
    struct Cleanup { fs::path path; ~Cleanup() { fs::remove(path); } } cleanup{ path };
    auto load = [&](const std::string& options)
    {
        { std::ofstream out(path); out << "[rules]\nprofile=dragon_dos12\n" << options; }
        loadGameRules(GameFixtureAccess::content(game), path.string()); GameFixtureAccess::state(game).ruleConfig = game.content.initialRuleConfig;
    };
    for (auto [text, mode] : { std::pair{ "original", GrowthMode::Original }, { "fixed_random", GrowthMode::FixedRandom },
             { "average", GrowthMode::Average }, { "maximum", GrowthMode::Maximum } })
    {
        load(std::string("growth_mode=") + text + "\ngrowth_max_priority=mp\n");
        check(getGrowthMode(game) == mode && getGrowthMaxPriority(game) == GrowthMaxPriority::Mp && hasConfigurableGrowth(game), "INI must select each mode and priority");
        check(describeGameRules(game).growthMode == text && describeGameRules(game).growthMaxPriority == "mp", "Rule metadata must expose selected growth configuration");
    }
    rejects([&] { load("growth_mode=typo\n"); }, "Unknown growth mode must not silently select a default");
    rejects([&] { load("growth_max_priority=typo\n"); }, "Unknown maximum priority must be rejected");
    for (const char* profiles : { "", "profile=remake\n" })
        for (const char* options : { "growth_mode=average\ngrowth_max_priority=mp\n",
                 "growth_mode=unrelated\ngrowth_max_priority=unrelated\n" })
        {
            { std::ofstream out(path); out << "[rules]\n" << profiles << options; }
            loadGameRules(GameFixtureAccess::content(game), path.string()); GameFixtureAccess::state(game).ruleConfig = game.content.initialRuleConfig;
            auto info = describeGameRules(game);
            check(!hasConfigurableGrowth(game) && !info.growthMode && !info.growthMaxPriority,
                "Only the Dragon mod may expose configurable growth");
            check(getGrowthMode(game) == GrowthMode::Original && getGrowthMaxPriority(game) == GrowthMaxPriority::Stats,
                "Other profiles must ignore Dragon-only options, including unrelated values");
        }
    load("");
    check(getGrowthMode(game) == GrowthMode::Original && getGrowthMaxPriority(game) == GrowthMaxPriority::Stats, "Default mode and tradeoff must be explicit and stable");
}

void nonDragonIsolation(FixtureRuntime& game)
{
    namespace g = rules::growth;
    struct Restore
    {
        FixtureRuntime& game;
        rules::Configuration config = GameFixtureAccess::state(game).ruleConfig;
        int version = GameFixtureAccess::content(game).modVersion;
        TRole hero = GameFixtureAccess::state(game).roles[0];
        decltype(GameFixtureAccess::state(game).maxAddPro) maxAdd = GameFixtureAccess::state(game).maxAddPro;
        int threshold = GameFixtureAccess::content(game).levelUpList[0];
        std::array<int, 16> caps;
        Restore(FixtureRuntime& context) : game(context) { std::copy(std::begin(GameFixtureAccess::content(game).maxProList), std::end(GameFixtureAccess::content(game).maxProList), caps.begin()); }
        ~Restore()
        {
            GameFixtureAccess::state(game).ruleConfig = config;
            selectMod(game, version);
            GameFixtureAccess::state(game).roles[0] = hero;
            GameFixtureAccess::state(game).maxAddPro = maxAdd;
            GameFixtureAccess::content(game).levelUpList[0] = threshold;
            std::copy(caps.begin(), caps.end(), std::begin(GameFixtureAccess::content(game).maxProList));
        }
    } restore{game};
    auto hero = role();
    std::fill(std::begin(hero.TakingItem), std::end(hero.TakingItem), -1);
    g::writeSeed(hero, 123);
    std::array<TRole, 4> fixtures{ role(), hero, hero, role() };
    std::fill(std::begin(fixtures[0].TakingItem), std::end(fixtures[0].TakingItem), -1);
    fixtures[2].TakingItemAmount[0] ^= 1;
    fixtures[3].TakingItem[0] = 5;
    fixtures[3].TakingItemAmount[0] = 9;
    GameFixtureAccess::content(game).levelUpList[0] = 50;
    std::fill(std::begin(GameFixtureAccess::content(game).maxProList), std::end(GameFixtureAccess::content(game).maxProList), 999);
    for (int version : { 0, 11, 22, 31, 41 })
    {
        selectMod(game, version);
        auto starting = role();
        auto result = mods::active(game).createStartingStats(starting, "ordinary", zero);
        check(!result.fixed && starting.MaxHP == 25 && starting.MaxMP == 25 && starting.Aptitude == 1,
            "Other mods must retain their own starting rolls");
        for (auto mode : { GrowthMode::Original, GrowthMode::FixedRandom, GrowthMode::Average, GrowthMode::Maximum })
        {
            game.campaign.setGrowthMode(mode);
            for (const auto& fixture : fixtures)
            {
                std::array<TRole, 2> saved{ fixture, role() };
                g::storeHalf(saved[1], true);
                auto unchanged = saved;
                g::prepareLoadedRoles(game, unchanged);
                g::startCampaign(game, unchanged, 999);
                check(std::memcmp(unchanged.data(), saved.data(), sizeof(saved)) == 0,
                    "Other profiles must never initialize, validate or reset Dragon growth metadata");
            }
            GameFixtureAccess::state(game).roles[0] = hero;
            GameFixtureAccess::instruct_41(game, 0, 5, 9);
            check(GameFixtureAccess::state(game).roles[0].TakingItem[0] == 5 && GameFixtureAccess::state(game).roles[0].TakingItemAmount[0] == 9,
                "Other profiles must retain role 0 personal item events even with Dragon-like quantities");
        }
        for (int fixed : { 0, 1 })
        {
            GameFixtureAccess::state(game).maxAddPro = fixed;
            TRole expected{ };
            int expectedRandom = 0;
            for (auto mode : { GrowthMode::Original, GrowthMode::FixedRandom, GrowthMode::Average, GrowthMode::Maximum })
            {
                game.campaign.setGrowthMode(mode);
                auto r = role();
                r.Exp = 750;
                g::storeHalf(r, true);
                game.random.seed(12345);
                check(advanceRoleLevels(game, r) == 1 && r.Exp == 700 && g::hasHalf(r),
                    "Remake progression must retain one-level XP deduction and leave reserved words unchanged");
                check(!fixed || r.Attack == 35, "Remake MAX_ADD_PRO must retain its aptitude-based stat increase");
                int nextRandom = game.random.next();
                if (mode == GrowthMode::Original) { expected = r; expectedRandom = nextRandom; }
                check(std::memcmp(&r, &expected, sizeof(r)) == 0 && nextRandom == expectedRandom,
                    "Dragon modes must not change remake growth or RNG consumption with either MAX_ADD_PRO setting");
            }
        }
    }
}

void dosDrainBenefits(FixtureRuntime& game)
{
    TMagic magic{ };
    magic.AddMP[0] = 20;
    magic.HurtMP[0] = 30;
    for (int targetMp : { 0, 1, 3, 10, 30, 100 })
    {
        auto a = role(), d = role();
        a.CurrentMP = 10;
        d.CurrentMP = targetMp;
        int actual = dos::applyMpHit(game, a, d, magic, 1, maximum);
        check(actual == std::min(targetMp, 30) && d.CurrentMP == std::max(targetMp - 30, 0),
            "Reported absorption must retain the original target MP calculation");
        check(a.CurrentMP == 30 && a.MaxMP == 109,
            "Preserve original recovery and growth even for empty or low-MP targets");
    }
    auto a = role(), d = role();
    a.CurrentMP = 50;
    d.CurrentMP = 0;
    int draw = 0;
    int actual = dos::applyMpHit(game, a, d, magic, 1, [&draw](int) { return draw++ == 2 ? 4 : 0; });
    check(actual == 0 && d.CurrentMP == 0 && a.CurrentMP == 70 && a.MaxMP == 104,
        "Match the original Z.dat empty-target recovery and permanent growth fixture");
    a = role();
    a.CurrentMP = 9998;
    a.MaxMP = 9999;
    dos::applyMpHit(game, a, d, magic, 1, maximum);
    check(a.CurrentMP == 9999 && a.MaxMP == 9999, "Drain must respect MP caps");

}

void setupBattle(FixtureRuntime& game)
{
    std::memset(GameFixtureAccess::state(game).battleField, 0, sizeof(GameFixtureAccess::state(game).battleField));
    GameFixtureAccess::state(game).battleRoleCount = 3;
    for (int i = 0; i < GameFixtureAccess::state(game).battleRoleCount; ++i)
    {
        GameFixtureAccess::state(game).battleRoles[i] = { };
        GameFixtureAccess::state(game).battleRoles[i].rnum = i;
        GameFixtureAccess::state(game).battleRoles[i].Team = i == 1 ? 1 : 0;
        GameFixtureAccess::state(game).battleRoles[i].X = i + 1;
        GameFixtureAccess::state(game).battleRoles[i].Y = 1;
        GameFixtureAccess::state(game).roles[i] = role();
        GameFixtureAccess::state(game).roles[i].MaxMP = 1000;
    }
    GameFixtureAccess::state(game).roles[0].CurrentMP = 80;
    GameFixtureAccess::state(game).battleField[4][2][1] = 1;
    GameFixtureAccess::state(game).magics[0] = { };
    GameFixtureAccess::state(game).magics[0].HurtType = 1;
    GameFixtureAccess::state(game).magics[0].NeedMP = 10;
    for (int i = 0; i < 10; ++i)
    {
        GameFixtureAccess::state(game).magics[0].AddMP[i] = 30;
        GameFixtureAccess::state(game).magics[0].HurtMP[i] = 20;
    }
    game.random.seed(123);
}

void magicCosts(FixtureRuntime& game)
{
    {
        setupBattle(game);
        auto info = battleRules(game).inspectMagic(&GameFixtureAccess::state(game).roles[0], GameFixtureAccess::state(game).magics[0], 8);
        check(info.mpCost == 40 && !info.usesCachedTier, "Inspection must calculate the current cast cost");
        battleRules(game).resolveMagic(game.battle, 0, 0, 8);
        check(GameFixtureAccess::state(game).roles[0].CurrentMP >= 68 && GameFixtureAccess::state(game).roles[0].CurrentMP <= 72,
            "Drain must pay this cast's cost while preserving original 28..32 MP recovery");

        setupBattle(game);
        GameFixtureAccess::state(game).battleField[4][2][1] = 0;
        battleRules(game).resolveMagic(game.battle, 0, 0, 8);
        check(GameFixtureAccess::state(game).roles[0].CurrentMP == 40, "A cast with no targets must still pay its own cost");
    }
    setupBattle(game);
    GameFixtureAccess::state(game).roles[0].CurrentMP = 25;
    auto info = battleRules(game).inspectMagic(&GameFixtureAccess::state(game).roles[0], GameFixtureAccess::state(game).magics[0], 8);
    check(info.mpCost == 20, "Cost must account for the current caster's MP");
    battleRules(game).resolveMagic(game.battle, 0, 0, 8);
    check(GameFixtureAccess::state(game).roles[0].CurrentMP >= 33 && GameFixtureAccess::state(game).roles[0].CurrentMP <= 37,
        "Recovery must not change a cost already determined for this cast");

    setupBattle(game);
    GameFixtureAccess::state(game).roles[1].CurrentMP = 0;
    battleRules(game).resolveMagic(game.battle, 0, 0, 8);
    check(GameFixtureAccess::state(game).roles[0].CurrentMP >= 68 && GameFixtureAccess::state(game).roles[0].CurrentMP <= 72,
        "An empty target must still provide original recovery, with the corrected cast cost");

    setupBattle(game);
    GameFixtureAccess::state(game).battleRoles[2].Team = 1;
    GameFixtureAccess::state(game).battleField[4][3][1] = 1;
    battleRules(game).resolveMagic(game.battle, 0, 0, 8);
    check(GameFixtureAccess::state(game).roles[0].CurrentMP >= 96 && GameFixtureAccess::state(game).roles[0].CurrentMP <= 104,
        "Area attacks must charge exactly once");

    setupBattle(game);
    GameFixtureAccess::state(game).magics[0].HurtType = 0;
    GameFixtureAccess::state(game).roles[0].CurrentMP = 25;
    GameFixtureAccess::state(game).battleField[4][2][1] = 0;
    battleRules(game).resolveMagic(game.battle, 0, 0, 8);
    check(GameFixtureAccess::state(game).roles[0].CurrentMP == 5, "HP attacks must also pay their own cost when missing");
}

void resourceBounds(FixtureRuntime& game)
{
    TemporaryIni ini;
    ini.load(game, "[system]\nMODVersion=12\n[rules]\nmax_hp=32767\nmax_mp=32767\nmax_stamina=32767\n");
    for (auto mode : { GrowthMode::Original, GrowthMode::Average, GrowthMode::Maximum })
    {
        game.campaign.setGrowthMode(mode);
        auto r = role();
        r.MaxHP = r.CurrentHP = r.MaxMP = r.CurrentMP = 32760;
        r.Exp = 50;
        check(dos::levelUp(game, r, maximum) == 1 && r.MaxHP == 32767 && r.CurrentHP == 32767
                && r.MaxMP == 32767 && r.CurrentMP == 32767,
            "DOS growth must clamp resources before narrowing to signed words");
    }
    auto a = role(), d = role();
    a.MaxMP = a.CurrentMP = 32760;
    TMagic magic{ };
    magic.AddMP[0] = 20;
    magic.HurtMP[0] = 30;
    dos::applyMpHit(game, a, d, magic, 1, maximum);
    check(a.MaxMP == 32767 && a.CurrentMP == 32767, "DOS absorption must clamp MP before narrowing");
    a.MaxHP = a.MaxMP = 32767;
    a.CurrentHP = a.CurrentMP = a.PhyPower = 32766;
    dos::rest(game, a, a.Speed / 10, maximum);
    check(a.CurrentHP == 32767 && a.CurrentMP == 32767 && a.PhyPower == 32767,
        "DOS rest must clamp HP, MP and stamina before narrowing");

    ini.load(game, "[system]\nMODVersion=0\n[rules]\nmax_hp=32767\nmax_mp=32767\n");
    auto r = role();
    r.MaxHP = r.CurrentHP = r.MaxMP = r.CurrentMP = 32760;
    r.IncLife = 10;
    r.Exp = 65535;
    check(advanceRoleLevels(game, r) == 1 && r.MaxHP == 32767 && r.MaxMP == 32767,
        "Remake growth must also clamp resources before narrowing");
    for (int mp : { 0, 9 })
    {
        setupBattle(game);
        GameFixtureAccess::state(game).roles[0].CurrentMP = mp;
        battleRules(game).resolveMagic(game.battle, 0, 0, 8);
        check(GameFixtureAccess::state(game).roles[0].CurrentMP == mp && GameFixtureAccess::state(game).roles[0].MaxMP == 1000
                && GameFixtureAccess::state(game).roles[1].CurrentMP == 100 && GameFixtureAccess::state(game).battleRoles[0].ExpGot == 0,
            "Zero-tier absorption must leave MP and experience unchanged");
    }
    setupBattle(game);
    GameFixtureAccess::state(game).magics[0].NeedMP = 0;
    GameFixtureAccess::state(game).roles[0].CurrentMP = GameFixtureAccess::state(game).roles[0].MaxMP = 32767;
    battleRules(game).resolveMagic(game.battle, 0, 0, 1);
    check(GameFixtureAccess::state(game).roles[0].CurrentMP == 32767 && GameFixtureAccess::state(game).roles[0].MaxMP == 32767,
        "Remake absorption must clamp MP before narrowing");
    ini.load(game, "[system]\nMODVersion=12\n");
}

void hiddenPoison(FixtureRuntime& game)
{
    TItem item{ };
    item.AddCurrentHP = -100;
    item.AddPoi = 100;
    for (int resistance : { 0, 20, 99, 100, 120 })
    {
        int lastPoison = -1, lastDamage = -1;
        for (int skill = 0; skill <= 200; ++skill)
        {
            auto a = role(), d = role();
            a.HidWeapon = skill;
            d.DefPoi = resistance;
            d.Poison = 10;
            d.CurrentHP = d.MaxHP = 999;
            int damage = dos::hiddenWeapon(game, a, d, item, zero);
            check(d.Poison >= lastPoison && damage >= lastDamage, "Improving hidden weapons must not weaken damage or poison");
            check(d.Poison >= 10 && d.Poison <= 99, "Poisoned weapons must neither cleanse nor exceed the cap");
            if (resistance >= 100)
            {
                check(d.Poison == 10, "Poison immunity must remain effective");
            }
            lastPoison = d.Poison;
            lastDamage = damage;
        }
    }
    item.AddPoi = 0;
    for (int poison : { 0, 10, 99 })
    {
        for (auto random : { zero, maximum })
        {
            auto a = role(), d = role();
            d.Poison = poison;
            dos::hiddenWeapon(game, a, d, item, random);
            check(d.Poison == poison, "An unpoisoned weapon must leave poison unchanged");
        }
    }
}

void knockoutExperience(FixtureRuntime& game)
{
    auto a = role();
    a.Attack = 6;
    a.PhyPower = 0;
    TMagic magic{ };
    magic.Attack[0] = 12;  // total attack 15, defence 0 -> damage 10
    for (int hp : { 9, 10, 11 })
    {
        auto d = role();
        d.Level = 5;
        d.Defence = 0;
        d.CurrentHP = hp;
        int16_t experience = 0;
        check(dos::applyHpHit(game, a, d, magic, 1, { }, experience, zero) == 10, "Fixture must deal ten damage");
        check(experience == (hp <= 10 ? 52 : 2), "Exact-zero and overkill must award the same knockout bonus");
        check(d.CurrentHP == std::max(hp - 10, 0), "Knockout must clamp HP to zero");
    }
}

void roundDamage(FixtureRuntime& game)
{
    for (int poison : { 9, 10, 11, 99 })
    {
        auto r = role();
        r.CurrentHP = 10;
        r.Poison = poison;
        dos::roundStatus(game, r, false);
        check(r.CurrentHP == 1, "Poison must leave one HP at and beyond the lethal boundary");
    }
    auto r = role();
    r.CurrentHP = 1;
    r.Hurt = 99;
    r.Poison = 99;
    dos::roundStatus(game, r, false);
    check(r.CurrentHP == 1, "Combined injury and poison must remain nonlethal");
    r.CurrentHP = 10;
    dos::roundStatus(game, r, true);
    check(r.CurrentHP == 10, "Dead actors must not receive status processing");
    r.CurrentHP = 0;
    dos::roundStatus(game, r, false);
    check(r.CurrentHP == 0, "Status damage must not revive a zero-HP actor");
    int divisor = GameFixtureAccess::content(game).poisonHurt;
    GameFixtureAccess::content(game).poisonHurt = 0;
    r = role();
    r.Poison = 99;
    dos::roundStatus(game, r, false);
    check(r.CurrentHP == 100, "Disabling poison damage must remain supported");
    GameFixtureAccess::content(game).poisonHurt = divisor;
}

void returnedCompoundScripts(FixtureRuntime&)
{
    {
        Game owned;
        auto& game = GameFixtureAccess::runtime(owned); game.random.seed(1);
        GameFixtureAccess::content(game).moneyId = 0;
        GameFixtureAccess::content(game).maxItemAmount = 3;
        GameFixtureAccess::state(game).itemCount = 3;
        GameFixtureAccess::state(game).inventory = {{0, 10}, {-1, 0}, {-1, 0}};
        GameFixtureAccess::content(game).scriptOffsets = {4};
        GameFixtureAccess::content(game).scriptBytes = {64, 0, 7, 0};
        GameFixtureAccess::content(game).talkOffsets.resize(0xBA1);
        std::memcpy(GameFixtureAccess::state(game).items[1].Name, "Medicine", 9);
        std::memcpy(GameFixtureAccess::state(game).items[2].Name, "Weapon", 7);
        for (int shop = 0; shop < 5; ++shop)
        {
            GameFixtureAccess::state(game).shops[shop].Item[1] = 1; GameFixtureAccess::state(game).shops[shop].Price[1] = 5; GameFixtureAccess::state(game).shops[shop].Amount[1] = 2;
            GameFixtureAccess::state(game).shops[shop].Item[4] = 2; GameFixtureAccess::state(game).shops[shop].Price[4] = 100; GameFixtureAccess::state(game).shops[shop].Amount[4] = 1;
        }
        check(owned.submitAndDrain(InvokeScriptAction{0}).accepted && owned.legalActions().answerChoice,
            "The script shop must return a decision without blocking in a menu");
        const auto choice = *std::get_if<ScriptChoiceDecision>(&owned.state().scripts.scriptContinuation.decision);
        check(choice.effect == ScriptChoiceEffect::Shop && choice.values == std::vector<int>{1, 4} &&
                choice.options[0].find("Medicine") != std::string::npos,
            "The shop decision must retain its sampled shop and actual stocked slots");
        auto saved = GameFixtureAccess::capture(game);
        const auto rng = owned.state().random;
        check(!owned.beginAction(AnswerScriptChoice{choice.id, 2}).accepted && owned.state().random == rng &&
                owned.submitAndDrain(AnswerScriptChoice{choice.id, -1}).accepted && game.campaign.itemQuantity(0) == 10,
            "An invalid shop choice must preserve state and canceling must spend nothing");
        check(GameFixtureAccess::restore(owned, saved).accepted && owned.submitAndDrain(AnswerScriptChoice{choice.id, 0}).accepted &&
                game.campaign.itemQuantity(0) == 5 && game.campaign.itemQuantity(1) == 1 &&
                owned.state().campaign.shops[choice.destination].Amount[1] == 1 && owned.state().random == rng,
            "Restoring and buying must use the original shop, debit money and stock once, without resampling RNG");
        check(GameFixtureAccess::restore(owned, saved).accepted && owned.submitAndDrain(AnswerScriptChoice{choice.id, 1}).accepted &&
                game.campaign.itemQuantity(0) == 10 && game.campaign.itemQuantity(2) == 0 &&
                owned.state().campaign.shops[choice.destination].Amount[4] == 1,
            "Insufficient money must preserve inventory and stock while finishing the shop script");

    }
    for (bool victory : {false, true})
    {
        Game owned;
        auto& game = GameFixtureAccess::runtime(owned); game.random.seed(1);
        TemporaryIni ini;
        ini.load(game, "[system]\nMODVersion=12\n[rules]\ngrowth_mode=average\n");
        GameFixtureAccess::state(game).location = 1;
        GameFixtureAccess::state(game).roleCount = 2;
        GameFixtureAccess::content(game).maxItemAmount = 1;
        GameFixtureAccess::state(game).inventory = {{-1, 0}};
        std::fill(std::begin(GameFixtureAccess::state(game).teamList), std::end(GameFixtureAccess::state(game).teamList), -1);
        GameFixtureAccess::state(game).teamList[0] = 0;
        for (int roleId = 0; roleId < 2; ++roleId)
        {
            GameFixtureAccess::state(game).roles[roleId] = role();
            GameFixtureAccess::state(game).roles[roleId].PracticeBook = -1;
            GameFixtureAccess::state(game).roles[roleId].Speed = roleId ? 15 : 90;
        }
        TWarData war;
        std::memset(&war, -1, sizeof(war));
        war.BFieldNum = 0; war.ExpGot = 0;
        war.TeamX[0] = 10; war.TeamY[0] = 10;
        war.Enemy[0] = 1; war.EnemyX[0] = 20; war.EnemyY[0] = 10;
        GameFixtureAccess::content(game).battles.resize(132, war);
        GameFixtureAccess::content(game).battleFields.resize(8192);
        GameFixtureAccess::content(game).talkOffsets.resize(3000);
        const std::vector<int16_t> script{58, 50, 0, 1, 99, 0, 0, 0, 0, 7};
        GameFixtureAccess::content(game).scriptOffsets = {static_cast<int>(script.size() * 2)};
        GameFixtureAccess::content(game).scriptBytes.resize(script.size() * 2);
        std::memcpy(GameFixtureAccess::content(game).scriptBytes.data(), script.data(), script.size() * 2);
        check(owned.submitAndDrain(InvokeScriptAction{0}).accepted && owned.battleRoster(),
            "A tournament must return its first battle roster through the same game operation");
        const int rounds = victory ? 15 : 1;
        for (int round = 0; round < rounds; ++round)
        {
            const auto roster = *owned.battleRoster();
            check(owned.submitAndDrain(AnswerBattleRoster{roster.id, 1}).accepted && owned.legalActions().battleCommand,
                "Each tournament battle must use the owned roster and manual scheduler");
            if (round == 0)
            {
                auto save = GameFixtureAccess::capture(game);
                check(GameFixtureAccess::restore(owned, save).accepted && owned.state().scripts.scriptContinuation.frames.back().tournament->round == 0,
                    "Saving a tournament battle must preserve its compound script continuation");
            }
            const auto decision = owned.state().battle.battleControl->decision;
            check(owned.beginAction(SubmitBattleAction{decision, {BattleAction::Rest}}).accepted,
                "Tournament commands must use the shared battle action path");
            GameFixtureAccess::state(game).roles[victory ? 1 : 0].CurrentHP = 0;
            auto advanced = owned.advanceAutomatic({256});
            check(advanced.state == (round + 1 == rounds ? WorkState::Idle : WorkState::NeedsInput),
                "Tournament advancement must stop at the next roster or finish its explicit reward stage");
        }
        check(owned.state().scripts.scriptContinuation.frames.empty() && !owned.state().battle.battleOperation &&
                owned.state().scripts.x50[1] == 99 && game.campaign.itemQuantity(0x8F) == 1 && owned.state().control.location == (victory ? 1 : 4),
            "Tournament completion must preserve all fifteen rounds and the original defeat/reward behavior before resuming its script");
    }
}

void returnedScriptBattle(FixtureRuntime&)
{
    for (int scheduler : {0, 1}) for (bool victory : {false, true})
    {
        Game owned;
        auto& game = GameFixtureAccess::runtime(owned); game.random.seed(1);
        TemporaryIni ini;
        ini.load(game, "[system]\nMODVersion=12\n[rules]\ngrowth_mode=average\n");
        GameFixtureAccess::state(game).location = 1; GameFixtureAccess::state(game).semiRealTime = scheduler;
        GameFixtureAccess::state(game).roleCount = 3;
        GameFixtureAccess::state(game).sceneAmount = 1;
        GameFixtureAccess::content(game).maxProList[1] = 200;
        std::fill(std::begin(GameFixtureAccess::state(game).teamList), std::end(GameFixtureAccess::state(game).teamList), -1);
        GameFixtureAccess::state(game).teamList[0] = 0; GameFixtureAccess::state(game).teamList[2] = 2;
        for (int actor = 0; actor < 3; ++actor)
        {
            GameFixtureAccess::state(game).roles[actor] = role();
            GameFixtureAccess::state(game).roles[actor].PracticeBook = -1;
            GameFixtureAccess::state(game).roles[actor].Speed = actor == 1 ? 15 : 90;
        }
        TWarData war;
        std::memset(&war, -1, sizeof(war));
        war.BFieldNum = 0; war.ExpGot = 100;
        war.TeamX[0] = war.TeamX[2] = 10;
        war.TeamY[0] = 10; war.TeamY[2] = 11;
        war.Enemy[0] = 1; war.EnemyX[0] = 20; war.EnemyY[0] = 10;
        GameFixtureAccess::content(game).battles = {war};
        GameFixtureAccess::content(game).battleFields.resize(8192);
        GameFixtureAccess::state(game).roles[0].Magic[0] = 1;
        GameFixtureAccess::state(game).roles[0].AmiFrameNum[1] = 2;
        GameFixtureAccess::state(game).magics[1].Attack[0] = 10000;
        GameFixtureAccess::state(game).magics[1].MoveDistance[0] = 20;
        GameFixtureAccess::state(game).magics[1].MagicType = 1;
        GameFixtureAccess::state(game).magics[1].AmiNum = 1;
        GameFixtureAccess::content(game).effectList[1] = 2;
        const std::vector<int16_t> script{6, 0, 0, 9, 0,
            50, 0, 1, 111, 0, 0, 0, 0, 7,
            50, 0, 1, 222, 0, 0, 0, 0, 7};
        GameFixtureAccess::content(game).scriptOffsets = {static_cast<int>(script.size() * 2)};
        GameFixtureAccess::content(game).scriptBytes.resize(script.size() * 2);
        std::memcpy(GameFixtureAccess::content(game).scriptBytes.data(), script.data(), script.size() * 2);
        check(owned.submitAndDrain(InvokeScriptAction{0}).accepted && owned.legalActions().answerBattleRoster &&
                owned.state().scripts.scriptContinuation.frames.back().pc == 5,
            "A script-started battle must return at roster selection with its parent instruction retained");
        auto roster = *owned.battleRoster();
        const auto rng = owned.state().random;
        check(roster.entries.size() == 2 && roster.entries[1].slot == 2 &&
                !owned.beginAction(AnswerBattleRoster{roster.id, 0}).accepted &&
                !owned.beginAction(AnswerBattleRoster{roster.id, 2}).accepted && owned.state().random == rng,
            "Roster choices must preserve actual party slots and reject empty or unavailable selections before mutation");
        auto rosterSave = GameFixtureAccess::capture(game);
        check(GameFixtureAccess::restore(owned, rosterSave).accepted && owned.submitAndDrain(AnswerBattleRoster{roster.id, 1}).accepted &&
                owned.legalActions().battleCommand && owned.state().scripts.x50[1] == 0,
            "A restored roster answer must enter combat without resuming the script early");
        const auto actor = owned.state().battle.battleControl->actor;
        check(owned.state().battle.battleRoles[actor].rnum == 0, "The faster party member must receive the first returned turn in both schedulers");

        auto saved = GameFixtureAccess::capture(game);

        check(GameFixtureAccess::restore(owned, saved).accepted && owned.state().battle.battleOperation->returnToScript &&
                owned.state().battle.battleOperation->scriptDepth == 1,
            "A durable combat decision must preserve the battle's waiting script and return branches");
        const auto turn = owned.state().battle.battleControl->decision;
        const auto command = victory ? BattleCommand{BattleAction::Attack, 20, 10, 0} : BattleCommand{BattleAction::Rest};
        check(owned.beginAction(SubmitBattleAction{turn, command}).accepted,
            "The returned combat action must use shared validation and execution");
        if (!victory) GameFixtureAccess::state(game).roles[0].CurrentHP = 0;
        auto settled = owned.advanceAutomatic({256});
        const int expectedExperience = victory ? 100 + GameFixtureAccess::state(game).battleRoles[actor].ExpGot : 0;
        check(settled.state == WorkState::Idle && !owned.state().battle.battleOperation && !owned.state().battle.battleControl &&
                owned.state().control.location == 1 && owned.state().battle.battleResult == (victory ? 1 : 2) &&
                owned.state().scripts.scriptContinuation.frames.empty() && owned.state().scripts.x50[1] == (victory ? 111 : 222),
            "Both battle results must settle and resume exactly the selected branch of the waiting script");
        check(owned.state().campaign.roles[0].Exp == expectedExperience && owned.state().campaign.roles[1].CurrentHP == 100,
            "Settlement must retain victory experience, loss reward policy and restored enemy status");
        if (victory)
        {
            bool actionImage = false, effectImage = false, damageImage = false;
            for (const auto& event : settled.events)
            {
                if (const auto* action = std::get_if<BattleActionAnimationEvent>(&event))
                    actionImage = action->begin == 6 && action->end == 7;
                if (const auto* effect = std::get_if<BattleEffectEvent>(&event))
                    effectImage = !effect->cells.empty() && effect->scene.actors[actor].actor.Pic == 0;
                if (const auto* numbers = std::get_if<BattleNumbersEvent>(&event))
                    for (const auto& image : numbers->scene.actors)
                        if (image.actor.rnum == 1) damageImage = image.role.CurrentHP == 0 && image.actor.ShowNumber > 0;
            }
            check(actionImage && effectImage && damageImage && owned.state().battle.battleRoles[actor].Pic == 0 &&
                    owned.state().battle.battleRoles[actor].ShowNumber == -1,
                "A native attack must return frozen animation/damage images while preserving script-visible picture/number cleanup");
        }
        check(owned.submitAndDrain(BeginBattleAction{0, 0}).accepted && owned.battleRoster()->id > roster.id &&
                !owned.beginAction(AnswerBattleRoster{roster.id, 1}).accepted,
            "A previous battle's roster reply must remain stale after starting another battle");
    }
}

void returnedScriptedAttack(FixtureRuntime&)
{
    Game owned;
    auto& game = GameFixtureAccess::runtime(owned); game.random.seed(1);
    TemporaryIni ini;
    ini.load(game, "[system]\nMODVersion=12\n");
    GameFixtureAccess::state(game).location = 2;
    GameFixtureAccess::state(game).roleCount = 2;
    GameFixtureAccess::state(game).battleRoleCount = 2;
    GameFixtureAccess::state(game).battleRound = 1;
    std::fill(&GameFixtureAccess::state(game).battleField[2][0][0], &GameFixtureAccess::state(game).battleField[2][0][0] + 4096, -1);
    for (int actor = 0; actor < 2; ++actor)
    {
        GameFixtureAccess::state(game).roles[actor] = role();
        GameFixtureAccess::state(game).roles[actor].Speed = actor ? 15 : 90;
        GameFixtureAccess::state(game).battleRoles[actor] = {};
        GameFixtureAccess::state(game).battleRoles[actor].rnum = GameFixtureAccess::state(game).battleRoles[actor].Team = actor;
        GameFixtureAccess::state(game).battleRoles[actor].X = 10 + actor * 10;
        GameFixtureAccess::state(game).battleRoles[actor].Y = 10;
        GameFixtureAccess::state(game).battleField[2][10 + actor * 10][10] = actor;
    }
    GameFixtureAccess::state(game).roles[0].Magic[0] = 1;
    GameFixtureAccess::state(game).roles[0].AttTwice = 1;
    GameFixtureAccess::state(game).magics[1].MoveDistance[0] = 20;
    GameFixtureAccess::state(game).magics[1].Unknown[4] = 1;
    const std::vector<int16_t> scripts{7, 11, 0, 0,
        50, 3, 0, 0, 10, 10, 1, 0,
        50, 16, 0, 0, 1, 34, 0, 0, 7};
    GameFixtureAccess::content(game).scriptOffsets = {2, static_cast<int>(scripts.size() * 2)};
    GameFixtureAccess::content(game).scriptBytes.resize(scripts.size() * 2);
    std::memcpy(GameFixtureAccess::content(game).scriptBytes.data(), scripts.data(), scripts.size() * 2);
    game.random.seed(42);
    GameFixtureAccess::beginBattleControl(game);
    owned.advanceAutomatic({256});
    const auto turn = owned.state().battle.battleControl->decision;
    check(owned.submitAndDrain(SubmitBattleAction{turn, {BattleAction::Attack, 20, 10, 0}}).accepted &&
            owned.legalActions().answerChoice && owned.state().battle.battleAttack->strike == 0 &&
            owned.state().battle.battleAttack->stage == BattleAttackStage::Return && owned.state().campaign.roles[0].MagLevel[0] == 0,
        "A scripted strike must return at its child decision before paying post-strike proficiency or stamina");
    const auto first = std::get_if<ScriptChoiceDecision>(&owned.state().scripts.scriptContinuation.decision)->id;

    auto saved = GameFixtureAccess::capture(game);

    check(owned.submitAndDrain(AnswerScriptChoice{first, 1}).accepted && owned.state().scripts.x50[10] == 1 &&
            owned.state().battle.battleAttack->strike == 1 && owned.state().campaign.roles[0].PhyPower == 100,
        "A returned child script must finish one strike and return at the second strike's decision");
    const auto expectedRng = owned.state().random;
    check(GameFixtureAccess::restore(owned, saved).accepted && owned.submitAndDrain(AnswerScriptChoice{first, 1}).accepted &&
            owned.state().random == expectedRng && owned.state().scripts.x50[10] == 1,
        "Restoring a scripted strike must reproduce exactly one proficiency draw and the next pending child");
    const auto second = std::get_if<ScriptChoiceDecision>(&owned.state().scripts.scriptContinuation.decision)->id;
    check(!owned.beginAction(AnswerScriptChoice{first, 1}).accepted && second != first,
        "A first strike's reply must remain stale at the next child decision");
    check(owned.beginAction(AnswerScriptChoice{second, 1}).accepted, "The second scripted strike must accept its current answer");
    const auto completed = owned.advanceAutomatic({256});
    check(completed.state == WorkState::Idle && !owned.state().battle.battleAttack && !owned.state().battle.battleControl &&
            owned.state().scripts.scriptContinuation.frames.empty() && owned.state().scripts.x50[10] == 2 &&
            owned.state().campaign.roles[0].PhyPower == 97 && owned.state().battle.battleResult == 1,
        "Both returned strikes must finish once, pay the final attack cost once and reach battle completion");
    bool resolved = false;
    GameFixtureAccess::state(game).roles[1].CurrentHP = 77;
    for (const auto& event : completed.events)
        if (const auto* result = std::get_if<BattleCommandResolvedEvent>(&event))
        {
            const auto effect = inspectBattleEffect(game, *result);
            resolved = effect.before.stamina == 100 && effect.after.stamina == 97 &&
                effect.target_before->hp[0] == 100 && effect.target_after->hp[0] == 0;
        }
    check(resolved, "Resolved battle effects must retain before/after values independently of later live-state changes");
}

void returnedBattleControl(FixtureRuntime&)
{
    for (int scheduler : {0, 1})
    {
        Game owned;
        auto& runtime = GameFixtureAccess::runtime(owned); runtime.random.seed(1);
        selectMod(runtime, 12);
        GameFixtureAccess::state(runtime).roleCount = 2;
        GameFixtureAccess::content(runtime).maxProList[1] = 200;
        GameFixtureAccess::state(runtime).location = 2; GameFixtureAccess::state(runtime).semiRealTime = scheduler;
        GameFixtureAccess::state(runtime).battleRoleCount = 2; GameFixtureAccess::state(runtime).battleRound = 1;
        std::fill(&GameFixtureAccess::state(runtime).battleField[2][0][0], &GameFixtureAccess::state(runtime).battleField[2][0][0] + 4096, -1);
        for (int actor = 0; actor < 2; ++actor)
        {
            GameFixtureAccess::state(runtime).roles[actor] = role();
            GameFixtureAccess::state(runtime).roles[actor].Speed = actor ? 15 : 90;
            GameFixtureAccess::state(runtime).battleRoles[actor] = {};
            GameFixtureAccess::state(runtime).battleRoles[actor].rnum = actor;
            GameFixtureAccess::state(runtime).battleRoles[actor].Team = actor;
            GameFixtureAccess::state(runtime).battleRoles[actor].X = 10 + actor * 10;
            GameFixtureAccess::state(runtime).battleRoles[actor].Y = 10;
            GameFixtureAccess::state(runtime).battleField[2][10 + actor * 10][10] = actor;
        }
        runtime.random.seed(123);
        GameFixtureAccess::beginBattleControl(runtime);
        GameFixtureAccess::state(runtime).battleRoles[0].Auto = 1;
        check(owned.beginAction(InterruptBattleAutoAction{}).accepted,
            "Auto-battle interruption must be an explicit backend request");
        auto waiting = owned.advanceAutomatic({256});
        check(waiting.state == WorkState::NeedsInput && owned.legalActions().battleCommand &&
                owned.state().battle.battleControl->actor == 0 && owned.state().battle.battleRoles[0].Step == 6 &&
                owned.state().battle.battleRoles[0].Auto == 0 && !owned.state().battle.battleControl->interruptAuto,
            "Both schedulers must return a manual turn without a frontend callback or native waiting stack");
        auto turn = owned.state().battle.battleControl->decision;
        auto rng = owned.state().random;
        check(!owned.beginAction(SubmitBattleAction{turn, {BattleAction::Move, 20, 10}}).accepted &&
                owned.state().random == rng && owned.state().battle.battleControl->decision == turn,
            "Invalid battle commands must preserve the ready actor, decision and RNG");
        check(!owned.beginAction(SubmitBattleAction{turn, {static_cast<BattleAction>(999)}}).accepted,
            "Forged battle action enum values must reject before execution or presentation");
        BattleCommand modes{BattleAction::Auto}; modes.autoModes = {{0, 2}, {0, 1}};
        check(!owned.beginAction(SubmitBattleAction{turn, modes}).accepted && owned.state().battle.battleRoles[0].AutoMode == 0,
            "Duplicate auto-mode choices must reject without changing actor behavior");
        modes.autoModes = {{0, 2}};
        check(owned.validateAction(SubmitBattleAction{turn, modes}).accepted && battleAutoModeChoices(owned.state()).size() == 1,
            "The shared auto-mode query must expose exactly the living party actors accepted by submission");
        const auto mask = buildBattleEffectMask(owned.state(), 10, 10, 12, 10, 3, 2, 1);
        check(mask.cells[12][10] > 0 && owned.state().random == rng && owned.state().battle.battleField[4][12][10] == 0,
            "A GUI effect preview must use local cells and leave live effect words and RNG unchanged");
        check(owned.submitAndDrain(SubmitBattleAction{turn, {BattleAction::Move, 11, 10}}).accepted &&
                owned.state().battle.battleRoles[0].X == 11 && owned.state().battle.battleRoles[0].Step == 5,
            "Partial movement must return the same turn with remaining movement");
        auto pathEvents = owned.advanceAutomatic({0});
        check(std::any_of(pathEvents.events.begin(), pathEvents.events.end(), [](const auto& event) {
            return std::holds_alternative<BattleMovementEvent>(event); }),
            "Battle movement must return a captured presentation path after applying its effects");

        auto save = GameFixtureAccess::capture(runtime);

        turn = owned.state().battle.battleControl->decision;
        check(owned.submitAndDrain(SubmitBattleAction{turn, {BattleAction::Move, 12, 10}}).accepted,
            "A partially moved actor must be able to continue the same movement allowance");
        check(GameFixtureAccess::restore(owned, save).accepted && owned.state().battle.battleRoles[0].X == 11 && owned.state().battle.battleRoles[0].Step == 5,
            "An in-memory fixture must restore the returned battle decision and remaining movement");
        check(owned.submitAndDrain(SubmitBattleAction{turn, {BattleAction::Cancel}}).accepted &&
                owned.state().battle.battleRoles[0].X == 10 && owned.state().battle.battleRoles[0].Y == 10 && owned.state().battle.battleRoles[0].Step == 6,
            "Cancel after save/load must restore the original turn-start movement state in both schedulers");

        GameFixtureAccess::state(runtime).roles[1].CurrentHP = 0;
        turn = owned.state().battle.battleControl->decision;
        check(owned.submitAndDrain(SubmitBattleAction{turn, {BattleAction::Rest}}).accepted &&
                !owned.state().battle.battleControl && owned.state().battle.battleResult == 1 && owned.state().battle.battleRound == 2,
            "Battle completion must pass through the original end-of-round status processing");
    }
}

void ownedExploration(FixtureRuntime&)
{
    Game owned;
    auto& runtime = GameFixtureAccess::runtime(owned); runtime.random.seed(1);
    auto& state = GameFixtureAccess::state(runtime);
    state.location = 1; state.currentScene = 0; state.sceneAmount = 2; state.campaignStarted = true;
    state.sceneX = state.sceneY = 10; state.sceneFacing = 3;
    for (int scene = 0; scene < 2; ++scene)
    {
        auto& record = state.scenes[scene];
        std::fill(std::begin(record.ExitX), std::end(record.ExitX), -1);
        std::fill(std::begin(record.ExitY), std::end(record.ExitY), -1);
        record.JumpScene = record.JumpX1 = record.JumpY1 = -1;
        record.MainEntranceX1 = record.MainEntranceY1 = record.MainEntranceX2 = record.MainEntranceY2 = -1;
        std::fill(&state.sceneTiles[scene][3][0][0], &state.sceneTiles[scene][3][0][0] + 4096, -1);
    }
    const std::vector<int16_t> words{7, 11, 0, 0, 7};
    GameFixtureAccess::content(runtime).scriptOffsets = {2, static_cast<int>(words.size() * 2)};
    GameFixtureAccess::content(runtime).scriptBytes.resize(words.size() * 2);
    std::memcpy(GameFixtureAccess::content(runtime).scriptBytes.data(), words.data(), words.size() * 2);
    state.sceneTiles[0][3][11][10] = 0;
    state.sceneEvents[0][0][2] = state.sceneEvents[0][0][4] = 1;
    state.scenes[0].ExitX[0] = 11; state.scenes[0].ExitY[0] = 10;
    runtime.random.seed(42);
    const auto start = GameFixtureAccess::capture(runtime);
    check(!owned.beginAction(StepAction{3, static_cast<StepMode>(9)}).accepted && state.sceneX == 10 && state.sceneStep == 0 &&
            !owned.beginAction(FaceAction{9}).accepted && state.sceneFacing == 3 && state.gameRandomState == 42,
        "Invalid exploration commands must reject before facing, position, animation or RNG changes");
    check(owned.beginAction(StepAction{3}).accepted && state.sceneX == 11 && state.location == 1 && state.currentEvent == 0 &&
            hasAutomaticWork(state) && !needsGameInput(state) && !owned.saveAvailability().accepted,
        "Stepping on an event and exit must return owned work before script execution or scene exit");
    check(owned.advanceAutomatic().state == WorkState::NeedsInput && state.location == 1 && state.currentEvent == 0,
        "An exploration script must return its real decision before resolving the same-tile exit");
    const auto pending = GameFixtureAccess::capture(runtime);
    const auto decision = std::get_if<ScriptChoiceDecision>(&state.scriptContinuation.decision)->id;
    check(!owned.beginAction(StepAction{2}).accepted && !owned.beginAction(FaceAction{0}).accepted &&
            !owned.beginAction(InteractAction{}).accepted && state.sceneFacing == 3 && state.sceneX == 11 && state.gameRandomState == 42,
        "A pending event must reject exploration commands without changing its event context or location");
    check(owned.submitAndDrain(AnswerScriptChoice{decision, 0}).accepted && state.location == 0 && state.currentEvent == -1 &&
            owned.saveAvailability().accepted,
        "Completing the owned step event must clear context and then resolve its exit exactly once");
    check(GameFixtureAccess::restore(owned, pending).accepted && owned.submitAndDrain(AnswerScriptChoice{decision, 0}).accepted &&
            state.location == 0 && state.gameRandomState == 42,
        "An internal exploration snapshot must retain the deferred transition without granting player-save permission");
    check(GameFixtureAccess::restore(owned, start).accepted && owned.submitAndDrain(InteractAction{}).accepted &&
            state.sceneX == 10 && state.currentEvent == 0 && owned.legalActions().answerChoice,
        "Talking must enter the same owned interpreter without moving or opening a frontend callback");
    check(owned.submitAndDrain(AnswerScriptChoice{std::get_if<ScriptChoiceDecision>(&state.scriptContinuation.decision)->id, 0}).accepted && state.location == 1 &&
            state.currentEvent == -1 && owned.saveAvailability().accepted,
        "Talk return must restore idle event context without triggering the adjacent exit");
    state.scenes[0].ExitX[0] = -1;
    state.scenes[0].MainEntranceX1 = 1;
    state.scenes[0].JumpScene = 1; state.scenes[0].JumpX1 = 11; state.scenes[0].JumpY1 = 10;
    state.scenes[1].EntranceX = 20; state.scenes[1].EntranceY = 21;
    state.sceneTiles[1][3][20][21] = 1; state.sceneEvents[1][1][4] = 1;
    check(owned.submitAndDrain(StepAction{3}).accepted && state.currentScene == 0 && owned.legalActions().answerChoice,
        "The source event must precede a linked-scene transition");
    check(owned.submitAndDrain(AnswerScriptChoice{std::get_if<ScriptChoiceDecision>(&state.scriptContinuation.decision)->id, 0}).accepted &&
            state.currentScene == 1 && state.sceneX == 20 && state.sceneY == 21 && state.currentEvent == 1 && state.sceneEntry &&
            owned.legalActions().answerChoice && !owned.saveAvailability().accepted,
        "A linked scene must own its standing event and return its decision after the source event finishes");
    check(owned.submitAndDrain(AnswerScriptChoice{std::get_if<ScriptChoiceDecision>(&state.scriptContinuation.decision)->id, 0}).accepted &&
            state.currentEvent == -1 && !state.sceneEntry && state.sceneJumpGuardX == 20 && owned.saveAvailability().accepted,
        "Completing the destination event must finish scene entry and retain the landing jump guard");
    check(owned.submitAndDrain(StepAction{3}).accepted && state.sceneX == 21 && state.sceneJumpGuardX == -1,
        "Leaving the landing tile must clear the jump guard through normal stepping");
}

void sceneExitMusic(FixtureRuntime&)
{
    Game owned;
    auto& runtime = GameFixtureAccess::runtime(owned);
    auto& state = GameFixtureAccess::state(runtime);
    state.location = 0; state.sceneAmount = 2; state.campaignStarted = true;
    for (int scene = 0; scene < 2; ++scene)
    {
        auto& record = state.scenes[scene];
        record.EnCondition = 0;
        record.MainEntranceX1 = record.MainEntranceY1 = 5 + scene;
        record.EntranceX = record.EntranceY = 10;
        record.ExitMusic = 7 + scene;
        std::fill(std::begin(record.ExitX), std::end(record.ExitX), -1);
        std::fill(std::begin(record.ExitY), std::end(record.ExitY), -1);
        record.ExitX[0] = 11; record.ExitY[0] = 10;
        record.JumpScene = record.JumpX1 = record.JumpY1 = -1;
        std::fill(&state.sceneTiles[scene][3][0][0], &state.sceneTiles[scene][3][0][0] + 4096, -1);
    }
    const std::vector<int16_t> words{7, 8, 42, 7, 8, 0, 7, 8, -1, 7};
    auto& content = GameFixtureAccess::content(runtime);
    content.scriptOffsets = {2, 8, 14, 20};
    content.scriptBytes.resize(words.size() * 2);
    std::memcpy(content.scriptBytes.data(), words.data(), words.size() * 2);
    auto enter = [&](int scene)
    {
        check(owned.submitAndDrain(TeleportAction{-1, -1, scene}).accepted && state.location == 1 && !state.sceneEntry,
            "Teleport must finish native scene entry");
        owned.advanceAutomatic({0});
    };
    auto leave = [&](std::vector<int> expected)
    {
        check(owned.beginAction(StepAction{3}).accepted && state.location == 0, "Stepping on the exit must return to the world");
        auto result = owned.advanceAutomatic({0});
        std::vector<int> tracks;
        for (const auto& event : result.events)
            if (const auto* music = std::get_if<MusicEvent>(&event)) tracks.push_back(music->track);
        check(tracks == expected, "Scene exit must emit exactly the active positive music track");
    };
    for (int script : {-1, 1, 2, 3})
    {
        enter(0);
        check(state.exitSceneMusicNum == 7, "Each entry must reset the previous visit's exit-music override");
        if (script >= 0)
        {
            check(owned.submitAndDrain(InvokeScriptAction{script}).accepted, "Opcode 8 must execute through the interpreter");
            owned.advanceAutomatic({0});
        }
        check(state.scenes[0].ExitMusic == 7, "Opcode 8 must preserve the scene record's default exit music");
        leave(script < 0 ? std::vector<int>{7} : script == 1 ? std::vector<int>{42} : std::vector<int>{});
    }
    // Entry scripts run after the destination's default is initialized.
    state.sceneTiles[0][3][10][10] = 0; state.sceneEvents[0][0][4] = 1;
    enter(0);
    check(state.exitSceneMusicNum == 42, "A standing entry event's opcode 8 must survive the remaining entry stages");
    state.scenes[0].JumpScene = 1; state.scenes[0].JumpX1 = 12; state.scenes[0].JumpY1 = 10;
    state.scenes[0].ExitX[0] = -1;
    check(owned.submitAndDrain(StepAction{3}).accepted && owned.submitAndDrain(StepAction{3}).accepted && state.currentScene == 1,
        "Walking onto a scene link must enter the destination scene");
    owned.advanceAutomatic({0});
    check(state.exitSceneMusicNum == 8, "A linked scene must replace the source scene's music override with its own default");
    leave({8});
}

void gameplayOperations(FixtureRuntime&)
{
    Game owned;
    auto& game = GameFixtureAccess::runtime(owned); game.random.seed(1);
    auto& state = GameFixtureAccess::state(game);
    state.roleCount = 3; state.itemCount = 10;
    for (int r = 0; r < 3; ++r)
    {
        state.roles[r] = role();
        state.roles[r].PracticeBook = -1;
        std::fill(std::begin(state.roles[r].TakingItem), std::end(state.roles[r].TakingItem), -1);
    }
    for (int i = 0; i < 10; ++i) { state.items[i] = {}; state.items[i].User = -1; }
    state.items[1].ItemType = state.items[2].ItemType = 1;
    state.items[1].EquipType = state.items[2].EquipType = 1;
    state.items[3].ItemType = state.items[4].ItemType = 2;
    state.teamList[0] = 0; state.teamList[1] = 1;
    state.inventory = {{1, 1}, {2, 1}, {3, 1}, {4, 1}};
    for (auto& item : state.items) { item.OnlyPracRole = -1; item.NeedMPType = 2; }
    check(game.campaign.equip({1, 0, true, true}).accepted, "Validated assignment must succeed");
    check(game.campaign.equip({2, 1, true, true}).accepted, "Validated assignment must succeed");
    check(game.campaign.equip({1, 1, true, true}).accepted, "Validated assignment must succeed");
    check(state.roles[0].Equip[1] == -1 && state.roles[1].Equip[1] == 1 &&
            state.items[1].User == 1 && state.items[2].User == -1,
        "Equipment transfer must clear both the previous owner and the recipient's displaced item");
    check(game.campaign.equip({3, 0, true, true}).accepted, "Validated assignment must succeed");
    check(game.campaign.equip({4, 1, true, true}).accepted, "Validated assignment must succeed");
    check(game.campaign.equip({3, 1, true, true}).accepted, "Validated assignment must succeed");
    check(game.campaign.equip({3, 1, true, true}).accepted, "Validated assignment must succeed");
    check(state.roles[0].PracticeBook == -1 && state.roles[1].PracticeBook == 3 &&
            state.items[3].User == 1 && state.items[4].User == -1,
        "Book transfer and reassignment must preserve both sides of the assignment");
    state.inventory = {{1, 2}, {3, 1}, {-1, 0}};
    GameFixtureAccess::content(game).maxItemAmount = static_cast<int>(state.inventory.size());
    GameFixtureAccess::instruct_32(game, 1, -1);
    check(state.roles[1].Equip[1] == 1 && state.items[1].User == 1,
        "Removing one of several owned copies must retain equipment links");
    game.campaign.changeItemQuantity(1, -1);
    check(state.roles[1].Equip[1] == -1 && state.items[1].User == -1,
        "Removing the last equipment copy must clear the assignment");
    GameFixtureAccess::instruct_32(game, 3, -1);
    check(state.roles[1].PracticeBook == 3 && state.items[3].User == 1,
        "Inventory removal must preserve existing practice book assignments");
    game.campaign.learnMagic(0, 5);
    GameFixtureAccess::instruct_33(game, 0, 5, 1);
    check(state.roles[0].Magic[0] == 5 && state.roles[0].MagLevel[0] == 100 && game.presentationEvents.empty(),
        "Gameplay and silent script learning must share the same magic progression");
    state.roles[0].MagLevel[0] = 950;
    GameFixtureAccess::instruct_33(game, 0, 5, 0);
    check(state.roles[0].MagLevel[0] == 999 && game.presentationEvents.size() == 1 &&
            std::holds_alternative<ScriptNoticeEvent>(game.presentationEvents.back()),
        "Script learning must cap the level and retain its notice");
    game.campaign.changePersonalItemQuantity(0, 6, 2);
    GameFixtureAccess::instruct_41(game, 0, 6, -2);
    check(state.roles[0].TakingItem[0] == -1 && state.roles[0].TakingItemAmount[0] == 0,
        "Gameplay and script changes must share personal-item removal");
    int16_t team[] = {0, 1, 2, 1, -1, -1};
    std::copy(std::begin(team), std::end(team), std::begin(state.teamList));
    check(instruct_16(state, 2, 7, 9) == 7 && isPartyMember(state, 1), "Party queries must agree");
    GameFixtureAccess::instruct_21(game, 1);
    check(state.teamList[0] == 0 && state.teamList[1] == 2 && state.teamList[2] == -1 &&
            !isPartyMember(state, 1) && instruct_16(state, 1, 7, 9) == 9,
        "Script party removal must preserve order and remove all matching entries");
}

void completeItemPartyCommands(FixtureRuntime&)
{
    Game owned;
    auto& runtime = GameFixtureAccess::runtime(owned); runtime.random.seed(1);
    selectMod(runtime, 12);
    auto& state = GameFixtureAccess::state(runtime);
    state.location = 1; state.currentScene = 0; state.sceneAmount = 1; state.campaignStarted = true;
    state.roleCount = 3; state.itemCount = 100;
    std::fill(std::begin(state.teamList), std::end(state.teamList), -1);
    state.teamList[0] = 0; state.teamList[3] = 2;
    for (int roleId = 0; roleId < 3; ++roleId)
    {
        state.roles[roleId] = role(); state.roles[roleId].PracticeBook = -1;
        std::memcpy(state.roles[roleId].Name, roleId == 0 ? "Healer" : "Target", 7);
    }
    state.roles[2].CurrentHP = 30; state.roles[2].Hurt = 10; state.roles[2].Poison = 40;
    state.inventory = {{0, 3}, {1, 1}, {2, 1}, {78, 1}, {3, 1}};
    GameFixtureAccess::content(runtime).maxItemAmount = static_cast<int>(state.inventory.size());
    for (int item : {0, 1, 2, 3, 78})
    {
        state.items[item] = {}; state.items[item].User = -1;
        state.items[item].OnlyPracRole = -1; state.items[item].NeedMPType = 2;
    }
    state.items[0].ItemType = 3; state.items[0].AddCurrentHP = 20;
    state.items[1].ItemType = 1; state.items[1].EquipType = 0;
    state.items[2].ItemType = state.items[78].ItemType = 2;
    state.items[3].ItemType = 0; state.items[3].Unknown7 = 1;
    const std::vector<int16_t> words{11, 0, 0, 7};
    GameFixtureAccess::content(runtime).scriptOffsets = {0, static_cast<int>(words.size() * 2)};
    GameFixtureAccess::content(runtime).scriptBytes.resize(words.size() * 2);
    std::memcpy(GameFixtureAccess::content(runtime).scriptBytes.data(), words.data(), words.size() * 2);
    runtime.random.seed(42);
    const auto starting = GameFixtureAccess::capture(runtime);
    const auto choices = owned.itemChoices(0);
    const auto party = owned.partySkillChoices(PartySkill::Medicine);
    check(choices.availability.accepted && choices.recipients.size() == 2 && choices.recipients[1].member.slot == 3 &&
            party.members.size() == 2 && party.members[1].role == 2 && state.currentItem == -1 &&
            owned.saveAvailability().accepted && state.gameRandomState == 42 && !needsGameInput(state),
        "Recipient queries must retain actual party slots without beginning an operation or consuming RNG");
    check(!owned.beginAction(UseItemAction{0}).accepted && !owned.beginAction(UseItemAction{0, 1}).accepted &&
            !owned.beginAction(UsePartySkillAction{PartySkill::Medicine, 1, 2}).accepted &&
            !owned.beginAction(UsePartySkillAction{static_cast<PartySkill>(9), 0, 2}).accepted &&
            state.currentItem == -1 && state.roles[2].CurrentHP == 30 && state.gameRandomState == 42 && runtime.campaign.itemQuantity(0) == 3,
        "Incomplete and invalid complete commands must reject before any item, role or RNG mutation");
    check(owned.beginAction(UseItemAction{0, 2}).accepted && state.roles[2].CurrentHP == 50 && runtime.campaign.itemQuantity(0) == 2 &&
            !needsGameInput(state) && !hasAutomaticWork(state),
        "A complete consumable command must apply immediately without a recipient continuation");
    const auto expectedRole = state.roles[2];
    const auto itemEvents = owned.advanceAutomatic({0});
    const auto consumed = std::find_if(itemEvents.events.begin(), itemEvents.events.end(), [](const auto& event) {
        return std::holds_alternative<RoleProgressEvent>(event); });
    check(consumed != itemEvents.events.end() && std::get<RoleProgressEvent>(*consumed).before->CurrentHP == 30 &&
            std::get<RoleProgressEvent>(*consumed).role.CurrentHP == 50,
        "Consumable presentation must retain the actual before/after role values");
    check(GameFixtureAccess::restore(owned, starting).accepted, "The item translation fixture must restore its starting state");
#ifdef KYS_GUI_TESTS
    {
    GuiSession gui(owned);
    GuiTestSurface surface(gui);
    const auto inventory = state.inventory;
    auto queueKey = [&](uint32_t type, SDL_Keycode key) {
        SDL_Event input{}; input.type = type; input.key.key = key;
        check(SDL_PushEvent(&input), "Inventory input must be queued");
    };
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    queueKey(SDL_EVENT_KEY_UP, SDLK_RETURN);
    queueKey(SDL_EVENT_KEY_DOWN, SDLK_PAGEDOWN);
    queueKey(SDL_EVENT_KEY_UP, SDLK_ESCAPE);
    queueKey(SDL_EVENT_KEY_UP, SDLK_ESCAPE);
    check(GameFixtureAccess::menus(gui).selectGuiItem() == -1 && state.currentItem == -1 && state.gameRandomState == 42 &&
            std::memcmp(state.inventory.data(), inventory.data(), inventory.size() * sizeof(TItemList)) == 0,
        "Inventory paging and cancellation must preserve current item, inventory and RNG");
    for (int index = 0; index < 6; ++index) queueKey(SDL_EVENT_KEY_DOWN, SDLK_DOWN);
    queueKey(SDL_EVENT_KEY_UP, SDLK_RETURN);
    for (int index = 0; index < 6; ++index) queueKey(SDL_EVENT_KEY_DOWN, SDLK_UP);
    queueKey(SDL_EVENT_KEY_UP, SDLK_RETURN);
    for (int index = 0; index < 3; ++index) queueKey(SDL_EVENT_KEY_DOWN, SDLK_RIGHT);
    queueKey(SDL_EVENT_KEY_UP, SDLK_RETURN);
    check(GameFixtureAccess::menus(gui).selectGuiItem() == 3 && state.currentItem == -1 && state.gameRandomState == 42 &&
            std::memcmp(state.inventory.data(), inventory.data(), inventory.size() * sizeof(TItemList)) == 0,
        "Inventory sorting and selection must return the displayed item without changing gameplay records");
    queueKey(SDL_EVENT_KEY_UP, SDLK_ESCAPE);
    check(GameFixtureAccess::useGuiItem(gui, 0).status == ActionStatus::Canceled && state.currentItem == -1 &&
            runtime.campaign.itemQuantity(0) == 3 && owned.saveAvailability().accepted && !needsGameInput(state),
        "Canceling a GUI recipient menu must send no backend command and retain the idle save boundary");
    queueKey(SDL_EVENT_KEY_UP, SDLK_RETURN);
    queueKey(SDL_EVENT_KEY_UP, SDLK_ESCAPE);
    check(GameFixtureAccess::useGuiPartySkill(gui, PartySkill::Medicine).status == ActionStatus::Canceled && state.gameRandomState == 42 &&
            state.roles[2].CurrentHP == 30 && !needsGameInput(state),
        "Canceling the second party menu must leave actor, recipient and RNG unchanged");
    queueKey(SDL_EVENT_KEY_DOWN, SDLK_DOWN);
    queueKey(SDL_EVENT_KEY_UP, SDLK_RETURN);
    queueKey(SDL_EVENT_KEY_UP, SDLK_RETURN);
    check(GameFixtureAccess::useGuiItem(gui, 0).accepted && std::memcmp(&state.roles[2], &expectedRole, sizeof(TRole)) == 0 &&
            runtime.campaign.itemQuantity(0) == 2,
        "GUI recipient translation across a party-slot gap must execute the same complete item command");

    }
#endif
    check(owned.beginAction(UseItemAction{1, 0}).accepted && state.roles[0].Equip[0] == 1 && state.items[1].User == 0,
        "Equipment must apply through the shared complete command");
    check(owned.itemChoices(1).requiresReplacement && !owned.beginAction(UseItemAction{1, 2}).accepted &&
            state.roles[0].Equip[0] == 1 && state.items[1].User == 0,
        "An equipment transfer must require explicit consent before clearing the old owner");
    check(owned.beginAction(UseItemAction{1, 2, true}).accepted && state.roles[0].Equip[0] == -1 && state.roles[2].Equip[0] == 1,
        "An accepted transfer must update old owner, new owner and item atomically");
    check(owned.itemChoices(78).recipients[1].requiresTransformation && !owned.beginAction(UseItemAction{78, 2}).accepted &&
            state.roles[2].Sexual != 2 && state.roles[2].PracticeBook == -1,
        "A transformation requirement must be a queried command precondition, not a pending backend menu");
    check(owned.beginAction(UseItemAction{78, 2, false, true}).accepted && state.roles[2].Sexual == 2 && state.roles[2].PracticeBook == 78,
        "Explicit transformation consent must apply with book assignment in one command");
    const auto rng = state.gameRandomState;
    check(owned.beginAction(UsePartySkillAction{PartySkill::Medicine, 0, 2}).accepted && state.gameRandomState != rng &&
            !needsGameInput(state) && owned.saveAvailability().accepted,
        "A complete party command must use native mechanics and finish without any UI continuation");
    const auto effects = owned.advanceAutomatic({0});
    check(std::any_of(effects.events.begin(), effects.events.end(), [](const auto& event) { return std::holds_alternative<PartySkillEffectEvent>(event); }),
        "Party healing must emit captured presentation without drawing or waiting");
    check(owned.submitAndDrain(UseItemAction{3}).accepted && owned.legalActions().answerChoice && !owned.saveAvailability().accepted,
        "A story item must start the existing owned event and block saving at its script choice");
    const auto decision = std::get_if<ScriptChoiceDecision>(&state.scriptContinuation.decision)->id;
    check(owned.submitAndDrain(AnswerScriptChoice{decision, 0}).accepted && state.currentEvent == -1 && owned.saveAvailability().accepted,
        "Finishing the item script must restore its event context and idle save boundary");
}

void ownedFrontendCommands(FixtureRuntime&)
{
    Game owned;
    auto& runtime = GameFixtureAccess::runtime(owned); runtime.random.seed(1);
    auto& state = GameFixtureAccess::state(runtime);
    state.campaignStarted = true; state.location = 0; state.sceneAmount = 1;
    state.worldX = state.worldY = 5; state.gameRandomState = 42;
    std::memset(&state.scenes[0], -1, sizeof(TScene));
    state.scenes[0].EnCondition = 1;
    state.scenes[0].MainEntranceX1 = 10; state.scenes[0].MainEntranceY1 = 20;
    state.scenes[0].EntranceX = 3; state.scenes[0].EntranceY = 4;
    std::fill(&state.sceneTiles[0][3][0][0], &state.sceneTiles[0][3][0][0] + 4096, -1);
    check(!owned.beginAction(TeleportAction{-1, -1, 0}).accepted && state.worldX == 5 && state.worldY == 5 &&
            state.location == 0 && state.gameRandomState == 42,
        "A locked teleport must reject before changing world coordinates or RNG");
    check(!owned.beginAction(TeleportAction{480, 0}).accepted &&
            owned.beginAction(TeleportAction{12, 13}).accepted && state.worldX == 12 && state.worldY == 13 && state.location == 0,
        "World teleport must validate its complete destination before applying it");
    check(owned.beginAction(ChangeGameSettingAction{GameSetting::ExperienceRate, 5}).accepted && state.expRate == 5 &&
            owned.beginAction(ChangeGameSettingAction{GameSetting::MaximumGrowth, 1}).accepted && state.maxAddPro == 1 &&
            !owned.beginAction(ChangeGameSettingAction{GameSetting::ProgressBattle, 2}).accepted && state.semiRealTime == 0,
        "Gameplay settings must use validated owner commands");
    state.scenes[0].EnCondition = 0;
    check(owned.beginAction(TeleportAction{-1, -1, 0}).accepted && state.sceneEntry && state.location == 1 &&
            state.worldX == 10 && state.worldY == 20 && state.sceneX == 3 && state.sceneY == 4 && !owned.saveAvailability().accepted,
        "Teleport must enter the owned scene stages and block saving until entry finishes");
    check(!owned.beginAction(ChangeGameSettingAction{GameSetting::ExperienceRate, 10}).accepted &&
            !owned.beginAction(ReturnToTitleAction{}).accepted && state.expRate == 5 && state.campaignStarted,
        "Pending entry must not allow settings changes or a title reset to abandon gameplay");
    owned.advanceAutomatic();
    check(!hasAutomaticWork(state) && owned.saveAvailability().accepted && state.gameRandomState == 42,
        "Ordinary teleport entry must finish at the same idle save boundary without an RNG draw");
    const auto saved = GameFixtureAccess::capture(runtime);
    state.maxAddPro = 0;
    check(GameFixtureAccess::restore(owned, saved).accepted && state.maxAddPro == 1,
        "Fixed growth must be owned state restored by the shared save contract");
#ifdef KYS_GUI_TESTS
    GuiSession gui(owned);
    state.sceneStep = 4;
    state.sceneEvents[0][0][5] = 10; state.sceneEvents[0][0][6] = 14; state.sceneEvents[0][0][7] = 10;
    GameFixtureAccess::animation(gui).ambientFrame = 1; GameFixtureAccess::animation(gui).sceneIdle = true;
    const auto rendered = GameFixtureAccess::sceneImage(gui);
    check(rendered.objects[0][5] == 12 && rendered.step == 0 && state.sceneEvents[0][0][5] == 10 && state.sceneStep == 4 &&
            state.gameRandomState == 42,
        "Ambient and idle display frames must leave script-visible pictures, steps and RNG unchanged");
    GameFixtureAccess::navigation(gui).currentStep = 9;
    GameFixtureAccess::resetPresentation(gui);
    check(GameFixtureAccess::navigation(gui).currentStep == 0 && GameFixtureAccess::animation(gui).ambientFrame == 0 && !GameFixtureAccess::animation(gui).sceneIdle,
        "Loading must invalidate GUI path and animation caches independently of the backend");
#endif
    check(owned.beginAction(ReturnToTitleAction{}).accepted && state.location == 3 && !state.campaignStarted && owned.legalActions().newGame,
        "Returning to the title must reopen character creation through the owner");
}



void namedEffectsAndScriptMemory(FixtureRuntime&)
{
    static_assert(sizeof(TRole) == 182 && sizeof(TItem) == 190 && sizeof(TScene) == 52 && sizeof(TBattleRole) == 38);
    static_assert(offsetof(TRole, CurrentHP) == 34 && offsetof(TItem, AddCurrentHP) == 90 &&
        offsetof(TBattleRole, X) == 6);
    Game owned;
    auto& game = GameFixtureAccess::runtime(owned); game.random.seed(1);
    auto& role = GameFixtureAccess::state(game).roles[0];
    auto& item = GameFixtureAccess::state(game).items[0];
    GameFixtureAccess::content(game).maxHp = 100; GameFixtureAccess::content(game).maxMp = 80;
    GameFixtureAccess::content(game).maxPhysicalPower = 100; GameFixtureAccess::content(game).lifeHurt = 10;
    std::fill(std::begin(GameFixtureAccess::content(game).maxProList), std::end(GameFixtureAccess::content(game).maxProList), 100);
    role.CurrentHP = 90; role.MaxHP = 95; role.Hurt = 8;
    role.CurrentMP = 60; role.MaxMP = 70; role.Attack = 98;
    item.ItemType = 2; item.AddCurrentHP = 20; item.AddMaxHP = 10;
    item.AddCurrentMP = 20; item.AddMaxMP = 20; item.AddAttack = 3;
    item.ChangeMPType = 2; item.AddAttTwice = 1;
    check(game.campaign.applyItem(0, 0, 3) == 1 && role.CurrentHP == 100 && role.MaxHP == 100 &&
        role.Hurt == 2 && role.CurrentMP == 80 && role.MaxMP == 80 && role.Attack == 100 &&
        role.MPType == 2 && role.AttTwice == 1,
        "Item effects must retain caps, healing-derived injury and special effect behavior");
    item = {}; item.ItemType = 2; item.ChangeMPType = 2; item.AddAttTwice = 1;
    check(game.campaign.applyItem(0, 0, 2) == 0, "Already-applied special effects must not consume training items");

    GameFixtureAccess::instruct_50e(game, 16, 0, 0, 0, static_cast<int>(offsetof(TRole, CurrentHP)) + 1, 321, 0);
    GameFixtureAccess::instruct_50e(game, 17, 0, 0, 0, static_cast<int>(offsetof(TRole, CurrentHP)), 12, 0);
    check(role.CurrentHP == 321 && GameFixtureAccess::state(game).x50[12] == 321,
        "Script record accesses must retain script byte offset rounding and word values");
    const unsigned char bytes[] = {0xa4, 0x40, 0};
    std::memcpy(&GameFixtureAccess::state(game).x50[20], bytes, sizeof(bytes));
    GameFixtureAccess::instruct_50e(game, 10, 20, 22, 0, 0, 0, 0);
    check(GameFixtureAccess::state(game).x50[22] == 2 && std::memcmp(&GameFixtureAccess::state(game).x50[20], bytes, sizeof(bytes)) == 0,
        "Script strings must measure and preserve Big5 bytes");
    GameFixtureAccess::instruct_50e(game, 31, 0, 0, static_cast<int>(offsetof(TBattleRole, X)), 7, 0, 0);
    GameFixtureAccess::instruct_50e(game, 30, 0, 0, static_cast<int>(offsetof(TBattleRole, X)), 13, 0, 0);
    check(GameFixtureAccess::state(game).battleRoles[0].X == 7 && GameFixtureAccess::state(game).x50[13] == 7,
        "Battle record reads and writes must use the serialized offsets");

    GameFixtureAccess::state(game).inventory.resize(200);
    GameFixtureAccess::instruct_50e(game, 25, 0, 0, 0xfe2c, 0x18, 42, 2);
    GameFixtureAccess::instruct_50e(game, 26, 0, 0, 0xfe2c, 0x18, 14, 2);
    check(GameFixtureAccess::state(game).inventory[0].Amount == 42 && GameFixtureAccess::state(game).x50[14] == 42,
        "Packed inventory addresses must preserve their word mapping");

    GameFixtureAccess::state(game).sceneAmount = 1;
    GameFixtureAccess::state(game).scenes[0].MainEntranceX1 = 4; GameFixtureAccess::state(game).scenes[0].MainEntranceY1 = 5;
    GameFixtureAccess::state(game).scenes[0].MainEntranceX2 = -1;
    game.exploration.rebuildEntrances();
    check(game.derived.entrance[4][5] == 0 && game.derived.entrance[5][5] == -1,
        "Entrance cache must be derived from campaign scenes");
    GameFixtureAccess::state(game).scenes[0].MainEntranceX1 = 6;
    game.exploration.rebuildEntrances();
    check(game.derived.entrance[4][5] == -1 && game.derived.entrance[6][5] == 0,
        "Rebuilding the entrance cache must discard stale campaign data");
}

void capturedScriptPresentation(FixtureRuntime&)
{
    Game owned;
    auto& runtime = GameFixtureAccess::runtime(owned); runtime.random.seed(1);
    auto& state = GameFixtureAccess::state(runtime);
    state.sceneAmount = 1; state.currentScene = 0; state.currentEvent = 0; state.location = 1;
    state.sceneX = 10; state.sceneY = 11; state.cameraX = 10; state.cameraY = 11;
    state.sceneRolePic = 100; state.roles[0] = role();
    std::memcpy(state.roles[0].Name, "Hero", 5);
    state.sceneEvents[0][0][5] = 200;
    state.sceneEvents[0][0][9] = 11; state.sceneEvents[0][0][10] = 10;
    GameFixtureAccess::instruct_27(runtime, 0, 200, 202);
    check(state.sceneEvents[0][0][5] == 203 && state.sceneEvents[0][0][6] == 203 && state.sceneEvents[0][0][7] == 203,
        "Sprite animation must apply its script-visible final fields without playback");
    GameFixtureAccess::instruct_30(runtime, 11, 10, 12, 12);
    check(state.sceneX == 12 && state.sceneY == 12 && state.sceneFacing == 3 && state.sceneStep == 0 && state.sceneRolePic == 2522,
        "Script walking must apply its final position and facing independently of rendering");
    GameFixtureAccess::newTalk(runtime, 0, 0, -2, 1, 0, 0, 0, "&&**hello", std::string{});
    std::memcpy(&state.x50[100], "one*two", 8);
    GameFixtureAccess::instruct_50e(runtime, 33, 0, 100, 20, 30, 0x1234, 0);
    check(std::strcmp(reinterpret_cast<char*>(&state.x50[100]), "one") == 0,
        "Drawing a script string must retain the historical separator mutation in x50");
    auto events = owned.advanceAutomatic({0}).events;
    check(events.size() == 5 && std::holds_alternative<SceneAnimationEvent>(events[0]) &&
            std::get<SceneAnimationEvent>(events[0]).scene->objects[0][5] == 200 &&
            std::get<SceneAnimationEvent>(events[1]).scene->x == 10 &&
            std::get<ExtendedDialogueEvent>(events[2]).text == "Hero**hello" &&
            std::get<ExtendedDialogueEvent>(events[2]).name == "Hero" &&
            std::get<ScriptTextEvent>(events[3]).text == "one" && std::get<ScriptTextEvent>(events[4]).text == "two",
        "Returned presentation must retain pre-animation scenes, resolved dialogue names and split script strings");
    state.sceneEvents[0][0][5] = 999; state.sceneX = 2;
    std::memcpy(state.roles[0].Name, "Next", 5);
    check(std::get<SceneAnimationEvent>(events[0]).scene->objects[0][5] == 200 &&
            std::get<ExtendedDialogueEvent>(events[2]).name == "Hero" && state.gameRandomState == 1,
        "Advancing gameplay must not change captured script presentation or consume gameplay RNG");
}

void binaryFileReads(FixtureRuntime&)
{
    namespace fs = std::filesystem;
    const auto path = fs::temp_directory_path() / ("kys-binary-read-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup { fs::path path; ~Cleanup() { fs::remove(path); } } cleanup{path};
    std::array<uint8_t, 6> buffer{9, 9, 9, 9, 9, 9};
    readFileInto(std::as_writable_bytes(std::span{buffer}), path.string());
    check(buffer == std::array<uint8_t, 6>{9, 9, 9, 9, 9, 9}, "A missing optional file leaves borrowed storage untouched");
    check(readBinaryVector<uint8_t>(path.string()).empty(), "A missing optional file produces an empty vector");
    {
        std::ofstream file(path, std::ios::binary);
        const char bytes[] = {1, 2, 3, 4, 5};
        file.write(bytes, sizeof(bytes));
    }
    readFileInto(std::as_writable_bytes(std::span{buffer}.first(3)), path.string());
    check(buffer == std::array<uint8_t, 6>{1, 2, 3, 9, 9, 9}, "A bounded read does not overwrite the remainder");
    readFileInto(std::as_writable_bytes(std::span{buffer}), path.string());
    check(buffer == std::array<uint8_t, 6>{1, 2, 3, 4, 5, 9}, "A short read leaves the remaining bytes untouched");
    const auto bytes = readBinaryVector<uint8_t>(path.string());
    check(bytes == std::vector<uint8_t>{1, 2, 3, 4, 5}, "An owned read returns all file bytes");
    check(readBinaryVector<uint16_t>(path.string()).size() == 2, "An owned typed read ignores an incomplete trailing element");
}

void contentAndCampaignInitialization(FixtureRuntime&)
{
    static_assert(std::is_const_v<std::remove_reference_t<decltype(std::declval<FixtureRuntime&>().content)>>);
    Game owned;
    auto& runtime = GameFixtureAccess::runtime(owned); runtime.random.seed(1);
    auto& content = GameFixtureAccess::content(runtime);
    auto& state = GameFixtureAccess::state(runtime);
    state.expRate = 9; state.inventory = {{7, 3}};
    TemporaryIni ini;
    ini.write("[system]\nMODVersion=12\n[rules]\ngrowth_mode=average\n");
    loadGameRules(content, ini.path.string());
    check(state.expRate == 9 && state.inventory.size() == 1 && state.inventory[0].Number == 7 &&
            state.ruleConfig.growthMode == GrowthMode::Original,
        "Reading mod rules must not mutate a campaign");
    content.maxItemAmount = 3; content.initialMaxAddPro = 1;
    content.initialSemiRealTime = 1; content.initialExpRate = 2.5;
    runtime.campaign.initialize();
    check(state.maxAddPro == 1 && state.semiRealTime == 1 && state.expRate == 2.5 &&
            state.ruleConfig.growthMode == GrowthMode::Average && state.inventory.size() == 3 &&
            std::all_of(state.inventory.begin(), state.inventory.end(), [](const TItemList& item) { return item.Number == -1 && item.Amount == 0; }),
        "Campaign initialization must copy configured defaults and create an empty inventory");
    state.expRate = 4; state.ruleConfig.growthMode = GrowthMode::Maximum;
    check(content.initialExpRate == 2.5 && content.initialRuleConfig.growthMode == GrowthMode::Average,
        "Campaign changes must not alter content defaults");
}

void capturedBattleMap(FixtureRuntime&)
{
    Game owned;
    auto& runtime = GameFixtureAccess::runtime(owned); runtime.random.seed(1);
    auto& state = GameFixtureAccess::state(runtime);
    state.battleRoleCount = 1; state.battleRoles[0].rnum = 0; state.roles[0] = role();
    state.semiRealTime = 1; state.battleCursorX = 10; state.battleCursorY = 11;
    state.battleField[0][10][11] = 100; state.battleField[1][20][21] = 200;
    const auto first = runtime.battle.captureBattleScene();
    state.roles[0].CurrentHP = 5; state.battleField[4][10][11] = 2;
    const auto sameMap = runtime.battle.captureBattleScene();
    check(first.map == sameMap.map && first.terrain && sameMap.terrain && first.terrain.get() != sameMap.terrain.get() && first.actors[0].role.CurrentHP == 100 && sameMap.actors[0].role.CurrentHP == 5,
        "Modified terrain snapshots must be exclusive and freeze actor values separately");
    state.battleField[0][10][11] = 999; state.battleField[1][20][21] = 998;
    state.semiRealTime = 0; state.battleCursorX = 20;
    const auto next = runtime.battle.captureBattleScene();
    check(first.terrain.get() != next.terrain.get() && first.terrain->tiles[0][10][11] == 100 && first.terrain->tiles[1][20][21] == 200 && next.terrain->tiles[0][10][11] == 999 && first.progress && !next.progress && first.cameraX == 10 && state.gameRandomState == 1,
        "Delayed battle playback must retain its terrain, buildings, scheduler display and camera after later simulation");
    auto& content = GameFixtureAccess::content(runtime);
    content.battleFields.resize(sizeof(BattleMapImage) / sizeof(int16_t));
    content.battleFieldOffsets = { int(sizeof(BattleMapImage)) };
    std::memcpy(content.battleFields.data(), state.battleField, sizeof(BattleMapImage));
    state.battleRecord.BFieldNum = 0;
    const auto staticMap = runtime.battle.captureBattleScene();
    const auto staticAgain = runtime.battle.captureBattleScene();
    check(staticMap.map == 0 && staticAgain.map == 0 && !staticMap.terrain && !staticAgain.terrain,
        "Unchanged battle terrain must reference content by ID without allocating event snapshots");
    state.battleField[0][10][11] = 997;
    auto snapshot = GameFixtureAccess::capture(runtime);
    check(GameFixtureAccess::restore(owned, snapshot).accepted, "A captured campaign must restore");
    const auto restored = runtime.battle.captureBattleScene();
    check(restored.terrain.get() != next.terrain.get() && restored.terrain->tiles[0][10][11] == 997,
        "Restoring a campaign must capture its modified terrain independently");
}



void scriptCampaignOperations(FixtureRuntime&)
{
    Game owned;
    auto& runtime = GameFixtureAccess::runtime(owned);
    auto& state = GameFixtureAccess::state(runtime);
    runtime.random.seed(123);
    state.location = 1; state.currentScene = 0; state.sceneAmount = 1; state.campaignStarted = true;
    state.roleCount = 2;
    state.roles[0] = role(); state.roles[1] = role();
    std::fill(std::begin(state.teamList), std::end(state.teamList), -1);
    state.teamList[0] = 0; state.teamList[1] = 1;
    auto& hero = state.roles[0];
    hero.Speed = 250; hero.Attack = 350; hero.Aptitude = 90; hero.Ethics = 90;
    hero.CurrentHP = 7; hero.CurrentMP = 3; hero.Hurt = 20; hero.Poison = 0;
    state.roles[1].Hurt = 34;
    const std::vector<int16_t> words{
        45, 0, 20, 46, 0, 50, 47, 0, 30, 48, 0, 40, 49, 0, 2,
        23, 1, 77, 34, 0, 50, 35, 0, -1, 5, 123, 37, 25, 37, -200, 63, 1, 2, 22, 12, 7
    };
    auto& content = GameFixtureAccess::content(runtime);
    content.scriptOffsets = {static_cast<int>(words.size() * 2)};
    content.scriptBytes.resize(words.size() * 2);
    std::memcpy(content.scriptBytes.data(), words.data(), words.size() * 2);
    const auto borrowed = owned.view();
    check(owned.submitAndDrain(InvokeScriptAction{0}).accepted, "Ordinary campaign instructions must complete through the interpreter");
    check(borrowed.state.campaign.roles[0].Speed == 270 && hero.Attack == 380 && hero.MaxMP == 150 && hero.CurrentMP == 150 &&
        hero.MaxHP == 140 && hero.CurrentHP == 140 && hero.MPType == 2 && hero.Aptitude == 100 && hero.Ethics == 0 &&
        hero.Magic[0] == 5 && hero.MagLevel[0] == 123 && hero.Hurt == 0 && hero.PhyPower == content.maxPhysicalPower,
        "Campaign methods must preserve script stat changes, refills, caps, magic slots and borrowed owner data");
    check(state.roles[1].UsePoi == 77 && state.roles[1].Sexual == 2 && state.roles[1].CurrentMP == 0 && runtime.random.state() == 123,
        "Party recovery must retain injury exclusions and ordinary script operations must not consume RNG");
}

void pendingDecisionQuery(FixtureRuntime&)
{
    Game owned;
    auto& runtime = GameFixtureAccess::runtime(owned); runtime.random.seed(1);
    auto& state = GameFixtureAccess::state(runtime);
    check(std::holds_alternative<std::monostate>(owned.pendingDecision()), "An idle game has no pending decision");
    state.characterCreation = CharacterCreationContinuation{CharacterCreationStage::Name, 10, 11, "Hero", false};
    check(std::get<CharacterNameDecision>(owned.pendingDecision()).initial == "Hero", "Name query retains the initial name");
    state.characterCreation->stage = CharacterCreationStage::Stats;
    state.characterCreation->fixedStats = true;
    check(std::get<StartingStatsDecision>(owned.pendingDecision()).fixedStats, "Stats query retains fixed-roll behavior");
    state.characterCreation.reset();
    state.battleOperation = BattleOperationContinuation{};
    state.battleOperation->stage = BattleOperationStage::Roster;
    state.battleOperation->decision = 12;
    check(std::get<BattleRosterDecision>(owned.pendingDecision()).id == 12, "Roster query retains its ID");
    state.battleOperation->stage = BattleOperationStage::Combat;
    state.battleControl = BattleControlContinuation{};
    state.battleControl->stage = BattleControlStage::Command;
    state.battleControl->decision = 13; state.battleControl->actor = 2;
    state.battleAttack = BattleAttackContinuation{};
    check(std::get<BattleCommandDecision>(owned.pendingDecision()).actor == 2, "Battle query retains its actor");

    const std::vector<ScriptDecision> decisions{std::monostate{},
        ScriptChoiceDecision{21, "choice", {"No", "Yes"}},
        ScriptNumberDecision{22, 1, 99, 7, 0, false},
        ScriptTextDecision{23, "name", "initial", 0, 0, 9},
        ScriptAimDecision{24, 2, 3, 0, 4, 5}};

    for (const auto& decision : decisions)
    {
        state.scriptContinuation.decision = decision;
        auto pending = owned.pendingDecision();
        check(pending.index() == (decision.index() ? decision.index() : 8),
            "A nested script input takes priority over its retained battle continuations");
        std::visit([&](const auto& value) {
            using T = std::decay_t<decltype(value)>;
            if constexpr (!std::is_same_v<T, std::monostate>)
                check(std::get<T>(pending).id == value.id, "Pending query retains its decision ID");
        }, decision);
    }
    state.scriptContinuation.decision = decisions[1];
    check(!owned.beginAction(AnswerScriptNumber{21, 3}).accepted &&
            std::holds_alternative<ScriptChoiceDecision>(owned.pendingDecision()),
        "An answer of the wrong type cannot consume a pending choice");

}

void returnedScriptAim(FixtureRuntime&)
{
    Game owned;
    auto& runtime = GameFixtureAccess::runtime(owned); runtime.random.seed(1);
    auto& state = GameFixtureAccess::state(runtime);
    const std::vector<int16_t> words{50, 29, 0, 0, 2, 90, 0, 0, 50, 29, 0, 0, 2, 91, 0, 0, 7};
    GameFixtureAccess::content(runtime).scriptOffsets = {static_cast<int>(words.size() * 2)};
    GameFixtureAccess::content(runtime).scriptBytes.resize(words.size() * 2);
    std::memcpy(GameFixtureAccess::content(runtime).scriptBytes.data(), words.data(), words.size() * 2);
    state.location = 2;
    state.battleRoleCount = 2;
    state.battleRoles[0].rnum = 0; state.battleRoles[0].X = 10; state.battleRoles[0].Y = 10;
    state.battleRoles[1].rnum = 1; state.battleRoles[1].X = 11; state.battleRoles[1].Y = 10;
    state.battleCursorX = 10; state.battleCursorY = 10; state.battleAimX = 5; state.battleAimY = 5;
    std::fill(&state.battleField[2][0][0], &state.battleField[2][0][0] + 4096, -1);
    std::fill(&state.battleField[3][0][0], &state.battleField[3][0][0] + 4096, -1);
    state.battleField[2][10][10] = 0; state.battleField[2][11][10] = 1;
    state.battleField[3][11][10] = 0;
    check(owned.submitAndDrain(InvokeScriptAction{0}).accepted && owned.legalActions().answerAim && state.battleAimX == 5,
        "A script aim request must yield without moving a GUI cursor or changing gameplay coordinates");
    auto aim = *std::get_if<ScriptAimDecision>(&state.scriptContinuation.decision);
    const auto rng = state.gameRandomState;
    check(validScriptAimTarget(runtime, aim, 11, 10) && !validScriptAimTarget(runtime, aim, 10, 11) &&
            !owned.beginAction(AnswerScriptAim{aim.id, 10, 11}).accepted && state.gameRandomState == rng && state.x50[90] == 0,
        "Script aim choices must share pure geometry and mask validation with submission");
    auto path = std::filesystem::temp_directory_path() / "kys-script-aim-test.json";
    auto save = GameFixtureAccess::capture(runtime);

    check(GameFixtureAccess::restore(owned, save).accepted && owned.submitAndDrain(AnswerScriptAim{aim.id, 11, 10}).accepted &&
            state.x50[90] == 1 && state.x50[28927] == 1 && state.battleAimX == 11 && state.battleField[4][11][10] > 0,
        "An in-memory aim reply must retain the selected actor, script flag, coordinates and effect mask");
    const auto second = *std::get_if<ScriptAimDecision>(&state.scriptContinuation.decision);
    check(second.id != aim.id && !owned.beginAction(AnswerScriptAim{aim.id, 11, 10}).accepted,
        "An aim reply from an earlier instruction must not answer a later aim request");
    check(owned.submitAndDrain(AnswerScriptAim{second.id, -1, -1, true}).accepted && state.x50[28927] == 0 &&
            state.x50[91] == 0 && state.battleAimX == 10 && state.battleAimY == 10 && state.scriptContinuation.frames.empty(),
        "Canceling aim must return at the initial cell, write its occupant and clear the script acceptance flag");
}

void returnedExtendedScriptInputs(FixtureRuntime&)
{
    Game owned;
    auto& runtime = GameFixtureAccess::runtime(owned); runtime.random.seed(1);
    const std::vector<int16_t> words{
        50, 35, 4, 0, 0, 0, 0, 0,
        50, 51, 5, 0, 0, 0, 0, 0,
        50, 50, 0, 0, 0, 0, 9, 0,
        50, 39, 0, 2, 90, 6, 0, 0,
        50, 36, 0, 120, 0, 0, 0, 0, 7};
    GameFixtureAccess::content(runtime).scriptOffsets = {static_cast<int>(words.size() * 2)};
    GameFixtureAccess::content(runtime).scriptBytes.resize(words.size() * 2);
    std::memcpy(GameFixtureAccess::content(runtime).scriptBytes.data(), words.data(), words.size() * 2);
    std::memcpy(GameFixtureAccess::state(runtime).roles[0].Name, "Hero", 5);
    GameFixtureAccess::state(runtime).x50[90] = 100; GameFixtureAccess::state(runtime).x50[91] = 105;
    std::memcpy(&GameFixtureAccess::state(runtime).x50[100], "One", 4);
    std::memcpy(&GameFixtureAccess::state(runtime).x50[105], "Two", 4);
    std::memcpy(&GameFixtureAccess::state(runtime).x50[120], "A*B", 4);
    check(owned.submitAndDrain(InvokeScriptAction{0}).accepted && std::get_if<ScriptChoiceDecision>(&owned.state().scripts.scriptContinuation.decision)->options.size() == 8,
        "Script key reads must return a typed key choice without waiting for SDL");
    auto decision = std::get_if<ScriptChoiceDecision>(&owned.state().scripts.scriptContinuation.decision)->id;
    check(owned.submitAndDrain(AnswerScriptChoice{decision, 2}).accepted && owned.state().scripts.x50[4] == 154 && owned.legalActions().answerNumber,
        "An arrow key reply must write its Pascal key value and return at number input");
    auto number = std::get_if<ScriptNumberDecision>(&owned.state().scripts.scriptContinuation.decision)->id;
    check(!owned.beginAction(AnswerScriptNumber{number, -1}).accepted && owned.state().scripts.x50[5] == 0,
        "Number replies must validate before writing script variables");
    auto numberSave = GameFixtureAccess::capture(runtime);
    check(GameFixtureAccess::restore(owned, numberSave).accepted && owned.submitAndDrain(AnswerScriptNumber{number, 123}).accepted &&
            owned.state().scripts.x50[5] == 123 && owned.legalActions().answerText,
        "A restored numeric decision must resume exactly at the following instruction");
    auto text = std::get_if<ScriptTextDecision>(&owned.state().scripts.scriptContinuation.decision)->id;
    check(owned.submitAndDrain(AnswerScriptText{text, "ignored", true}).accepted &&
            std::string(owned.state().campaign.roles[0].Name) == "Hero",
        "Canceling a script rename must retain the original packed name record");
    auto menu = *std::get_if<ScriptChoiceDecision>(&owned.state().scripts.scriptContinuation.decision);
    check(menu.options == std::vector<std::string>{"One", "Two"} &&
            !owned.beginAction(AnswerScriptChoice{menu.id, 2}).accepted && owned.state().scripts.x50[6] == 0,
        "Script menus must expose their actual x50 strings and reject an invalid option");
    auto menuSave = GameFixtureAccess::capture(runtime);
    check(GameFixtureAccess::restore(owned, menuSave).accepted && owned.submitAndDrain(AnswerScriptChoice{menu.id, 1}).accepted && owned.state().scripts.x50[6] == 2,
        "A restored menu reply must preserve one-based script option storage");
    const auto& yesNo = *std::get_if<ScriptChoiceDecision>(&owned.state().scripts.scriptContinuation.decision);
    check(reinterpret_cast<const char*>(&owned.state().scripts.x50[120])[1] == 0,
        "The script-visible NUL written by string drawing must remain a backend mutation");
    check(owned.submitAndDrain(AnswerScriptChoice{yesNo.id, 0}).accepted && owned.state().scripts.x50[0x7000] == 1 &&
            owned.state().scripts.scriptContinuation.frames.empty(),
        "The yes/no flag and script return must continue through the same interpreter");
}

void returnedCharacterCreation(FixtureRuntime&)
{
    Game owned;
    auto& runtime = GameFixtureAccess::runtime(owned); runtime.random.seed(1);
    TemporaryIni ini;
    ini.load(runtime, "[system]\nMODVersion=12\n[rules]\ngrowth_mode=average\n");
    struct TemporaryContent
    {
        std::filesystem::path path = std::filesystem::temp_directory_path() /
            ("kys-character-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        ~TemporaryContent() { std::filesystem::remove_all(path); }
    } content;
    std::filesystem::create_directories(content.path / "save");
    GameFixtureAccess::content(runtime).appPath = content.path.generic_string() + "/";
    GameFixtureAccess::content(runtime).appPathCommon = GameFixtureAccess::content(runtime).appPath;
    GameFixtureAccess::content(runtime).maxItemAmount = 1;
    GameFixtureAccess::content(runtime).beginScene = GameFixtureAccess::content(runtime).beginEvent = 0;
    GameFixtureAccess::content(runtime).beginSx = GameFixtureAccess::content(runtime).beginSy = 10;
    GameFixtureAccess::state(runtime).inventory.resize(1);
    GameFixtureAccess::state(runtime).roles[0] = role();
    std::memcpy(GameFixtureAccess::state(runtime).roles[0].Name, "Hero", 5);
    std::array<int, 6> offsets{40};
    for (int i = 0; i < 5; ++i) offsets[i + 1] = offsets[i] + RecordStrides[i];
    {
        std::ofstream output(content.path / "save/ranger.idx", std::ios::binary);
        output.write(reinterpret_cast<const char*>(offsets.data()), sizeof(offsets));
    }
    GameFixtureAccess::state(runtime).roleCount = GameFixtureAccess::state(runtime).itemCount = GameFixtureAccess::state(runtime).sceneAmount = GameFixtureAccess::state(runtime).magicCount = 1;
    writePackedCampaign(runtime, content.path / "save", 0);
    const std::array<int16_t, 4> opening{11, 0, 0, 7};
    GameFixtureAccess::content(runtime).scriptOffsets = {sizeof(opening)};
    GameFixtureAccess::content(runtime).scriptBytes.resize(sizeof(opening));
    std::memcpy(GameFixtureAccess::content(runtime).scriptBytes.data(), opening.data(), sizeof(opening));
    check(owned.beginAction(BeginNewGameAction{42}).accepted && owned.legalActions().answerName,
        "Beginning a game must return at a name decision without a frontend callback");
    const auto nameDecision = owned.state().control.characterCreation->decision;
    check(!owned.beginAction(AnswerCharacterName{nameDecision + 1, "Test"}).accepted && owned.state().random == 42,
        "Stale name replies must preserve the campaign seed");
    check(owned.submitAndDrain(AnswerCharacterName{nameDecision, "Test"}).accepted && owned.legalActions().answerStats,
        "Submitting a name must roll through shared automatic advancement and return at confirmation");
    const auto firstDecision = owned.state().control.characterCreation->decision;
    check(owned.submitAndDrain(AnswerStartingStats{firstDecision, false}).accepted,
        "A displayed reroll must be accepted through the same backend action path");
    check(owned.state().random == 3630673804u,
        "Seeded backend creation must match the native Dragon name/reroll scenario");
    auto statsSave = GameFixtureAccess::capture(runtime);
    const auto statsDecision = owned.state().control.characterCreation->decision;
    check(!owned.beginAction(AnswerStartingStats{firstDecision, true}).accepted &&
            owned.state().control.characterCreation->decision == statsDecision,
        "A previous roll's confirmation must not accept the current stats");
    check(owned.submitAndDrain(AnswerStartingStats{statsDecision, true}).accepted &&
            owned.state().control.characterCreation->stage == CharacterCreationStage::Opening && owned.legalActions().answerChoice,
        "Accepting stats must return at the opening script's decision with creation continuation retained");
    auto scriptDecision = std::get_if<ScriptChoiceDecision>(&owned.state().scripts.scriptContinuation.decision)->id;
    check(owned.submitAndDrain(AnswerScriptChoice{scriptDecision, 0}).accepted && owned.state().control.campaignStarted &&
            !owned.state().control.characterCreation && !owned.state().exploration.sceneEntry && owned.state().control.currentEvent == -1,
        "Finishing the opening choice must complete scene entry and character creation exactly once");
    check(GameFixtureAccess::restore(owned, statsSave).accepted && owned.legalActions().answerStats && !owned.state().control.campaignStarted,
        "Restoring stats confirmation must restore its owned stage and choices");
    check(owned.submitAndDrain(AnswerStartingStats{statsDecision, true}).accepted &&
            owned.state().random == 3630673804u && std::get_if<ScriptChoiceDecision>(&owned.state().scripts.scriptContinuation.decision),
        "Restoring and accepting character stats must reproduce the opening continuation without another random roll");
}

void returnedScriptContinuation(FixtureRuntime&)
{
    Game owned;
    auto& runtime = GameFixtureAccess::runtime(owned); runtime.random.seed(1);
    const std::vector<int16_t> parent{
        50, 0, 0, 7, 0, 0, 0, 0,
        50, 43, 0, 1, 11, 22, 33, 44,
        50, 0, 3, 99, 0, 0, 0, 0, 7};
    const std::vector<int16_t> child{
        50, 32, 0, 0, 3, 0, 0, 0,
        11, 0, 1,
        65,
        50, 0, 4, 123, 0, 0, 0, 0, 7};
    GameFixtureAccess::content(runtime).scriptOffsets = {static_cast<int>(parent.size() * 2), static_cast<int>((parent.size() + child.size()) * 2)};
    GameFixtureAccess::content(runtime).scriptBytes.resize(GameFixtureAccess::content(runtime).scriptOffsets.back());
    std::memcpy(GameFixtureAccess::content(runtime).scriptBytes.data(), parent.data(), parent.size() * 2);
    std::memcpy(GameFixtureAccess::content(runtime).scriptBytes.data() + parent.size() * 2, child.data(), child.size() * 2);
    check(owned.beginAction(InvokeScriptAction{0}).accepted, "A native action must start the owned interpreter");
    auto first = owned.advanceAutomatic({1});
    check(first.work == 1 && first.state == WorkState::Automatic && owned.state().scripts.x50[0] == 7,
        "Work budgets must return after the requested instruction count");
    auto waiting = owned.advanceAutomatic({8});
    const auto& continuation = owned.state().scripts.scriptContinuation;
    check(waiting.state == WorkState::NeedsInput && continuation.frames.size() == 2 && continuation.frames.back().pc == 8,
        "A nested choice must return with both script frames owned by the game");
    check(continuation.frames.back().words[11] == 7 && GameFixtureAccess::content(runtime).scriptBytes[parent.size() * 2 + 22] == 65,
        "Opcode 50 must retain modified frame words without modifying baseline content");
    check(owned.state().scripts.x50[0x7100] == 11 && owned.state().scripts.x50[0x7103] == 44,
        "Nested dispatch must preserve x50 argument writes");
    const auto decision = *std::get_if<ScriptChoiceDecision>(&continuation.decision);
    const auto pc = continuation.frames.back().pc;
    const auto rng = owned.state().random;
    check(owned.legalActions().answerChoice && !owned.legalActions().invokeScript,
        "Legal actions must describe the returned decision boundary");
    check(!owned.beginAction(AnswerScriptChoice{decision.id, 99}).accepted &&
            !owned.beginAction(AnswerScriptChoice{decision.id + 1, 1}).accepted,
        "Invalid and stale replies must be ordinary rejections");
    check(continuation.frames.back().pc == pc && std::get_if<ScriptChoiceDecision>(&continuation.decision)->id == decision.id && owned.state().random == rng,
        "Rejected replies and legal-action queries must preserve continuation and RNG");
    // Persist the actual returned boundary, including the modified word buffer,
    // rule configuration and both random streams' campaign metadata.
    GameFixtureAccess::state(runtime).ruleConfig.growthMode = GrowthMode::Average;
    GameFixtureAccess::state(runtime).roles[0].Data[90] = 231;

    auto save = GameFixtureAccess::capture(runtime);
    auto loaded = std::move(save);

    GameFixtureAccess::state(runtime).ruleConfig.growthMode = GrowthMode::Maximum;
    GameFixtureAccess::state(runtime).roles[0].Data[90] = 0;
    check(GameFixtureAccess::restore(owned, loaded).accepted, "A saved pending nested choice must restore through the public game contract");
    check(owned.state().scripts.scriptContinuation.frames.back().words[11] == 7 &&
            owned.state().campaign.ruleConfig.growthMode == GrowthMode::Average && owned.state().campaign.roles[0].Data[90] == 231 &&
            owned.state().random == rng,
        "In-memory operation replay must preserve modified scripts, metadata, rules and RNG");

    check(owned.submitAndDrain(AnswerScriptChoice{decision.id, 1}).accepted,
        "The displayed choice must validate and resume through shared advancement");
    check(owned.state().scripts.scriptContinuation.frames.empty() && owned.state().scripts.x50[3] == 99 && owned.state().scripts.x50[4] == 0,
        "Modified child return must resume the parent's next instruction exactly once");
}

void ownedGameIsolation(FixtureRuntime&)
{
    Game first, second;
    auto& left = GameFixtureAccess::runtime(first); left.random.seed(1);
    auto& right = GameFixtureAccess::runtime(second); right.random.seed(1);
    TemporaryIni ini;
    ini.load(left, "[system]\nMODVersion=12\n[rules]\ngrowth_mode=average\n");
    ini.load(right, "[system]\nMODVersion=0\n");
    GameFixtureAccess::state(left).roles[0] = role();
    GameFixtureAccess::state(right).roles[0] = role();
    GameFixtureAccess::state(left).roles[0].Exp = GameFixtureAccess::state(right).roles[0].Exp = 50;
    GameFixtureAccess::content(right).levelUpList[0] = 50;
    GameFixtureAccess::content(right).maxLevel = 30;
    std::fill(std::begin(GameFixtureAccess::content(right).maxProList), std::end(GameFixtureAccess::content(right).maxProList), 999);
    left.random.seed(123);
    right.random.seed(456);
    check(advanceRoleLevels(left, GameFixtureAccess::state(left).roles[0]) == 1, "First owned game must use its own progression");
    check(first.state().campaign.roles[0].Level == 2 && second.state().campaign.roles[0].Level == 1 && second.state().random == 456,
        "Advancing one game must leave the other game's state and RNG alone");
    check(describeGameRules(left).profile == "dragon_dos12" && describeGameRules(right).profile == "remake",
        "Interleaved game queries must retain each game's mod and rule configuration");
    advanceRoleLevels(right, GameFixtureAccess::state(right).roles[0]);
    check(first.state().random == 123 && second.state().random != 456,
        "Gameplay random draws must consume only their owner's stream");

    GameFixtureAccess::state(left).sceneAmount = 2;
    GameFixtureAccess::state(left).currentScene = 0;
    GameFixtureAccess::state(left).sceneTiles[1][3][10][10] = -1;
    GameFixtureAccess::state(left).roleCount = 1;
    GameFixtureAccess::state(left).itemCount = 100;
    GameFixtureAccess::state(left).teamList[0] = 0;
    std::fill(std::begin(GameFixtureAccess::state(left).teamList) + 1, std::end(GameFixtureAccess::state(left).teamList), -1);
    GameFixtureAccess::state(left).roles[0].Sexual = 0;
    GameFixtureAccess::state(left).roles[0].PracticeBook = -1;
    GameFixtureAccess::state(left).items[78] = {};
    GameFixtureAccess::state(left).items[78].OnlyPracRole = -1;
    GameFixtureAccess::state(left).items[78].NeedMPType = 2;
    GameFixtureAccess::state(left).items[78].ItemType = 2;
    GameFixtureAccess::state(left).inventory = {{78, 1}};
    const auto rng = first.state().random;
    check(left.campaign.canEquip(0, 78), "Training eligibility must be available before the separate confirmation");
    auto scene = inspectScene(left, 1, false, 10, 10);
    auto item = searchRecords(left, {RecordKind::Item, "", 78, 0, 1});
    check(first.state().campaign.roles[0].Sexual == 0 && first.state().exploration.currentScene == 0 && first.state().random == rng,
        "Inspecting choices must not confirm an item effect, switch scenes, or consume RNG");
}

void dosDamage(FixtureRuntime& game)
{
    auto a = role(), d = role();
    a.Attack = 100;
    a.PhyPower = 90;
    TMagic magic{ };
    magic.Attack[0] = 300;
    d.Defence = 99;
    check(dos::hpDamage(a, d, magic, 1, { }, zero) == 8, "Preserve original damage just before the fallback");
    d.Defence = 100;
    check(dos::hpDamage(a, d, magic, 1, { }, zero) == 36, "Preserve the requested DOS fallback discontinuity");
}
}    //namespace

} // namespace kysppc

int main(int argc, char** argv)
{
    using namespace kysppc;
    configureNativeFailureReporting();
    std::cout << std::unitbuf;
    Game ownedGame;
    auto& game = GameFixtureAccess::runtime(ownedGame); game.random.seed(1);
    try
    {
        check(argc == 2, "Pass a dragon_dos12 INI path");
        loadGameRules(GameFixtureAccess::content(game), argv[1]); GameFixtureAccess::state(game).ruleConfig = game.content.initialRuleConfig;
        for (auto [name, test] : { std::pair{ "dialogue input lifetime", dialogueInputLifetime }, std::pair{ "GUI resource ownership", guiResourceOwnership }, std::pair{ "returned compound scripts", returnedCompoundScripts }, std::pair{ "returned script battle", returnedScriptBattle }, std::pair{ "returned scripted attack", returnedScriptedAttack }, std::pair{ "returned battle control", returnedBattleControl }, std::pair{ "gameplay operations", gameplayOperations }, std::pair{ "complete item and party commands", completeItemPartyCommands }, std::pair{ "owned exploration", ownedExploration }, std::pair{ "scene exit music", sceneExitMusic }, std::pair{ "binary file reads", binaryFileReads }, std::pair{ "content and campaign initialization", contentAndCampaignInitialization }, std::pair{ "captured battle map", capturedBattleMap }, std::pair{ "named effects and script memory", namedEffectsAndScriptMemory }, std::pair{ "captured script presentation", capturedScriptPresentation }, std::pair{ "owned frontend commands", ownedFrontendCommands }, std::pair{ "pending decision query", pendingDecisionQuery }, std::pair{ "returned script aim", returnedScriptAim }, std::pair{ "returned extended script inputs", returnedExtendedScriptInputs }, std::pair{ "returned character creation", returnedCharacterCreation }, std::pair{ "returned nested script continuation", returnedScriptContinuation }, std::pair{ "owned game isolation and pure queries", ownedGameIsolation }, std::pair{ "mod configuration", modConfiguration }, { "mod compatibility", modCompatibility },
                 { "special starting stats", specialStartingStats }, { "DOS starting stats", startingStats }, { "original DOS batch growth", originalGrowth },
                 { "per-level growth", levelGrowth }, { "average and attainable maximum", averageAndMaximum },
                 { "fixed growth reload/order independence", fixedGrowth }, { "growth metadata storage", growthStorage },
                 { "complete packed persistence", saveRoundTrip }, { "growth INI options", configOptions },
                 { "non-Dragon growth isolation", nonDragonIsolation }, { "script campaign operations", scriptCampaignOperations },
                 { "preserved DOS drain benefits", dosDrainBenefits }, { "per-cast MP costs", magicCosts },
                 { "resource bounds and zero-tier absorption", resourceBounds }, { "script mutation bounds", scriptMutationBounds }, { "shared gameplay commands", sharedCommands },
                 { "hidden weapon poison", hiddenPoison }, { "knockout experience", knockoutExperience },
                 { "nonlethal round damage", roundDamage }, { "preserved DOS damage", dosDamage } })
        {
            test(game);
            std::cout << "PASS " << name << '\n';
        }
    }
    catch (const std::exception& e)
    {
        std::cerr << "FAIL " << e.what() << '\n';
        return 1;
    }
}
