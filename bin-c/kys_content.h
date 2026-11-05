#pragma once

#include "kys_records.h"
#include "rules/rules_internal.h"
#include <string>
#include <vector>

namespace kysppc
{

// Baseline maps, script bytecode and resolved content configuration.
// Scripts mutate the campaign copies in GameState.
struct GameContent
{
    uint64_t identity = 0;
    std::string appPath, appPathCommon{};
    int modVersion = 0;
    int itemBeginPic = 3501;
    int beginEvent = 691;
    int beginScene = 70;
    int beginSx = 20;
    int beginSy = 19;
    int softstarBeginTalk = 2547;
    int softstarNumTalk = 18;
    int maxPhysicalPower = 100;
    int moneyId = 174;
    int compassId = 182;
    int beginLeaveEvent = 950;
    int beginBattleRolePic = 2553;
    int maxLevel = 30;
    int maxWeaponMatch = 7;
    int minKnowledge = 80;
    int maxItemAmount = 200;
    int initialMaxAddPro = 0, initialSemiRealTime = 0;
    double initialExpRate = 1.0;
    rules::Configuration initialRuleConfig;
    int maxHp = 999;
    int maxMp = 999;
    int maxProList[16] = { };
    int lifeHurt = 10;
    int poisonHurt = 10;
    int medLife = 4;
    int novelBook = 144;
    int maxHeadNum = 189;
    int beginWalkPic = 2501;
    int16_t earth[480][480]{};
    int16_t surface[480][480]{};
    int16_t building[480][480]{};
    int16_t buildX[480][480]{};
    int16_t buildY[480][480]{};
    int16_t leaveList[100] = { };
    int16_t effectList[200] = { };
    int16_t levelUpList[100] = { };
    int16_t matchList[100][3] = { };
    std::vector<uint8_t> scriptBytes, talkBytes;
    std::vector<int> scriptOffsets, talkOffsets;
    std::vector<TWarData> battles;
    std::vector<int> battleFieldOffsets;
    std::vector<int16_t> battleFields;
};

} // namespace kysppc
