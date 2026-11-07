#include "kys_party_execution.h"
#include "definitions.h"

namespace kysppc
{

namespace mods
{
namespace
{
class XiaomengMod final : public Definition
{
public:
    int version() const override { return 23; }
    const char* name() const override { return "笑梦游记"; }
    PresentationDefaults presentationDefaults() const override { return {"All Heros in Kam Yung's Stories - Four Dreams", {}, 165, 24, 200}; }
    bool sceneTilePassable(int picture, bool passable) const override { return passable || picture == 1358 * 2 || picture == 1269 * 2; }
    bool applySpecialStartingStats(TRole& role, const std::string& input_name) const override
    {
        if (input_name == "小小豬")
        {
            role.MaxHP = 10;
            role.CurrentHP = 10;
            role.MaxMP = 50;
            role.CurrentMP = 50;
            role.MPType = 2;
            role.IncLife = 10;
            role.Attack = 10;
            role.Speed = 10;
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
            role.Knowledge = 0;
            role.Magic[0] = 27;
            role.MagLevel[0] = 850;
            role.Magic[1] = 37;
            role.MagLevel[1] = 850;
            role.Magic[2] = 94;
            role.MagLevel[2] = 850;
            role.Magic[3] = 62;
            role.MagLevel[3] = 850;
            role.AttPoi = 0;
            return true;
        }
        if (input_name == "k小邪")
        {
            role.MaxHP = 150;
            role.CurrentHP = 120;
            role.MaxMP = 150;
            role.CurrentMP = 220;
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
            role.Knowledge = 0;
            role.Magic[0] = 27;
            role.MagLevel[0] = 850;
            role.AttPoi = 70;
            role.Magic[1] = 15;
            return true;
        }
        if (input_name == "南宮夢")
        {
            role.MaxHP = 500;
            role.CurrentHP = 500;
            role.MaxMP = 500;
            role.CurrentMP = 500;
            role.MPType = 2;
            role.IncLife = 10;
            role.Attack = 70;
            role.Speed = 90;
            role.Defence = 30;
            role.Medicine = 30;
            role.UsePoi = 30;
            role.MedPoi = 30;
            role.Fist = 30;
            role.Sword = 60;
            role.Knife = 30;
            role.Unusual = 30;
            role.HidWeapon = 30;
            role.Aptitude = 100;
            role.Knowledge = 0;
            role.Magic[0] = 37;
            role.MagLevel[0] = 890;
            return true;
        }
        if (input_name == "遊客" || input_name == "游客")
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
            role.Knowledge = 0;
            role.Magic[0] = 94;
            role.MagLevel[0] = 850;
            role.AttTwice = 1;
            return true;
        }
        if (input_name == "飛蟲王")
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
            role.Knowledge = 60;
            role.Magic[0] = 62;
            role.MagLevel[0] = 850;
            role.AttPoi = 95;
            return true;
        }
        if (input_name == "破劍式")
        {
            role.MaxHP = 499;
            role.CurrentHP = 499;
            role.MaxMP = 499;
            role.CurrentMP = 499;
            role.MPType = 2;
            role.IncLife = 5;
            role.Attack = 90;
            role.Speed = 90;
            role.Defence = 90;
            role.Medicine = 90;
            role.UsePoi = 90;
            role.MedPoi = 90;
            role.Fist = 90;
            role.Sword = 90;
            role.Knife = 90;
            role.Unusual = 90;
            role.HidWeapon = 90;
            role.Aptitude = 100;
            role.Knowledge = 0;
            role.Magic[0] = 27;
            role.MagLevel[0] = 899;
            role.Magic[1] = 37;
            role.MagLevel[1] = 899;
            role.Magic[2] = 94;
            role.MagLevel[2] = 899;
            role.Magic[3] = 62;
            role.MagLevel[3] = 899;
            role.AttPoi = 90;
            return true;
        }
        if (input_name == "9523")
        {
            role.MPType = 2;
            role.IncLife = 10;
            role.Attack = 10;
            role.Speed = 10;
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
            role.Magic[0] = 15;
            role.Magic[1] = 16;
            role.Magic[2] = 17;
            return true;
        }
        if (input_name == "鳳凰ice")
        {
            role.MPType = 2;
            role.IncLife = 10;
            role.Aptitude = 100;
            return true;
        }
        return false;
    }
    void finishCharacterCreation(PartyExecution game, const std::string& input_name) const override
    {
        if (input_name == "k小邪")
        {
            for (int i = 0; i <= 9; i++)
            {
                game.campaign.setMagicAttack(15, i, 1400);
                game.campaign.setMagicAttack(16, i, 1400);
                game.campaign.setMagicAttack(17, i, 1000);
                game.campaign.setMagicAttackDistance(15, i, 6);
                game.campaign.setMagicAttackDistance(16, i, 4);
                game.campaign.setMagicAttackDistance(17, i, 8);
            }
        }
        if (input_name == "南宮夢")
        {
            game.campaign.setMagicArea(37, 3);
            game.campaign.setMagicMoveDistance(37, 9, 4);
            game.campaign.setMagicAttackDistance(37, 9, 4);
        }

        if (input_name == "9523")
        {
            for (int i = 0; i <= 9; i++)
            {
                game.campaign.setMagicAttack(15, i, 1400);
                game.campaign.setMagicAttack(16, i, 1400);
                game.campaign.setMagicAttack(17, i, 1000);
                game.campaign.setMagicAttackDistance(15, i, 6);
                game.campaign.setMagicAttackDistance(16, i, 4);
                game.campaign.setMagicAttackDistance(17, i, 8);
            }
        }
        if (input_name == "鳳凰ice")
        {
            for (int i = 0; i < 100; i++)
            {
                if (game.content.leaveList[i] > 0)
                {
                    game.campaign.setRoleStat(game.content.leaveList[i], RoleStat::IncLife, 30);
                    game.campaign.setRoleStat(game.content.leaveList[i], RoleStat::MPType, 2);
                    game.campaign.setRoleStat(game.content.leaveList[i], RoleStat::Attack, 90);
                    game.campaign.setRoleStat(game.content.leaveList[i], RoleStat::Aptitude, 95);
                }
            }
        }
        game.campaign.copyRole(401, 0);
        game.campaign.copyRole(402, 0);
        game.campaign.copyRole(403, 0);
        game.campaign.copyRole(404, 0);
    }
};
}    //namespace

const Definition& xiaomeng()
{
    static XiaomengMod mod;
    return mod;
}
}    //namespace mods

} // namespace kysppc
