#pragma once
#include "kys_party_execution.h"
#include "kys_battle.h"
#include "kys_campaign.h"
#include "kys_script.h"
#include "kys_presentation_events.h"
namespace kysppc
{
struct BattleScriptReturn { size_t depth; bool victory; int winJump, lossJump; };
struct BattleTransfer
{
    std::optional<int> location, item, actor;
    std::optional<ScriptInvocation> script;
    std::optional<BattleScriptReturn> returned;
};
// A single battle operation borrows read-only game input. It can mutate only
// Campaign through domain methods and BattleSystem through its own boundary.
struct BattleExecution : PartyExecution
{
    BattleSystem& battle;
    size_t scriptDepth;
    BattleTransfer transfer;
    BattleExecution(GameView view, Campaign& records, BattleSystem& owner,
        GameplayRandom& rng, std::vector<PresentationEvent>& events, size_t depth)
        : PartyExecution(view, records, rng, events), battle(owner), scriptDepth(depth) {}
};
}
