#pragma once

#include <memory>
#include "kys_rule_view.h"
#include "kys_campaign_data.h"
#include "kys_script.h"
#include "kys_exploration.h"
#include "kys_battle.h"
#include "kys_control.h"

namespace kysppc
{

struct GameControlData;
struct CampaignData;
struct ScriptData;
struct ExplorationData;
struct BattleData;
struct GameStateView;
struct GameContent;
class Campaign;
struct BattleMapImage;

struct SceneStateView
{
    const GameControlData& control;
    const CampaignData& campaign;
    const ExplorationData& exploration;
};
// Script-visible owners also provide the continuation blockers for exploration.
struct ScriptStateView
{
    const GameControlData& control;
    const CampaignData& campaign;
    const ScriptData& scripts;
    const ExplorationData& exploration;
    const BattleData& battle;
    operator SceneStateView() const { return {control, campaign, exploration}; }
};
struct BattleStateView
{
    const CampaignData& campaign;
    const ExplorationData& exploration;
    const BattleData& battle;
    const uint32_t& random;
};

// Borrow complete const owner data; no field-by-field projection or copied records.
struct GameStateView
{
    const GameControlData& control;
    const CampaignData& campaign;
    const ScriptData& scripts;
    const ExplorationData& exploration;
    const BattleData& battle;
    const uint32_t& random;
    operator SceneStateView() const { return {control, campaign, exploration}; }
    operator ScriptStateView() const { return {control, campaign, scripts, exploration, battle}; }
    operator BattleStateView() const { return {campaign, exploration, battle, random}; }
};

// Rebuilt or cached from campaign state; excluded from content and saves.
struct CampaignDerivedData
{
    const short (&entrance)[480][480];
};

struct ScriptView
{
    ScriptStateView state;
    const GameContent& content;
    operator RuleView() const { return {state.campaign, content}; }
};
struct BattleView
{
    BattleStateView state;
    const Campaign& campaign;
    const GameContent& content;
    operator RuleView() const { return {state.campaign, content}; }
};
struct ExplorationView
{
    ScriptStateView state;
    const Campaign& campaign;
    const GameContent& content;
    const CampaignDerivedData& derived;
    operator RuleView() const { return {state.campaign, content}; }
};

// A borrowed, read-only view of the live owner. Queries do not need mutation
// internals, adapter state or a serialized observation to inspect the game.
struct GameView
{
    GameStateView state;
    const Campaign& campaign;
    const GameContent& content;
    const CampaignDerivedData& derived;
    operator RuleView() const { return {state.campaign, content}; }
    operator ScriptView() const { return {state, content}; }
    operator BattleView() const { return {state, campaign, content}; }
    operator ExplorationView() const { return {state, campaign, content, derived}; }
};

} // namespace kysppc
