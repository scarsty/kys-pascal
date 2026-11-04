#pragma once

#include "kys_game.h"
#include "kys_queries.h"

struct GameRuntime;
int SelectTeamMembers(GameRuntime& game);
BattleCommand SelectGuiBattleCommand(GameRuntime& game, int actor);
int BattleMenu(GameRuntime& game, int actor);
int SelectMagic(GameRuntime& game, int role);
bool TeamModeMenu(GameRuntime& game, std::vector<BattleAutoMode>& choices);

struct GuiBattleAim
{
    int actor = 0, originX = 0, originY = 0, range = 0, area = 0, radius = 0;
    BattleSelection selection;
};
struct GuiBattleAimResult { bool accepted = false; int x = 0, y = 0; };
GuiBattleAimResult SelectGuiBattleAim(GameRuntime& game, const GuiBattleAim& request);
