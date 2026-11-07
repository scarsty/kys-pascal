#pragma once

#include <memory>
#include "kys_state.h"

namespace kysppc
{

struct GameControlData;
struct CampaignData;
struct ScriptData;
struct ExplorationData;
struct BattleData;
struct GameState;
struct GameStateView;
struct GameContent;
class Campaign;
struct BattleMapImage;

// References to live fields. Constructing a view never copies records or frames.
struct GameStateView
{
#define KYS_CAMPAIGN_FIELD(name) const decltype(GameState::name)& name;
#define KYS_TRANSIENT_FIELD(name) KYS_CAMPAIGN_FIELD(name)
#include "kys_state_fields.inc"
#undef KYS_CAMPAIGN_FIELD
#undef KYS_TRANSIENT_FIELD
    GameStateView(const GameControlData& control, const CampaignData& campaign,
        const ScriptData& scripts, const ExplorationData& exploration,
        const BattleData& battle, const uint32_t& random);
    template<class State> GameStateView(State& state) :
        inShip(state.inShip),
        savedSceneIndex(state.savedSceneIndex),
        worldX(state.worldX),
        worldY(state.worldY),
        sceneX(state.sceneX),
        sceneY(state.sceneY),
        worldFacing(state.worldFacing),
        shipX(state.shipX),
        shipY(state.shipY),
        shipX1(state.shipX1),
        shipY1(state.shipY1),
        shipFace(state.shipFace),
        teamList(state.teamList),
        inventory(state.inventory),
        roles(state.roles),
        items(state.items),
        scenes(state.scenes),
        magics(state.magics),
        shops(state.shops),
        sceneAmount(state.sceneAmount),
        roleCount(state.roleCount),
        itemCount(state.itemCount),
        magicCount(state.magicCount),
        sceneTiles(state.sceneTiles),
        sceneEvents(state.sceneEvents),
        battleField(state.battleField),
        battleRecord(state.battleRecord),
        exitSceneMusicNum(state.exitSceneMusicNum),
        x50(state.x50),
        sceneRolePic(state.sceneRolePic),
        needRefreshScene(state.needRefreshScene),
        semiRealTime(state.semiRealTime),
        cameraX(state.cameraX),
        cameraY(state.cameraY),
        sceneFacing(state.sceneFacing),
        sceneStep(state.sceneStep),
        currentScene(state.currentScene),
        currentEvent(state.currentEvent),
        currentItem(state.currentItem),
        currentBattle(state.currentBattle),
        location(state.location),
        battleRoles(state.battleRoles),
        battleRoleCount(state.battleRoleCount),
        battleCursorX(state.battleCursorX),
        battleCursorY(state.battleCursorY),
        battleAimX(state.battleAimX),
        battleAimY(state.battleAimY),
        battleResult(state.battleResult),
        battleRound(state.battleRound),
        maxAddPro(state.maxAddPro),
        gameRandomState(state.gameRandomState),
        sceneJumpGuardX(state.sceneJumpGuardX),
        sceneJumpGuardY(state.sceneJumpGuardY),
        expRate(state.expRate),
        scriptContinuation(state.scriptContinuation),
        characterCreation(state.characterCreation),
        sceneEntry(state.sceneEntry),
        campaignStarted(state.campaignStarted),
        battleControl(state.battleControl),
        battleOperation(state.battleOperation),
        battleAttack(state.battleAttack),
        nextBattleDecision(state.nextBattleDecision),
        ruleRuntime(state.ruleRuntime),
        ruleConfig(state.ruleConfig) {}
};
std::unique_ptr<GameState> captureState(const GameStateView& state);

// Rebuilt or cached from campaign state; excluded from content and saves.
struct CampaignDerivedData
{
    const short (&entrance)[480][480];
};

// A borrowed, read-only view of the live owner. Queries do not need mutation
// internals, adapter state or a serialized observation to inspect the game.
struct GameView
{
    GameStateView state;
    const Campaign& campaign;
    const GameContent& content;
    const CampaignDerivedData& derived;
    const bool& legacySaveLineage;
};

} // namespace kysppc
