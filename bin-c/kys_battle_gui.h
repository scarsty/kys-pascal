#pragma once

#include "kys_game.h"
#include "kys_queries.h"

struct GuiContext;
int SelectTeamMembers(GuiContext& game);
BattleCommand SelectGuiBattleCommand(GuiContext& game, int actor);
int BattleMenu(GuiContext& game, int actor);
int SelectMagic(GuiContext& game, int role);
bool TeamModeMenu(GuiContext& game, std::vector<BattleAutoMode>& choices);

struct GuiBattleAim
{
    int actor = 0, originX = 0, originY = 0, range = 0, area = 0, radius = 0;
    BattleSelection selection;
};
struct GuiBattleAimResult { bool accepted = false; int x = 0, y = 0; };
GuiBattleAimResult SelectGuiBattleAim(GuiContext& game, const GuiBattleAim& request);
