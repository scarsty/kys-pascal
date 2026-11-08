#include "kys_campaign.h"
#include "kys_operations.h"
#include "kys_content.h"
#include "definitions.h"
#include "kys_event.h"

namespace kysppc
{

namespace mods
{
namespace
{
class BaseMod final : public Definition
{
public:
    int version() const override { return 0; }
    const char* name() const override { return "原版"; }
    const char* confirmationPrompt() const override { return "是否需要住宿？"; }
    StartingStatsResult createStartingStats(TRole& role, const std::string&, const RulesRandom& random) const override
    {
        Definition::createStartingStats(role, "", random);
        role.Magic[0] = 1;
        if (random(100) < 70) role.Magic[0] = random(93);
        return { };
    }
    bool applySpecialStartingStats(TRole& role, const std::string& name) const override { return applyBaseStartingStats(role, name); }
    void finishCharacterCreation(Campaign& campaign, const GameContent& content, const std::string& input_name, uint32_t seed) const override { applyBaseCharacterSetup(campaign, input_name, seed); }
};
}    //namespace

bool applyBaseStartingStats(TRole& role, const std::string& input_name)
{
    if (input_name == "TXDX尊使")
    {
        role.MaxHP = 50;
        role.CurrentHP = 50;
        role.MaxMP = 50;
        role.CurrentMP = 50;
        role.MPType = 2;
        role.IncLife = 10;
        role.Attack = 30;
        role.Speed = 30;
        role.Defence = 30;
        role.Medicine = 30;
        role.UsePoi = 30;
        role.MedPoi = 30;
        role.Fist = 30;
        role.Sword = 30;
        role.Knife = 30;
        role.Unusual = 30;
        role.HidWeapon = 30;
        role.Aptitude = 100;
        role.Magic[0] = 62;
        role.MagLevel[0] = 800;
        return true;
    }
    return false;
}

void applyBaseCharacterSetup(Campaign& campaign, const std::string& input_name, uint32_t seed)
{
    if (input_name == "TXDX尊使")
    {
        campaign.setMagicAttack(62, 9, 2000);
        campaign.setItemMagic(93, 26);
        campaign.setItemPracticeRole(66, -1);
        campaign.setItemPracticeRole(79, -1);
        campaign.changeItemQuantity(82, 1);
        campaign.changeItemQuantity(74, 1);
    }
    campaign.setMagicSlot(13, 1, 91, campaign.view().roles[13].MagLevel[1]);
}

const Definition& base()
{
    static BaseMod mod;
    return mod;
}
}    //namespace mods

} // namespace kysppc
