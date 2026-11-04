#pragma once
struct GameRuntime;
int EffectMedcine(GameRuntime& game, int actor, int recipient);
int EffectMedPoison(GameRuntime& game, int actor, int recipient);
int EatOneItem(GameRuntime& game, int role, int item, int times = 1);
