#pragma once

#include "kys_rules.h"

namespace kysppc
{
struct GameRuntime;
struct RuleExecution;

// Regression tests exercise pure effects directly. Production uses the common
// interfaces; all profile-specific integration lives in this module.
namespace rules::dragon_dos12
{
struct HitContext
{
    int attackEquipment = 0, defenceEquipment = 0, weaponMatch = 0;
    int attackKnowledge = 0, defenceKnowledge = 0, distance = 1;
};

void rollStartingStats(TRole&, const RulesRandom&);
int effectiveLevel(const TRole&, const TMagic&, int trainedLevel);
void payMagicCost(TRole&, const TMagic&, int effectiveLevel);
int levelUp(RuleExecution game, TRole&, const RulesRandom&, int roleIndex = -1);
int hpDamage(const TRole&, const TRole&, const TMagic&, int effectiveLevel,
    const HitContext&, const RulesRandom&);
int applyHpHit(RuleExecution game, TRole&, TRole&, const TMagic&, int trainedLevel, const HitContext&,
    int16_t& experience, const RulesRandom&);
int applyMpHit(RuleExecution game, TRole&, TRole&, const TMagic&, int trainedLevel, const RulesRandom&);
int usePoison(RuleExecution game, const TRole&, TRole&);
int detox(const TRole&, TRole&, const RulesRandom&);
int heal(TRole&, TRole&, const RulesRandom&);
int hiddenWeapon(RuleExecution game, const TRole&, TRole&, const TItem&, const RulesRandom&);
void rest(RuleExecution game, TRole&, int remainingSteps, const RulesRandom&);
void roundStatus(RuleExecution game, TRole&, bool dead);
}    //namespace rules::dragon_dos12

} // namespace kysppc
