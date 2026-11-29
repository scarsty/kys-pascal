#pragma once

#include "kys_types.h"
#include "kys_game.h"
#include <vector>

namespace kysppc
{
struct ExplorationView;
struct BattleStateView;

struct GameStateView;

// Query-local scratch. Asking for choices never writes a live BField layer.
struct BattleSelection
{
    int16_t distance[64][64]{};
    int16_t initialRange[64][64]{};
    int16_t adjacent[64][64]{};
};
BattleSelection buildBattleSelection(BattleStateView state, int actor, BattleSelectionMode mode, int step);
std::vector<int> inventorySlots(const GameStateView& state, int itemType = 100);
std::vector<BattleAutoMode> battleAutoModeChoices(BattleStateView state);
std::vector<int> learnedMagicSlots(const GameStateView& state, int role);

struct WorldStepEvaluation { bool passable; int16_t inShip; };
WorldStepEvaluation evaluateWorldStep(const ExplorationView& game, int x, int y);
bool worldPathTilePassable(const ExplorationView& game, int x, int y);
bool checkCanEnter(const ExplorationView& game, int scene);
bool sceneTilePassable(const ExplorationView& game, int scene, int x, int y);
bool canWalkInScene(const ExplorationView& game, int x, int y);
bool canWalkInScene(const ExplorationView& game, int fromX, int fromY, int x, int y);

struct BattleEffectMask { int16_t cells[64][64]{}; };
BattleEffectMask buildBattleEffectMask(BattleStateView state, int originX, int originY, int aimX, int aimY,
    int area, int step, int radius = 0);

} // namespace kysppc
