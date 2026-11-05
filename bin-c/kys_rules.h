#pragma once

#include "kys_records.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace kysppc
{
struct GameState;
struct GameView;
struct GameRuntime;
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
    virtual int beginStrike(GameRuntime& game, TRole&, int slot, int selectedLevel) const = 0;
    virtual void finishStrike(GameRuntime& game, TRole&, int slot) const = 0;
    virtual void finishAttack(TRole&) const = 0;
    virtual void resolveMagic(GameRuntime& game, int actor, int magic, int trainedLevel) const = 0;
    virtual int hpDamage(GameRuntime& game, int attacker, int defender, int magic, int trainedLevel) const = 0;
    virtual void roundEnd(GameRuntime& game, int actor) const = 0;
    virtual void paySkillCost(GameRuntime& game, TRole&, BattleSkill) const = 0;
    virtual void awardSkillExperience(GameRuntime& game, int actor, int target, int amount) const = 0;
    virtual int poison(GameRuntime& game, TRole& actor, TRole& target) const = 0;
    virtual int heal(GameRuntime& game, TRole& actor, TRole& target) const = 0;
    virtual int detox(GameRuntime& game, TRole& actor, TRole& target) const = 0;
    virtual int hiddenWeapon(GameRuntime& game, int actor, int target, const TItem&) const = 0;
    virtual void rest(GameRuntime& game, int actor) const = 0;
    virtual MagicRuleInfo inspectMagic(const TRole*, const TMagic&, int trainedLevel) const = 0;
    virtual int minimumCheckpointVersion() const = 0;
};

const CombatRules& battleRules(const GameView& game);

struct LevelGrowth
{
    int hp = 3, mp = 4, attack = 1, speed = 1, defence = 1;
};

enum class GrowthMode { Original, FixedRandom, Average, Maximum };
enum class GrowthMaxPriority { Stats, Mp };

bool hasConfigurableGrowth(const GameView& game);
GrowthMode getGrowthMode(const GameView& game);
GrowthMaxPriority getGrowthMaxPriority(const GameView& game);
void setGrowthMode(GameState& state, GrowthMode mode);
void setGrowthMaxPriority(GameState& state, GrowthMaxPriority priority);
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

// Reserved historical state. The MP-cost cache no longer affects gameplay;
// keep the binary layout and value range compatible with V4 checkpoints.
struct RuleRuntimeState
{
    int32_t magicCostTier = 0;
};

RuleRuntimeState captureRuleState(const GameState& state);
void restoreRuleState(GameState& state, RuleRuntimeState rules);
GameRuleDescription describeGameRules(const GameView& game);
void loadGameRules(GameContent& content, const std::string& iniPath);
int nextLevelExperience(const GameView& game, const TRole& role);    // -1 at cap
int advanceRoleLevels(GameRuntime& game, TRole& role);            // one settlement; zero when no level is due

using RulesRandom = std::function<int(int)>;
int rulesRandomDraw(GameRuntime& game, int bound);

} // namespace kysppc
