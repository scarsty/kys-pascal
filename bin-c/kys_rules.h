#pragma once

#include "kys_records.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace kysppc
{
struct GameStateView;
struct GameView;
class BattleSystem;
struct RuleExecution;
struct GameContent;

// The active mod owns these interfaces and its mechanics, costs and experience.
// Frontends consume the resolved behavior.
enum class BattleSkill
{
    Poison,
    Medicine,
    Detox
};

struct MagicRuleInfo
{
    int effectiveLevel, mpCost;
    int staminaPerAction = 0, staminaPerStrike = 3;
    bool reportsEffectiveLevel = false, usesCachedTier = false;
};

struct CombatDefaults
{
    std::optional<int> stamina;
    int minKnowledge, lifeHurt, poisonHurt;
};

class CombatRules
{
public:
    virtual ~CombatRules() = default;
    virtual const char* name() const = 0;
    virtual CombatDefaults defaults(const GameContent& content) const = 0;
    virtual int strikeCount(const TRole&) const = 0;
    virtual int beginStrike(RuleExecution inputs, TRole&, int slot, int selectedLevel) const = 0;
    virtual void finishStrike(RuleExecution inputs, TRole&, int slot) const = 0;
    virtual void finishAttack(TRole&) const = 0;
    virtual void resolveMagic(BattleSystem& battle, int actor, int magic, int trainedLevel) const = 0;
    virtual int hpDamage(BattleSystem& battle, int attacker, int defender, int magic, int trainedLevel) const = 0;
    virtual void roundEnd(BattleSystem& battle, int actor) const = 0;
    virtual void paySkillCost(RuleExecution inputs, TRole&, BattleSkill) const = 0;
    virtual void awardSkillExperience(BattleSystem& battle, int actor, int target, int amount) const = 0;
    virtual int poison(RuleExecution inputs, TRole& actor, TRole& target) const = 0;
    virtual int heal(RuleExecution inputs, TRole& actor, TRole& target) const = 0;
    virtual int detox(RuleExecution inputs, TRole& actor, TRole& target) const = 0;
    virtual int hiddenWeapon(BattleSystem& battle, int actor, int target, const TItem&) const = 0;
    virtual void rest(BattleSystem& battle, int actor) const = 0;
    virtual MagicRuleInfo inspectMagic(const TRole*, const TMagic&, int trainedLevel) const = 0;
};

const CombatRules& battleRules(const GameView& inputs);

struct LevelGrowth
{
    int hp = 3, mp = 4, attack = 1, speed = 1, defence = 1;
};

enum class GrowthMode { Original, FixedRandom, Average, Maximum };
enum class GrowthMaxPriority { Stats, Mp };

bool hasConfigurableGrowth(const GameView& inputs);
GrowthMode getGrowthMode(const GameView& inputs);
GrowthMaxPriority getGrowthMaxPriority(const GameView& inputs);
const char* growthModeName(GrowthMode mode);
const char* growthMaxPriorityName(GrowthMaxPriority priority);

struct GameRuleDescription
{
    std::string profile, progression, combat;
    bool cumulativeExperience = false, batchGrowth = false;
    std::vector<uint16_t> xpThresholds;
    std::optional<LevelGrowth> growth;
    std::optional<std::string> growthMode, growthMaxPriority;
    std::optional<std::string> levelStatCaps;
};

GameRuleDescription describeGameRules(const GameView& inputs);
void loadGameRules(GameContent& content, const std::string& iniPath);
int nextLevelExperience(const GameView& inputs, const TRole& role);    // -1 at cap
int advanceRoleLevels(RuleExecution inputs, TRole& role);            // one settlement; zero when no level is due

using RulesRandom = std::function<int(int)>;
int rulesRandomDraw(RuleExecution inputs, int bound);

} // namespace kysppc
