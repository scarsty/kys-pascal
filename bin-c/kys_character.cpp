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

void BeginCharacterCreation(GameRuntime& game, uint32_t seed)
{
    game.legacySaveLineage = false;
    SeedGameRandom(game, seed);
    LoadR(game, 0);
    game.state.Where = 3;
    game.state.campaignStarted = false;
    game.state.sceneEntry.reset();
    game.state.characterCreation = CharacterCreationContinuation{};
    game.state.characterCreation->name = mods::Active(game).defaultPlayerName(cp950toutf8(game.state.Rrole[0].Name, sizeof(game.state.Rrole[0].Name)));
}

ActionResult ValidateCharacterName(const GameView& game, const AnswerCharacterName& answer)
{
    const auto& creation = game.state.characterCreation;
    if (!creation || creation->stage != CharacterCreationStage::Name || creation->decision != answer.decision)
        return RejectAction("No matching character name decision");
    if (answer.text.size() > 1024) return RejectAction("Character name exceeds the input limit");
    return {};
}
ActionResult ValidateStartingStats(const GameView& game, const AnswerStartingStats& answer)
{
    const auto& creation = game.state.characterCreation;
    if (!creation || creation->stage != CharacterCreationStage::Stats || creation->decision != answer.decision)
        return RejectAction("No matching starting stats decision");
    if (!answer.accept && creation->fixedStats) return RejectAction("This character has fixed starting stats");
    return {};
}
ActionResult SubmitCharacterName(GameRuntime& game, const AnswerCharacterName& answer)
{
    auto validation = ValidateCharacterName(game, answer);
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
    std::memset(game.state.Rrole[0].Name, 0, sizeof(game.state.Rrole[0].Name));
    std::memcpy(game.state.Rrole[0].Name, name.data(), std::min(name.size(), size_t{9}));
    if (mods::Active(game).renameHomeScene())
    {
        auto& scene = game.state.Rscene[game.content.BEGIN_SCENE];
        std::memset(scene.Name, 0, sizeof(scene.Name));
        std::memcpy(scene.Name, home.data(), std::min(home.size(), size_t{9}));
    }
    creation.stage = CharacterCreationStage::Roll;
    return {};
}
ActionResult SubmitStartingStats(GameRuntime& game, const AnswerStartingStats& answer)
{
    auto validation = ValidateStartingStats(game, answer);
    if (!validation.accepted) return validation;
    game.state.characterCreation->stage = answer.accept ? CharacterCreationStage::Finish : CharacterCreationStage::Roll;
    return {};
}

void BeginSceneEntry(GameRuntime& game, bool opening)
{
    auto& s = game.state;
    s.Where = 1;
    s.CurEvent = -1;
    s.Cx = s.Sx; s.Cy = s.Sy;
    // These animation record words are script-visible and belong to simulation.
    for (auto& event : s.DData[s.CurScene])
        if (event[7] < event[6]) event[5] = event[7] + (event[8] * 2) % (event[6] - event[7] + 2);
    s.sceneEntry = SceneEntryContinuation{};
    game.presentationEvents.emplace_back(SceneRefreshEvent{});
    if (opening)
    {
        s.Sx = game.content.BEGIN_Sx; s.Sy = game.content.BEGIN_Sy;
        s.Cx = s.Sx; s.Cy = s.Sy; s.SceneRolePic = 3445;
        s.CurEvent = game.content.BEGIN_EVENT;
        PushScriptFrame(game, game.content.BEGIN_EVENT);
    }
}
bool AdvanceSceneEntry(GameRuntime& game)
{
    auto& s = game.state;
    if (!s.sceneEntry || !s.scriptContinuation.frames.empty()) return false;
    if (s.sceneEntry->stage == SceneEntryStage::Opening)
    {
        s.CurEvent = -1;
        s.SStep = 0;
        s.SceneRolePic = game.content.BEGIN_WALKPIC + s.SFace * 7;
        game.presentationEvents.emplace_back(SceneEnteredEvent{s.CurScene});
        s.sceneEntry->stage = SceneEntryStage::StandingEvent;
    }
    else if (s.sceneEntry->stage == SceneEntryStage::StandingEvent)
    {
        s.sceneEntry->stage = SceneEntryStage::Complete;
        int event = s.SData[s.CurScene][3][s.Sx][s.Sy];
        if (event >= 0 && s.DData[s.CurScene][event][4] > 0)
        {
            s.CurEvent = event;
            s.Cx = s.Sx; s.Cy = s.Sy;
            PushScriptFrame(game, s.DData[s.CurScene][event][4]);
        }
    }
    else { s.CurEvent = -1; s.sceneEntry.reset(); ResolveSceneTransition(game); }
    return true;
}

bool AdvanceCharacterCreation(GameRuntime& game)
{
    auto& s = game.state;
    if (!s.characterCreation) return false;
    auto& creation = *s.characterCreation;
    switch (creation.stage)
    {
    case CharacterCreationStage::Roll:
    {
        auto stats = mods::Active(game).createStartingStats(s.Rrole[0], creation.name,
            [&game](int bound) { return RulesRandomDraw(game, bound); });
        creation.fixedStats = mods::Active(game).applySpecialStartingStats(s.Rrole[0], creation.name) || stats.fixed;
        creation.decision = creation.nextDecision++;
        creation.stage = CharacterCreationStage::Stats;
        return true;
    }
    case CharacterCreationStage::Finish:
        mods::Active(game).finishCharacterCreation(game, creation.name);
        game.presentationEvents.emplace_back(IntroductionEvent{filefunc::readFileToString(game.content.AppPath + "list/start.txt")});
        creation.stage = CharacterCreationStage::EnterScene;
        return true;
    case CharacterCreationStage::EnterScene:
        s.CurScene = game.content.BEGIN_SCENE;
        s.CurEvent = -1;
        s.SceneJumpGuardX = s.SceneJumpGuardY = -1;
        creation.stage = CharacterCreationStage::Opening;
        if (s.CurScene >= 0) BeginSceneEntry(game, true);
        else s.Where = 0;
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

bool NeedsGameInput(const GameState& state)
{
    if (state.scriptContinuation.decision || state.scriptContinuation.number || state.scriptContinuation.text || state.scriptContinuation.aim) return true;
    if (state.battleOperation && state.battleOperation->stage == BattleOperationStage::Roster) return true;
    if (state.battleControl && state.battleControl->stage == BattleControlStage::Command) return true;
    return state.characterCreation && (state.characterCreation->stage == CharacterCreationStage::Name ||
        state.characterCreation->stage == CharacterCreationStage::Stats);
}
bool HasAutomaticWork(const GameState& state)
{
    return !NeedsGameInput(state) && (!state.scriptContinuation.frames.empty() || state.sceneEntry || state.characterCreation ||
        state.battleControl || state.battleOperation || state.battleAttack);
}
bool AdvanceGameOperation(GameRuntime& game)
{
    if (NeedsGameInput(game.state)) return false;
    if (AdvanceScriptInstruction(game)) return true;
    if (AdvanceBattleAttack(game)) return true;
    if (AdvanceBattleOperation(game)) return true;
    if (AdvanceBattleControl(game)) return true;
    if (AdvanceSceneEntry(game)) return true;
    return AdvanceCharacterCreation(game);
}
