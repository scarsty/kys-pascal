#pragma once

struct GameView;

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
    virtual ProgressionDefaults defaults(const GameView& game) const = 0;
    virtual int nextExperience(const GameView& game, const TRole&) const = 0;
    virtual int advance(GameRuntime& game, TRole&) const = 0;
    virtual void describe(const GameView& game, GameRuleDescription&) const = 0;
};

const ProgressionRules& RemakeProgression();
const CombatRules& RemakeCombat();
const ProgressionRules& DragonDos12Progression();
const CombatRules& DragonDos12Combat();
}    //namespace rules
