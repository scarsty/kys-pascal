#pragma once

#include "kys_state.h"
#include "kys_content.h"
#include "SimpleCC.h"

// Internal procedural execution context. Never selected through process globals.
struct GameFrontend;

struct GameRuntime
{
    GameFrontend* frontend = nullptr;
    SimpleCC sccS2T, sccT2S;
    bool sccS2TLoaded = false, sccT2SLoaded = false;
    int16_t linex[480 * 480]{};
    int16_t liney[480 * 480]{};
    int PathCost[480][480]{};
    int nowstep = 0;
    std::vector<TPosition> movetable;
    std::vector<PresentationEvent> presentationEvents;
    bool legacySaveLineage = false;
    GameState state;
    GameContent content;
};


// Temporary access for procedural callers during the coordinated cutover.
// It never installs or swaps an active process-wide game.
#include "kys_backend.h"
struct GameAccess
{
    static GameRuntime& runtime(Game& game) { return *game.runtime_; }
};
