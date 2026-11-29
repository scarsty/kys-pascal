#pragma once
#include "kys_campaign.h"
#include "kys_view.h"
#include <algorithm>
#include <iterator>
namespace kysppc
{
inline bool isPartyMember(const GameStateView& state, int role)
{
    return std::find(std::begin(state.campaign.teamList), std::end(state.campaign.teamList), role) != std::end(state.campaign.teamList);
}
} // namespace kysppc
