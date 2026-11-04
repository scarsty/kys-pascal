#include "kys_runtime.h"
#include "kys_frontend.h"
#include "rules_internal.h"
#include <algorithm>

namespace rules
{
namespace
{
class RemakeProgressionRules final : public ProgressionRules
{
public:
    const char* name() const override { return "remake"; }

    ProgressionDefaults defaults(const GameRuntime& game) const override { return { game.content.MAX_LEVEL, game.content.MAX_HP, game.content.MAX_MP, std::nullopt, { } }; }

    int nextExperience(const GameRuntime& game, const TRole& role) const override { return static_cast<uint16_t>(game.content.LevelUpList[role.Level - 1]); }

    int advance(GameRuntime& game, TRole& role) const override
    {
        if (role.Level < 1 || role.Level >= game.content.MAX_LEVEL || role.Exp < nextExperience(game, role))
        {
            return 0;
        }
        role.Exp -= game.content.LevelUpList[role.Level - 1];
        role.Level++;
        // MaxHP: IncLife * 3 + random(6)
        role.MaxHP = std::min<int>(role.MaxHP + role.IncLife * 3 + GameRandom(game) % 6, game.content.MAX_HP);
        role.CurrentHP = role.MaxHP;

        int add = role.Aptitude / 15 + 1;
        if (game.content.MAX_ADD_PRO == 0)
        {
            add = GameRandom(game) % add + 1;
        }

        // MaxMP: (9 - add) * 3
        role.MaxMP = std::min<int>(role.MaxMP + (9 - add) * 3, game.content.MAX_MP);
        role.CurrentMP = role.MaxMP;

        role.Attack += add;
        role.Speed += add;
        role.Defence += add;

        // 抗性成长 Data[46..54]
        for (int j = 46; j <= 54; j++)
        {
            if (role.Data[j] > 0)
            {
                role.Data[j] += GameRandom(game) % 3 + 1;
            }
        }
        // 属性上限 Data[43..58]
        for (int j = 43; j <= 58; j++)
        {
            role.Data[j] = std::min((int)role.Data[j], game.content.MaxProList[j - 43]);
        }

        role.PhyPower = game.content.MAX_PHYSICAL_POWER;
        role.Hurt = 0;
        role.Poison = 0;
        return 1;
    }

    void describe(const GameRuntime& game, GameRuleDescription&) const override { }
};

class RemakeCombatRules final : public CombatRules
{
public:
    const char* name() const override { return "remake"; }

    CombatDefaults defaults(const GameRuntime& game) const override { return { std::nullopt, game.content.MIN_KNOWLEDGE, game.content.LIFE_HURT, game.content.POISON_HURT }; }

    int strikeCount(const TRole& role) const override { return role.AttTwice > 0 ? 2 : 1; }

    int beginStrike(GameRuntime& game, TRole& role, int slot, int selected) const override
    {
        role.MagLevel[slot] += GameRandom(game) % 2 + 1;
        if (role.MagLevel[slot] > 999)
        {
            role.MagLevel[slot] = 999;
        }
        return selected;
    }

    void finishStrike(GameRuntime& game, TRole&, int) const override { }

    void finishAttack(TRole&) const override { }

    void resolveMagic(GameRuntime& game, int bnum, int mnum, int level) const override
    {
        int rnum = game.state.Brole[bnum].rnum;
        game.state.Rrole[rnum].PhyPower -= 3;
        // 根据内力调整等级
        if (game.state.Rrole[rnum].CurrentMP < game.state.Rmagic[mnum].NeedMP * ((level + 1) / 2))
        {
            level = game.state.Rrole[rnum].CurrentMP / game.state.Rmagic[mnum].NeedMP * 2;
        }
        if (level > 10)
        {
            level = 10;
        }
        game.state.Rrole[rnum].CurrentMP -= game.state.Rmagic[mnum].NeedMP * ((level + 1) / 2);

        for (int i = 0; i < game.state.BRoleAmount; i++)
        {
            game.state.Brole[i].ShowNumber = -1;
            if (game.state.BField[4][game.state.Brole[i].X][game.state.Brole[i].Y] != 0 && game.state.Brole[bnum].Team != game.state.Brole[i].Team && game.state.Brole[i].Dead == 0)
            {
                // 生命伤害
                if (game.state.Rmagic[mnum].HurtType == 0)
                {
                    int hurt = hpDamage(game, bnum, i, mnum, level);
                    game.state.Brole[i].ShowNumber = hurt;
                    game.state.Rrole[game.state.Brole[i].rnum].CurrentHP -= hurt;
                    game.state.Rrole[game.state.Brole[i].rnum].Hurt += hurt / game.content.LIFE_HURT;
                    if (game.state.Rrole[game.state.Brole[i].rnum].Hurt > 99)
                    {
                        game.state.Rrole[game.state.Brole[i].rnum].Hurt = 99;
                    }
                    game.state.Brole[bnum].ExpGot += hurt / 2;
                    if (game.state.Rrole[game.state.Brole[i].rnum].CurrentHP <= 0)
                    {
                        game.state.Brole[bnum].ExpGot += hurt / 2;
                    }
                    if (game.state.Brole[bnum].ExpGot < 0)
                    {
                        game.state.Brole[bnum].ExpGot = 32767;
                    }
                }
                // 内力伤害
                if (game.state.Rmagic[mnum].HurtType == 1 && level > 0)
                {
                    int hurt = std::max<int>(game.state.Rmagic[mnum].HurtMP[level - 1] + GameRandom(game) % 5 - GameRandom(game) % 5, 0);
                    game.state.Brole[i].ShowNumber = hurt;
                    game.state.Rrole[game.state.Brole[i].rnum].CurrentMP = std::max<int>(game.state.Rrole[game.state.Brole[i].rnum].CurrentMP - hurt, 0);
                    // 增加己方内力及最大值
                    int recovered = game.state.Rrole[rnum].CurrentMP + hurt;
                    game.state.Brole[bnum].ExpGot += hurt;
                    game.state.Rrole[rnum].MaxMP = std::min<int>(game.state.Rrole[rnum].MaxMP + GameRandom(game) % (hurt / 2 + 1), game.content.MAX_MP);
                    game.state.Rrole[rnum].CurrentMP = std::min<int>(recovered, game.state.Rrole[rnum].MaxMP);
                }
                // 中毒
                int addpoi = game.state.Rrole[rnum].AttPoi / 5 + game.state.Rmagic[mnum].Poison * level / 2 * (100 - game.state.Rrole[game.state.Brole[i].rnum].DefPoi) / 100;
                if (addpoi + game.state.Rrole[game.state.Brole[i].rnum].Poison > 99)
                {
                    addpoi = 99 - game.state.Rrole[game.state.Brole[i].rnum].Poison;
                }
                if (addpoi < 0)
                {
                    addpoi = 0;
                }
                if (game.state.Rrole[game.state.Brole[i].rnum].DefPoi >= 99)
                {
                    addpoi = 0;
                }
                game.state.Rrole[game.state.Brole[i].rnum].Poison += addpoi;
            }
        }
    }

    int hpDamage(GameRuntime& game, int bnum1, int bnum2, int mnum, int level) const override
    {
        int rnum1 = game.state.Brole[bnum1].rnum, rnum2 = game.state.Brole[bnum2].rnum;
        // 计算双方武学常识
        int k1 = 0, k2 = 0;
        for (int i = 0; i < game.state.BRoleAmount; i++)
        {
            if (game.state.Brole[i].Team == game.state.Brole[bnum1].Team && game.state.Brole[i].Dead == 0 && game.state.Rrole[game.state.Brole[i].rnum].Knowledge > game.content.MIN_KNOWLEDGE)
            {
                k1 += game.state.Rrole[game.state.Brole[i].rnum].Knowledge;
            }
            if (game.state.Brole[i].Team == game.state.Brole[bnum2].Team && game.state.Brole[i].Dead == 0 && game.state.Rrole[game.state.Brole[i].rnum].Knowledge > game.content.MIN_KNOWLEDGE)
            {
                k2 += game.state.Rrole[game.state.Brole[i].rnum].Knowledge;
            }
        }

        int mhurt = 0;
        if (level > 0)
        {
            mhurt = game.state.Rmagic[mnum].Attack[level - 1];
        }

        int att = game.state.Rrole[rnum1].Attack + k1 * 3 / 2 + mhurt / 3;
        int def = game.state.Rrole[rnum2].Defence * 2 + k2 * 3;

        // 武功类型加成
        switch (game.state.Rmagic[mnum].MagicType)
        {
        case 1:
            att += game.state.Rrole[rnum1].Fist;
            def += game.state.Rrole[rnum2].Fist;
            break;
        case 2:
            att += game.state.Rrole[rnum1].Sword;
            def += game.state.Rrole[rnum2].Sword;
            break;
        case 3:
            att += game.state.Rrole[rnum1].Knife;
            def += game.state.Rrole[rnum2].Knife;
            break;
        case 4:
            att += game.state.Rrole[rnum1].Unusual;
            def += game.state.Rrole[rnum2].Unusual;
            break;
        }

        // 按受伤折扣
        att = att * (100 - game.state.Rrole[rnum1].Hurt / 2) / 100;
        def = def * (100 - game.state.Rrole[rnum2].Hurt / 2) / 100;

        // 武器加攻击 + 配合列表
        if (game.state.Rrole[rnum1].Equip[0] >= 0)
        {
            att += game.state.Ritem[game.state.Rrole[rnum1].Equip[0]].AddAttack;
            for (int i = 0; i < game.content.MAX_WEAPON_MATCH; i++)
            {
                if (game.state.Rrole[rnum1].Equip[0] == game.content.MatchList[i][0] && mnum == game.content.MatchList[i][1])
                {
                    att += game.content.MatchList[i][2] * 2 / 3;
                    break;
                }
            }
        }
        // 防具加攻击
        if (game.state.Rrole[rnum1].Equip[1] >= 0)
        {
            att += game.state.Ritem[game.state.Rrole[rnum1].Equip[1]].AddAttack;
        }
        // 对方武器防具加防御
        if (game.state.Rrole[rnum2].Equip[0] >= 0)
        {
            def += game.state.Ritem[game.state.Rrole[rnum2].Equip[0]].AddDefence;
        }
        if (game.state.Rrole[rnum2].Equip[1] >= 0)
        {
            def += game.state.Ritem[game.state.Rrole[rnum2].Equip[1]].AddDefence;
        }

        int result = att - def + GameRandom(game) % 20 - GameRandom(game) % 20;
        int dis = abs(game.state.Brole[bnum1].X - game.state.Brole[bnum2].X) + abs(game.state.Brole[bnum1].Y - game.state.Brole[bnum2].Y);
        if (dis > 10)
        {
            dis = 10;
        }

        result = std::max(result, att / 10 + GameRandom(game) % 10 - GameRandom(game) % 10);
        result = result * (100 - (dis - 1) * 3) / 100;
        if (result <= 0 || level <= 0)
        {
            result = GameRandom(game) % 10 + 1;
        }
        if (result > 9999)
        {
            result = 9999;
        }
        return result;
    }

    void roundEnd(GameRuntime& game, int actor) const override
    {
        auto& state = game.state.Brole[actor];
        auto& role = game.state.Rrole[state.rnum];
        if (role.Poison > 0 && state.Dead == 0 && state.Acted == 1)
        {
            if (game.content.POISON_HURT != 0)
            {
                role.CurrentHP -= role.Poison / game.content.POISON_HURT + 1;
            }
            if (role.CurrentHP <= 0)
            {
                role.CurrentHP = 1;
            }
        }
    }

    void paySkillCost(GameRuntime& game, TRole& role, BattleSkill skill) const override { role.PhyPower -= skill == BattleSkill::Poison ? 3 : 5; }

    void awardSkillExperience(GameRuntime& game, int, int target, int amount) const override { game.state.Brole[target].ExpGot += amount; }

    int poison(GameRuntime& game, TRole& a, TRole& d) const override
    {
        int amount = std::max(a.UsePoi / 3 - d.DefPoi / 4, 0);
        if (amount + d.Poison > 99)
        {
            amount = 99 - d.Poison;
        }
        d.Poison += amount;
        return amount;
    }

    int heal(GameRuntime& game, TRole& a, TRole& d) const override
    {
        int addlife = 0, minushurt = 0;

        addlife = a.Medicine * game.content.MED_LIFE * (10 - d.Hurt / 15) / 10;
        if (d.Hurt - a.Medicine > 20)
        {
            addlife = 0;
        }
        minushurt = addlife / game.content.LIFE_HURT;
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

    int detox(GameRuntime& game, TRole& a, TRole& d) const override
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

    int hiddenWeapon(GameRuntime& game, int bnum, int bnum1, const TItem& item) const override
    {
        int rnum = game.state.Brole[bnum].rnum, rnum1 = game.state.Brole[bnum1].rnum;
        int hidden = game.state.Rrole[rnum].HidWeapon, hurt;
        hurt = hidden / 2 - item.AddCurrentHP / 3 - game.state.Rrole[rnum1].HidWeapon;
        hurt = std::max(hurt * (game.state.Rrole[rnum1].Hurt / 33 + 1), 1 + GameRandom(game) % 10);
        game.state.Rrole[rnum1].CurrentHP -= hurt;
        game.state.Brole[bnum1].ExpGot += hurt;
        game.state.Rrole[rnum1].Hurt = std::min<int>(game.state.Rrole[rnum1].Hurt + hurt / game.content.LIFE_HURT, 99);
        // Mods can legitimately raise resistance above 100. A hostile
        // poisoned weapon must not create negative poison or cleanse
        // existing poison when the resistance multiplier becomes negative.
        int poisonAdded = item.AddPoi * std::max(0, 100 - game.state.Rrole[rnum1].DefPoi) / 100;
        game.state.Rrole[rnum1].Poison = std::clamp<int>(game.state.Rrole[rnum1].Poison + poisonAdded, 0, 99);
        return hurt;
    }

    void rest(GameRuntime& game, int bnum) const override
    {
        int rnum = game.state.Brole[bnum].rnum;
        game.state.Rrole[rnum].CurrentHP = std::min<int>(game.state.Rrole[rnum].CurrentHP + (5 + game.state.Brole[bnum].Step) * game.state.Rrole[rnum].MaxHP / 200, game.state.Rrole[rnum].MaxHP);
        game.state.Rrole[rnum].CurrentMP = std::min<int>(game.state.Rrole[rnum].CurrentMP + (5 + game.state.Brole[bnum].Step) * game.state.Rrole[rnum].MaxMP / 200, game.state.Rrole[rnum].MaxMP);
        game.state.Rrole[rnum].PhyPower = std::min<int>(game.state.Rrole[rnum].PhyPower + (5 + game.state.Brole[bnum].Step) * game.content.MAX_PHYSICAL_POWER / 200, game.content.MAX_PHYSICAL_POWER);
    }

    MagicRuleInfo inspectMagic(const TRole*, const TMagic& magic, int trained) const override
    {
        return { trained, magic.NeedMP * ((trained + 1) / 2) };
    }

    int minimumCheckpointVersion() const override { return 1; }
};
}    //namespace

const ProgressionRules& RemakeProgression()
{
    static RemakeProgressionRules rules;
    return rules;
}

const CombatRules& RemakeCombat()
{
    static RemakeCombatRules rules;
    return rules;
}
}    //namespace rules
