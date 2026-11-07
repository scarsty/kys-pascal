#pragma once

#include "kys_state.h"
#include "kys_types.h"
#include <vector>

namespace kysppc
{
struct GameState;
struct GameStateView;
struct GameView;

// Query-local scratch. Asking for choices never writes a live BField layer.
struct BattleSelection
{
    int16_t distance[64][64]{};
    int16_t initialRange[64][64]{};
    int16_t adjacent[64][64]{};
};
BattleSelection buildBattleSelection(const GameStateView& state, int actor, BattleSelectionMode mode, int step);
std::vector<int> inventorySlots(const GameStateView& state, int itemType = 100);
std::vector<BattleAutoMode> battleAutoModeChoices(const GameStateView& state);
std::vector<int> learnedMagicSlots(const GameStateView& state, int role);

struct GameRuntime;
struct WorldStepEvaluation { bool passable; int16_t inShip; };
WorldStepEvaluation evaluateWorldStep(const GameView& game, int x, int y);
bool worldPathTilePassable(const GameView& game, int x, int y);
bool checkCanEnter(const GameView& game, int scene);
bool sceneTilePassable(const GameView& game, int scene, int x, int y);
bool canWalkInScene(const GameView& game, int x, int y);
bool canWalkInScene(const GameView& game, int fromX, int fromY, int x, int y);
bool canEquip(const GameView& game, int role, int item);

struct BattleEffectMask { int16_t cells[64][64]{}; };
BattleEffectMask buildBattleEffectMask(const GameStateView& state, int originX, int originY, int aimX, int aimY,
    int area, int step, int radius = 0);

} // namespace kysppc
