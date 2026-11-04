#pragma once

struct GameView;

#include "kys_state.h"
#include <vector>

// Query-local scratch. Asking for choices never writes a live BField layer.
struct BattleSelection
{
    int16_t distance[64][64]{};
    int16_t initialRange[64][64]{};
    int16_t adjacent[64][64]{};
};
BattleSelection BuildBattleSelection(const GameState& state, int actor, int mode, int step);
std::vector<int> InventorySlots(const GameState& state, int itemType = 100);
std::vector<BattleAutoMode> BattleAutoModeChoices(const GameState& state);
std::vector<int> LearnedMagicSlots(const GameState& state, int role);

struct GameRuntime;
struct WorldStepEvaluation { bool passable; int16_t inShip; };
WorldStepEvaluation EvaluateWorldStep(const GameView& game, int x, int y);
bool WorldPathTilePassable(const GameView& game, int x, int y);
bool CheckCanEnter(const GameView& game, int scene);
bool SceneTilePassable(const GameView& game, int scene, int x, int y);
bool CanWalkInScene(const GameView& game, int x, int y);
bool CanWalkInScene(const GameView& game, int fromX, int fromY, int x, int y);
bool CanEquip(const GameView& game, int role, int item);

struct BattleEffectMask { int16_t cells[64][64]{}; };
BattleEffectMask BuildBattleEffectMask(const GameState& state, int originX, int originY, int aimX, int aimY,
    int area, int step, int radius = 0);
