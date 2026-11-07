#include "kys_game_impl.h"

namespace kysppc
{
GameStateView::GameStateView(const GameControlData& control, const CampaignData& campaign,
    const ScriptData& scripts, const ExplorationData& exploration,
    const BattleData& battle, const uint32_t& random) :
    inShip(exploration.inShip),
    savedSceneIndex(exploration.savedSceneIndex),
    worldX(exploration.worldX),
    worldY(exploration.worldY),
    sceneX(exploration.sceneX),
    sceneY(exploration.sceneY),
    worldFacing(exploration.worldFacing),
    shipX(exploration.shipX),
    shipY(exploration.shipY),
    shipX1(exploration.shipX1),
    shipY1(exploration.shipY1),
    shipFace(exploration.shipFace),
    teamList(campaign.teamList),
    inventory(campaign.inventory),
    roles(campaign.roles),
    items(campaign.items),
    scenes(campaign.scenes),
    magics(campaign.magics),
    shops(campaign.shops),
    sceneAmount(campaign.sceneAmount),
    roleCount(campaign.roleCount),
    itemCount(campaign.itemCount),
    magicCount(campaign.magicCount),
    sceneTiles(campaign.sceneTiles),
    sceneEvents(campaign.sceneEvents),
    battleField(battle.battleField),
    battleRecord(battle.battleRecord),
    exitSceneMusicNum(exploration.exitSceneMusicNum),
    x50(scripts.x50),
    sceneRolePic(exploration.sceneRolePic),
    needRefreshScene(exploration.needRefreshScene),
    semiRealTime(campaign.semiRealTime),
    cameraX(exploration.cameraX),
    cameraY(exploration.cameraY),
    sceneFacing(exploration.sceneFacing),
    sceneStep(exploration.sceneStep),
    currentScene(exploration.currentScene),
    currentEvent(control.currentEvent),
    currentItem(control.currentItem),
    currentBattle(battle.currentBattle),
    location(control.location),
    battleRoles(battle.battleRoles),
    battleRoleCount(battle.battleRoleCount),
    battleCursorX(battle.battleCursorX),
    battleCursorY(battle.battleCursorY),
    battleAimX(battle.battleAimX),
    battleAimY(battle.battleAimY),
    battleResult(battle.battleResult),
    battleRound(battle.battleRound),
    maxAddPro(campaign.maxAddPro),
    gameRandomState(random),
    sceneJumpGuardX(exploration.sceneJumpGuardX),
    sceneJumpGuardY(exploration.sceneJumpGuardY),
    expRate(campaign.expRate),
    scriptContinuation(scripts.scriptContinuation),
    characterCreation(control.characterCreation),
    sceneEntry(exploration.sceneEntry),
    campaignStarted(control.campaignStarted),
    battleControl(battle.battleControl),
    battleOperation(battle.battleOperation),
    battleAttack(battle.battleAttack),
    nextBattleDecision(battle.nextBattleDecision),
    ruleRuntime(campaign.ruleRuntime),
    ruleConfig(campaign.ruleConfig) {}

std::unique_ptr<GameState> captureState(const GameStateView& state)
{
    auto snapshot = std::make_unique<GameState>();
#define KYS_CAMPAIGN_FIELD(name) copySnapshotField(snapshot->name, state.name);
#define KYS_TRANSIENT_FIELD(name) KYS_CAMPAIGN_FIELD(name)
#include "kys_state_fields.inc"
#undef KYS_CAMPAIGN_FIELD
#undef KYS_TRANSIENT_FIELD
    return snapshot;
}
void Game::restoreSnapshot(const GameState& snapshot)
{
    auto& game = *runtime_;
    game.campaign.restore(snapshot);
    game.scripts.restore(snapshot);
    game.exploration.restore(snapshot);
    game.battle.restore(snapshot);
    game.random.seed(snapshot.gameRandomState);
#define KYS_RANDOM_FIELD(name)
#define KYS_BATTLE_FIELD(name)
#define KYS_EXPLORATION_FIELD(name)
#define KYS_SCRIPT_FIELD(name)
#define KYS_CAMPAIGN_FIELD(name)
#define KYS_TRANSIENT_FIELD(name) copySnapshotField(game.control.name, snapshot.name);
#include "kys_state_fields.inc"
#undef KYS_CAMPAIGN_FIELD
#undef KYS_TRANSIENT_FIELD
#undef KYS_SCRIPT_FIELD
#undef KYS_EXPLORATION_FIELD
#undef KYS_BATTLE_FIELD
#undef KYS_RANDOM_FIELD
}
} // namespace kysppc
