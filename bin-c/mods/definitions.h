#pragma once

#include "mod.h"

namespace kysppc
{
struct PartyExecution;

namespace mods
{
const Definition& base();
const Definition& xiaozhu();
const Definition& dragon();
const Definition& tianshuQixia();
const Definition& boluoSanguo();
const Definition& xiaomeng();
const Definition& zaizhan();
const Definition& ptt();
const Definition& weizheng();
const Definition& tianshuJie();
const Definition& shakeWorld();
const Definition& zhenlong();
const Definition& wenqing();
const Definition& other();
const Definition& unspecified(int version);

// The base game and MODVersion=100 share these character setup bonuses.
bool applyBaseStartingStats(TRole& role, const std::string& name);
void applyBaseCharacterSetup(PartyExecution game, const std::string& name);
}    //namespace mods

} // namespace kysppc
