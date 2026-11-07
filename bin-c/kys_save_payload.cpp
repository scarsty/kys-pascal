#include "kys_game_impl.h"
#include "kys_save_payload.h"
#include "kys_battle_control.h"
#include "kys_character.h"
#include <glaze/glaze.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>

// Packed variant records retain their exact native word representation,
// including names and the reserved growth RNG metadata.
#define KYS_RECORD_JSON(Type) \
    template <> struct glz::meta<Type> { \
        using T = Type; \
        static constexpr auto value = glz::object("words", &T::Data); \
    }
KYS_RECORD_JSON(kysppc::TRole);
KYS_RECORD_JSON(kysppc::TItem);
KYS_RECORD_JSON(kysppc::TScene);
KYS_RECORD_JSON(kysppc::TMagic);
KYS_RECORD_JSON(kysppc::TShop);
KYS_RECORD_JSON(kysppc::TBattleRole);
KYS_RECORD_JSON(kysppc::TWarData);
#undef KYS_RECORD_JSON

// Preserve the version 7 wire fields while keeping the live decision exclusive.
struct SavedScriptContinuation
{
    std::deque<kysppc::ScriptFrame> frames;
    std::optional<kysppc::ScriptChoiceDecision> decision;
    std::optional<kysppc::ScriptNumberDecision> number;
    std::optional<kysppc::ScriptTextDecision> text;
    std::optional<kysppc::ScriptAimDecision> aim;
    uint64_t nextDecision = 1;
};

template <> struct glz::from<glz::JSON, kysppc::ScriptContinuation>
{
    template <auto Opts> static void op(auto& value, glz::is_context auto& ctx, auto& it, auto end)
    {
        SavedScriptContinuation saved;
        glz::parse<glz::JSON>::op<Opts>(saved, ctx, it, end);
        if (bool(ctx.error)) return;
        if (int(saved.decision.has_value()) + int(saved.number.has_value()) + int(saved.text.has_value()) + int(saved.aim.has_value()) > 1)
        { ctx.error = glz::error_code::syntax_error; return; }
        value.frames = std::move(saved.frames);
        value.nextDecision = saved.nextDecision;
        value.decision = std::monostate{};
        if (saved.decision) value.decision = std::move(*saved.decision);
        else if (saved.number) value.decision = std::move(*saved.number);
        else if (saved.text) value.decision = std::move(*saved.text);
        else if (saved.aim) value.decision = std::move(*saved.aim);
    }
};
template <> struct glz::to<glz::JSON, kysppc::ScriptContinuation>
{
    template <auto Opts> static void op(const auto& value, glz::is_context auto& ctx, auto& buffer, auto& index)
    {
        SavedScriptContinuation saved;
        saved.frames = value.frames;
        saved.nextDecision = value.nextDecision;
        std::visit([&](const auto& decision) {
            using T = std::decay_t<decltype(decision)>;
            if constexpr (std::is_same_v<T, kysppc::ScriptChoiceDecision>) saved.decision = decision;
            else if constexpr (std::is_same_v<T, kysppc::ScriptNumberDecision>) saved.number = decision;
            else if constexpr (std::is_same_v<T, kysppc::ScriptTextDecision>) saved.text = decision;
            else if constexpr (std::is_same_v<T, kysppc::ScriptAimDecision>) saved.aim = decision;
        }, value.decision);
        glz::to<glz::JSON, SavedScriptContinuation>::op<Opts>(saved, ctx, buffer, index);
    }
};

// Explicit schema avoids aggregate reflection treating each element of the
// original C arrays as a separate constructor argument.
template <> struct glz::meta<kysppc::GameState>
{
    using T = kysppc::GameState;
    static constexpr auto value = glz::object(
        "InShip", &T::inShip, "SavedSceneIndex", &T::savedSceneIndex,
        "Mx", &T::worldX, "My", &T::worldY, "Sx", &T::sceneX, "Sy", &T::sceneY, "MFace", &T::worldFacing,
        "ShipX", &T::shipX, "ShipY", &T::shipY, "ShipX1", &T::shipX1, "ShipY1", &T::shipY1, "ShipFace", &T::shipFace,
        "TeamList", &T::teamList, "RItemList", &T::inventory,
        "Rrole", &T::roles, "Ritem", &T::items, "Rscene", &T::scenes, "Rmagic", &T::magics, "RShop", &T::shops,
        "SceneAmount", &T::sceneAmount, "RoleCount", &T::roleCount, "ItemCount", &T::itemCount, "MagicCount", &T::magicCount,
        "SData", &T::sceneTiles, "DData", &T::sceneEvents, "BField", &T::battleField, "WarSta", &T::battleRecord,
        "ExitSceneMusicNum", &T::exitSceneMusicNum, "x50", &T::x50, "SceneRolePic", &T::sceneRolePic,
        "NeedRefreshScene", &T::needRefreshScene, "SEMIREAL", &T::semiRealTime,
        "Cx", &T::cameraX, "Cy", &T::cameraY, "SFace", &T::sceneFacing, "SStep", &T::sceneStep,
        "CurScene", &T::currentScene, "CurEvent", &T::currentEvent, "CurItem", &T::currentItem,
        "CurrentBattle", &T::currentBattle, "Where", &T::location, "Brole", &T::battleRoles, "BRoleAmount", &T::battleRoleCount,
        "Bx", &T::battleCursorX, "By", &T::battleCursorY, "Ax", &T::battleAimX, "Ay", &T::battleAimY,
        "BattleResult", &T::battleResult, "BattleRound", &T::battleRound,
        "MAX_ADD_PRO", &T::maxAddPro,
        "GameRandomState", &T::gameRandomState, "SceneJumpGuardX", &T::sceneJumpGuardX, "SceneJumpGuardY", &T::sceneJumpGuardY,
        "EXP_RATE", &T::expRate, "scriptContinuation", &T::scriptContinuation,
        "characterCreation", &T::characterCreation, "sceneEntry", &T::sceneEntry, "campaignStarted", &T::campaignStarted,
        "battleControl", &T::battleControl,
        "battleOperation", &T::battleOperation, "battleAttack", &T::battleAttack,
        "nextBattleDecision", &T::nextBattleDecision,
        "ruleRuntime", &T::ruleRuntime, "ruleConfig", &T::ruleConfig);
};

namespace kysppc
{

ActionResult evaluateGameSave(const GameStateView& state)
{
    if (!state.campaignStarted) return rejectAction("Start a campaign before saving");
    if (state.location != 0 && state.location != 1) return rejectAction("Saving requires an idle world or scene");
    if (state.currentEvent >= 0 || hasAutomaticWork(state) || needsGameInput(state))
        return rejectAction("Finish the active event or game operation before saving");
    return {};
}
GameSaveCapture captureGameSave(const GameView& game, bool legacyLineage)
{
    auto availability = evaluateGameSave(game.state);
    if (!availability.accepted) return {std::move(availability), {}};
    return {{}, captureGameSnapshot(game, legacyLineage)};
}

GameSavePayload captureGameSnapshot(const GameView& game, bool legacyLineage)
{
    return {gameSaveVersion, game.content.identity, legacyLineage || game.legacySaveLineage, captureState(game.state)};
}

ActionResult validateGameSave(const GameView& game, const GameSavePayload& save)
{
    if (save.version != gameSaveVersion || !save.state) return rejectAction("Unsupported or incomplete game save");
    if (save.contentIdentity != game.content.identity) return rejectAction("Save content fingerprint differs");
    const auto& s = *save.state;
    if (s.roleCount < 0 || s.roleCount > std::size(s.roles) ||
        s.itemCount < 0 || s.itemCount > std::size(s.items) ||
        s.magicCount < 0 || s.magicCount > std::size(s.magics) ||
        s.sceneAmount < 0 || s.sceneAmount > std::size(s.scenes) ||
        s.battleRoleCount < 0 || s.battleRoleCount > std::size(s.battleRoles) ||
        s.inventory.size() != game.state.inventory.size())
        return rejectAction("Save record counts differ");
    if (s.location < 0 || s.location > 4 || s.currentScene < -1 || s.currentScene >= static_cast<int>(std::size(s.scenes)) ||
        s.sceneStep < 0 || s.sceneStep > 6 || (s.maxAddPro != 0 && s.maxAddPro != 1) || (s.semiRealTime != 0 && s.semiRealTime != 1) ||
        !std::isfinite(s.expRate) || s.expRate < 0)
        return rejectAction("Invalid saved game phase or configuration");
    const auto& continuation = s.scriptContinuation;
    if (!continuation.nextDecision || continuation.frames.size() > 1024)
        return rejectAction("Invalid saved script continuation");
    for (const auto& frame : continuation.frames)
    {
        if (frame.script < 0 || frame.script >= static_cast<int>(game.content.scriptOffsets.size()))
            return rejectAction("Saved script identity differs");
        const int offset = frame.script ? game.content.scriptOffsets[frame.script - 1] : 0;
        const int length = game.content.scriptOffsets[frame.script] - offset;
        if (length < 0 || length % 2 || frame.words.size() != length / 2 + 1 || frame.words.back() != 0)
            return rejectAction("Invalid saved script words");
        if (frame.returnEvent && (*frame.returnEvent < -1 || *frame.returnEvent >= 200))
            return rejectAction("Invalid saved script return event");
        if (frame.checkSceneTransition && (&frame != &continuation.frames.front() || !frame.returnEvent || *frame.returnEvent != -1))
            return rejectAction("Invalid saved exploration script return");
        if (const auto& tournament = frame.tournament)
            if (frame.pc < 0 || frame.pc >= static_cast<int>(frame.words.size()) || frame.words[frame.pc] != 58 ||
                tournament->stage < TournamentStage::Challenge || tournament->stage > TournamentStage::Reward ||
                tournament->round < 0 || tournament->round > 15 ||
                (tournament->round == 15 && tournament->stage != TournamentStage::Reward) ||
                tournament->rewardLine < 0 || tournament->rewardLine > 6)
                return rejectAction("Invalid saved tournament stage");
    }
    auto validInputFrame = [&](uint64_t id, int width, int opcode) {
        if (continuation.frames.empty() || !id || id >= continuation.nextDecision) return false;
        const auto& frame = continuation.frames.back();
        return frame.pc >= 0 && frame.pc + width < static_cast<int>(frame.words.size()) && frame.words[frame.pc] == opcode;
    };
    if (const auto* decision = std::get_if<ScriptChoiceDecision>(&continuation.decision))
    {
        if (continuation.frames.empty() || !decision->id || decision->id >= continuation.nextDecision ||
            decision->options.empty() || (decision->width != 1 && decision->width != 3 && decision->width != 8))
            return rejectAction("Invalid saved script decision");
        const auto& frame = continuation.frames.back();
        if (frame.pc < 0 || frame.pc + decision->width >= static_cast<int>(frame.words.size()))
            return rejectAction("Invalid saved script decision position");
        const auto opcode = frame.words[frame.pc];
        if (decision->effect == ScriptChoiceEffect::Shop)
        {
            if (decision->width != 1 || opcode != 64 || decision->destination < 0 || decision->destination >= 5 ||
                decision->options.size() != decision->values.size() || decision->values.size() > 5)
                return rejectAction("Invalid saved shop decision");
            int previous = -1;
            for (int slot : decision->values)
            {
                if (slot <= previous || slot >= 5 || s.shops[decision->destination].Amount[slot] <= 0 ||
                    s.shops[decision->destination].Item[slot] < 0 || s.shops[decision->destination].Item[slot] >= s.itemCount)
                    return rejectAction("Invalid saved shop offer");
                previous = slot;
            }
        }
        else if (decision->effect == ScriptChoiceEffect::Branch ?
            (decision->width != 3 || decision->options.size() != 2 || (opcode != 5 && opcode != 9 && opcode != 11) ||
             frame.words[frame.pc + 1] != decision->yesJump || frame.words[frame.pc + 2] != decision->noJump) :
            (decision->width != 8 || opcode != 50 || decision->destination < 0 || decision->destination >= 0x8000 ||
             decision->effect < ScriptChoiceEffect::StoreIndex || decision->effect > ScriptChoiceEffect::YesNoFlag ||
             (decision->effect == ScriptChoiceEffect::StoreKey && decision->options.size() != 8)))
            return rejectAction("Saved script decision does not match its instruction");
    }
    if (const auto* number = std::get_if<ScriptNumberDecision>(&continuation.decision))
        if (!validInputFrame(number->id, 8, 50) || number->minimum > number->maximum || number->minimum < 0 ||
            number->maximum > 32767 || number->initial < number->minimum || number->initial > number->maximum ||
            number->destination < 0 || number->destination >= 0x8000)
            return rejectAction("Invalid saved number decision");
    if (const auto* text = std::get_if<ScriptTextDecision>(&continuation.decision))
    {
        const int counts[]{s.roleCount, s.itemCount, s.magicCount, s.sceneAmount};
        if (!validInputFrame(text->id, 8, 50) || text->recordKind < 0 || text->recordKind > 3 ||
            text->record < 0 || text->record >= counts[text->recordKind] || text->maximumBytes < 0 ||
            text->maximumBytes > (text->recordKind == 1 ? 20 : 10)) return rejectAction("Invalid saved text decision");
    }
    if (const auto* aim = std::get_if<ScriptAimDecision>(&continuation.decision))
        if (!validInputFrame(aim->id, 8, 50) || continuation.frames.back().words[continuation.frames.back().pc + 1] != 29 ||
            aim->actor < 0 || aim->actor >= s.battleRoleCount || aim->range < 0 || aim->range > 32767 ||
            aim->destination < 0 || aim->destination >= 0x8000 || aim->originX < 0 || aim->originX >= 64 ||
            aim->originY < 0 || aim->originY >= 64) return rejectAction("Invalid saved script aim decision");
    if (const auto& creation = s.characterCreation)
        if (creation->stage < CharacterCreationStage::Name || creation->stage > CharacterCreationStage::Opening ||
            !creation->decision || creation->decision >= creation->nextDecision || creation->name.size() > 1024 || s.campaignStarted)
            return rejectAction("Invalid saved character creation");
    if (s.sceneEntry && (s.sceneEntry->stage < SceneEntryStage::Opening || s.sceneEntry->stage > SceneEntryStage::Complete))
        return rejectAction("Invalid saved scene entry");
    if (!s.nextBattleDecision) return rejectAction("Invalid saved battle decision counter");
    if (const auto& attack = s.battleAttack)
    {
        if (!s.battleControl || s.battleControl->stage != BattleControlStage::AfterAction ||
            s.battleControl->actor != attack->actor || !s.battleControl->command ||
            s.location != 2 || attack->actor < 0 || attack->actor >= s.battleRoleCount || attack->slot < 0 || attack->slot >= 10 ||
            attack->magic <= 0 || attack->magic >= s.magicCount || attack->level < 1 || attack->level > 10 ||
            attack->strike < 0 || attack->strike > 2 || attack->scriptDepth > continuation.frames.size() ||
            attack->stage < BattleAttackStage::Strike || attack->stage > BattleAttackStage::Finish)
            return rejectAction("Invalid saved battle attack");
    }
    if (const auto& operation = s.battleOperation)
    {
        if (operation->stage < BattleOperationStage::Initialize || operation->stage > BattleOperationStage::Finish ||
            operation->battle < 0 || operation->battle >= static_cast<int>(game.content.battles.size()) ||
            operation->actor < 0 || operation->actor > s.battleRoleCount || operation->decision >= s.nextBattleDecision ||
            operation->scriptDepth > continuation.frames.size()) return rejectAction("Invalid saved battle operation");
        if (operation->stage == BattleOperationStage::Roster && !operation->decision)
            return rejectAction("Invalid saved battle roster decision");
        if (operation->stage >= BattleOperationStage::Combat && s.location != 2)
            return rejectAction("Invalid saved battle phase");
        if (s.battleControl && operation->stage != BattleOperationStage::Combat)
            return rejectAction("Battle controller outside combat");
        if (operation->returnToScript)
        {
            if (!operation->scriptDepth) return rejectAction("Battle has no waiting script");
            const auto& frame = continuation.frames[operation->scriptDepth - 1];
            if (frame.pc < 5 || frame.pc >= static_cast<int>(frame.words.size()) || frame.words[frame.pc - 5] != 6 ||
                frame.words[frame.pc - 4] != operation->battle || frame.words[frame.pc - 3] != operation->winJump ||
                frame.words[frame.pc - 2] != operation->lossJump || frame.words[frame.pc - 1] != operation->getexp)
                return rejectAction("Saved battle does not match its waiting instruction");
        }
        else if (operation->scriptDepth)
        {
            const auto& frame = continuation.frames[operation->scriptDepth - 1];
            if (!frame.tournament || frame.tournament->stage != TournamentStage::Result)
                return rejectAction("Saved battle has no owned caller");
        }
    }
    if (const auto& control = s.battleControl)
    {
        if (s.location != 2 || control->stage < BattleControlStage::Cycle || control->stage > BattleControlStage::RoundEnd ||
            control->actor < 0 || control->actor > s.battleRoleCount || control->decision >= s.nextBattleDecision ||
            (control->stage == BattleControlStage::AfterAction && control->actor >= s.battleRoleCount))
            return rejectAction("Invalid saved battle controller");
        if (control->command)
        {
            if (control->stage != BattleControlStage::AfterAction || control->before.size() > 200 ||
                control->before.size() <= static_cast<size_t>(control->actor) ||
                control->command->action < BattleAction::Move || control->command->action > BattleAction::None ||
                control->command->item < -1 || control->command->item >= s.itemCount ||
                control->command->magicSlot < -1 || control->command->magicSlot >= 10 ||
                control->command->x < -1 || control->command->x >= 64 || control->command->y < -1 || control->command->y >= 64 ||
                control->command->autoModes.size() > 200 ||
                (!control->command->autoModes.empty() && control->command->action != BattleAction::Auto))
                return rejectAction("Invalid saved battle command continuation");
            std::vector<int> modeActors;
            for (const auto& choice : control->command->autoModes)
            {
                if (choice.actor < 0 || choice.actor >= s.battleRoleCount || choice.mode < 0 || choice.mode > 3 ||
                    std::find(modeActors.begin(), modeActors.end(), choice.actor) != modeActors.end())
                    return rejectAction("Invalid saved battle auto modes");
                modeActors.push_back(choice.actor);
            }
            for (const auto& image : control->before)
                if (image.actor.rnum < 0 || image.actor.rnum >= s.roleCount ||
                    image.actor.X < 0 || image.actor.X >= 64 || image.actor.Y < 0 || image.actor.Y >= 64)
                    return rejectAction("Invalid saved battle command participant");
        }
        if (control->stage == BattleControlStage::Command)
        {
            if (!control->decision || control->actor >= s.battleRoleCount || s.battleRoles[control->actor].Dead ||
                s.battleRoles[control->actor].Team != 0 || control->turnStart.rnum != s.battleRoles[control->actor].rnum ||
                control->turnStart.X < 0 || control->turnStart.X >= 64 || control->turnStart.Y < 0 || control->turnStart.Y >= 64)
                return rejectAction("Invalid saved manual battle turn");
        }
    }
    if (s.battleControl || s.battleOperation || s.battleAttack)
    {
        for (int actor = 0; actor < s.battleRoleCount; ++actor)
            if (s.battleRoles[actor].rnum < 0 || s.battleRoles[actor].rnum >= s.roleCount ||
                s.battleRoles[actor].X < 0 || s.battleRoles[actor].X >= 64 || s.battleRoles[actor].Y < 0 || s.battleRoles[actor].Y >= 64)
                return rejectAction("Invalid saved battle participant");
    }
    return {};
}

ActionResult Game::restoreSave(const GameSavePayload& save)
{
    auto& game = *runtime_;
    auto validation = validateGameSave(game, save);
    if (!validation.accepted) return validation;
    restoreSnapshot(*save.state);
    game.legacySaveLineage = save.legacyLineage;
    game.exploration.rebuildEntrances();
    game.battle.resetPresentationCache();
    game.presentationEvents.clear();
    if (game.state.location == 2 && (game.state.battleControl || game.state.battleOperation))
        game.presentationEvents.emplace_back(BattleStartedEvent{game.state.currentBattle, game.state.battleRecord.MusicNum,
            game.state.semiRealTime == 1, game.battle.captureBattleScene(game)});
    else game.presentationEvents.emplace_back(SceneRefreshEvent{});
    return {};
}

void writeGameSave(const GameSavePayload& save, const std::filesystem::path& path)
{
    std::string json;
    if (auto error = glz::write_json(save, json))
        throw std::runtime_error("Cannot encode game save: " + glz::format_error(error, json));
    const auto temporary = std::filesystem::path(path.native() + std::filesystem::path(".tmp").native());
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        output.write(json.data(), json.size());
        output.close();
        if (!output) throw std::runtime_error("Cannot write game save");
    }
    // A failed write leaves the previous complete save available.
    std::filesystem::copy_file(temporary, path, std::filesystem::copy_options::overwrite_existing);
    std::filesystem::remove(temporary);
}

GameSavePayload readGameSave(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input || input.tellg() < 0 || input.tellg() > 256 * 1024 * 1024)
        throw std::runtime_error("Cannot read game save or save exceeds size limit");
    std::string json(static_cast<size_t>(input.tellg()), '\0');
    input.seekg(0);
    input.read(json.data(), json.size());
    if (!input) throw std::runtime_error("Cannot read game save");
    GameSavePayload save;
    constexpr glz::opts options{.error_on_missing_keys = true};
    if (auto error = glz::read<options>(save, json))
        throw std::runtime_error("Invalid game save: " + glz::format_error(error, json));
    return save;
}

} // namespace kysppc
