#pragma once

namespace kysppc
{
struct GameRuntime;
int effectMedcine(GameRuntime& game, int actor, int recipient);
int effectMedPoison(GameRuntime& game, int actor, int recipient);

} // namespace kysppc
