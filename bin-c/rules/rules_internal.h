#pragma once

struct GameRuntime;

#include "kys_rules.h"

namespace rules
{
struct Configuration
{
    std::vector<uint16_t> xpThresholds;
    LevelGrowth growth;
    GrowthMode growthMode = GrowthMode::Original;
    GrowthMaxPriority growthMaxPriority = GrowthMaxPriority::Stats;
};



struct ProgressionDefaults
{
    int maxLevel, maxHp, maxMp;
    std::optional<int> stamina;
    std::vector<uint16_t> xpThresholds;
};

class ProgressionRules
{
public:
    virtual ~ProgressionRules() = default;
    virtual const char* name() const = 0;
    virtual ProgressionDefaults defaults(const GameRuntime& game) const = 0;
    virtual int nextExperience(const GameRuntime& game, const TRole&) const = 0;
    virtual int advance(GameRuntime& game, TRole&) const = 0;
    virtual void describe(const GameRuntime& game, GameRuleDescription&) const = 0;
};

const ProgressionRules& RemakeProgression();
const CombatRules& RemakeCombat();
const ProgressionRules& DragonDos12Progression();
const CombatRules& DragonDos12Combat();
}    //namespace rules
