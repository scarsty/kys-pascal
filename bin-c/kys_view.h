#pragma once

namespace kysppc
{

struct GameState;
struct GameContent;

// A borrowed, read-only view of the live owner. Queries do not need mutation
// internals, adapter state or a serialized observation to inspect the game.
struct GameView
{
    const GameState& state;
    const GameContent& content;
    const bool& legacySaveLineage;
};

} // namespace kysppc
