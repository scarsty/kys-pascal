#pragma once

#include "kys_state.h"
#include "kys_content.h"
#include "kys_view.h"
#include "kys_text.h"
#include <chrono>

namespace kysppc
{

// Internal procedural execution context. Never selected through process globals.

struct GameRuntime
{
    ChineseConversion conversion;
    std::vector<PresentationEvent> presentationEvents;
    std::weak_ptr<const BattleMapImage> battlePresentationMap;
    bool legacySaveLineage = false;
    std::chrono::steady_clock::time_point clockOrigin = std::chrono::steady_clock::now();
    GameState state;
    GameContent content;
    CampaignDerivedData derived;
    operator GameView() const { return {state, content, derived, legacySaveLineage}; }
};

} // namespace kysppc
