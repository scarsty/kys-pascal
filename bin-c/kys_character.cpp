#include "kys_runtime.h"
#include "kys_backend.h"
#include "kys_character.h"
#include "kys_native_save.h"
#include "kys_script.h"
#include "kys_battle_control.h"
#include "kys_text.h"
#include "mods/mod.h"
#include "filefunc.h"
#include <algorithm>
#include <cstring>

namespace kysppc
{

void Game::beginCreation(uint32_t seed)
{
    auto& game = *runtime_;
    game.legacySaveLineage = false;
    seedGameRandom(game.state, seed);
    loadR(game, 0);
    game.state.location = 3;
    game.state.campaignStarted = false;
    game.exploration.resetEntry();
    game.state.characterCreation = CharacterCreationContinuation{};
    game.state.characterCreation->name = mods::active(game).defaultPlayerName(cp950toutf8(game.state.roles[0].Name, sizeof(game.state.roles[0].Name)));
}

ActionResult validateCharacterName(const GameView& game, const AnswerCharacterName& answer)
{
    const auto& creation = game.state.characterCreation;
    if (!creation || creation->stage != CharacterCreationStage::Name || creation->decision != answer.decision)
        return rejectAction("No matching character name decision");
    if (answer.text.size() > 1024) return rejectAction("Character name exceeds the input limit");
    return {};
}
ActionResult validateStartingStats(const GameView& game, const AnswerStartingStats& answer)
{
    const auto& creation = game.state.characterCreation;
    if (!creation || creation->stage != CharacterCreationStage::Stats || creation->decision != answer.decision)
        return rejectAction("No matching starting stats decision");
    if (!answer.accept && creation->fixedStats) return rejectAction("This character has fixed starting stats");
    return {};
}
ActionResult Game::answerCreation(const AnswerCharacterName& answer)
{
    auto& game = *runtime_;
    auto validation = validateCharacterName(game, answer);
    if (!validation.accepted) return validation;
    if (answer.cancel)
    {
        game.state.characterCreation.reset();
        return {true, ActionStatus::Canceled, "Character creation canceled"};
    }
    auto& creation = *game.state.characterCreation;
    if (!answer.text.empty()) creation.name = answer.text;
    creation.name = game.conversion.toTraditional(game, creation.name);
    const auto name = utf8tocp950(creation.name);
    const auto home = utf8tocp950(name.size() >= 1 && name.size() <= 7 && creation.name != " " ? creation.name + "居" : "主角的家");
    game.campaign.nameCharacter(name, home, mods::active(game).renameHomeScene());
    creation.stage = CharacterCreationStage::Roll;
    return {};
}
ActionResult Game::answerCreation(const AnswerStartingStats& answer)
{
    auto& game = *runtime_;
    auto validation = validateStartingStats(game, answer);
    if (!validation.accepted) return validation;
    game.state.characterCreation->stage = answer.accept ? CharacterCreationStage::Finish : CharacterCreationStage::Roll;
    return {};
}

bool Game::advanceCreation()
{
    auto& game = *runtime_;
    if (!game.state.characterCreation) return false;
    auto& creation = *game.state.characterCreation;
    switch (creation.stage)
    {
    case CharacterCreationStage::Roll:
    {
        creation.fixedStats = game.campaign.rollStartingStats(game, creation.name);
        creation.decision = creation.nextDecision++;
        creation.stage = CharacterCreationStage::Stats;
        return true;
    }
    case CharacterCreationStage::Finish:
        mods::active(game).finishCharacterCreation(game, creation.name);
        game.presentationEvents.emplace_back(IntroductionEvent{filefunc::readFileToString(game.content.appPath + "list/start.txt")});
        creation.stage = CharacterCreationStage::EnterScene;
        return true;
    case CharacterCreationStage::EnterScene:
        game.exploration.setScene(game.content.beginScene);
        game.state.currentEvent = -1;
        game.exploration.resetJumpGuard();
        creation.stage = CharacterCreationStage::Opening;
        if (game.state.currentScene >= 0) beginSceneEntry(true);
        else game.state.location = 0;
        return true;
    case CharacterCreationStage::Opening:
        if (!game.state.sceneEntry && game.state.scriptContinuation.frames.empty())
        {
            game.state.campaignStarted = true;
            game.state.characterCreation.reset();
            return true;
        }
        return false;
    default: return false;
    }
}

bool needsGameInput(const GameStateView& state)
{
    if (!std::holds_alternative<std::monostate>(state.scriptContinuation.decision)) return true;
    if (state.battleOperation && state.battleOperation->stage == BattleOperationStage::Roster) return true;
    if (state.battleControl && state.battleControl->stage == BattleControlStage::Command) return true;
    return state.characterCreation && (state.characterCreation->stage == CharacterCreationStage::Name ||
        state.characterCreation->stage == CharacterCreationStage::Stats);
}
bool hasAutomaticWork(const GameStateView& state)
{
    return !needsGameInput(state) && (!state.scriptContinuation.frames.empty() || state.sceneEntry || state.characterCreation ||
        state.battleControl || state.battleOperation || state.battleAttack);
}

} // namespace kysppc
