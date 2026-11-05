#include "kys_runtime.h"
#include "mod.h"
#include "rules/dragon_dos12.h"
#include "rules/growth_state.h"
#include "rules/rules_internal.h"
#include <random>

namespace kysppc
{

namespace mods
{
namespace
{
class DragonMod final : public Definition
{
public:
    int version() const override { return 12; }
    const char* name() const override { return "苍龙逐日"; }
    const char* ruleProfile() const override { return "dragon_dos12"; }
    const rules::ProgressionRules& progression() const override { return rules::dragonDos12Progression(); }
    const CombatRules& combat() const override { return rules::dragonDos12Combat(); }
    bool configurableGrowth() const override { return true; }
    const char* titleMenuImage() const override { return "resource/title-menu.webp"; }
    bool renameHomeScene() const override { return false; }
    bool clearPreviousEventTile(int targetScene, int currentScene) const override { return targetScene == currentScene; }

    PresentationDefaults presentationDefaults() const override { return {"All Heros in Kam Yung's Stories - We Are Dragons", 200, 250, {}, 200}; }

    std::string defaultPlayerName(const std::string& dataName) const override
    {
        return dataName == "資" ? "小虾米" : dataName;
    }

    StartingStatsResult createStartingStats(TRole& role, const std::string&, const RulesRandom& random) const override
    {
        rules::dragon_dos12::rollStartingStats(role, random);
        return { };
    }

    bool applySpecialStartingStats(TRole& role, const std::string& name) const override
    {
        if (name != "小小豬" && name != "見賢思齊")
            return false;
        const bool alternate = name == "見賢思齊";
        role.CurrentHP = role.MaxHP = 50;
        role.CurrentMP = role.MaxMP = 50;
        role.MPType = 2;
        role.IncLife = 10;
        role.Attack = role.Defence = alternate ? 60 : 30;
        role.Speed = 30;
        role.Medicine = role.UsePoi = role.MedPoi = 30;
        role.Fist = role.Sword = role.Knife = role.Unusual = role.HidWeapon = 30;
        role.Aptitude = alternate ? 45 : 100;
        return true;
    }

    void finishCharacterCreation(GameRuntime& game, const std::string&) const override
    {
        // Growth has its own seed and does not consume battle randomness.
        uint32_t seed = game.state.gameRandomState;
        rules::growth::startCampaign(game, game.state.roles, seed);
    }
};
}    //namespace

const Definition& dragon()
{
    static DragonMod mod;
    return mod;
}
}    //namespace mods

} // namespace kysppc
