#include "kys_game_impl.h"
#include "kys_backend.h"
#include "kys_character.h"
#include "kys_packed_save.h"
#include "kys_script.h"
#include "kys_battle_control.h"
#include "kys_text.h"
#include "mods/mod.h"
#include "filefunc.h"
#include <algorithm>
#include <cstring>

namespace kysppc
{

void Game::beginCreation(std::optional<uint32_t> seed)
{
    auto& runtime = *runtime_;
    loadInitialCampaign();
    runtime.random.seed(seed.value_or(systemRandomSeed()));
    runtime.control.location = 3;
    runtime.control.campaignStarted = false;
    runtime.exploration.resetEntry();
    runtime.control.characterCreation = CharacterCreationContinuation{};
    runtime.control.characterCreation->name = mods::active(runtime).defaultPlayerName(cp950toutf8(runtime.state.campaign.roles[0].Name, sizeof(runtime.state.campaign.roles[0].Name)));
}

ActionResult validateCharacterName(const GameView& game, const AnswerCharacterName& answer)
{
    const auto& creation = game.state.control.characterCreation;
    if (!creation || creation->stage != CharacterCreationStage::Name || creation->decision != answer.decision)
        return rejectAction("No matching character name decision");
    if (answer.text.size() > 1024) return rejectAction("Character name exceeds the input limit");
    return {};
}
ActionResult validateStartingStats(const GameView& game, const AnswerStartingStats& answer)
{
    const auto& creation = game.state.control.characterCreation;
    if (!creation || creation->stage != CharacterCreationStage::Stats || creation->decision != answer.decision)
        return rejectAction("No matching starting stats decision");
    if (!answer.accept && creation->fixedStats) return rejectAction("This character has fixed starting stats");
    return {};
}
ActionResult Game::answerCreation(const AnswerCharacterName& answer)
{
    auto& runtime = *runtime_;
    auto validation = validateCharacterName(runtime, answer);
    if (!validation.accepted) return validation;
    if (answer.cancel)
    {
        runtime.control.characterCreation.reset();
        return {true, ActionStatus::Canceled, "Character creation canceled"};
    }
    auto& creation = *runtime.control.characterCreation;
    if (!answer.text.empty()) creation.name = answer.text;
    creation.name = runtime.conversion.toTraditional(runtime, creation.name);
    const auto name = utf8tocp950(creation.name);
    const auto home = utf8tocp950(name.size() >= 1 && name.size() <= 7 && creation.name != " " ? creation.name + "居" : "主角的家");
    runtime.campaign.nameCharacter(name, home, mods::active(runtime).renameHomeScene());
    creation.stage = CharacterCreationStage::Roll;
    return {};
}
ActionResult Game::answerCreation(const AnswerStartingStats& answer)
{
    auto& runtime = *runtime_;
    auto validation = validateStartingStats(runtime, answer);
    if (!validation.accepted) return validation;
    runtime.control.characterCreation->stage = answer.accept ? CharacterCreationStage::Finish : CharacterCreationStage::Roll;
    return {};
}

bool Game::advanceCreation()
{
    auto& runtime = *runtime_;
    if (!runtime.control.characterCreation) return false;
    auto& creation = *runtime.control.characterCreation;
    switch (creation.stage)
    {
    case CharacterCreationStage::Roll:
    {
        creation.fixedStats = runtime.campaign.rollStartingStats(creation.name);
        creation.decision = creation.nextDecision++;
        creation.stage = CharacterCreationStage::Stats;
        return true;
    }
    case CharacterCreationStage::Finish:
        runtime.campaign.finishCharacterCreation(creation.name);
        runtime.presentationEvents.emplace_back(IntroductionEvent{filefunc::readFileToString(runtime.content.appPath + "list/start.txt")});
        creation.stage = CharacterCreationStage::EnterScene;
        return true;
    case CharacterCreationStage::EnterScene:
        runtime.exploration.setScene(runtime.content.beginScene);
        runtime.control.currentEvent = -1;
        runtime.exploration.resetJumpGuard();
        creation.stage = CharacterCreationStage::Opening;
        if (runtime.state.exploration.currentScene >= 0) beginSceneEntry(true);
        else runtime.control.location = 0;
        return true;
    case CharacterCreationStage::Opening:
        if (!runtime.state.exploration.sceneEntry && runtime.state.scripts.scriptContinuation.frames.empty())
        {
            runtime.control.campaignStarted = true;
            runtime.control.characterCreation.reset();
            return true;
        }
        return false;
    default: return false;
    }
}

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
