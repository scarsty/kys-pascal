#pragma once

#include "kys_game.h"
#include "kys_queries.h"

namespace kysppc
{

struct GuiBattleAim
{
    int actor = 0, originX = 0, originY = 0, range = 0, area = 0, radius = 0;
    BattleSelection selection;
};
struct GuiBattleAimResult { bool accepted = false; int x = 0, y = 0; };

} // namespace kysppc
