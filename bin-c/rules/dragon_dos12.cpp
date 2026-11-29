#include "kys_campaign.h"
#include "kys_rule_execution.h"
#include "dragon_dos12.h"
#include "rules_internal.h"
#include "growth_state.h"
#include <algorithm>
#include <bit>
#include <stdexcept>

namespace kysppc
{

namespace rules::dragon_dos12
{
namespace
{
int16_t word(int value) { return std::bit_cast<int16_t>(static_cast<uint16_t>(value)); }

int bounded(const RulesRandom& random, int bound) { return bound <= 1 || bound > 30000 ? 0 : random(bound); }

int noise(const RulesRandom& random, int bound)
{
    int plus = bounded(random, bound);
    return plus - bounded(random, bound);
}
}    //namespace

void rollStartingStats(TRole& role, const RulesRandom& random)
{
    role.MPType = bounded(random, 2);
    role.MaxMP = 21 + bounded(random, 20);
    for (int index = 43; index <= 54; ++index)
    {
        role.Data[index] = 21 + bounded(random, 10);
    }
    role.IncLife = 3 + bounded(random, 5);
    role.MaxHP = word(29 + 3 * role.IncLife * role.Level);
    int aptitudeTier = bounded(random, 10);
    role.Aptitude = aptitudeTier < 2 ? 30 + bounded(random, 35) :
        aptitudeTier < 8 ? 60 + bounded(random, 20) : 75 + bounded(random, 20);
    role.CurrentHP = role.MaxHP;
    role.CurrentMP = role.MaxMP;
}

int effectiveLevel(const TRole& role, const TMagic& magic, int trainedLevel)
{
    int level = std::clamp(trainedLevel, 1, 10);
    while (level > 1 && role.CurrentMP < magic.NeedMP * (level / 2))
    {
        --level;
    }
    return level;
}

void payMagicCost(TRole& role, const TMagic& magic, int effectiveLevel)
{
    role.CurrentMP = std::max<int>(word(role.CurrentMP - magic.NeedMP * (effectiveLevel / 2)), 0);
}

int levelUp(RuleExecution inputs, TRole& role, const RulesRandom& random, int roleIndex)
{
    if (role.Level < 1 || role.Level >= inputs.content.maxLevel)
    {
        return 0;
    }
    int next = role.Level;
    while (next < inputs.content.maxLevel && role.Exp >= inputs.campaign.ruleConfig.xpThresholds.at(next - 1))
    {
        ++next;
    }
    int delta = next - role.Level;
    if (!delta)
    {
        return 0;
    }
    int tier = role.Aptitude < 30 ? 2 : role.Aptitude < 50 ? 3 :
        role.Aptitude < 70                                 ? 4 :
        role.Aptitude < 90                                 ? 5 :
                                                             6;
    uint32_t seed = 0;
    auto mode = getGrowthMode(inputs);
    if (mode == GrowthMode::FixedRandom)
    {
        seed = growth::readSeed(inputs.campaign.roles[0]);
        if (roleIndex < 0)
            for (int i = 0; i < 2032; ++i)
                if (&role == &inputs.campaign.roles[i]) { roleIndex = i; break; }
        if (roleIndex < 0) throw std::runtime_error("Fixed growth requires the role's array index");
    }
    while (role.Level < next)
    {
        int levels = mode == GrowthMode::Original ? delta : 1;
        role.Level += levels;
        auto draw = [&](int group, int bound)
        {
            if (mode == GrowthMode::FixedRandom) return growth::fixedDraw(seed, roleIndex, role.Level, group, bound);
            if (mode == GrowthMode::Average) return (bound - 1) / 2;
            if (mode == GrowthMode::Maximum) return bound - 1;
            return bounded(random, bound);
        };
        // Group 0 is the linked three-stat/MP roll, group 1 is HP;
        // ability group IDs are their stable Data indices.
        int gain = mode == GrowthMode::Maximum && getGrowthMaxPriority(inputs) == GrowthMaxPriority::Mp ? 1 : 1 + draw(0, tier);
        bool half = growth::hasHalf(role);
        auto statGain = [&](int factor)
        {
            return mode == GrowthMode::Average ? ((tier + 1) * factor + int(half)) / 2 : gain * factor * levels;
        };
        int mpGain = mode == GrowthMode::Average ? ((17 - tier) * inputs.campaign.ruleConfig.growth.mp + int(!half)) / 2 : inputs.campaign.ruleConfig.growth.mp * (9 - gain) * levels;
        role.MaxHP = std::min<int>(role.MaxHP + levels * inputs.campaign.ruleConfig.growth.hp * (role.IncLife + draw(1, 3)), inputs.content.maxHp);
        role.CurrentHP = role.MaxHP;
        role.Hurt = 0;
        role.Poison = 0;
        role.PhyPower = inputs.content.maxPhysicalPower;
        role.MaxMP = std::min<int>(role.MaxMP + mpGain, inputs.content.maxMp);
        role.CurrentMP = role.MaxMP;
        role.Attack = word(role.Attack + statGain(inputs.campaign.ruleConfig.growth.attack));
        role.Speed = word(role.Speed + statGain(inputs.campaign.ruleConfig.growth.speed));
        role.Defence = word(role.Defence + statGain(inputs.campaign.ruleConfig.growth.defence));
        if (mode == GrowthMode::Average) growth::storeHalf(role, half != (tier % 2 == 0));
        for (int index : { 46, 47, 48, 50, 51, 52 })
        {
            if (role.Data[index] > 20)
            {
                role.Data[index] = word(role.Data[index] + draw(index, 3));
            }
        }
        role.HidWeapon = word(role.HidWeapon + draw(54, 3));
        for (int index : { 46, 47, 48 })
        {
            role.Data[index] = std::min<int>(role.Data[index], 100);
        }
    }
    return delta;
}

int hpDamage(const TRole& a, const TRole& d, const TMagic& m, int level, const HitContext& c, const RulesRandom& random)
{
    int attack = word((3 * a.Attack + m.Attack[std::clamp(level, 1, 10) - 1]) / 2 + c.attackEquipment + c.weaponMatch + c.attackKnowledge);
    int defence = word(d.Defence + c.defenceEquipment + c.defenceKnowledge);
    int damage = word(2 * (attack - 3 * defence) / 3 + noise(random, 20));
    if (damage <= 0)
    {
        damage = word(attack / 10 + noise(random, 4));
    }
    if (damage < 0)
    {
        return 1;
    }
    damage = word(damage + a.PhyPower / 15);
    damage = word(damage + d.Hurt / 20);
    damage = c.distance <= 10 ? word(damage * (100 - (c.distance - 1) * 3) / 100) : word(damage * 2 / 3);
    return std::max(damage, 1);
}

int applyHpHit(RuleExecution inputs, TRole& a, TRole& d, const TMagic& m, int trained, const HitContext& c, int16_t& exp, const RulesRandom& random)
{
    int damage = hpDamage(a, d, m, effectiveLevel(a, m, trained), c, random);
    exp = word(exp + damage / 5);
    d.CurrentHP = word(d.CurrentHP - damage);
    if (d.CurrentHP <= 0)
    {
        d.CurrentHP = 0;
        exp = word(exp + d.Level * 10);
    }
    d.Hurt = std::min<int>(word(d.Hurt + damage / inputs.content.lifeHurt), 99);
    int poison = a.AttPoi + trained * m.Poison;
    if (poison > d.DefPoi && d.DefPoi < 90)
    {
        d.Poison = word(d.Poison + (poison - d.DefPoi) / 15);
        if (d.Poison > 100)
        {
            d.Poison = 99;
        }
        d.Poison = std::max<int>(d.Poison, 0);
    }
    return damage;
}

int applyMpHit(RuleExecution inputs, TRole& a, TRole& d, const TMagic& m, int trained, const RulesRandom& random)
{
    int level = std::clamp(trained, 1, 10) - 1;
    int recoverNoise = noise(random, 3);
    int recovered = a.CurrentMP + m.AddMP[level] + recoverNoise;
    a.MaxMP = std::min<int>(a.MaxMP + bounded(random, m.AddMP[level] / 2), inputs.content.maxMp);
    a.CurrentMP = std::clamp<int>(recovered, 0, a.MaxMP);
    int lostNoise = noise(random, 3), before = d.CurrentMP;
    d.CurrentMP = std::clamp<int>(d.CurrentMP - m.HurtMP[level] - lostNoise, 0, d.MaxMP);
    return before - d.CurrentMP;
}

int usePoison(RuleExecution inputs, const TRole& a, TRole& d)
{
    int amount = std::clamp((a.UsePoi - d.DefPoi) / 4, 0, 99);
    amount = std::min(amount, 99 - d.Poison);
    d.Poison = std::clamp<int>(word(d.Poison + amount), 0, 99);
    return amount;
}

int detox(const TRole& a, TRole& d, const RulesRandom& random)
{
    int amount = std::clamp<int>(word(a.MedPoi / 3 + noise(random, 10)), 0, 99);
    if (d.Poison > a.MedPoi + 20)
    {
        amount = 0;
    }
    amount = std::min<int>(amount, d.Poison);
    d.Poison = std::max<int>(word(d.Poison - amount), 0);
    if (d.Poison > 100)
    {
        d.Poison = 99;
    }
    return amount;
}

int heal(TRole& a, TRole& d, const RulesRandom& random)
{
    if (a.PhyPower < 50)
    {
        return 0;
    }
    int medicine = std::max<int>(a.Medicine, 0);
    int amount = d.Hurt <= 25 ? medicine * 2 : d.Hurt <= 50 ? medicine * 3 / 4 :
        d.Hurt <= 75                                        ? medicine * 2 / 3 :
                                                              medicine / 2;
    amount += bounded(random, 5);
    if (d.Hurt > a.Medicine + 20)
    {
        amount = 0;
        medicine = 0;
    }
    amount = std::min<int>(amount, d.MaxHP - d.CurrentHP);
    d.CurrentHP = std::min<int>(d.CurrentHP + amount, d.MaxHP);
    d.Hurt = std::max<int>(word(d.Hurt - medicine), 0);
    a.PhyPower = word(a.PhyPower - 2);
    return amount;
}

int hiddenWeapon(RuleExecution inputs, const TRole& a, TRole& d, const TItem& item, const RulesRandom& random)
{
    int before = d.CurrentHP, divisor = d.Hurt == 0 ? 4 : d.Hurt <= 33 ? 3 :
        d.Hurt <= 66                                                   ? 2 :
                                                                         1;
    int change = (word(item.AddCurrentHP / divisor - bounded(random, 5)) - 2 * a.HidWeapon) / 3;
    d.Hurt = std::clamp<int>(word(d.Hurt - change / 4), 0, 99);
    d.CurrentHP = std::clamp<int>(d.CurrentHP + change, 0, d.MaxHP);
    if (item.AddPoi > 0)
    {
        int poison = item.AddPoi / 2 - d.DefPoi;
        if (d.DefPoi >= 100)
        {
            poison = 0;
        }
        poison = std::max(poison, 0);
        d.Poison = word(d.Poison + poison / 2);
        d.Poison = std::clamp<int>(d.Poison, 0, 99);
    }
    return before - d.CurrentHP;
}

void rest(RuleExecution inputs, TRole& r, int steps, const RulesRandom& random)
{
    r.PhyPower = std::min<int>(r.PhyPower + (steps == r.Speed / 10 ? 3 : 2) + bounded(random, 3), inputs.content.maxPhysicalPower);
    if (r.PhyPower >= 30)
    {
        int bound = r.PhyPower / 10 - 2;
        r.CurrentHP = std::min<int>(r.CurrentHP + 3 + bounded(random, bound), r.MaxHP);
        r.CurrentMP = std::min<int>(r.CurrentMP + 3 + bounded(random, bound), r.MaxMP);
    }
}

void roundStatus(RuleExecution inputs, TRole& r, bool dead)
{
    if (dead || r.CurrentHP <= 0 || (r.Hurt <= 0 && (r.Poison <= 0 || r.PhyPower <= 0)))
    {
        return;
    }
    int poison = inputs.content.poisonHurt ? r.Poison / inputs.content.poisonHurt : 0;
    r.CurrentHP = std::max<int>(r.CurrentHP - r.Hurt / 20 - poison, 1);
    if (r.PhyPower < 0)
    {
        r.PhyPower = 1;
    }
}
}    //namespace rules::dragon_dos12

namespace rules
{
static dragon_dos12::HitContext hitContext(const BattleView& inputs, int bnum1, int bnum2, int mnum)
{
    dragon_dos12::HitContext context;
    auto& attacker = inputs.state.campaign.roles[inputs.state.battle.battleRoles[bnum1].rnum];
    auto& defender = inputs.state.campaign.roles[inputs.state.battle.battleRoles[bnum2].rnum];
    context.distance = abs(inputs.state.battle.battleRoles[bnum1].X - inputs.state.battle.battleRoles[bnum2].X) + abs(inputs.state.battle.battleRoles[bnum1].Y - inputs.state.battle.battleRoles[bnum2].Y);
    for (int id : attacker.Equip)
    {
        if (id >= 0 && id < 725)
        {
            context.attackEquipment += inputs.state.campaign.items[id].AddAttack;
        }
    }
    for (int id : defender.Equip)
    {
        if (id >= 0 && id < 725)
        {
            context.defenceEquipment += inputs.state.campaign.items[id].AddDefence;
        }
    }
    for (int i = 0; i < inputs.content.maxWeaponMatch; ++i)
    {
        if (attacker.Equip[0] == inputs.content.matchList[i][0] && mnum == inputs.content.matchList[i][1])
        {
            context.weaponMatch = inputs.content.matchList[i][2];
        }
    }
    for (int i = 0; i < inputs.state.battle.battleRoleCount; ++i)
    {
        auto& role = inputs.state.campaign.roles[inputs.state.battle.battleRoles[i].rnum];
        if (inputs.state.battle.battleRoles[i].Dead || role.CurrentHP <= 0 || role.Knowledge <= inputs.content.minKnowledge)
        {
            continue;
        }
        if (inputs.state.battle.battleRoles[i].Team == inputs.state.battle.battleRoles[bnum1].Team)
        {
            context.attackKnowledge += role.Knowledge * 2;
        }
        else
        {
            context.defenceKnowledge += role.Knowledge * 2;
        }
    }
    return context;
}

class DragonProgression final : public ProgressionRules
{
public:
    const char* name() const override { return "dragon_dos12"; }

    ProgressionDefaults defaults(const GameContent& content) const override
    {
        return { 30, 999, 9999, 100,
            { 50, 150, 300, 500, 750, 1050, 1400, 1800, 2250, 2750, 3850, 5050, 6350, 7750,
                9250, 10850, 12550, 14350, 16750, 18250, 21400, 24700, 28150, 31750, 35500,
                39400, 43450, 47650, 52000 } };
    }

    int nextExperience(RuleView inputs, const TRole& role) const override { return inputs.campaign.ruleConfig.xpThresholds.at(role.Level - 1); }

    int advance(RuleExecution inputs, TRole& role) const override { return dragon_dos12::levelUp(inputs, role, [&inputs](int bound) { return rulesRandomDraw(inputs, bound); }); }

    void describe(RuleView inputs, GameRuleDescription& out) const override
    {
        out.cumulativeExperience = true;
        out.batchGrowth = getGrowthMode(inputs) == GrowthMode::Original;
        out.xpThresholds = inputs.campaign.ruleConfig.xpThresholds;
        out.growth = inputs.campaign.ruleConfig.growth;
        out.growthMode = growthModeName(getGrowthMode(inputs));
        out.growthMaxPriority = growthMaxPriorityName(getGrowthMaxPriority(inputs));
        out.levelStatCaps = "Medicine/use-poison/detox 100; attack/speed/defence/fist/sword/knife/hidden weapon retain original 16-bit growth without a 100 cap. Resistance/unusual do not grow.";
    }
};

class DragonCombat final : public CombatRules
{
public:
    const char* name() const override { return "dragon_dos12"; }

    CombatDefaults defaults(const GameContent& content) const override { return { 100, 80, 10, 1 }; }

    int strikeCount(const TRole& role) const override { return role.AttTwice == 1 ? 2 : 1; }

    int beginStrike(RuleExecution inputs, TRole& role, int slot, int) const override { return role.MagLevel[slot] / 100 + 1; }

    void finishStrike(RuleExecution inputs, TRole& role, int slot) const override
    {
        role.MagLevel[slot] = std::min<int>(role.MagLevel[slot] + rulesRandomDraw(inputs, 2) + 1, 999);
    }

    void finishAttack(TRole& role) const override { role.PhyPower = std::max<int>(role.PhyPower - 3, 0); }

    void resolveMagic(BattleSystem& battle, int bnum, int mnum, int level) const override
    {
        int rnum = battle.policyActor(bnum).rnum;
        auto& attacker = battle.campaign_.policyRole(rnum);
        auto& magic = battle.inputs().state.campaign.magics[mnum];
        // Snapshot this cast's cost before MP recovery and independently of
        // whether it hits a target. The old DOS cache survives only in saves.
        int costTier = dragon_dos12::effectiveLevel(attacker, magic, level);
        for (int i = 0; i < battle.inputs().state.battle.battleRoleCount; ++i)
        {
            battle.policyActor(i).ShowNumber = -1;
            if (battle.inputs().state.battle.battleField[4][battle.policyActor(i).X][battle.policyActor(i).Y] == 0 || battle.policyActor(bnum).Team == battle.policyActor(i).Team || battle.policyActor(i).Dead)
            {
                continue;
            }
            auto& defender = battle.campaign_.policyRole(battle.policyActor(i).rnum);
            if (magic.HurtType == 0)
            {
                battle.policyActor(i).ShowNumber = dragon_dos12::applyHpHit(battle.policy(), attacker, defender, magic, level,
                    hitContext(battle.inputs(), bnum, i, mnum), battle.policyActor(bnum).ExpGot, [&battle](int bound) { return rulesRandomDraw(battle.policy(), bound); });
            }
            else if (magic.HurtType == 1)
            {
                battle.policyActor(i).ShowNumber = dragon_dos12::applyMpHit(battle.policy(), attacker, defender, magic, level, [&battle](int bound) { return rulesRandomDraw(battle.policy(), bound); });
            }
        }
        dragon_dos12::payMagicCost(attacker, magic, costTier);
        battle.policyActor(bnum).ExpGot += 2;
    }

    int hpDamage(BattleSystem& battle, int attacker, int defender, int magic, int trained) const override
    {
        auto& role = battle.campaign_.policyRole(battle.policyActor(attacker).rnum);
        return dragon_dos12::hpDamage(role, battle.campaign_.policyRole(battle.policyActor(defender).rnum), battle.inputs().state.campaign.magics[magic],
            dragon_dos12::effectiveLevel(role, battle.inputs().state.campaign.magics[magic], trained), hitContext(battle.inputs(), attacker, defender, magic), [&battle](int bound) { return rulesRandomDraw(battle.policy(), bound); });
    }

    void roundEnd(BattleSystem& battle, int actor) const override { dragon_dos12::roundStatus(battle.policy(), battle.campaign_.policyRole(battle.policyActor(actor).rnum), battle.policyActor(actor).Dead != 0); }

    void paySkillCost(RuleExecution inputs, TRole& role, BattleSkill skill) const override
    {
        // Healing owns its eligibility check and cost, including out of battle.
        if (skill != BattleSkill::Medicine)
        {
            role.PhyPower -= 2;
        }
    }

    void awardSkillExperience(BattleSystem& battle, int actor, int, int) const override { battle.policyActor(actor).ExpGot++; }

    int poison(RuleExecution inputs, TRole& a, TRole& d) const override { return dragon_dos12::usePoison(inputs, a, d); }

    int heal(RuleExecution inputs, TRole& a, TRole& d) const override { return dragon_dos12::heal(a, d, [&inputs](int bound) { return rulesRandomDraw(inputs, bound); }); }

    int detox(RuleExecution inputs, TRole& a, TRole& d) const override { return dragon_dos12::detox(a, d, [&inputs](int bound) { return rulesRandomDraw(inputs, bound); }); }

    int hiddenWeapon(BattleSystem& battle, int actor, int target, const TItem& item) const override
    {
        return dragon_dos12::hiddenWeapon(battle.policy(), battle.campaign_.policyRole(battle.policyActor(actor).rnum), battle.campaign_.policyRole(battle.policyActor(target).rnum), item, [&battle](int bound) { return rulesRandomDraw(battle.policy(), bound); });
    }

    void rest(BattleSystem& battle, int actor) const override { dragon_dos12::rest(battle.policy(), battle.campaign_.policyRole(battle.policyActor(actor).rnum), battle.policyActor(actor).Step, [&battle](int bound) { return rulesRandomDraw(battle.policy(), bound); }); }

    MagicRuleInfo inspectMagic(const TRole* role, const TMagic& magic, int trained) const override
    {
        int effective = magic.HurtType == 0 && role ? dragon_dos12::effectiveLevel(*role, magic, trained) : trained;
        int costTier = role ? dragon_dos12::effectiveLevel(*role, magic, trained) : trained;
        return { effective, magic.NeedMP * (costTier / 2), 3, 0, true, false };
    }

};


const ProgressionRules& dragonDos12Progression()
{
    static DragonProgression rules;
    return rules;
}

const CombatRules& dragonDos12Combat()
{
    static DragonCombat rules;
    return rules;
}
}    //namespace rules

} // namespace kysppc
