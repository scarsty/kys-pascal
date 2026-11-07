#pragma once
#include "kys_campaign_data.h"
#include "kys_script.h"
#include "kys_exploration.h"
#include <cstring>
#include <type_traits>

namespace kysppc
{
// Transitional non-campaign storage; subsequent owner cutovers remove it.
struct GameLiveState
{
    const decltype(GameState::inShip)& inShip;
    const decltype(GameState::savedSceneIndex)& savedSceneIndex;
    const decltype(GameState::worldX)& worldX;
    const decltype(GameState::worldY)& worldY;
    const decltype(GameState::sceneX)& sceneX;
    const decltype(GameState::sceneY)& sceneY;
    const decltype(GameState::worldFacing)& worldFacing;
    const decltype(GameState::shipX)& shipX;
    const decltype(GameState::shipY)& shipY;
    const decltype(GameState::shipX1)& shipX1;
    const decltype(GameState::shipY1)& shipY1;
    const decltype(GameState::shipFace)& shipFace;
    int16_t battleField[8][64][64]{};
    TWarData battleRecord{};
    const decltype(GameState::exitSceneMusicNum)& exitSceneMusicNum;
    const decltype(GameState::x50)& x50;
    const decltype(GameState::sceneRolePic)& sceneRolePic;
    const decltype(GameState::needRefreshScene)& needRefreshScene;
    const decltype(GameState::cameraX)& cameraX;
    const decltype(GameState::cameraY)& cameraY;
    const decltype(GameState::sceneFacing)& sceneFacing;
    const decltype(GameState::sceneStep)& sceneStep;
    const decltype(GameState::currentScene)& currentScene;
    int currentEvent = -1;
    int currentItem = -1;
    int currentBattle = 0;
    int location = 0;
    TBattleRole battleRoles[200] = { };
    int battleRoleCount = 0;
    int battleCursorX = 0;
    int battleCursorY = 0;
    int battleAimX = 0;
    int battleAimY = 0;
    int battleResult = 0;
    int battleRound = 0;
    uint32_t gameRandomState = 1;
    const decltype(GameState::sceneJumpGuardX)& sceneJumpGuardX;
    const decltype(GameState::sceneJumpGuardY)& sceneJumpGuardY;
    const ScriptContinuation& scriptContinuation;
    std::optional<CharacterCreationContinuation> characterCreation;
    const decltype(GameState::sceneEntry)& sceneEntry;
    bool campaignStarted = false;
    std::optional<BattleControlContinuation> battleControl;
    std::optional<BattleOperationContinuation> battleOperation;
    std::optional<BattleAttackContinuation> battleAttack;
    uint64_t nextBattleDecision = 1;
#define KYS_CAMPAIGN_FIELD(name) const decltype(GameState::name)& name;
#define KYS_TRANSIENT_FIELD(name)
#include "kys_state_fields.inc"
#undef KYS_CAMPAIGN_FIELD
#undef KYS_TRANSIENT_FIELD
    explicit GameLiveState(const CampaignData& records, const ScriptData& scripts, const ExplorationData& exploration) :
        inShip(exploration.inShip), savedSceneIndex(exploration.savedSceneIndex), worldX(exploration.worldX), worldY(exploration.worldY), sceneX(exploration.sceneX), sceneY(exploration.sceneY), worldFacing(exploration.worldFacing), shipX(exploration.shipX), shipY(exploration.shipY), shipX1(exploration.shipX1), shipY1(exploration.shipY1), shipFace(exploration.shipFace), exitSceneMusicNum(exploration.exitSceneMusicNum), sceneRolePic(exploration.sceneRolePic), needRefreshScene(exploration.needRefreshScene), cameraX(exploration.cameraX), cameraY(exploration.cameraY), sceneFacing(exploration.sceneFacing), sceneStep(exploration.sceneStep), currentScene(exploration.currentScene), sceneJumpGuardX(exploration.sceneJumpGuardX), sceneJumpGuardY(exploration.sceneJumpGuardY), sceneEntry(exploration.sceneEntry),
        x50(scripts.x50), scriptContinuation(scripts.scriptContinuation),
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
        semiRealTime(records.semiRealTime),
        maxAddPro(records.maxAddPro),
        expRate(records.expRate),
        ruleRuntime(records.ruleRuntime),
        ruleConfig(records.ruleConfig) {}
};

// Copy only at an explicit snapshot boundary. Arrays retain their packed bytes.
template<class T> void copySnapshotField(T& destination, const T& source)
{
    if constexpr (std::is_array_v<T>)
    {
        static_assert(std::is_trivially_copyable_v<T>);
        std::memcpy(destination, source, sizeof(destination));
    }
    else destination = source;
}
} // namespace kysppc
