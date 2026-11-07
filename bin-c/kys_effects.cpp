#include "kys_party_execution.h"
#include "kys_effects.h"
#include "kys_rules.h"
#include <algorithm>
#include <cmath>

namespace kysppc
{

int effectMedcine(PartyExecution game, int actor, int recipient)
{
    const int injury = game.state.roles[recipient].Hurt;
    const int amount = game.campaign.heal(game, actor, recipient);
    if (game.state.location != 2)
        game.presentationEvents.emplace_back(PartySkillEffectEvent{PartySkill::Medicine, recipient, game.state.roles[recipient],
            amount, injury - game.state.roles[recipient].Hurt});
    return amount;
}
int effectMedPoison(PartyExecution game, int actor, int recipient)
{
    const int amount = game.campaign.detox(game, actor, recipient);
    if (game.state.location != 2)
        game.presentationEvents.emplace_back(PartySkillEffectEvent{PartySkill::Detox, recipient, game.state.roles[recipient], amount, 0});
    return amount;
}

int Campaign::applyItem(int rnum, int inum, int times)
{
    if (inum < 0 || inum >= 725)
    {
        return 0;
    }

    auto& role = state_->roles[rnum];
    const auto& item = state_->items[inum];
    int addvalue[std::size(ItemEffects)] = {};
    auto& hp = addvalue[itemEffectIndex(ItemEffect::CurrentHP)];
    auto& maxHp = addvalue[itemEffectIndex(ItemEffect::MaxHP)];
    auto& poison = addvalue[itemEffectIndex(ItemEffect::Poison)];
    auto& stamina = addvalue[itemEffectIndex(ItemEffect::PhysicalPower)];
    auto& mp = addvalue[itemEffectIndex(ItemEffect::CurrentMP)];
    auto& maxMp = addvalue[itemEffectIndex(ItemEffect::MaxMP)];
    auto& injury = addvalue[itemEffectIndex(ItemEffect::Injury)];
    for (size_t i = 0; i < std::size(ItemEffects); ++i)
    {
        const auto& effect = ItemEffects[i];
        if (effect.item)
            addvalue[i] = item.*effect.item * (effect.kind == ItemEffectKind::Additive ? times : 1);
    }
    injury = -(hp / content_.lifeHurt);
    if (-injury > role.Hurt) injury = -role.Hurt;
    if (maxHp + role.MaxHP > content_.maxHp) maxHp = content_.maxHp - role.MaxHP;
    if (maxMp + role.MaxMP > content_.maxMp) maxMp = content_.maxMp - role.MaxMP;
    if (maxHp + role.MaxHP < 0) maxHp = -role.MaxHP;
    if (maxMp + role.MaxMP < 0) maxMp = -role.MaxMP;
    for (size_t i = itemEffectIndex(ItemEffect::Attack); i <= itemEffectIndex(ItemEffect::AttackPoison); ++i)
    {
        const auto& effect = ItemEffects[i];
        const int value = role.*effect.role;
        if (addvalue[i] != 0)
        {
            if (effect.limit == ItemEffectLimit::Property && addvalue[i] + value > content_.maxProList[effect.propertyLimit])
                addvalue[i] = content_.maxProList[effect.propertyLimit] - value;
            if (addvalue[i] + value < 0) addvalue[i] = -value;
        }
    }
    if (hp + role.CurrentHP > maxHp + role.MaxHP) hp = maxHp + role.MaxHP - role.CurrentHP;
    if (poison + role.Poison < 0) poison = -role.Poison;
    if (stamina + role.PhyPower > content_.maxPhysicalPower) stamina = content_.maxPhysicalPower - role.PhyPower;
    if (mp + role.CurrentMP > maxMp + role.MaxMP) mp = maxMp + role.MaxMP - role.CurrentMP;

    int effective = 0;
    for (size_t i = 0; i < std::size(ItemEffects); ++i)
    {
        const auto& effect = ItemEffects[i];
        if (effect.kind == ItemEffectKind::MPType) effective += addvalue[i] == 2 && role.MPType != 2;
        else if (effect.kind == ItemEffectKind::DoubleAttack) effective += addvalue[i] == 1 && role.AttTwice != 1;
        else effective += addvalue[i] != 0;
    }

    int result;
    if (item.ItemType == 2 && item.Magic <= 0)
    {
        result = 0;
        for (size_t i = 0; i < std::size(ItemEffects); ++i)
        {
            const auto& effect = ItemEffects[i];
            if (effect.kind == ItemEffectKind::Additive && effect.item && item.*effect.item != 0)
            {
                const int value = addvalue[i] == 0 ? 0 : static_cast<int>(ceil(fabs(static_cast<double>(addvalue[i]) / (item.*effect.item))));
                result = std::max(result, value);
            }
        }
        result = std::min(times, result);
        if (effective == 0) result = 0;
    }
    else result = times;

    for (size_t i = 0; i < std::size(ItemEffects); ++i)
    {
        const auto& effect = ItemEffects[i];
        auto& value = role.*effect.role;
        if (effect.kind == ItemEffectKind::MPType) { if (addvalue[i] == 2) value = 2; }
        else if (effect.kind == ItemEffectKind::DoubleAttack) { if (addvalue[i] == 1) value = 1; }
        else value += addvalue[i];
    }

    return result;
}

} // namespace kysppc
