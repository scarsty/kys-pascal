#pragma once

#include "kys_presentation_events.h"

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
    bool legacySaveLineage = false;
    std::chrono::steady_clock::time_point clockOrigin = std::chrono::steady_clock::now();
    GameState state;
private:
    GameContent contentStorage_;
    friend class Game;
    friend struct GameFixtureAccess;
public:
    const GameContent& content = contentStorage_;
    GameRuntime() = default;
    GameRuntime(const GameRuntime&) = delete;
    GameRuntime& operator=(const GameRuntime&) = delete;
    CampaignDerivedData derived;
    operator GameView() const { return {state, content, derived, legacySaveLineage}; }
};

} // namespace kysppc
