#include "kys_campaign.h"
#include "kys_rule_execution.h"
#include "mods/mod.h"
#include "rules/growth_state.h"
#include "kys_queries.h"
#include <algorithm>
#include <cstring>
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

} // namespace kysppc
