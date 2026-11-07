#include "kys_runtime.h"

namespace kysppc
{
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
void GameRuntime::restoreSnapshot(const GameState& snapshot)
{
    campaign.restore(snapshot);
    scripts.restore(snapshot);
    exploration.restore(snapshot);
    battle.restore(snapshot);
    random.seed(snapshot.gameRandomState);
#define KYS_RANDOM_FIELD(name)
#define KYS_BATTLE_FIELD(name)
#define KYS_EXPLORATION_FIELD(name)
#define KYS_SCRIPT_FIELD(name)
#define KYS_CAMPAIGN_FIELD(name)
#define KYS_TRANSIENT_FIELD(name) copySnapshotField(state.name, snapshot.name);
#include "kys_state_fields.inc"
#undef KYS_CAMPAIGN_FIELD
#undef KYS_TRANSIENT_FIELD
#undef KYS_SCRIPT_FIELD
#undef KYS_EXPLORATION_FIELD
#undef KYS_BATTLE_FIELD
#undef KYS_RANDOM_FIELD
}
} // namespace kysppc
