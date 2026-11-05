#pragma once

namespace kysppc
{
struct GameRuntime;
int effectMedcine(GameRuntime& game, int actor, int recipient);
int effectMedPoison(GameRuntime& game, int actor, int recipient);
int eatOneItem(GameRuntime& game, int role, int item, int times = 1);

} // namespace kysppc
