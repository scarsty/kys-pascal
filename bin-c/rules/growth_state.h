#pragma once

#include "kys_rules.h"
#include <span>

namespace kysppc
{
struct GameRuntime;

// DOS-compatible metadata in existing role words; no runtime state or save footer.
namespace rules::growth
{
bool hasSeed(const TRole& hero);
uint32_t readSeed(const TRole& hero);
void writeSeed(TRole& hero, uint32_t seed);
void prepareLoadedRoles(GameRuntime& game, std::span<TRole> roles);
void startCampaign(GameRuntime& game, std::span<TRole> roles, uint32_t seed);
bool hasHalf(const TRole& role);
void storeHalf(TRole& role, bool half);
int fixedDraw(uint32_t seed, int roleIndex, int targetLevel, int group, int bound);
void checkPersonalItemWrite(GameRuntime& game, int roleIndex);
}

} // namespace kysppc
