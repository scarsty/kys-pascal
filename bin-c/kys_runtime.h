#pragma once

#include "kys_presentation_events.h"

#include "kys_state.h"
#include "kys_live_state.h"
#include "kys_campaign.h"
#include "kys_content.h"
#include "kys_view.h"
#include "kys_text.h"
#include "kys_rule_execution.h"
#include "kys_battle_execution.h"
#include <chrono>

namespace kysppc
{

// Internal procedural execution context. Never selected through process globals.

struct GameRuntime
{
private:
    GameContent contentStorage_;
    friend class Game;
    friend struct GameFixtureAccess;
public:
    const GameContent& content = contentStorage_;
    Campaign campaign{contentStorage_};
    ScriptMachine scripts{contentStorage_};
    Exploration exploration{contentStorage_, campaign};
    GameplayRandom random;
    std::vector<PresentationEvent> presentationEvents;
    BattleSystem battle{campaign, random, presentationEvents};
    GameLiveState state{campaign.view(), scripts.view(), exploration.view(), battle.view(), random};
    GameStateView stateView{state};
    void restoreSnapshot(const GameState& snapshot);
    ChineseConversion conversion;
    bool legacySaveLineage = false;
    std::chrono::steady_clock::time_point clockOrigin = std::chrono::steady_clock::now();
    GameRuntime() = default;
    GameRuntime(const GameRuntime&) = delete;
    GameRuntime& operator=(const GameRuntime&) = delete;
    CampaignDerivedData derived{exploration.entrances()};
    operator PartyExecution() { return {view(), campaign, random, presentationEvents}; }
    operator BattleExecution() { return battle.execution(view(), scripts.view().scriptContinuation.frames.size()); }
    operator RuleExecution() { return {view(), random}; }
    operator GameView() const { return view(); }
    GameView view() const { return {state, campaign, content, derived, legacySaveLineage}; }
};

} // namespace kysppc
