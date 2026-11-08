#pragma once

#include <memory>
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

// References to live fields. Constructing a view never copies records or frames.
struct GameStateView
{
    const decltype(ExplorationData::inShip)& inShip;
    const decltype(ExplorationData::worldX)& worldX;
    const decltype(ExplorationData::worldY)& worldY;
    const decltype(ExplorationData::sceneX)& sceneX;
    const decltype(ExplorationData::sceneY)& sceneY;
    const decltype(ExplorationData::worldFacing)& worldFacing;
    const decltype(ExplorationData::shipX)& shipX;
    const decltype(ExplorationData::shipY)& shipY;
    const decltype(ExplorationData::shipX1)& shipX1;
    const decltype(ExplorationData::shipY1)& shipY1;
    const decltype(ExplorationData::shipFace)& shipFace;
    const decltype(CampaignData::teamList)& teamList;
    const decltype(CampaignData::inventory)& inventory;
    const decltype(CampaignData::roles)& roles;
    const decltype(CampaignData::items)& items;
    const decltype(CampaignData::scenes)& scenes;
    const decltype(CampaignData::magics)& magics;
    const decltype(CampaignData::shops)& shops;
    const decltype(CampaignData::sceneAmount)& sceneAmount;
    const decltype(CampaignData::roleCount)& roleCount;
    const decltype(CampaignData::itemCount)& itemCount;
    const decltype(CampaignData::magicCount)& magicCount;
    const decltype(CampaignData::sceneTiles)& sceneTiles;
    const decltype(CampaignData::sceneEvents)& sceneEvents;
    const decltype(BattleData::battleField)& battleField;
    const decltype(BattleData::battleRecord)& battleRecord;
    const decltype(ExplorationData::exitSceneMusicNum)& exitSceneMusicNum;
    const decltype(ScriptData::x50)& x50;
    const decltype(ExplorationData::sceneRolePic)& sceneRolePic;
    const decltype(ExplorationData::needRefreshScene)& needRefreshScene;
    const decltype(CampaignData::semiRealTime)& semiRealTime;
    const decltype(ExplorationData::cameraX)& cameraX;
    const decltype(ExplorationData::cameraY)& cameraY;
    const decltype(ExplorationData::sceneFacing)& sceneFacing;
    const decltype(ExplorationData::sceneStep)& sceneStep;
    const decltype(ExplorationData::currentScene)& currentScene;
    const decltype(GameControlData::currentEvent)& currentEvent;
    const decltype(GameControlData::currentItem)& currentItem;
    const decltype(BattleData::currentBattle)& currentBattle;
    const decltype(GameControlData::location)& location;
    const decltype(BattleData::battleRoles)& battleRoles;
    const decltype(BattleData::battleRoleCount)& battleRoleCount;
    const decltype(BattleData::battleCursorX)& battleCursorX;
    const decltype(BattleData::battleCursorY)& battleCursorY;
    const decltype(BattleData::battleAimX)& battleAimX;
    const decltype(BattleData::battleAimY)& battleAimY;
    const decltype(BattleData::battleResult)& battleResult;
    const decltype(BattleData::battleRound)& battleRound;
    const decltype(CampaignData::maxAddPro)& maxAddPro;
    const uint32_t& gameRandomState;
    const decltype(ExplorationData::sceneJumpGuardX)& sceneJumpGuardX;
    const decltype(ExplorationData::sceneJumpGuardY)& sceneJumpGuardY;
    const decltype(CampaignData::expRate)& expRate;
    const decltype(ScriptData::scriptContinuation)& scriptContinuation;
    const decltype(GameControlData::characterCreation)& characterCreation;
    const decltype(ExplorationData::sceneEntry)& sceneEntry;
    const decltype(GameControlData::campaignStarted)& campaignStarted;
    const decltype(BattleData::battleControl)& battleControl;
    const decltype(BattleData::battleOperation)& battleOperation;
    const decltype(BattleData::battleAttack)& battleAttack;
    const decltype(BattleData::nextBattleDecision)& nextBattleDecision;
    const decltype(CampaignData::ruleConfig)& ruleConfig;
    GameStateView(const GameControlData& control, const CampaignData& campaign,
        const ScriptData& scripts, const ExplorationData& exploration,
        const BattleData& battle, const uint32_t& random);

};

// Rebuilt or cached from campaign state; excluded from content and saves.
struct CampaignDerivedData
{
    const short (&entrance)[480][480];
};

// A borrowed, read-only view of the live owner. Queries do not need mutation
// internals, adapter state or a serialized observation to inspect the game.
struct GameView
{
    GameStateView state;
    const Campaign& campaign;
    const GameContent& content;
    const CampaignDerivedData& derived;
};

} // namespace kysppc
