#pragma once
#include "kys_campaign_data.h"
#include <cstring>
#include <type_traits>

namespace kysppc
{
// Transitional non-campaign storage; subsequent owner cutovers remove it.
struct GameLiveState
{
    int16_t inShip = 0;
    int16_t savedSceneIndex = 0;
    int16_t worldX = 0;
    int16_t worldY = 0;
    int16_t sceneX = 0;
    int16_t sceneY = 0;
    int16_t worldFacing = 0;
    int16_t shipX = 0;
    int16_t shipY = 0;
    int16_t shipX1 = 0;
    int16_t shipY1 = 0;
    int16_t shipFace = 0;
    int16_t battleField[8][64][64]{};
    TWarData battleRecord{};
    int exitSceneMusicNum = 0;
    int16_t x50[0x8000]{};
    int sceneRolePic = 0;
    int needRefreshScene = 1;
    int cameraX = 0;
    int cameraY = 0;
    int sceneFacing = 0;
    int sceneStep = 0;
    int currentScene = 0;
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
    int sceneJumpGuardX = -1;
    int sceneJumpGuardY = -1;
    ScriptContinuation scriptContinuation;
    std::optional<CharacterCreationContinuation> characterCreation;
    std::optional<SceneEntryContinuation> sceneEntry;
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
    explicit GameLiveState(const CampaignData& records) :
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
