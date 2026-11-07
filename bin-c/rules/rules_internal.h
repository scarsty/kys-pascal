#pragma once

#include "kys_rules.h"

namespace kysppc
{
struct GameView;
struct GameRuntime;
struct RuleExecution;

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
    virtual ProgressionDefaults defaults(const GameContent& content) const = 0;
    virtual int nextExperience(const GameView& game, const TRole&) const = 0;
    virtual int advance(RuleExecution game, TRole&) const = 0;
    virtual void describe(const GameView& game, GameRuleDescription&) const = 0;
};

const ProgressionRules& remakeProgression();
const CombatRules& remakeCombat();
const ProgressionRules& dragonDos12Progression();
const CombatRules& dragonDos12Combat();
}    //namespace rules

} // namespace kysppc
