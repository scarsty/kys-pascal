#pragma once

#include "kys_state.h"
#include "kys_content.h"
#include "kys_view.h"
#include "SimpleCC.h"
#include <chrono>

// Internal procedural execution context. Never selected through process globals.

struct GameRuntime
{
    SimpleCC sccS2T, sccT2S;
    bool sccS2TLoaded = false, sccT2SLoaded = false;
    int16_t linex[480 * 480]{};
    int16_t liney[480 * 480]{};
    int PathCost[480][480]{};
    int nowstep = 0;
    std::vector<TPosition> movetable;
    std::vector<PresentationEvent> presentationEvents;
    std::weak_ptr<const BattleMapImage> battlePresentationMap;
    bool legacySaveLineage = false;
    std::chrono::steady_clock::time_point clockOrigin = std::chrono::steady_clock::now();
    GameState state;
    GameContent content;
    operator GameView() const { return {state, content, legacySaveLineage}; }
};


// Temporary access for procedural callers during the coordinated cutover.
// It never installs or swaps an active process-wide game.
#include "kys_backend.h"
struct GameAccess
{
    static GameRuntime& runtime(Game& game) { return *game.runtime_; }
};
