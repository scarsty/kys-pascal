#pragma once

#include "kys_records.h"
#include <string>
#include <vector>

// Baseline maps, script bytecode and resolved content configuration.
// Scripts mutate the campaign copies in GameState.
struct GameContent
{
    uint64_t identity = 0;
    std::string AppPath, AppPathCommon{};
    int MODVersion = 0;
    int ITEM_BEGIN_PIC = 3501;
    int BEGIN_EVENT = 691;
    int BEGIN_SCENE = 70;
    int BEGIN_Sx = 20;
    int BEGIN_Sy = 19;
    int SOFTSTAR_BEGIN_TALK = 2547;
    int SOFTSTAR_NUM_TALK = 18;
    int MAX_PHYSICAL_POWER = 100;
    int MONEY_ID = 174;
    int COMPASS_ID = 182;
    int BEGIN_LEAVE_EVENT = 950;
    int BEGIN_BATTLE_ROLE_PIC = 2553;
    int MAX_LEVEL = 30;
    int MAX_WEAPON_MATCH = 7;
    int MIN_KNOWLEDGE = 80;
    int MAX_ITEM_AMOUNT = 200;
    int MAX_HP = 999;
    int MAX_MP = 999;
    int MaxProList[16] = { };
    int LIFE_HURT = 10;
    int POISON_HURT = 10;
    int MED_LIFE = 4;
    int MAX_ADD_PRO = 0;
    int NOVEL_BOOK = 144;
    int MAX_HEAD_NUM = 189;
    int BEGIN_WALKPIC = 2501;
    int16_t Earth[480][480]{};
    int16_t Surface[480][480]{};
    int16_t Building[480][480]{};
    int16_t BuildX[480][480]{};
    int16_t BuildY[480][480]{};
    int16_t Entrance[480][480]{};
    int16_t LeaveList[100] = { };
    int16_t EffectList[200] = { };
    int16_t LevelUpList[100] = { };
    int16_t MatchList[100][3] = { };
    std::vector<uint8_t> KDef, TDef;
    std::vector<int> KIdx, TIdx;
    std::vector<TWarData> battles;
    std::vector<int> battleFieldOffsets;
    std::vector<int16_t> battleFields;
};
