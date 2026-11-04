#include "kys_runtime.h"
#include "kys_character.h"
#include "kys_rules.h"
#include "INIReader.h"
#include "mods/mod.h"
#include "rules/rules_internal.h"
#include <charconv>
#include <sstream>
#include <stdexcept>


namespace
{
int integer(INIReaderNormal& ini, const std::string& key, int fallback, int low, int high)
{
    auto text = ini.getString("rules", key, std::to_string(fallback));
    int value = 0;
    auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{ } || end != text.data() + text.size() || value < low || value > high)
    {
        throw std::runtime_error("Invalid [rules] " + key + " (expected " + std::to_string(low) + ".." + std::to_string(high) + ")");
    }
    return value;
}
}    //namespace

void LoadGameRules(GameRuntime& game, const std::string& iniPath)
{
    INIReaderNormal ini;
    ini.loadFile(iniPath);
    mods::LoadDefinition(game, iniPath);
    game.state.ruleConfig = { };
    game.state.ruleRuntime = { };
    if (HasConfigurableGrowth(game))
    {
        auto growth = ini.getString("rules", "growth_mode", "original");
        if (growth == "original") game.state.ruleConfig.growthMode = GrowthMode::Original;
        else if (growth == "fixed_random") game.state.ruleConfig.growthMode = GrowthMode::FixedRandom;
        else if (growth == "average") game.state.ruleConfig.growthMode = GrowthMode::Average;
        else if (growth == "maximum") game.state.ruleConfig.growthMode = GrowthMode::Maximum;
        else throw std::runtime_error("Invalid [rules] growth_mode (use original, fixed_random, average or maximum)");
        auto priority = ini.getString("rules", "growth_max_priority", "stats");
        if (priority == "stats") game.state.ruleConfig.growthMaxPriority = GrowthMaxPriority::Stats;
        else if (priority == "mp") game.state.ruleConfig.growthMaxPriority = GrowthMaxPriority::Mp;
        else throw std::runtime_error("Invalid [rules] growth_max_priority (use stats or mp)");
    }
    auto progression = mods::Active(game).progression().defaults(game);
    auto combat = BattleRules(game).defaults(game);
    game.content.MAX_LEVEL = integer(ini, "max_level", progression.maxLevel, 1, 100);
    game.content.MAX_HP = integer(ini, "max_hp", progression.maxHp, 1, 32767);
    game.content.MAX_MP = integer(ini, "max_mp", progression.maxMp, 1, 32767);
    game.content.MAX_PHYSICAL_POWER = integer(ini, "max_stamina", progression.stamina.value_or(combat.stamina.value_or(game.content.MAX_PHYSICAL_POWER)), 1, 32767);
    game.content.MIN_KNOWLEDGE = integer(ini, "min_knowledge", combat.minKnowledge, 0, 32767);
    game.content.LIFE_HURT = integer(ini, "life_hurt", combat.lifeHurt, 1, 32767);
    game.content.POISON_HURT = integer(ini, "poison_hurt", combat.poisonHurt, 0, 32767);
    game.state.ruleConfig.growth.hp = integer(ini, "hp_growth_factor", 3, 0, 100);
    game.state.ruleConfig.growth.mp = integer(ini, "mp_growth_factor", 4, 0, 100);
    game.state.ruleConfig.growth.attack = integer(ini, "attack_growth_factor", 1, 0, 100);
    game.state.ruleConfig.growth.speed = integer(ini, "speed_growth_factor", 1, 0, 100);
    game.state.ruleConfig.growth.defence = integer(ini, "defence_growth_factor", 1, 0, 100);
    if (!progression.xpThresholds.empty())
    {
        game.state.ruleConfig.xpThresholds = std::move(progression.xpThresholds);
        auto custom = ini.getString("rules", "xp_thresholds", "");
        if (!custom.empty())
        {
            game.state.ruleConfig.xpThresholds.clear();
            std::istringstream stream(custom);
            std::string token;
            if (custom.back() == ',')
            {
                throw std::runtime_error("Trailing comma in xp_thresholds");
            }
            while (std::getline(stream, token, ','))
            {
                auto first = token.find_first_not_of(" \t");
                auto last = token.find_last_not_of(" \t");
                if (first == std::string::npos)
                {
                    throw std::runtime_error("Empty XP threshold");
                }
                token = token.substr(first, last - first + 1);
                int value = 0;
                auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), value);
                if (error != std::errc{ } || end != token.data() + token.size() || value <= 0 || value > 65535 || (!game.state.ruleConfig.xpThresholds.empty() && value <= game.state.ruleConfig.xpThresholds.back()))
                {
                    throw std::runtime_error("xp_thresholds must contain strictly increasing integers in 1..65535");
                }
                game.state.ruleConfig.xpThresholds.push_back(static_cast<uint16_t>(value));
            }
        }
        if (game.state.ruleConfig.xpThresholds.size() < static_cast<size_t>(game.content.MAX_LEVEL - 1))
        {
            throw std::runtime_error("MAX_LEVEL exceeds the profile XP table; supply [rules] xp_thresholds for every next level");
        }
    }
    if (game.content.MAX_LEVEL < 1 || game.content.MAX_LEVEL > 100)
    {
        throw std::runtime_error("MAX_LEVEL must be 1..100");
    }
}

const CombatRules& BattleRules(const GameView& game) { return mods::Active(game).combat(); }

int NextLevelExperience(const GameView& game, const TRole& role)
{
    return role.Level < 1 || role.Level >= game.content.MAX_LEVEL ? -1 : mods::Active(game).progression().nextExperience(game, role);
}

int AdvanceRoleLevels(GameRuntime& game, TRole& role) { return mods::Active(game).progression().advance(game, role); }

bool HasConfigurableGrowth(const GameView& game) { return mods::Active(game).configurableGrowth(); }
GrowthMode GetGrowthMode(const GameView& game) { return game.state.ruleConfig.growthMode; }
GrowthMaxPriority GetGrowthMaxPriority(const GameView& game) { return game.state.ruleConfig.growthMaxPriority; }
void SetGrowthMode(GameRuntime& game, GrowthMode mode) { GrowthModeName(mode); game.state.ruleConfig.growthMode = mode; }
void SetGrowthMaxPriority(GameRuntime& game, GrowthMaxPriority priority) { GrowthMaxPriorityName(priority); game.state.ruleConfig.growthMaxPriority = priority; }

const char* GrowthModeName(GrowthMode mode)
{
    switch (mode)
    {
    case GrowthMode::Original: return "original";
    case GrowthMode::FixedRandom: return "fixed_random";
    case GrowthMode::Average: return "average";
    case GrowthMode::Maximum: return "maximum";
    }
    throw std::runtime_error("Invalid growth mode");
}

const char* GrowthMaxPriorityName(GrowthMaxPriority priority)
{
    switch (priority)
    {
    case GrowthMaxPriority::Stats: return "stats";
    case GrowthMaxPriority::Mp: return "mp";
    }
    throw std::runtime_error("Invalid growth maximum priority");
}

GameRuleDescription DescribeGameRules(const GameView& game)
{
    GameRuleDescription out;
    out.profile = mods::Active(game).ruleProfile();
    out.progression = mods::Active(game).progression().name();
    out.combat = BattleRules(game).name();
    mods::Active(game).progression().describe(game, out);
    return out;
}

RuleRuntimeState CaptureRuleState(GameRuntime& game) { return game.state.ruleRuntime; }

void RestoreRuleState(GameRuntime& game, RuleRuntimeState state)
{
    if (state.magicCostTier < 0 || state.magicCostTier > 10)
    {
        throw std::runtime_error("Invalid rule runtime state");
    }
    game.state.ruleRuntime = state;
}

int RulesRandomDraw(GameRuntime& game, int bound) { return bound <= 1 || bound > 30000 ? 0 : GameRandom(game) % bound; }

ActionResult EvaluateGameSetting(const GameView& game, const ChangeGameSettingAction& action)
{
    // Scheduler and growth choices are campaign settings, changed only between
    // operations. A pending battle/script cannot change rules underneath itself.
    if (game.state.Where == 2 || HasAutomaticWork(game.state) || NeedsGameInput(game.state))
        return RejectAction("Finish the active game operation before changing gameplay settings");
    int maximum = 1, minimum = 0;
    switch (action.setting)
    {
    case GameSetting::ExperienceRate: minimum = 1; maximum = 100; break;
    case GameSetting::ProgressBattle:
    case GameSetting::MaximumGrowth: break;
    case GameSetting::GrowthMode:
    case GameSetting::GrowthPriority:
        if (!HasConfigurableGrowth(game)) return RejectAction("This mod does not offer configurable growth");
        maximum = action.setting == GameSetting::GrowthMode ? 3 : 1;
        break;
    default: return RejectAction("Unknown gameplay setting");
    }
    if (action.value < minimum || action.value > maximum) return RejectAction("Gameplay setting value is out of range");
    return {};
}
ActionResult ApplyGameSetting(GameRuntime& game, const ChangeGameSettingAction& action)
{
    const auto validation = EvaluateGameSetting(game, action);
    if (!validation.accepted) return validation;
    switch (action.setting)
    {
    case GameSetting::ExperienceRate: game.state.EXP_RATE = action.value; break;
    case GameSetting::ProgressBattle: game.state.SEMIREAL = action.value; break;
    case GameSetting::MaximumGrowth: game.state.MAX_ADD_PRO = action.value; break;
    case GameSetting::GrowthMode: SetGrowthMode(game, static_cast<GrowthMode>(action.value)); break;
    case GameSetting::GrowthPriority: SetGrowthMaxPriority(game, static_cast<GrowthMaxPriority>(action.value)); break;
    }
    return {};
}
