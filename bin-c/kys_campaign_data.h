#pragma once
#include "kys_records.h"
#include "rules/rules_internal.h"

namespace kysppc
{
struct CampaignData
{
    int16_t teamList[6] = { };
    std::vector<TItemList> inventory{};
    TRole roles[2032]{};
    TItem items[725]{};
    TScene scenes[201]{};
    TMagic magics[999]{};
    TShop shops[11]{};
    int sceneAmount = 0;
    int roleCount = 2032;
    int itemCount = 725;
    int magicCount = 999;
    int16_t sceneTiles[401][6][64][64]{};
    int16_t sceneEvents[401][200][11]{};
    int semiRealTime = 0;
    int maxAddPro = 0;
    double expRate = 1.0;
    rules::Configuration ruleConfig;
};
} // namespace kysppc
