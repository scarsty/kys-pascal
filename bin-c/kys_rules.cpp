#include "kys_runtime.h"
#include "kys_character.h"
#include "kys_rules.h"
#include "INIReader.h"
#include "mods/mod.h"
#include "rules/rules_internal.h"
#include <charconv>
#include <sstream>
#include <stdexcept>

namespace kysppc
{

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

void loadGameRules(GameContent& content, const std::string& iniPath)
{
    INIReaderNormal ini;
    ini.loadFile(iniPath);
    mods::loadDefinition(content, iniPath);
    content.initialRuleConfig = { };
    if (mods::find(content.modVersion).configurableGrowth())
    {
        auto growth = ini.getString("rules", "growth_mode", "original");
        if (growth == "original") content.initialRuleConfig.growthMode = GrowthMode::Original;
        else if (growth == "fixed_random") content.initialRuleConfig.growthMode = GrowthMode::FixedRandom;
        else if (growth == "average") content.initialRuleConfig.growthMode = GrowthMode::Average;
        else if (growth == "maximum") content.initialRuleConfig.growthMode = GrowthMode::Maximum;
        else throw std::runtime_error("Invalid [rules] growth_mode (use original, fixed_random, average or maximum)");
        auto priority = ini.getString("rules", "growth_max_priority", "stats");
        if (priority == "stats") content.initialRuleConfig.growthMaxPriority = GrowthMaxPriority::Stats;
        else if (priority == "mp") content.initialRuleConfig.growthMaxPriority = GrowthMaxPriority::Mp;
        else throw std::runtime_error("Invalid [rules] growth_max_priority (use stats or mp)");
    }
    auto progression = mods::find(content.modVersion).progression().defaults(content);
    auto combat = mods::find(content.modVersion).combat().defaults(content);
    content.maxLevel = integer(ini, "max_level", progression.maxLevel, 1, 100);
    content.maxHp = integer(ini, "max_hp", progression.maxHp, 1, 32767);
    content.maxMp = integer(ini, "max_mp", progression.maxMp, 1, 32767);
    content.maxPhysicalPower = integer(ini, "max_stamina", progression.stamina.value_or(combat.stamina.value_or(content.maxPhysicalPower)), 1, 32767);
    content.minKnowledge = integer(ini, "min_knowledge", combat.minKnowledge, 0, 32767);
    content.lifeHurt = integer(ini, "life_hurt", combat.lifeHurt, 1, 32767);
    content.poisonHurt = integer(ini, "poison_hurt", combat.poisonHurt, 0, 32767);
    content.initialRuleConfig.growth.hp = integer(ini, "hp_growth_factor", 3, 0, 100);
    content.initialRuleConfig.growth.mp = integer(ini, "mp_growth_factor", 4, 0, 100);
    content.initialRuleConfig.growth.attack = integer(ini, "attack_growth_factor", 1, 0, 100);
    content.initialRuleConfig.growth.speed = integer(ini, "speed_growth_factor", 1, 0, 100);
    content.initialRuleConfig.growth.defence = integer(ini, "defence_growth_factor", 1, 0, 100);
    if (!progression.xpThresholds.empty())
    {
        content.initialRuleConfig.xpThresholds = std::move(progression.xpThresholds);
        auto custom = ini.getString("rules", "xp_thresholds", "");
        if (!custom.empty())
        {
            content.initialRuleConfig.xpThresholds.clear();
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
                if (error != std::errc{ } || end != token.data() + token.size() || value <= 0 || value > 65535 || (!content.initialRuleConfig.xpThresholds.empty() && value <= content.initialRuleConfig.xpThresholds.back()))
                {
                    throw std::runtime_error("xp_thresholds must contain strictly increasing integers in 1..65535");
                }
                content.initialRuleConfig.xpThresholds.push_back(static_cast<uint16_t>(value));
            }
        }
        if (content.initialRuleConfig.xpThresholds.size() < static_cast<size_t>(content.maxLevel - 1))
        {
            throw std::runtime_error("MAX_LEVEL exceeds the profile XP table; supply [rules] xp_thresholds for every next level");
        }
    }
    if (content.maxLevel < 1 || content.maxLevel > 100)
    {
        throw std::runtime_error("MAX_LEVEL must be 1..100");
    }
}

const CombatRules& battleRules(const GameView& game) { return mods::active(game).combat(); }

int nextLevelExperience(const GameView& game, const TRole& role)
{
    return role.Level < 1 || role.Level >= game.content.maxLevel ? -1 : mods::active(game).progression().nextExperience(game, role);
}

int advanceRoleLevels(GameRuntime& game, TRole& role) { return mods::active(game).progression().advance(game, role); }

bool hasConfigurableGrowth(const GameView& game) { return mods::active(game).configurableGrowth(); }
GrowthMode getGrowthMode(const GameView& game) { return game.state.ruleConfig.growthMode; }
GrowthMaxPriority getGrowthMaxPriority(const GameView& game) { return game.state.ruleConfig.growthMaxPriority; }
void setGrowthMode(GameState& state, GrowthMode mode) { growthModeName(mode); state.ruleConfig.growthMode = mode; }
void setGrowthMaxPriority(GameState& state, GrowthMaxPriority priority) { growthMaxPriorityName(priority); state.ruleConfig.growthMaxPriority = priority; }

const char* growthModeName(GrowthMode mode)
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

const char* growthMaxPriorityName(GrowthMaxPriority priority)
{
    switch (priority)
    {
    case GrowthMaxPriority::Stats: return "stats";
    case GrowthMaxPriority::Mp: return "mp";
    }
    throw std::runtime_error("Invalid growth maximum priority");
}

GameRuleDescription describeGameRules(const GameView& game)
{
    GameRuleDescription out;
    out.profile = mods::active(game).ruleProfile();
    out.progression = mods::active(game).progression().name();
    out.combat = battleRules(game).name();
    mods::active(game).progression().describe(game, out);
    return out;
}

RuleRuntimeState captureRuleState(const GameState& state) { return state.ruleRuntime; }

void restoreRuleState(GameState& state, RuleRuntimeState rules)
{
    if (rules.magicCostTier < 0 || rules.magicCostTier > 10)
    {
        throw std::runtime_error("Invalid rule runtime state");
    }
    state.ruleRuntime = rules;
}

int rulesRandomDraw(GameRuntime& game, int bound) { return bound <= 1 || bound > 30000 ? 0 : gameRandom(game.state) % bound; }

ActionResult evaluateGameSetting(const GameView& game, const ChangeGameSettingAction& action)
{
    // Scheduler and growth choices are campaign settings, changed only between
    // operations. A pending battle/script cannot change rules underneath itself.
    if (game.state.location == 2 || hasAutomaticWork(game.state) || needsGameInput(game.state))
        return rejectAction("Finish the active game operation before changing gameplay settings");
    int maximum = 1, minimum = 0;
    switch (action.setting)
    {
    case GameSetting::ExperienceRate: minimum = 1; maximum = 100; break;
    case GameSetting::ProgressBattle:
    case GameSetting::MaximumGrowth: break;
    case GameSetting::GrowthMode:
    case GameSetting::GrowthPriority:
        if (!hasConfigurableGrowth(game)) return rejectAction("This mod does not offer configurable growth");
        maximum = action.setting == GameSetting::GrowthMode ? 3 : 1;
        break;
    default: return rejectAction("Unknown gameplay setting");
    }
    if (action.value < minimum || action.value > maximum) return rejectAction("Gameplay setting value is out of range");
    return {};
}
ActionResult applyGameSetting(GameRuntime& game, const ChangeGameSettingAction& action)
{
    const auto validation = evaluateGameSetting(game, action);
    if (!validation.accepted) return validation;
    switch (action.setting)
    {
    case GameSetting::ExperienceRate: game.state.expRate = action.value; break;
    case GameSetting::ProgressBattle: game.state.semiRealTime = action.value; break;
    case GameSetting::MaximumGrowth: game.state.maxAddPro = action.value; break;
    case GameSetting::GrowthMode: setGrowthMode(game.state, static_cast<GrowthMode>(action.value)); break;
    case GameSetting::GrowthPriority: setGrowthMaxPriority(game.state, static_cast<GrowthMaxPriority>(action.value)); break;
    }
    return {};
}

} // namespace kysppc
