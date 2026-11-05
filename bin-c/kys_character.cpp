#include "kys_runtime.h"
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

void beginCharacterCreation(GameRuntime& game, uint32_t seed)
{
    game.legacySaveLineage = false;
    seedGameRandom(game.state, seed);
    loadR(game, 0);
    game.state.location = 3;
    game.state.campaignStarted = false;
    game.state.sceneEntry.reset();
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
ActionResult submitCharacterName(GameRuntime& game, const AnswerCharacterName& answer)
{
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
    std::memset(game.state.roles[0].Name, 0, sizeof(game.state.roles[0].Name));
    std::memcpy(game.state.roles[0].Name, name.data(), std::min(name.size(), size_t{9}));
    if (mods::active(game).renameHomeScene())
    {
        auto& scene = game.state.scenes[game.content.beginScene];
        std::memset(scene.Name, 0, sizeof(scene.Name));
        std::memcpy(scene.Name, home.data(), std::min(home.size(), size_t{9}));
    }
    creation.stage = CharacterCreationStage::Roll;
    return {};
}
ActionResult submitStartingStats(GameRuntime& game, const AnswerStartingStats& answer)
{
    auto validation = validateStartingStats(game, answer);
    if (!validation.accepted) return validation;
    game.state.characterCreation->stage = answer.accept ? CharacterCreationStage::Finish : CharacterCreationStage::Roll;
    return {};
}

void beginSceneEntry(GameRuntime& game, bool opening)
{
    auto& s = game.state;
    s.location = 1;
    s.currentEvent = -1;
    s.cameraX = s.sceneX; s.cameraY = s.sceneY;
    // These animation record words are script-visible and belong to simulation.
    for (auto& event : s.sceneEvents[s.currentScene])
        if (event[7] < event[6]) event[5] = event[7] + (event[8] * 2) % (event[6] - event[7] + 2);
    s.sceneEntry = SceneEntryContinuation{};
    game.presentationEvents.emplace_back(SceneRefreshEvent{});
    if (opening)
    {
        s.sceneX = game.content.beginSx; s.sceneY = game.content.beginSy;
        s.cameraX = s.sceneX; s.cameraY = s.sceneY; s.sceneRolePic = 3445;
        s.currentEvent = game.content.beginEvent;
        pushScriptFrame(game, game.content.beginEvent);
    }
}
bool advanceSceneEntry(GameRuntime& game)
{
    auto& s = game.state;
    if (!s.sceneEntry || !s.scriptContinuation.frames.empty()) return false;
    if (s.sceneEntry->stage == SceneEntryStage::Opening)
    {
        s.currentEvent = -1;
        s.sceneStep = 0;
        s.sceneRolePic = game.content.beginWalkPic + s.sceneFacing * 7;
        game.presentationEvents.emplace_back(SceneEnteredEvent{s.currentScene});
        s.sceneEntry->stage = SceneEntryStage::StandingEvent;
    }
    else if (s.sceneEntry->stage == SceneEntryStage::StandingEvent)
    {
        s.sceneEntry->stage = SceneEntryStage::Complete;
        int event = s.sceneTiles[s.currentScene][3][s.sceneX][s.sceneY];
        if (event >= 0 && s.sceneEvents[s.currentScene][event][4] > 0)
        {
            s.currentEvent = event;
            s.cameraX = s.sceneX; s.cameraY = s.sceneY;
            pushScriptFrame(game, s.sceneEvents[s.currentScene][event][4]);
        }
    }
    else { s.currentEvent = -1; s.sceneEntry.reset(); resolveSceneTransition(game); }
    return true;
}

bool advanceCharacterCreation(GameRuntime& game)
{
    auto& s = game.state;
    if (!s.characterCreation) return false;
    auto& creation = *s.characterCreation;
    switch (creation.stage)
    {
    case CharacterCreationStage::Roll:
    {
        auto stats = mods::active(game).createStartingStats(s.roles[0], creation.name,
            [&game](int bound) { return rulesRandomDraw(game, bound); });
        creation.fixedStats = mods::active(game).applySpecialStartingStats(s.roles[0], creation.name) || stats.fixed;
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
        s.currentScene = game.content.beginScene;
        s.currentEvent = -1;
        s.sceneJumpGuardX = s.sceneJumpGuardY = -1;
        creation.stage = CharacterCreationStage::Opening;
        if (s.currentScene >= 0) beginSceneEntry(game, true);
        else s.location = 0;
        return true;
    case CharacterCreationStage::Opening:
        if (!s.sceneEntry && s.scriptContinuation.frames.empty())
        {
            s.campaignStarted = true;
            s.characterCreation.reset();
            return true;
        }
        return false;
    default: return false;
    }
}

bool needsGameInput(const GameState& state)
{
    if (state.scriptContinuation.decision || state.scriptContinuation.number || state.scriptContinuation.text || state.scriptContinuation.aim) return true;
    if (state.battleOperation && state.battleOperation->stage == BattleOperationStage::Roster) return true;
    if (state.battleControl && state.battleControl->stage == BattleControlStage::Command) return true;
    return state.characterCreation && (state.characterCreation->stage == CharacterCreationStage::Name ||
        state.characterCreation->stage == CharacterCreationStage::Stats);
}
bool hasAutomaticWork(const GameState& state)
{
    return !needsGameInput(state) && (!state.scriptContinuation.frames.empty() || state.sceneEntry || state.characterCreation ||
        state.battleControl || state.battleOperation || state.battleAttack);
}
bool advanceGameOperation(GameRuntime& game)
{
    if (needsGameInput(game.state)) return false;
    if (advanceScriptInstruction(game)) return true;
    if (advanceBattleAttack(game)) return true;
    if (advanceBattleOperation(game)) return true;
    if (advanceBattleControl(game)) return true;
    if (advanceSceneEntry(game)) return true;
    return advanceCharacterCreation(game);
}

} // namespace kysppc
