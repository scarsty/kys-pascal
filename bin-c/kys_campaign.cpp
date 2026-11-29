#include "kys_campaign.h"
#include "kys_queries.h"
#include "kys_rule_execution.h"
#include "mods/mod.h"
#include "rules/growth_state.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <stdexcept>

namespace kysppc
{

Campaign::Campaign(const GameContent& content) : content_(content), state_(std::make_unique<CampaignData>()) {}
Campaign::~Campaign() = default;
void Campaign::bind(GameplayRandom& random, std::vector<PresentationEvent>& events)
{
    random_ = &random; events_ = &events;
}
RuleExecution Campaign::policy() const { return {{*state_, content_}, *random_}; }
void Campaign::initialize()
{
    state_->maxAddPro = content_.initialMaxAddPro;
    state_->semiRealTime = content_.initialSemiRealTime;
    state_->expRate = content_.initialExpRate;
    state_->ruleConfig = content_.initialRuleConfig;
    state_->inventory.assign(content_.maxItemAmount, TItemList{-1, 0});
}

int Campaign::itemQuantity(int item) const
{
    for (int slot = 0; slot < static_cast<int>(state_->inventory.size()); ++slot)
        if (state_->inventory[slot].Number == item) return state_->inventory[slot].Amount;
    return 0;
}
ActionResult Campaign::equip(const UseItemAction& action)
{
    if (action.item < 0 || action.item >= state_->itemCount || itemQuantity(action.item) <= 0)
        return rejectAction("Item is not owned");
    const auto& item = state_->items[action.item];
    if (item.ItemType != 1 && item.ItemType != 2) return rejectAction("Item is not equipment or a practice book");
    if (!isPartyMember(action.recipient) || action.recipient < 0 || action.recipient >= state_->roleCount)
        return rejectAction("Choose a party member as recipient");
    if (item.User >= state_->roleCount) return rejectAction("Item has an invalid current user");
    if (!canEquip(action.recipient, action.item)) return rejectAction("Role does not meet item requirements");
    const auto& role = state_->roles[action.recipient];
    const int slot = item.EquipType == 1 ? 1 : 0;
    if ((item.ItemType == 1 && role.Equip[slot] >= state_->itemCount) ||
        (item.ItemType == 2 && role.PracticeBook >= state_->itemCount))
        return rejectAction("Role has an invalid assigned item");
    if (item.User >= 0 && !action.replaceExisting) return rejectAction("Confirm replacing the item's current user");
    if ((action.item == 78 || action.item == 93) && role.Sexual != 2 && !action.acceptTransformation)
        return rejectAction("Confirm the required character transformation");
    if ((action.item == 78 || action.item == 93) && role.Sexual != 2) state_->roles[action.recipient].Sexual = 2;
    assignEquipment(action.recipient, action.item);
    return {};
}

namespace
{
constexpr std::variant<int16_t TRole::*, uint16_t TRole::*> roleStats[]{
    &TRole::IncLife,
    &TRole::Sexual,
    &TRole::Level,
    &TRole::Exp,
    &TRole::CurrentHP,
    &TRole::MaxHP,
    &TRole::Hurt,
    &TRole::Poison,
    &TRole::PhyPower,
    &TRole::ExpForMakeItem,
    &TRole::MPType,
    &TRole::CurrentMP,
    &TRole::MaxMP,
    &TRole::Attack,
    &TRole::Speed,
    &TRole::Defence,
    &TRole::Medicine,
    &TRole::UsePoi,
    &TRole::MedPoi,
    &TRole::DefPoi,
    &TRole::Fist,
    &TRole::Sword,
    &TRole::Knife,
    &TRole::Unusual,
    &TRole::HidWeapon,
    &TRole::Knowledge,
    &TRole::Ethics,
    &TRole::AttPoi,
    &TRole::AttTwice,
    &TRole::Repute,
    &TRole::Aptitude,
    &TRole::ExpForBook,
};
static_assert(std::size(roleStats) == static_cast<size_t>(RoleStat::ExpForBook) + 1);
}
void Campaign::setRoleStat(int role, RoleStat stat, int value)
{
    std::visit([&](auto field) { state_->roles[role].*field = value; }, roleStats[static_cast<size_t>(stat)]);
}
void Campaign::changeRoleStat(int role, RoleStat stat, int amount)
{
    std::visit([&](auto field) { state_->roles[role].*field += amount; }, roleStats[static_cast<size_t>(stat)]);
}
void Campaign::setMagicSlot(int role, int slot, int magic, int level)
{
    state_->roles[role].Magic[slot] = magic;
    state_->roles[role].MagLevel[slot] = level;
}
void Campaign::copyRole(int destination, int source) { state_->roles[destination] = state_->roles[source]; }
void Campaign::nameCharacter(std::string_view name, std::string_view home, bool renameHome)
{
    auto& role = state_->roles[0];
    std::memset(role.Name, 0, sizeof(role.Name));
    std::memcpy(role.Name, name.data(), std::min(name.size(), size_t{9}));
    if (renameHome)
    {
        auto& scene = state_->scenes[content_.beginScene];
        std::memset(scene.Name, 0, sizeof(scene.Name));
        std::memcpy(scene.Name, home.data(), std::min(home.size(), size_t{9}));
    }
}
void Campaign::initializeSceneAnimation(int scene)
{
    for (auto& event : state_->sceneEvents[scene])
        if (event[7] < event[6]) event[5] = event[7] + (event[8] * 2) % (event[6] - event[7] + 2);
}
void Campaign::setMagicAttack(int magic, int level, int value) { state_->magics[magic].Attack[level] = value; }
void Campaign::setSceneEntryCondition(int scene, int condition) { state_->scenes[scene].EnCondition = condition; }
void Campaign::clearPartySlot(int slot) { state_->teamList[slot] = -1; }
void Campaign::setMagicMoveDistance(int magic, int level, int value) { state_->magics[magic].MoveDistance[level] = value; }
void Campaign::setMagicAttackDistance(int magic, int level, int value) { state_->magics[magic].AttDistance[level] = value; }
void Campaign::setMagicArea(int magic, int value) { state_->magics[magic].AttAreaType = value; }
void Campaign::setItemMagic(int item, int magic) { state_->items[item].Magic = magic; }
void Campaign::setItemPracticeRole(int item, int role) { state_->items[item].OnlyPracRole = role; }
void Campaign::consumeShopStock(int shop, int slot) { --state_->shops[shop].Amount[slot]; }
void Campaign::setExperienceRate(double value) { state_->expRate = value; }
void Campaign::setProgressBattle(int value) { state_->semiRealTime = value; }
void Campaign::setMaximumGrowth(int value) { state_->maxAddPro = value; }
void Campaign::setGrowthMode(GrowthMode mode) { growthModeName(mode); state_->ruleConfig.growthMode = mode; }
void Campaign::setGrowthMaxPriority(GrowthMaxPriority priority) { growthMaxPriorityName(priority); state_->ruleConfig.growthMaxPriority = priority; }
int Campaign::heal(int actor, int recipient) { return battleRules(policy()).heal(policy(), state_->roles[actor], state_->roles[recipient]); }
int Campaign::detox(int actor, int recipient) { return battleRules(policy()).detox(policy(), state_->roles[actor], state_->roles[recipient]); }
int Campaign::poison(int actor, int recipient) { return battleRules(policy()).poison(policy(), state_->roles[actor], state_->roles[recipient]); }
void Campaign::paySkillCost(int role, BattleSkill skill) { battleRules(policy()).paySkillCost(policy(), state_->roles[role], skill); }
int Campaign::beginStrike(int role, int slot, int level) { return battleRules(policy()).beginStrike(policy(), state_->roles[role], slot, level); }
void Campaign::finishStrike(int role, int slot) { battleRules(policy()).finishStrike(policy(), state_->roles[role], slot); }
void Campaign::finishAttack(int role) { battleRules(policy()).finishAttack(state_->roles[role]); }
int Campaign::advanceRoleLevels(int role) { return kysppc::advanceRoleLevels(policy(), state_->roles[role]); }
bool Campaign::rollStartingStats(const std::string& name)
{
    auto stats = mods::active(policy()).createStartingStats(state_->roles[0], name,
        [this](int bound) { return rulesRandomDraw(policy(), bound); });
    return mods::active(policy()).applySpecialStartingStats(state_->roles[0], name) || stats.fixed;
}
void Campaign::startGrowthCampaign(uint32_t seed) { rules::growth::startCampaign(policy(), state_->roles, seed); }
void Campaign::finishCharacterCreation(const std::string& name)
{
    mods::active(policy()).finishCharacterCreation(*this, content_, name, random_->state());
}
bool Campaign::canEquip(int rnum, int inum) const
{
    const auto signof = [](int value) { return (value > 0) - (value < 0); };
    if (rnum < 0 || rnum >= state_->roleCount || inum < 0 || inum >= state_->itemCount) return false;
    bool result = true;
    if (signof(state_->items[inum].NeedMP) * state_->roles[rnum].MaxMP < state_->items[inum].NeedMP)
    {
        result = false;
    }
    if (signof(state_->items[inum].NeedAttack) * state_->roles[rnum].Attack < state_->items[inum].NeedAttack)
    {
        result = false;
    }
    if (signof(state_->items[inum].NeedSpeed) * state_->roles[rnum].Speed < state_->items[inum].NeedSpeed)
    {
        result = false;
    }
    if (signof(state_->items[inum].NeedUsePoi) * state_->roles[rnum].UsePoi < state_->items[inum].NeedUsePoi)
    {
        result = false;
    }
    if (signof(state_->items[inum].NeedMedicine) * state_->roles[rnum].Medicine < state_->items[inum].NeedMedicine)
    {
        result = false;
    }
    if (signof(state_->items[inum].NeedMedPoi) * state_->roles[rnum].MedPoi < state_->items[inum].NeedMedPoi)
    {
        result = false;
    }
    if (signof(state_->items[inum].NeedFist) * state_->roles[rnum].Fist < state_->items[inum].NeedFist)
    {
        result = false;
    }
    if (signof(state_->items[inum].NeedSword) * state_->roles[rnum].Sword < state_->items[inum].NeedSword)
    {
        result = false;
    }
    if (signof(state_->items[inum].NeedKnife) * state_->roles[rnum].Knife < state_->items[inum].NeedKnife)
    {
        result = false;
    }
    if (signof(state_->items[inum].NeedUnusual) * state_->roles[rnum].Unusual < state_->items[inum].NeedUnusual)
    {
        result = false;
    }
    if (signof(state_->items[inum].NeedHidWeapon) * state_->roles[rnum].HidWeapon < state_->items[inum].NeedHidWeapon)
    {
        result = false;
    }
    if (signof(state_->items[inum].NeedAptitude) * state_->roles[rnum].Aptitude < state_->items[inum].NeedAptitude)
    {
        result = false;
    }
    // 内力性质
    if (state_->roles[rnum].MPType < 2 && state_->items[inum].NeedMPType < 2)
    {
        if (state_->roles[rnum].MPType != state_->items[inum].NeedMPType)
        {
            result = false;
        }
    }
    // 专用人物
    if (state_->items[inum].OnlyPracRole >= 0 && result)
    {
        result = (state_->items[inum].OnlyPracRole == rnum);
    }
    // 武功槽满
    int r = 0;
    for (int i = 0; i < 10; i++)
    {
        if (state_->roles[rnum].Magic[i] > 0)
        {
            r++;
        }
    }
    if (r >= 10 && state_->items[inum].Magic > 0)
    {
        result = false;
    }
    // 已有该武功且未满级
    for (int i = 0; i < 10; i++)
    {
        if (state_->roles[rnum].Magic[i] == state_->items[inum].Magic && state_->roles[rnum].MagLevel[i] < 900)
        {
            result = true;
            break;
        }
    }
    return result;
}

void Campaign::rearrangeInventory(int sort)
{
    std::vector<int> item(content_.maxItemAmount, -1);
    std::vector<int> amount(726, 0);
    int p = 0;
    for (int i = 0; i < content_.maxItemAmount; i++)
    {
        if (state_->inventory[i].Number >= 0 && state_->inventory[i].Amount > 0)
        {
            if (amount[state_->inventory[i].Number] == 0) { item[p++] = state_->inventory[i].Number; }
            amount[state_->inventory[i].Number] += state_->inventory[i].Amount;
        }
    }
    if (sort == 0)
    {
        for (int i = 0; i < content_.maxItemAmount; i++)
        {
            if (i < p)
            {
                state_->inventory[i].Number = item[i];
                state_->inventory[i].Amount = amount[item[i]];
            }
            else
            {
                state_->inventory[i].Number = -1;
                state_->inventory[i].Amount = 0;
            }
        }
    }
    else
    {
        for (int i = 0; i < content_.maxItemAmount; i++)
        {
            state_->inventory[i].Number = -1;
            state_->inventory[i].Amount = 0;
        }
        int j = 0;
        for (int i = 0; i < (int)amount.size(); i++)
        {
            if (amount[i] > 0)
            {
                state_->inventory[j].Number = i;
                state_->inventory[j].Amount = amount[i];
                j++;
            }
        }
    }
}

void Campaign::removePartyMember(int rnum)
{
    int16_t newlist[6];
    int p = 0;
    for (int i = 0; i < 6; i++)
    {
        newlist[i] = -1;
        if (state_->teamList[i] != rnum)
        {
            newlist[p++] = state_->teamList[i];
        }
    }
    memcpy(state_->teamList, newlist, sizeof(state_->teamList));
}

bool Campaign::isPartyMember(int role) const
{
    return std::find(std::begin(state_->teamList), std::end(state_->teamList), role) != std::end(state_->teamList);
}

std::vector<TItemList> Campaign::addPartyMember(int role)
{
    std::vector<TItemList> received;
    for (auto& member : state_->teamList)
        if (member < 0)
        {
            member = role;
            auto& record = state_->roles[role];
            for (int slot = 0; slot < 4; ++slot)
            {
                if (record.TakingItem[slot] >= 0 && record.TakingItemAmount[slot] <= 0)
                    record.TakingItemAmount[slot] = 1;
                if (record.TakingItem[slot] >= 0 && record.TakingItemAmount[slot] > 0)
                {
                    received.push_back({record.TakingItem[slot], record.TakingItemAmount[slot]});
                    changeItemQuantity(record.TakingItem[slot], record.TakingItemAmount[slot]);
                    record.TakingItem[slot] = -1;
                    record.TakingItemAmount[slot] = 0;
                }
            }
            break;
        }
    return received;
}

void Campaign::changeItemQuantity(int inum, int amount)
{
    if (amount == 0)
    {
        return;
    }
    int i = 0;
    while (i < content_.maxItemAmount && state_->inventory[i].Number >= 0)
    {
        if (state_->inventory[i].Number == inum)
        {
            int previousAmount = state_->inventory[i].Amount;
            state_->inventory[i].Amount += amount;
            if (state_->inventory[i].Amount < 0 && amount >= 0)
            {
                state_->inventory[i].Amount = 32767;
            }
            if (state_->inventory[i].Amount < 0 && amount < 0)
            {
                state_->inventory[i].Amount = 0;
            }
            // Quest handovers must not leave an unowned weapon/armor granting
            // bonuses. Only an actual last-unit removal changes these links;
            // existing save inconsistencies and practice books stay untouched.
            if (amount < 0 && previousAmount > 0 && state_->inventory[i].Amount == 0 && inum >= 0 && inum < static_cast<int>(std::size(state_->items)) && state_->items[inum].ItemType == 1)
            {
                for (auto& role : state_->roles)
                {
                    for (auto& equipped : role.Equip)
                    {
                        if (equipped == inum)
                        {
                            equipped = -1;
                        }
                    }
                }
                state_->items[inum].User = -1;
            }
            break;
        }
        i++;
    }
    if (i < content_.maxItemAmount && state_->inventory[i].Number < 0)
    {
        state_->inventory[i].Number = inum;
        state_->inventory[i].Amount = amount;
    }
    rearrangeInventory(0);
}

void Campaign::learnMagic(int rnum, int magicnum)
{
    for (int i = 0; i < 10; i++)
    {
        if (state_->roles[rnum].Magic[i] <= 0 || state_->roles[rnum].Magic[i] == magicnum)
        {
            if (state_->roles[rnum].Magic[i] > 0)
            {
                state_->roles[rnum].MagLevel[i] += 100;
            }
            state_->roles[rnum].Magic[i] = magicnum;
            if (state_->roles[rnum].MagLevel[i] > 999)
            {
                state_->roles[rnum].MagLevel[i] = 999;
            }
            break;
        }
    }
}

void Campaign::changePersonalItemQuantity(int rnum, int inum, int amount)
{
    rules::growth::checkPersonalItemWrite(content_, state_->roles[rnum], rnum);
    int found = 0;
    for (int i = 0; i < 4; i++)
    {
        if (state_->roles[rnum].TakingItem[i] == inum)
        {
            state_->roles[rnum].TakingItemAmount[i] += amount;
            found = 1;
            break;
        }
    }
    if (!found)
    {
        for (int i = 0; i < 4; i++)
        {
            if (state_->roles[rnum].TakingItem[i] == -1)
            {
                state_->roles[rnum].TakingItem[i] = inum;
                state_->roles[rnum].TakingItemAmount[i] = amount;
                break;
            }
        }
    }
    for (int i = 0; i < 4; i++)
    {
        if (state_->roles[rnum].TakingItemAmount[i] <= 0)
        {
            state_->roles[rnum].TakingItem[i] = -1;
            state_->roles[rnum].TakingItemAmount[i] = 0;
        }
    }
}

void Campaign::assignEquipment(int role, int itemNumber)
{
    auto& item = state_->items[itemNumber];
    auto& recipient = state_->roles[role];
    if (item.ItemType == 1)
    {
        const int slot = item.EquipType >= 0 && item.EquipType <= 1 ? item.EquipType : 0;
        if (item.User >= 0) state_->roles[item.User].Equip[slot] = -1;
        if (recipient.Equip[slot] >= 0) state_->items[recipient.Equip[slot]].User = -1;
        recipient.Equip[slot] = itemNumber;
    }
    else
    {
        if (item.User >= 0) state_->roles[item.User].PracticeBook = -1;
        if (recipient.PracticeBook >= 0) state_->items[recipient.PracticeBook].User = -1;
        recipient.PracticeBook = itemNumber;
    }
    item.User = role;
}

int Campaign::healPartyMember(int actor, int recipient)
{
    const int injury = state_->roles[recipient].Hurt;
    const int amount = heal(actor, recipient);
    events_->emplace_back(PartySkillEffectEvent{PartySkill::Medicine, recipient, state_->roles[recipient],
        amount, injury - state_->roles[recipient].Hurt});
    return amount;
}
int Campaign::detoxPartyMember(int actor, int recipient)
{
    const int amount = detox(actor, recipient);
    events_->emplace_back(PartySkillEffectEvent{PartySkill::Detox, recipient, state_->roles[recipient], amount, 0});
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

ActionResult Campaign::usePartySkill(const UsePartySkillAction& action)
{
    if (action.skill < PartySkill::Medicine || action.skill > PartySkill::Detox) return rejectAction("Unknown party skill");
    if (action.actor < 0 || action.actor >= state_->roleCount || action.recipient < 0 || action.recipient >= state_->roleCount ||
        !isPartyMember(action.actor) || !isPartyMember(action.recipient)) return rejectAction("Choose party members as actor and recipient");
    const int amount = action.skill == PartySkill::Medicine ? healPartyMember(action.actor, action.recipient)
        : detoxPartyMember(action.actor, action.recipient);
    return {true, amount > 0 ? ActionStatus::Completed : ActionStatus::NoEffect, {}};
}

namespace
{
ActionResult evaluateSettingValue(RuleView inputs, const ChangeGameSettingAction& action)
{
    int maximum = 1, minimum = 0;
    switch (action.setting)
    {
    case GameSetting::ExperienceRate: minimum = 1; maximum = 100; break;
    case GameSetting::ProgressBattle:
    case GameSetting::MaximumGrowth: break;
    case GameSetting::GrowthMode:
    case GameSetting::GrowthPriority:
        if (!hasConfigurableGrowth(inputs)) return rejectAction("This mod does not offer configurable growth");
        maximum = action.setting == GameSetting::GrowthMode ? 3 : 1;
        break;
    default: return rejectAction("Unknown gameplay setting");
    }
    if (action.value < minimum || action.value > maximum) return rejectAction("Gameplay setting value is out of range");
    return {};
}
}
ActionResult evaluateGameSetting(const ExplorationView& inputs, const ChangeGameSettingAction& action)
{
    // Scheduler and growth choices are campaign settings, changed only between
    // operations. A pending battle/script cannot change rules underneath itself.
    if (inputs.state.control.location == 2 || hasAutomaticWork(inputs.state) || needsGameInput(inputs.state))
        return rejectAction("Finish the active inputs operation before changing gameplay settings");
    return evaluateSettingValue(inputs, action);
}
ActionResult Campaign::changeSetting(const ChangeGameSettingAction& action)
{
    const auto validation = evaluateSettingValue(policy(), action);
    if (!validation.accepted) return validation;
    switch (action.setting)
    {
    case GameSetting::ExperienceRate: setExperienceRate(action.value); break;
    case GameSetting::ProgressBattle: setProgressBattle(action.value); break;
    case GameSetting::MaximumGrowth: setMaximumGrowth(action.value); break;
    case GameSetting::GrowthMode: setGrowthMode(static_cast<GrowthMode>(action.value)); break;
    case GameSetting::GrowthPriority: setGrowthMaxPriority(static_cast<GrowthMaxPriority>(action.value)); break;
    }
    return {};
}

} // namespace kysppc
