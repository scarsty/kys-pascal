#pragma once

namespace kysppc
{
struct GameRuntime;
struct PartyExecution;
int effectMedcine(PartyExecution game, int actor, int recipient);
int effectMedPoison(PartyExecution game, int actor, int recipient);

} // namespace kysppc
