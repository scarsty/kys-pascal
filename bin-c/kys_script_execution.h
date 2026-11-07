#pragma once
#include "kys_party_execution.h"
#include "kys_script.h"
#include "kys_exploration.h"
#include "kys_battle_execution.h"
#include <chrono>

namespace kysppc
{
struct ScriptTransfer
{
    std::optional<int> location;
    std::optional<ScriptInvocation> invocation;
};

// Opcode execution has domain operations, a read-only projection and output.
// Scheduling and mode/invocation handoffs are applied by Game at the boundary.
struct ScriptExecution : PartyExecution
{
    ScriptMachine& scripts;
    Exploration& exploration;
    BattleSystem& battle;
    const std::chrono::steady_clock::time_point& clockOrigin;
    ScriptTransfer transfer;
    ScriptExecution(GameView view, Campaign& records, GameplayRandom& rng,
        std::vector<PresentationEvent>& events, ScriptMachine& machine,
        Exploration& world, BattleSystem& combat,
        const std::chrono::steady_clock::time_point& clock)
        : PartyExecution(view, records, rng, events), scripts(machine),
          exploration(world), battle(combat), clockOrigin(clock) {}
};
}
