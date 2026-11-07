#pragma once

#include "kys_presentation_events.h"

#include "kys_state.h"
#include "kys_backend.h"
#include "kys_snapshot_fields.h"
#include "kys_campaign.h"
#include "kys_content.h"
#include "kys_view.h"
#include "kys_text.h"
#include "kys_rule_execution.h"
#include "kys_battle_execution.h"
#include "kys_script_execution.h"
#include <chrono>

namespace kysppc
{

struct GameControlData
{
    int currentEvent = -1;
    int currentItem = -1;
    int location = 0;
    std::optional<CharacterCreationContinuation> characterCreation;
    bool campaignStarted = false;
};

// Private Game composition. No gameplay helper accepts or retrieves this type.

struct Game::Impl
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
    GameControlData control;
    GameStateView state{control, campaign.view(), scripts.view(), exploration.view(), battle.view(), random.state()};
    const GameStateView& stateView = state;
    ChineseConversion conversion;
    bool legacySaveLineage = false;
    std::chrono::steady_clock::time_point clockOrigin = std::chrono::steady_clock::now();
    Impl() = default;
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    CampaignDerivedData derived{exploration.entrances()};
    operator ScriptExecution() { return {view(), campaign, random, presentationEvents, scripts, exploration, battle, clockOrigin}; }
    operator PartyExecution() { return {view(), campaign, random, presentationEvents}; }
    operator BattleExecution() { return battle.execution(view(), scripts.view().scriptContinuation.frames.size()); }
    operator RuleExecution() { return {view(), random}; }
    operator GameView() const { return view(); }
    GameView view() const { return {state, campaign, content, derived, legacySaveLineage}; }
};

} // namespace kysppc
