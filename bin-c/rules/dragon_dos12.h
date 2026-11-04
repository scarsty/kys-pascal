#pragma once

struct GameRuntime;

#include "kys_rules.h"

// Regression tests exercise pure effects directly. Production uses the common
// interfaces; all profile-specific integration lives in this module.
namespace rules::dragon_dos12
{
struct HitContext
{
    int attackEquipment = 0, defenceEquipment = 0, weaponMatch = 0;
    int attackKnowledge = 0, defenceKnowledge = 0, distance = 1;
};

void RollStartingStats(TRole&, const RulesRandom&);
int EffectiveLevel(const TRole&, const TMagic&, int trainedLevel);
void PayMagicCost(TRole&, const TMagic&, int effectiveLevel);
int LevelUp(GameRuntime& game, TRole&, const RulesRandom&, int roleIndex = -1);
int HpDamage(const TRole&, const TRole&, const TMagic&, int effectiveLevel,
    const HitContext&, const RulesRandom&);
int ApplyHpHit(GameRuntime& game, TRole&, TRole&, const TMagic&, int trainedLevel, const HitContext&,
    int16_t& experience, const RulesRandom&);
int ApplyMpHit(GameRuntime& game, TRole&, TRole&, const TMagic&, int trainedLevel, const RulesRandom&);
int UsePoison(GameRuntime& game, const TRole&, TRole&);
int Detox(const TRole&, TRole&, const RulesRandom&);
int Heal(TRole&, TRole&, const RulesRandom&);
int HiddenWeapon(GameRuntime& game, const TRole&, TRole&, const TItem&, const RulesRandom&);
void Rest(GameRuntime& game, TRole&, int remainingSteps, const RulesRandom&);
void RoundStatus(GameRuntime& game, TRole&, bool dead);
}    //namespace rules::dragon_dos12
