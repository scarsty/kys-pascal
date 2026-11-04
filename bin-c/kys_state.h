#pragma once

#include "kys_records.h"
#include "kys_continuation.h"
#include "rules/rules_internal.h"

// Authoritative mutable campaign data. Default construction starts empty;
// loading baseline records and capturing saves are explicit operations.
struct GameState
{
    int16_t InShip = 0, SavedSceneIndex = 0;
    int16_t Mx = 0, My = 0, Sx = 0, Sy = 0, MFace = 0;
    int16_t ShipX = 0, ShipY = 0, ShipX1 = 0, ShipY1 = 0, ShipFace = 0;
    int16_t TeamList[6] = { };
    std::vector<TItemList> RItemList{};
    TRole Rrole[2032]{};
    TItem Ritem[725]{};
    TScene Rscene[201]{};
    TMagic Rmagic[999]{};
    TShop RShop[11]{};
    int SceneAmount = 0;
    int RoleCount = 2032, ItemCount = 725, MagicCount = 999;
    int16_t SData[401][6][64][64]{};
    int16_t DData[401][200][11]{};
    int16_t BField[8][64][64]{};
    TWarData WarSta{};
    int ExitSceneMusicNum = 0;
    int16_t x50[0x8000]{};
    int SceneRolePic = 0;
    int NeedRefreshScene = 1;
    int SEMIREAL = 0;
    int Cx = 0, Cy = 0, SFace = 0, SStep = 0;
    int CurScene = 0, CurEvent = -1, CurItem = -1;
    int CurrentBattle = 0, Where = 0;
    TBattleRole Brole[200] = { };
    int BRoleAmount = 0;
    int Bx = 0, By = 0, Ax = 0, Ay = 0;
    int BattleResult = 0;
    int BattleRound = 0;
    int MainMapStep = 0, MainMapStill = 0, MainMapStillcount = 0;
    uint32_t GameRandomState = 1;
    int SceneJumpGuardX = -1, SceneJumpGuardY = -1;
    double EXP_RATE = 1.0;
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
