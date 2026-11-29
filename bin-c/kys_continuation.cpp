#include "kys_continuation.h"
#include "kys_view.h"

namespace kysppc
{

bool needsGameInput(ScriptStateView state)
{
    if (!std::holds_alternative<std::monostate>(state.scripts.scriptContinuation.decision)) return true;
    if (state.battle.battleOperation && state.battle.battleOperation->stage == BattleOperationStage::Roster) return true;
    if (state.battle.battleControl && state.battle.battleControl->stage == BattleControlStage::Command) return true;
    return state.control.characterCreation && (state.control.characterCreation->stage == CharacterCreationStage::Name ||
        state.control.characterCreation->stage == CharacterCreationStage::Stats);
}
bool hasAutomaticWork(ScriptStateView state)
{
    return !needsGameInput(state) && (!state.scripts.scriptContinuation.frames.empty() || state.exploration.sceneEntry || state.control.characterCreation ||
        state.battle.battleControl || state.battle.battleOperation || state.battle.battleAttack);
}

} // namespace kysppc
