#pragma once

#include <memory>

namespace kysppc
{

struct GameState;
struct GameContent;
struct BattleMapImage;

// Rebuilt or cached from campaign state; excluded from content and saves.
struct CampaignDerivedData
{
    short entrance[480][480]{};
    std::weak_ptr<const BattleMapImage> battlePresentationMap;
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
