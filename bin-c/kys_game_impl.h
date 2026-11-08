#pragma once

#include "kys_presentation_events.h"

#include "kys_backend.h"
#include "kys_control.h"
#include "kys_rule_execution.h"
#include "kys_campaign.h"
#include "kys_content.h"
#include "kys_view.h"
#include "kys_text.h"
#include <chrono>

namespace kysppc
{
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
    ChineseConversion conversion;
    std::chrono::steady_clock::time_point clockOrigin = std::chrono::steady_clock::now();
    Impl()
    {
        campaign.bind(random, presentationEvents);
        scripts.bind(view(), campaign, random, presentationEvents, exploration, battle, clockOrigin);
        battle.bind(view(), scripts);
        exploration.bind(view(), presentationEvents);
    }
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    CampaignDerivedData derived{exploration.entrances()};
    operator RuleExecution() { return {view(), random}; }
    operator RuleView() const { return {campaign.view(), content}; }
    operator ScriptView() const { return {state, content}; }
    operator BattleView() const { return {state, campaign, content}; }
    operator ExplorationView() const { return {state, campaign, content, derived}; }
    operator GameView() const { return view(); }
    GameView view() const { return {state, campaign, content, derived}; }
};

} // namespace kysppc
