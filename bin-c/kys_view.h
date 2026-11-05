#pragma once

namespace kysppc
{

struct GameState;
struct GameContent;

// Rebuilt from campaign scene records; excluded from content and saves.
struct CampaignDerivedData
{
    short entrance[480][480]{};
};

// A borrowed, read-only view of the live owner. Queries do not need mutation
// internals, adapter state or a serialized observation to inspect the game.
struct GameView
{
    const GameState& state;
    const GameContent& content;
    const CampaignDerivedData& derived;
    const bool& legacySaveLineage;
};

} // namespace kysppc
