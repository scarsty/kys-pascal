#pragma once

#include "kys_records.h"
#include "kys_continuation.h"
#include "rules/rules_internal.h"

namespace kysppc
{

// Flat schema-7 snapshot and native-import representation. Live records belong
// to their owners; capture/restore are explicit boundaries, never query helpers.
struct GameState
{
    int16_t inShip = 0, savedSceneIndex = 0;
    int16_t worldX = 0, worldY = 0, sceneX = 0, sceneY = 0, worldFacing = 0;
    int16_t shipX = 0, shipY = 0, shipX1 = 0, shipY1 = 0, shipFace = 0;
    int16_t teamList[6] = { };
    std::vector<TItemList> inventory{};
    TRole roles[2032]{};
    TItem items[725]{};
    TScene scenes[201]{};
    TMagic magics[999]{};
    TShop shops[11]{};
    int sceneAmount = 0;
    int roleCount = 2032, itemCount = 725, magicCount = 999;
    int16_t sceneTiles[401][6][64][64]{};
    int16_t sceneEvents[401][200][11]{};
    int16_t battleField[8][64][64]{};
    TWarData battleRecord{};
    int exitSceneMusicNum = 0;
    int16_t x50[0x8000]{};
    int sceneRolePic = 0;
    int needRefreshScene = 1;
    int semiRealTime = 0;
    int cameraX = 0, cameraY = 0, sceneFacing = 0, sceneStep = 0;
    int currentScene = 0, currentEvent = -1, currentItem = -1;
    int currentBattle = 0, location = 0;
    TBattleRole battleRoles[200] = { };
    int battleRoleCount = 0;
    int battleCursorX = 0, battleCursorY = 0, battleAimX = 0, battleAimY = 0;
    int battleResult = 0;
    int battleRound = 0;
    int maxAddPro = 0;
    uint32_t gameRandomState = 1;
    int sceneJumpGuardX = -1, sceneJumpGuardY = -1;
    double expRate = 1.0;
    ScriptContinuation scriptContinuation;
    std::optional<CharacterCreationContinuation> characterCreation;
    std::optional<SceneEntryContinuation> sceneEntry;
    bool campaignStarted = false;
    std::optional<BattleControlContinuation> battleControl;
    std::optional<BattleOperationContinuation> battleOperation;
    std::optional<BattleAttackContinuation> battleAttack;
    uint64_t nextBattleDecision = 1;
    RuleRuntimeState ruleRuntime;
    rules::Configuration ruleConfig;
};

} // namespace kysppc
