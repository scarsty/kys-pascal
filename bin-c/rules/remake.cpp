#include "kys_campaign.h"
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

    int nextExperience(RuleView inputs, const TRole& role) const override { return static_cast<uint16_t>(inputs.content.levelUpList[role.Level - 1]); }

    int advance(RuleExecution inputs, TRole& role) const override
    {
        if (role.Level < 1 || role.Level >= inputs.content.maxLevel || role.Exp < nextExperience(inputs, role))
        {
            return 0;
        }
        role.Exp -= inputs.content.levelUpList[role.Level - 1];
        role.Level++;
        // MaxHP: IncLife * 3 + random(6)
        role.MaxHP = std::min<int>(role.MaxHP + role.IncLife * 3 + inputs.random.next() % 6, inputs.content.maxHp);
        role.CurrentHP = role.MaxHP;

        int add = role.Aptitude / 15 + 1;
        if (inputs.campaign.maxAddPro == 0)
        {
            add = inputs.random.next() % add + 1;
        }

        // MaxMP: (9 - add) * 3
        role.MaxMP = std::min<int>(role.MaxMP + (9 - add) * 3, inputs.content.maxMp);
        role.CurrentMP = role.MaxMP;

        role.Attack += add;
        role.Speed += add;
        role.Defence += add;

        // 抗性成长 Data[46..54]
        for (int j = 46; j <= 54; j++)
        {
            if (role.Data[j] > 0)
            {
                role.Data[j] += inputs.random.next() % 3 + 1;
            }
        }
        // 属性上限 Data[43..58]
        for (int j = 43; j <= 58; j++)
        {
            role.Data[j] = std::min((int)role.Data[j], inputs.content.maxProList[j - 43]);
        }

        role.PhyPower = inputs.content.maxPhysicalPower;
        role.Hurt = 0;
        role.Poison = 0;
        return 1;
    }

    void describe(RuleView inputs, GameRuleDescription&) const override { }
};

class RemakeCombatRules final : public CombatRules
{
public:
    const char* name() const override { return "remake"; }

    CombatDefaults defaults(const GameContent& content) const override { return { std::nullopt, content.minKnowledge, content.lifeHurt, content.poisonHurt }; }

    int strikeCount(const TRole& role) const override { return role.AttTwice > 0 ? 2 : 1; }

    int beginStrike(RuleExecution inputs, TRole& role, int slot, int selected) const override
    {
        role.MagLevel[slot] += inputs.random.next() % 2 + 1;
        if (role.MagLevel[slot] > 999)
        {
            role.MagLevel[slot] = 999;
        }
        return selected;
    }

    void finishStrike(RuleExecution inputs, TRole&, int) const override { }

    void finishAttack(TRole&) const override { }

    void resolveMagic(BattleSystem& battle, int bnum, int mnum, int level) const override
    {
        int rnum = battle.policyActor(bnum).rnum;
        battle.campaign_.policyRole(rnum).PhyPower -= 3;
        // 根据内力调整等级
        if (battle.campaign_.policyRole(rnum).CurrentMP < battle.inputs().state.campaign.magics[mnum].NeedMP * ((level + 1) / 2))
        {
            level = battle.campaign_.policyRole(rnum).CurrentMP / battle.inputs().state.campaign.magics[mnum].NeedMP * 2;
        }
        if (level > 10)
        {
            level = 10;
        }
        battle.campaign_.policyRole(rnum).CurrentMP -= battle.inputs().state.campaign.magics[mnum].NeedMP * ((level + 1) / 2);

        for (int i = 0; i < battle.inputs().state.battle.battleRoleCount; i++)
        {
            battle.policyActor(i).ShowNumber = -1;
            if (battle.inputs().state.battle.battleField[4][battle.policyActor(i).X][battle.policyActor(i).Y] != 0 && battle.policyActor(bnum).Team != battle.policyActor(i).Team && battle.policyActor(i).Dead == 0)
            {
                // 生命伤害
                if (battle.inputs().state.campaign.magics[mnum].HurtType == 0)
                {
                    int hurt = hpDamage(battle, bnum, i, mnum, level);
                    battle.policyActor(i).ShowNumber = hurt;
                    battle.campaign_.policyRole(battle.policyActor(i).rnum).CurrentHP -= hurt;
                    battle.campaign_.policyRole(battle.policyActor(i).rnum).Hurt += hurt / battle.inputs().content.lifeHurt;
                    if (battle.campaign_.policyRole(battle.policyActor(i).rnum).Hurt > 99)
                    {
                        battle.campaign_.policyRole(battle.policyActor(i).rnum).Hurt = 99;
                    }
                    battle.policyActor(bnum).ExpGot += hurt / 2;
                    if (battle.campaign_.policyRole(battle.policyActor(i).rnum).CurrentHP <= 0)
                    {
                        battle.policyActor(bnum).ExpGot += hurt / 2;
                    }
                    if (battle.policyActor(bnum).ExpGot < 0)
                    {
                        battle.policyActor(bnum).ExpGot = 32767;
                    }
                }
                // 内力伤害
                if (battle.inputs().state.campaign.magics[mnum].HurtType == 1 && level > 0)
                {
                    int hurt = std::max<int>(battle.inputs().state.campaign.magics[mnum].HurtMP[level - 1] + battle.random_.next() % 5 - battle.random_.next() % 5, 0);
                    battle.policyActor(i).ShowNumber = hurt;
                    battle.campaign_.policyRole(battle.policyActor(i).rnum).CurrentMP = std::max<int>(battle.campaign_.policyRole(battle.policyActor(i).rnum).CurrentMP - hurt, 0);
                    // 增加己方内力及最大值
                    int recovered = battle.campaign_.policyRole(rnum).CurrentMP + hurt;
                    battle.policyActor(bnum).ExpGot += hurt;
                    battle.campaign_.policyRole(rnum).MaxMP = std::min<int>(battle.campaign_.policyRole(rnum).MaxMP + battle.random_.next() % (hurt / 2 + 1), battle.inputs().content.maxMp);
                    battle.campaign_.policyRole(rnum).CurrentMP = std::min<int>(recovered, battle.campaign_.policyRole(rnum).MaxMP);
                }
                // 中毒
                int addpoi = battle.campaign_.policyRole(rnum).AttPoi / 5 + battle.inputs().state.campaign.magics[mnum].Poison * level / 2 * (100 - battle.campaign_.policyRole(battle.policyActor(i).rnum).DefPoi) / 100;
                if (addpoi + battle.campaign_.policyRole(battle.policyActor(i).rnum).Poison > 99)
                {
                    addpoi = 99 - battle.campaign_.policyRole(battle.policyActor(i).rnum).Poison;
                }
                if (addpoi < 0)
                {
                    addpoi = 0;
                }
                if (battle.campaign_.policyRole(battle.policyActor(i).rnum).DefPoi >= 99)
                {
                    addpoi = 0;
                }
                battle.campaign_.policyRole(battle.policyActor(i).rnum).Poison += addpoi;
            }
        }
    }

    int hpDamage(BattleSystem& battle, int bnum1, int bnum2, int mnum, int level) const override
    {
        int rnum1 = battle.policyActor(bnum1).rnum, rnum2 = battle.policyActor(bnum2).rnum;
        // 计算双方武学常识
        int k1 = 0, k2 = 0;
        for (int i = 0; i < battle.inputs().state.battle.battleRoleCount; i++)
        {
            if (battle.policyActor(i).Team == battle.policyActor(bnum1).Team && battle.policyActor(i).Dead == 0 && battle.campaign_.policyRole(battle.policyActor(i).rnum).Knowledge > battle.inputs().content.minKnowledge)
            {
                k1 += battle.campaign_.policyRole(battle.policyActor(i).rnum).Knowledge;
            }
            if (battle.policyActor(i).Team == battle.policyActor(bnum2).Team && battle.policyActor(i).Dead == 0 && battle.campaign_.policyRole(battle.policyActor(i).rnum).Knowledge > battle.inputs().content.minKnowledge)
            {
                k2 += battle.campaign_.policyRole(battle.policyActor(i).rnum).Knowledge;
            }
        }

        int mhurt = 0;
        if (level > 0)
        {
            mhurt = battle.inputs().state.campaign.magics[mnum].Attack[level - 1];
        }

        int att = battle.campaign_.policyRole(rnum1).Attack + k1 * 3 / 2 + mhurt / 3;
        int def = battle.campaign_.policyRole(rnum2).Defence * 2 + k2 * 3;

        // 武功类型加成
        switch (battle.inputs().state.campaign.magics[mnum].MagicType)
        {
        case 1:
            att += battle.campaign_.policyRole(rnum1).Fist;
            def += battle.campaign_.policyRole(rnum2).Fist;
            break;
        case 2:
            att += battle.campaign_.policyRole(rnum1).Sword;
            def += battle.campaign_.policyRole(rnum2).Sword;
            break;
        case 3:
            att += battle.campaign_.policyRole(rnum1).Knife;
            def += battle.campaign_.policyRole(rnum2).Knife;
            break;
        case 4:
            att += battle.campaign_.policyRole(rnum1).Unusual;
            def += battle.campaign_.policyRole(rnum2).Unusual;
            break;
        }

        // 按受伤折扣
        att = att * (100 - battle.campaign_.policyRole(rnum1).Hurt / 2) / 100;
        def = def * (100 - battle.campaign_.policyRole(rnum2).Hurt / 2) / 100;

        // 武器加攻击 + 配合列表
        if (battle.campaign_.policyRole(rnum1).Equip[0] >= 0)
        {
            att += battle.inputs().state.campaign.items[battle.campaign_.policyRole(rnum1).Equip[0]].AddAttack;
            for (int i = 0; i < battle.inputs().content.maxWeaponMatch; i++)
            {
                if (battle.campaign_.policyRole(rnum1).Equip[0] == battle.inputs().content.matchList[i][0] && mnum == battle.inputs().content.matchList[i][1])
                {
                    att += battle.inputs().content.matchList[i][2] * 2 / 3;
                    break;
                }
            }
        }
        // 防具加攻击
        if (battle.campaign_.policyRole(rnum1).Equip[1] >= 0)
        {
            att += battle.inputs().state.campaign.items[battle.campaign_.policyRole(rnum1).Equip[1]].AddAttack;
        }
        // 对方武器防具加防御
        if (battle.campaign_.policyRole(rnum2).Equip[0] >= 0)
        {
            def += battle.inputs().state.campaign.items[battle.campaign_.policyRole(rnum2).Equip[0]].AddDefence;
        }
        if (battle.campaign_.policyRole(rnum2).Equip[1] >= 0)
        {
            def += battle.inputs().state.campaign.items[battle.campaign_.policyRole(rnum2).Equip[1]].AddDefence;
        }

        int result = att - def + battle.random_.next() % 20 - battle.random_.next() % 20;
        int dis = abs(battle.policyActor(bnum1).X - battle.policyActor(bnum2).X) + abs(battle.policyActor(bnum1).Y - battle.policyActor(bnum2).Y);
        if (dis > 10)
        {
            dis = 10;
        }

        result = std::max(result, att / 10 + battle.random_.next() % 10 - battle.random_.next() % 10);
        result = result * (100 - (dis - 1) * 3) / 100;
        if (result <= 0 || level <= 0)
        {
            result = battle.random_.next() % 10 + 1;
        }
        if (result > 9999)
        {
            result = 9999;
        }
        return result;
    }

    void roundEnd(BattleSystem& battle, int actor) const override
    {
        auto& state = battle.policyActor(actor);
        auto& role = battle.campaign_.policyRole(state.rnum);
        if (role.Poison > 0 && state.Dead == 0 && state.Acted == 1)
        {
            if (battle.inputs().content.poisonHurt != 0)
            {
                role.CurrentHP -= role.Poison / battle.inputs().content.poisonHurt + 1;
            }
            if (role.CurrentHP <= 0)
            {
                role.CurrentHP = 1;
            }
        }
    }

    void paySkillCost(RuleExecution inputs, TRole& role, BattleSkill skill) const override { role.PhyPower -= skill == BattleSkill::Poison ? 3 : 5; }

    void awardSkillExperience(BattleSystem& battle, int, int target, int amount) const override { battle.policyActor(target).ExpGot += amount; }

    int poison(RuleExecution inputs, TRole& a, TRole& d) const override
    {
        int amount = std::max(a.UsePoi / 3 - d.DefPoi / 4, 0);
        if (amount + d.Poison > 99)
        {
            amount = 99 - d.Poison;
        }
        d.Poison += amount;
        return amount;
    }

    int heal(RuleExecution inputs, TRole& a, TRole& d) const override
    {
        int addlife = 0, minushurt = 0;

        addlife = a.Medicine * inputs.content.medLife * (10 - d.Hurt / 15) / 10;
        if (d.Hurt - a.Medicine > 20)
        {
            addlife = 0;
        }
        minushurt = addlife / inputs.content.lifeHurt;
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

    int detox(RuleExecution inputs, TRole& a, TRole& d) const override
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

    int hiddenWeapon(BattleSystem& battle, int bnum, int bnum1, const TItem& item) const override
    {
        int rnum = battle.policyActor(bnum).rnum, rnum1 = battle.policyActor(bnum1).rnum;
        int hidden = battle.campaign_.policyRole(rnum).HidWeapon, hurt;
        hurt = hidden / 2 - item.AddCurrentHP / 3 - battle.campaign_.policyRole(rnum1).HidWeapon;
        hurt = std::max(hurt * (battle.campaign_.policyRole(rnum1).Hurt / 33 + 1), 1 + battle.random_.next() % 10);
        battle.campaign_.policyRole(rnum1).CurrentHP -= hurt;
        battle.policyActor(bnum1).ExpGot += hurt;
        battle.campaign_.policyRole(rnum1).Hurt = std::min<int>(battle.campaign_.policyRole(rnum1).Hurt + hurt / battle.inputs().content.lifeHurt, 99);
        // Mods can legitimately raise resistance above 100. A hostile
        // poisoned weapon must not create negative poison or cleanse
        // existing poison when the resistance multiplier becomes negative.
        int poisonAdded = item.AddPoi * std::max(0, 100 - battle.campaign_.policyRole(rnum1).DefPoi) / 100;
        battle.campaign_.policyRole(rnum1).Poison = std::clamp<int>(battle.campaign_.policyRole(rnum1).Poison + poisonAdded, 0, 99);
        return hurt;
    }

    void rest(BattleSystem& battle, int bnum) const override
    {
        int rnum = battle.policyActor(bnum).rnum;
        battle.campaign_.policyRole(rnum).CurrentHP = std::min<int>(battle.campaign_.policyRole(rnum).CurrentHP + (5 + battle.policyActor(bnum).Step) * battle.campaign_.policyRole(rnum).MaxHP / 200, battle.campaign_.policyRole(rnum).MaxHP);
        battle.campaign_.policyRole(rnum).CurrentMP = std::min<int>(battle.campaign_.policyRole(rnum).CurrentMP + (5 + battle.policyActor(bnum).Step) * battle.campaign_.policyRole(rnum).MaxMP / 200, battle.campaign_.policyRole(rnum).MaxMP);
        battle.campaign_.policyRole(rnum).PhyPower = std::min<int>(battle.campaign_.policyRole(rnum).PhyPower + (5 + battle.policyActor(bnum).Step) * battle.inputs().content.maxPhysicalPower / 200, battle.inputs().content.maxPhysicalPower);
    }

    MagicRuleInfo inspectMagic(const TRole*, const TMagic& magic, int trained) const override
    {
        return { trained, magic.NeedMP * ((trained + 1) / 2) };
    }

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
