#pragma once
#include "kys_campaign_data.h"
#include "kys_game.h"
#include <memory>
#include <string_view>

namespace kysppc
{
struct GameRuntime;
struct RuleExecution;
class LegacyCampaignAccess;
namespace rules { class RemakeCombatRules; class DragonCombat; }

// Scalar role mechanics exclude inventory, equipment, books and magic identities.
enum class RoleStat
{
    IncLife, Sexual, Level, Exp, CurrentHP, MaxHP, Hurt, Poison, PhyPower,
    ExpForMakeItem, MPType, CurrentMP, MaxMP, Attack, Speed, Defence, Medicine,
    UsePoi, MedPoi, DefPoi, Fist, Sword, Knife, Unusual, HidWeapon, Knowledge,
    Ethics, AttPoi, AttTwice, Repute, Aptitude, ExpForBook
};

class Campaign
{
public:
    explicit Campaign(const GameContent& content);
    ~Campaign();
    Campaign(const Campaign&) = delete;
    Campaign& operator=(const Campaign&) = delete;
    const CampaignData& view() const { return *state_; }
    int itemQuantity(int item) const;
    void changeItemQuantity(int item, int amount);
    void changePersonalItemQuantity(int role, int item, int amount);
    bool isPartyMember(int role) const;
    std::vector<TItemList> addPartyMember(int role);
    void removePartyMember(int role);
    void learnMagic(int role, int magic);
    void setMagicSlot(int role, int slot, int magic, int level);
    bool canEquip(int role, int item) const;
    ActionResult equip(const UseItemAction& action);
    int applyItem(int role, int item, int times = 1);
    void setRoleStat(int role, RoleStat stat, int value);
    void changeRoleStat(int role, RoleStat stat, int amount);
    void nameCharacter(std::string_view name, std::string_view home, bool renameHome);
    void copyRole(int destination, int source);
    void initializeSceneAnimation(int scene);
    void setMagicAttack(int magic, int level, int value);
    void setMagicMoveDistance(int magic, int level, int value);
    void setMagicAttackDistance(int magic, int level, int value);
    void setMagicArea(int magic, int value);
    void setItemMagic(int item, int magic);
    void setItemPracticeRole(int item, int role);
    void consumeShopStock(int shop, int slot);
    void setExperienceRate(double value);
    void setProgressBattle(int value);
    void setMaximumGrowth(int value);
    void setGrowthMode(GrowthMode mode);
    void setGrowthMaxPriority(GrowthMaxPriority priority);
    void restoreRuleState(RuleRuntimeState rules);

    // The policy receives only the mutable roles involved in this operation.
    // Runtime is a temporary migration collaborator, never retained by Campaign.
    int heal(RuleExecution game, int actor, int recipient);
    int detox(RuleExecution game, int actor, int recipient);
    int poison(RuleExecution game, int actor, int recipient);
    void paySkillCost(RuleExecution game, int role, BattleSkill skill);
    int beginStrike(RuleExecution game, int role, int slot, int level);
    void finishStrike(RuleExecution game, int role, int slot);
    void finishAttack(RuleExecution game, int role);
    int advanceRoleLevels(RuleExecution game, int role);
    bool rollStartingStats(RuleExecution game, const std::string& name);
    void startGrowthCampaign(const GameView& game, uint32_t seed);
private:
    const GameContent& content_;
    std::unique_ptr<CampaignData> state_;
    void restore(const GameState& snapshot);
    void rearrangeInventory(int sort);
    void assignEquipment(int role, int item);
    TRole& policyRole(int role) { return state_->roles[role]; }
    friend struct GameRuntime;
    friend struct GameFixtureAccess;
    friend class LegacyCampaignAccess;
    friend class rules::RemakeCombatRules;
    friend class rules::DragonCombat;
};
} // namespace kysppc
