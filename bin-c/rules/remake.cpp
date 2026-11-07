#include "kys_battle_execution.h"
#include "kys_rule_execution.h"
#include "rules_internal.h"
#include <algorithm>

namespace kysppc
{

namespace rules
{
class RemakeProgressionRules final : public ProgressionRules
{
public:
    const char* name() const override { return "remake"; }

    ProgressionDefaults defaults(const GameContent& content) const override { return { content.maxLevel, content.maxHp, content.maxMp, std::nullopt, { } }; }

    int nextExperience(const GameView& game, const TRole& role) const override { return static_cast<uint16_t>(game.content.levelUpList[role.Level - 1]); }

    int advance(RuleExecution game, TRole& role) const override
    {
        if (role.Level < 1 || role.Level >= game.content.maxLevel || role.Exp < nextExperience(game, role))
        {
            return 0;
        }
        role.Exp -= game.content.levelUpList[role.Level - 1];
        role.Level++;
        // MaxHP: IncLife * 3 + random(6)
        role.MaxHP = std::min<int>(role.MaxHP + role.IncLife * 3 + game.random.next() % 6, game.content.maxHp);
        role.CurrentHP = role.MaxHP;

        int add = role.Aptitude / 15 + 1;
        if (game.state.maxAddPro == 0)
        {
            add = game.random.next() % add + 1;
        }

        // MaxMP: (9 - add) * 3
        role.MaxMP = std::min<int>(role.MaxMP + (9 - add) * 3, game.content.maxMp);
        role.CurrentMP = role.MaxMP;

        role.Attack += add;
        role.Speed += add;
        role.Defence += add;

        // 抗性成长 Data[46..54]
        for (int j = 46; j <= 54; j++)
        {
            if (role.Data[j] > 0)
            {
                role.Data[j] += game.random.next() % 3 + 1;
            }
        }
        // 属性上限 Data[43..58]
        for (int j = 43; j <= 58; j++)
        {
            role.Data[j] = std::min((int)role.Data[j], game.content.maxProList[j - 43]);
        }

        role.PhyPower = game.content.maxPhysicalPower;
        role.Hurt = 0;
        role.Poison = 0;
        return 1;
    }

    void describe(const GameView& game, GameRuleDescription&) const override { }
};

class RemakeCombatRules final : public CombatRules
{
public:
    const char* name() const override { return "remake"; }

    CombatDefaults defaults(const GameContent& content) const override { return { std::nullopt, content.minKnowledge, content.lifeHurt, content.poisonHurt }; }

    int strikeCount(const TRole& role) const override { return role.AttTwice > 0 ? 2 : 1; }

    int beginStrike(RuleExecution game, TRole& role, int slot, int selected) const override
    {
        role.MagLevel[slot] += game.random.next() % 2 + 1;
        if (role.MagLevel[slot] > 999)
        {
            role.MagLevel[slot] = 999;
        }
        return selected;
    }

    void finishStrike(RuleExecution game, TRole&, int) const override { }

    void finishAttack(TRole&) const override { }

    void resolveMagic(BattleExecution game, int bnum, int mnum, int level) const override
    {
        int rnum = game.battle.policyActor(bnum).rnum;
        game.campaign.policyRole(rnum).PhyPower -= 3;
        // 根据内力调整等级
        if (game.campaign.policyRole(rnum).CurrentMP < game.state.magics[mnum].NeedMP * ((level + 1) / 2))
        {
            level = game.campaign.policyRole(rnum).CurrentMP / game.state.magics[mnum].NeedMP * 2;
        }
        if (level > 10)
        {
            level = 10;
        }
        game.campaign.policyRole(rnum).CurrentMP -= game.state.magics[mnum].NeedMP * ((level + 1) / 2);

        for (int i = 0; i < game.state.battleRoleCount; i++)
        {
            game.battle.policyActor(i).ShowNumber = -1;
            if (game.state.battleField[4][game.battle.policyActor(i).X][game.battle.policyActor(i).Y] != 0 && game.battle.policyActor(bnum).Team != game.battle.policyActor(i).Team && game.battle.policyActor(i).Dead == 0)
            {
                // 生命伤害
                if (game.state.magics[mnum].HurtType == 0)
                {
                    int hurt = hpDamage(game, bnum, i, mnum, level);
                    game.battle.policyActor(i).ShowNumber = hurt;
                    game.campaign.policyRole(game.battle.policyActor(i).rnum).CurrentHP -= hurt;
                    game.campaign.policyRole(game.battle.policyActor(i).rnum).Hurt += hurt / game.content.lifeHurt;
                    if (game.campaign.policyRole(game.battle.policyActor(i).rnum).Hurt > 99)
                    {
                        game.campaign.policyRole(game.battle.policyActor(i).rnum).Hurt = 99;
                    }
                    game.battle.policyActor(bnum).ExpGot += hurt / 2;
                    if (game.campaign.policyRole(game.battle.policyActor(i).rnum).CurrentHP <= 0)
                    {
                        game.battle.policyActor(bnum).ExpGot += hurt / 2;
                    }
                    if (game.battle.policyActor(bnum).ExpGot < 0)
                    {
                        game.battle.policyActor(bnum).ExpGot = 32767;
                    }
                }
                // 内力伤害
                if (game.state.magics[mnum].HurtType == 1 && level > 0)
                {
                    int hurt = std::max<int>(game.state.magics[mnum].HurtMP[level - 1] + game.random.next() % 5 - game.random.next() % 5, 0);
                    game.battle.policyActor(i).ShowNumber = hurt;
                    game.campaign.policyRole(game.battle.policyActor(i).rnum).CurrentMP = std::max<int>(game.campaign.policyRole(game.battle.policyActor(i).rnum).CurrentMP - hurt, 0);
                    // 增加己方内力及最大值
                    int recovered = game.campaign.policyRole(rnum).CurrentMP + hurt;
                    game.battle.policyActor(bnum).ExpGot += hurt;
                    game.campaign.policyRole(rnum).MaxMP = std::min<int>(game.campaign.policyRole(rnum).MaxMP + game.random.next() % (hurt / 2 + 1), game.content.maxMp);
                    game.campaign.policyRole(rnum).CurrentMP = std::min<int>(recovered, game.campaign.policyRole(rnum).MaxMP);
                }
                // 中毒
                int addpoi = game.campaign.policyRole(rnum).AttPoi / 5 + game.state.magics[mnum].Poison * level / 2 * (100 - game.campaign.policyRole(game.battle.policyActor(i).rnum).DefPoi) / 100;
                if (addpoi + game.campaign.policyRole(game.battle.policyActor(i).rnum).Poison > 99)
                {
                    addpoi = 99 - game.campaign.policyRole(game.battle.policyActor(i).rnum).Poison;
                }
                if (addpoi < 0)
                {
                    addpoi = 0;
                }
                if (game.campaign.policyRole(game.battle.policyActor(i).rnum).DefPoi >= 99)
                {
                    addpoi = 0;
                }
                game.campaign.policyRole(game.battle.policyActor(i).rnum).Poison += addpoi;
            }
        }
    }

    int hpDamage(BattleExecution game, int bnum1, int bnum2, int mnum, int level) const override
    {
        int rnum1 = game.battle.policyActor(bnum1).rnum, rnum2 = game.battle.policyActor(bnum2).rnum;
        // 计算双方武学常识
        int k1 = 0, k2 = 0;
        for (int i = 0; i < game.state.battleRoleCount; i++)
        {
            if (game.battle.policyActor(i).Team == game.battle.policyActor(bnum1).Team && game.battle.policyActor(i).Dead == 0 && game.campaign.policyRole(game.battle.policyActor(i).rnum).Knowledge > game.content.minKnowledge)
            {
                k1 += game.campaign.policyRole(game.battle.policyActor(i).rnum).Knowledge;
            }
            if (game.battle.policyActor(i).Team == game.battle.policyActor(bnum2).Team && game.battle.policyActor(i).Dead == 0 && game.campaign.policyRole(game.battle.policyActor(i).rnum).Knowledge > game.content.minKnowledge)
            {
                k2 += game.campaign.policyRole(game.battle.policyActor(i).rnum).Knowledge;
            }
        }

        int mhurt = 0;
        if (level > 0)
        {
            mhurt = game.state.magics[mnum].Attack[level - 1];
        }

        int att = game.campaign.policyRole(rnum1).Attack + k1 * 3 / 2 + mhurt / 3;
        int def = game.campaign.policyRole(rnum2).Defence * 2 + k2 * 3;

        // 武功类型加成
        switch (game.state.magics[mnum].MagicType)
        {
        case 1:
            att += game.campaign.policyRole(rnum1).Fist;
            def += game.campaign.policyRole(rnum2).Fist;
            break;
        case 2:
            att += game.campaign.policyRole(rnum1).Sword;
            def += game.campaign.policyRole(rnum2).Sword;
            break;
        case 3:
            att += game.campaign.policyRole(rnum1).Knife;
            def += game.campaign.policyRole(rnum2).Knife;
            break;
        case 4:
            att += game.campaign.policyRole(rnum1).Unusual;
            def += game.campaign.policyRole(rnum2).Unusual;
            break;
        }

        // 按受伤折扣
        att = att * (100 - game.campaign.policyRole(rnum1).Hurt / 2) / 100;
        def = def * (100 - game.campaign.policyRole(rnum2).Hurt / 2) / 100;

        // 武器加攻击 + 配合列表
        if (game.campaign.policyRole(rnum1).Equip[0] >= 0)
        {
            att += game.state.items[game.campaign.policyRole(rnum1).Equip[0]].AddAttack;
            for (int i = 0; i < game.content.maxWeaponMatch; i++)
            {
                if (game.campaign.policyRole(rnum1).Equip[0] == game.content.matchList[i][0] && mnum == game.content.matchList[i][1])
                {
                    att += game.content.matchList[i][2] * 2 / 3;
                    break;
                }
            }
        }
        // 防具加攻击
        if (game.campaign.policyRole(rnum1).Equip[1] >= 0)
        {
            att += game.state.items[game.campaign.policyRole(rnum1).Equip[1]].AddAttack;
        }
        // 对方武器防具加防御
        if (game.campaign.policyRole(rnum2).Equip[0] >= 0)
        {
            def += game.state.items[game.campaign.policyRole(rnum2).Equip[0]].AddDefence;
        }
        if (game.campaign.policyRole(rnum2).Equip[1] >= 0)
        {
            def += game.state.items[game.campaign.policyRole(rnum2).Equip[1]].AddDefence;
        }

        int result = att - def + game.random.next() % 20 - game.random.next() % 20;
        int dis = abs(game.battle.policyActor(bnum1).X - game.battle.policyActor(bnum2).X) + abs(game.battle.policyActor(bnum1).Y - game.battle.policyActor(bnum2).Y);
        if (dis > 10)
        {
            dis = 10;
        }

        result = std::max(result, att / 10 + game.random.next() % 10 - game.random.next() % 10);
        result = result * (100 - (dis - 1) * 3) / 100;
        if (result <= 0 || level <= 0)
        {
            result = game.random.next() % 10 + 1;
        }
        if (result > 9999)
        {
            result = 9999;
        }
        return result;
    }

    void roundEnd(BattleExecution game, int actor) const override
    {
        auto& state = game.battle.policyActor(actor);
        auto& role = game.campaign.policyRole(state.rnum);
        if (role.Poison > 0 && state.Dead == 0 && state.Acted == 1)
        {
            if (game.content.poisonHurt != 0)
            {
                role.CurrentHP -= role.Poison / game.content.poisonHurt + 1;
            }
            if (role.CurrentHP <= 0)
            {
                role.CurrentHP = 1;
            }
        }
    }

    void paySkillCost(RuleExecution game, TRole& role, BattleSkill skill) const override { role.PhyPower -= skill == BattleSkill::Poison ? 3 : 5; }

    void awardSkillExperience(BattleExecution game, int, int target, int amount) const override { game.battle.policyActor(target).ExpGot += amount; }

    int poison(RuleExecution game, TRole& a, TRole& d) const override
    {
        int amount = std::max(a.UsePoi / 3 - d.DefPoi / 4, 0);
        if (amount + d.Poison > 99)
        {
            amount = 99 - d.Poison;
        }
        d.Poison += amount;
        return amount;
    }

    int heal(RuleExecution game, TRole& a, TRole& d) const override
    {
        int addlife = 0, minushurt = 0;

        addlife = a.Medicine * game.content.medLife * (10 - d.Hurt / 15) / 10;
        if (d.Hurt - a.Medicine > 20)
        {
            addlife = 0;
        }
        minushurt = addlife / game.content.lifeHurt;
        if (minushurt > d.Hurt)
        {
            minushurt = d.Hurt;
        }
        d.Hurt -= minushurt;
        if (d.Hurt < 0)
        {
            d.Hurt = 0;
        }
        if (addlife > d.MaxHP - d.CurrentHP)
        {
            addlife = d.MaxHP - d.CurrentHP;
        }
        d.CurrentHP += addlife;
        return addlife;
    }

    int detox(RuleExecution game, TRole& a, TRole& d) const override
    {
        int minuspoi;

        minuspoi = a.MedPoi;
        if (minuspoi > d.Poison)
        {
            minuspoi = d.Poison;
        }
        d.Poison -= minuspoi;
        return minuspoi;
    }

    int hiddenWeapon(BattleExecution game, int bnum, int bnum1, const TItem& item) const override
    {
        int rnum = game.battle.policyActor(bnum).rnum, rnum1 = game.battle.policyActor(bnum1).rnum;
        int hidden = game.campaign.policyRole(rnum).HidWeapon, hurt;
        hurt = hidden / 2 - item.AddCurrentHP / 3 - game.campaign.policyRole(rnum1).HidWeapon;
        hurt = std::max(hurt * (game.campaign.policyRole(rnum1).Hurt / 33 + 1), 1 + game.random.next() % 10);
        game.campaign.policyRole(rnum1).CurrentHP -= hurt;
        game.battle.policyActor(bnum1).ExpGot += hurt;
        game.campaign.policyRole(rnum1).Hurt = std::min<int>(game.campaign.policyRole(rnum1).Hurt + hurt / game.content.lifeHurt, 99);
        // Mods can legitimately raise resistance above 100. A hostile
        // poisoned weapon must not create negative poison or cleanse
        // existing poison when the resistance multiplier becomes negative.
        int poisonAdded = item.AddPoi * std::max(0, 100 - game.campaign.policyRole(rnum1).DefPoi) / 100;
        game.campaign.policyRole(rnum1).Poison = std::clamp<int>(game.campaign.policyRole(rnum1).Poison + poisonAdded, 0, 99);
        return hurt;
    }

    void rest(BattleExecution game, int bnum) const override
    {
        int rnum = game.battle.policyActor(bnum).rnum;
        game.campaign.policyRole(rnum).CurrentHP = std::min<int>(game.campaign.policyRole(rnum).CurrentHP + (5 + game.battle.policyActor(bnum).Step) * game.campaign.policyRole(rnum).MaxHP / 200, game.campaign.policyRole(rnum).MaxHP);
        game.campaign.policyRole(rnum).CurrentMP = std::min<int>(game.campaign.policyRole(rnum).CurrentMP + (5 + game.battle.policyActor(bnum).Step) * game.campaign.policyRole(rnum).MaxMP / 200, game.campaign.policyRole(rnum).MaxMP);
        game.campaign.policyRole(rnum).PhyPower = std::min<int>(game.campaign.policyRole(rnum).PhyPower + (5 + game.battle.policyActor(bnum).Step) * game.content.maxPhysicalPower / 200, game.content.maxPhysicalPower);
    }

    MagicRuleInfo inspectMagic(const TRole*, const TMagic& magic, int trained) const override
    {
        return { trained, magic.NeedMP * ((trained + 1) / 2) };
    }

    int minimumCheckpointVersion() const override { return 1; }
};


const ProgressionRules& remakeProgression()
{
    static RemakeProgressionRules rules;
    return rules;
}

const CombatRules& remakeCombat()
{
    static RemakeCombatRules rules;
    return rules;
}
}    //namespace rules

} // namespace kysppc
