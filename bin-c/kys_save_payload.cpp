#include "kys_runtime.h"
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
KYS_RECORD_JSON(TRole);
KYS_RECORD_JSON(TItem);
KYS_RECORD_JSON(TScene);
KYS_RECORD_JSON(TMagic);
KYS_RECORD_JSON(TShop);
KYS_RECORD_JSON(TBattleRole);
KYS_RECORD_JSON(TWarData);
#undef KYS_RECORD_JSON

// Explicit schema avoids aggregate reflection treating each element of the
// original C arrays as a separate constructor argument.
template <> struct glz::meta<GameState>
{
    using T = GameState;
    static constexpr auto value = glz::object(
        "InShip", &T::InShip, "SavedSceneIndex", &T::SavedSceneIndex,
        "Mx", &T::Mx, "My", &T::My, "Sx", &T::Sx, "Sy", &T::Sy, "MFace", &T::MFace,
        "ShipX", &T::ShipX, "ShipY", &T::ShipY, "ShipX1", &T::ShipX1, "ShipY1", &T::ShipY1, "ShipFace", &T::ShipFace,
        "TeamList", &T::TeamList, "RItemList", &T::RItemList,
        "Rrole", &T::Rrole, "Ritem", &T::Ritem, "Rscene", &T::Rscene, "Rmagic", &T::Rmagic, "RShop", &T::RShop,
        "SceneAmount", &T::SceneAmount, "RoleCount", &T::RoleCount, "ItemCount", &T::ItemCount, "MagicCount", &T::MagicCount,
        "SData", &T::SData, "DData", &T::DData, "BField", &T::BField, "WarSta", &T::WarSta,
        "ExitSceneMusicNum", &T::ExitSceneMusicNum, "x50", &T::x50, "SceneRolePic", &T::SceneRolePic,
        "NeedRefreshScene", &T::NeedRefreshScene, "SEMIREAL", &T::SEMIREAL,
        "Cx", &T::Cx, "Cy", &T::Cy, "SFace", &T::SFace, "SStep", &T::SStep,
        "CurScene", &T::CurScene, "CurEvent", &T::CurEvent, "CurItem", &T::CurItem,
        "CurrentBattle", &T::CurrentBattle, "Where", &T::Where, "Brole", &T::Brole, "BRoleAmount", &T::BRoleAmount,
        "Bx", &T::Bx, "By", &T::By, "Ax", &T::Ax, "Ay", &T::Ay,
        "BattleResult", &T::BattleResult, "BattleRound", &T::BattleRound,
        "MainMapStep", &T::MainMapStep, "MainMapStill", &T::MainMapStill, "MainMapStillcount", &T::MainMapStillcount,
        "GameRandomState", &T::GameRandomState, "SceneJumpGuardX", &T::SceneJumpGuardX, "SceneJumpGuardY", &T::SceneJumpGuardY,
        "EXP_RATE", &T::EXP_RATE, "scriptContinuation", &T::scriptContinuation,
        "characterCreation", &T::characterCreation, "sceneEntry", &T::sceneEntry, "campaignStarted", &T::campaignStarted,
        "battleControl", &T::battleControl,
        "battleOperation", &T::battleOperation, "battleAttack", &T::battleAttack,
        "nextBattleDecision", &T::nextBattleDecision,
        "ruleRuntime", &T::ruleRuntime, "ruleConfig", &T::ruleConfig);
};

ActionResult EvaluateGameSave(const GameState& state)
{
    if (!state.campaignStarted) return RejectAction("Start a campaign before saving");
    if (state.Where != 0 && state.Where != 1) return RejectAction("Saving requires an idle world or scene");
    if (state.CurEvent >= 0 || HasAutomaticWork(state) || NeedsGameInput(state))
        return RejectAction("Finish the active event or game operation before saving");
    return {};
}
GameSaveCapture CaptureGameSave(const GameRuntime& game, bool legacyLineage)
{
    auto availability = EvaluateGameSave(game.state);
    if (!availability.accepted) return {std::move(availability), {}};
    return {{}, CaptureGameSnapshot(game, legacyLineage)};
}

GameSavePayload CaptureGameSnapshot(const GameRuntime& game, bool legacyLineage)
{
    return {6, game.content.identity, legacyLineage || game.legacySaveLineage, std::make_unique<GameState>(game.state)};
}

ActionResult ValidateGameSave(const GameRuntime& game, const GameSavePayload& save)
{
    if (save.version != 6 || !save.state) return RejectAction("Unsupported or incomplete game save");
    if (save.contentIdentity != game.content.identity) return RejectAction("Save content fingerprint differs");
    const auto& s = *save.state;
    if (s.RoleCount < 0 || s.RoleCount > std::size(s.Rrole) ||
        s.ItemCount < 0 || s.ItemCount > std::size(s.Ritem) ||
        s.MagicCount < 0 || s.MagicCount > std::size(s.Rmagic) ||
        s.SceneAmount < 0 || s.SceneAmount > std::size(s.Rscene) ||
        s.BRoleAmount < 0 || s.BRoleAmount > std::size(s.Brole) ||
        s.RItemList.size() != game.state.RItemList.size())
        return RejectAction("Save record counts differ");
    if (s.Where < 0 || s.Where > 4 || s.CurScene < -1 || s.CurScene >= static_cast<int>(std::size(s.Rscene)) ||
        s.SStep < 0 || s.SStep > 6 || (s.SEMIREAL != 0 && s.SEMIREAL != 1) ||
        !std::isfinite(s.EXP_RATE) || s.EXP_RATE < 0)
        return RejectAction("Invalid saved game phase or configuration");
    const auto& continuation = s.scriptContinuation;
    if (!continuation.nextDecision || continuation.frames.size() > 1024)
        return RejectAction("Invalid saved script continuation");
    for (const auto& frame : continuation.frames)
    {
        if (frame.script < 0 || frame.script >= static_cast<int>(game.content.KIdx.size()))
            return RejectAction("Saved script identity differs");
        const int offset = frame.script ? game.content.KIdx[frame.script - 1] : 0;
        const int length = game.content.KIdx[frame.script] - offset;
        if (length < 0 || length % 2 || frame.words.size() != length / 2 + 1 || frame.words.back() != 0)
            return RejectAction("Invalid saved script words");
        if (frame.returnEvent && (*frame.returnEvent < -1 || *frame.returnEvent >= 200))
            return RejectAction("Invalid saved script return event");
        if (frame.checkSceneTransition && (&frame != &continuation.frames.front() || !frame.returnEvent || *frame.returnEvent != -1))
            return RejectAction("Invalid saved exploration script return");
        if (const auto& tournament = frame.tournament)
            if (frame.pc < 0 || frame.pc >= static_cast<int>(frame.words.size()) || frame.words[frame.pc] != 58 ||
                tournament->stage < TournamentStage::Challenge || tournament->stage > TournamentStage::Reward ||
                tournament->round < 0 || tournament->round > 15 ||
                (tournament->round == 15 && tournament->stage != TournamentStage::Reward) ||
                tournament->rewardLine < 0 || tournament->rewardLine > 6)
                return RejectAction("Invalid saved tournament stage");
    }
    const int decisions = continuation.decision.has_value() + continuation.number.has_value() + continuation.text.has_value() + continuation.aim.has_value();
    if (decisions > 1) return RejectAction("Save has conflicting script decisions");
    auto validInputFrame = [&](uint64_t id, int width, int opcode) {
        if (continuation.frames.empty() || !id || id >= continuation.nextDecision) return false;
        const auto& frame = continuation.frames.back();
        return frame.pc >= 0 && frame.pc + width < static_cast<int>(frame.words.size()) && frame.words[frame.pc] == opcode;
    };
    if (const auto& decision = continuation.decision)
    {
        if (continuation.frames.empty() || !decision->id || decision->id >= continuation.nextDecision ||
            decision->options.empty() || (decision->width != 1 && decision->width != 3 && decision->width != 8))
            return RejectAction("Invalid saved script decision");
        const auto& frame = continuation.frames.back();
        if (frame.pc < 0 || frame.pc + decision->width >= static_cast<int>(frame.words.size()))
            return RejectAction("Invalid saved script decision position");
        const auto opcode = frame.words[frame.pc];
        if (decision->effect == ScriptChoiceEffect::Shop)
        {
            if (decision->width != 1 || opcode != 64 || decision->destination < 0 || decision->destination >= 5 ||
                decision->options.size() != decision->values.size() || decision->values.size() > 5)
                return RejectAction("Invalid saved shop decision");
            int previous = -1;
            for (int slot : decision->values)
            {
                if (slot <= previous || slot >= 5 || s.RShop[decision->destination].Amount[slot] <= 0 ||
                    s.RShop[decision->destination].Item[slot] < 0 || s.RShop[decision->destination].Item[slot] >= s.ItemCount)
                    return RejectAction("Invalid saved shop offer");
                previous = slot;
            }
        }
        else if (decision->effect == ScriptChoiceEffect::Branch ?
            (decision->width != 3 || decision->options.size() != 2 || (opcode != 5 && opcode != 9 && opcode != 11) ||
             frame.words[frame.pc + 1] != decision->yesJump || frame.words[frame.pc + 2] != decision->noJump) :
            (decision->width != 8 || opcode != 50 || decision->destination < 0 || decision->destination >= 0x8000 ||
             decision->effect < ScriptChoiceEffect::StoreIndex || decision->effect > ScriptChoiceEffect::YesNoFlag ||
             (decision->effect == ScriptChoiceEffect::StoreKey && decision->options.size() != 8)))
            return RejectAction("Saved script decision does not match its instruction");
    }
    if (const auto& number = continuation.number)
        if (!validInputFrame(number->id, 8, 50) || number->minimum > number->maximum || number->minimum < 0 ||
            number->maximum > 32767 || number->initial < number->minimum || number->initial > number->maximum ||
            number->destination < 0 || number->destination >= 0x8000)
            return RejectAction("Invalid saved number decision");
    if (const auto& text = continuation.text)
    {
        const int counts[]{s.RoleCount, s.ItemCount, s.MagicCount, s.SceneAmount};
        if (!validInputFrame(text->id, 8, 50) || text->recordKind < 0 || text->recordKind > 3 ||
            text->record < 0 || text->record >= counts[text->recordKind] || text->maximumBytes < 0 ||
            text->maximumBytes > (text->recordKind == 1 ? 20 : 10)) return RejectAction("Invalid saved text decision");
    }
    if (const auto& aim = continuation.aim)
        if (!validInputFrame(aim->id, 8, 50) || continuation.frames.back().words[continuation.frames.back().pc + 1] != 29 ||
            aim->actor < 0 || aim->actor >= s.BRoleAmount || aim->range < 0 || aim->range > 32767 ||
            aim->destination < 0 || aim->destination >= 0x8000 || aim->originX < 0 || aim->originX >= 64 ||
            aim->originY < 0 || aim->originY >= 64) return RejectAction("Invalid saved script aim decision");
    if (const auto& creation = s.characterCreation)
        if (creation->stage < CharacterCreationStage::Name || creation->stage > CharacterCreationStage::Opening ||
            !creation->decision || creation->decision >= creation->nextDecision || creation->name.size() > 1024 || s.campaignStarted)
            return RejectAction("Invalid saved character creation");
    if (s.sceneEntry && (s.sceneEntry->stage < SceneEntryStage::Opening || s.sceneEntry->stage > SceneEntryStage::Complete))
        return RejectAction("Invalid saved scene entry");
    if (!s.nextBattleDecision) return RejectAction("Invalid saved battle decision counter");
    if (const auto& attack = s.battleAttack)
    {
        if (!s.battleControl || s.battleControl->stage != BattleControlStage::AfterAction ||
            s.battleControl->actor != attack->actor || !s.battleControl->command ||
            s.Where != 2 || attack->actor < 0 || attack->actor >= s.BRoleAmount || attack->slot < 0 || attack->slot >= 10 ||
            attack->magic <= 0 || attack->magic >= s.MagicCount || attack->level < 1 || attack->level > 10 ||
            attack->strike < 0 || attack->strike > 2 || attack->scriptDepth > continuation.frames.size() ||
            attack->stage < BattleAttackStage::Strike || attack->stage > BattleAttackStage::Finish)
            return RejectAction("Invalid saved battle attack");
    }
    if (const auto& operation = s.battleOperation)
    {
        if (operation->stage < BattleOperationStage::Initialize || operation->stage > BattleOperationStage::Finish ||
            operation->battle < 0 || operation->battle >= static_cast<int>(game.content.battles.size()) ||
            operation->actor < 0 || operation->actor > s.BRoleAmount || operation->decision >= s.nextBattleDecision ||
            operation->scriptDepth > continuation.frames.size()) return RejectAction("Invalid saved battle operation");
        if (operation->stage == BattleOperationStage::Roster && !operation->decision)
            return RejectAction("Invalid saved battle roster decision");
        if (operation->stage >= BattleOperationStage::Combat && s.Where != 2)
            return RejectAction("Invalid saved battle phase");
        if (s.battleControl && operation->stage != BattleOperationStage::Combat)
            return RejectAction("Battle controller outside combat");
        if (operation->returnToScript)
        {
            if (!operation->scriptDepth) return RejectAction("Battle has no waiting script");
            const auto& frame = continuation.frames[operation->scriptDepth - 1];
            if (frame.pc < 5 || frame.pc >= static_cast<int>(frame.words.size()) || frame.words[frame.pc - 5] != 6 ||
                frame.words[frame.pc - 4] != operation->battle || frame.words[frame.pc - 3] != operation->winJump ||
                frame.words[frame.pc - 2] != operation->lossJump || frame.words[frame.pc - 1] != operation->getexp)
                return RejectAction("Saved battle does not match its waiting instruction");
        }
        else if (operation->scriptDepth)
        {
            const auto& frame = continuation.frames[operation->scriptDepth - 1];
            if (!frame.tournament || frame.tournament->stage != TournamentStage::Result)
                return RejectAction("Saved battle has no owned caller");
        }
    }
    if (const auto& control = s.battleControl)
    {
        if (s.Where != 2 || control->stage < BattleControlStage::Cycle || control->stage > BattleControlStage::RoundEnd ||
            control->actor < 0 || control->actor > s.BRoleAmount || control->decision >= s.nextBattleDecision ||
            (control->stage == BattleControlStage::AfterAction && control->actor >= s.BRoleAmount))
            return RejectAction("Invalid saved battle controller");
        if (control->command)
        {
            if (control->stage != BattleControlStage::AfterAction || control->before.size() > 200 ||
                control->before.size() <= static_cast<size_t>(control->actor) ||
                control->command->action < BattleAction::Move || control->command->action > BattleAction::None ||
                control->command->item < -1 || control->command->item >= s.ItemCount ||
                control->command->magicSlot < -1 || control->command->magicSlot >= 10 ||
                control->command->x < -1 || control->command->x >= 64 || control->command->y < -1 || control->command->y >= 64 ||
                control->command->autoModes.size() > 200 ||
                (!control->command->autoModes.empty() && control->command->action != BattleAction::Auto))
                return RejectAction("Invalid saved battle command continuation");
            std::vector<int> modeActors;
            for (const auto& choice : control->command->autoModes)
            {
                if (choice.actor < 0 || choice.actor >= s.BRoleAmount || choice.mode < 0 || choice.mode > 3 ||
                    std::find(modeActors.begin(), modeActors.end(), choice.actor) != modeActors.end())
                    return RejectAction("Invalid saved battle auto modes");
                modeActors.push_back(choice.actor);
            }
            for (const auto& image : control->before)
                if (image.actor.rnum < 0 || image.actor.rnum >= s.RoleCount ||
                    image.actor.X < 0 || image.actor.X >= 64 || image.actor.Y < 0 || image.actor.Y >= 64)
                    return RejectAction("Invalid saved battle command participant");
        }
        if (control->stage == BattleControlStage::Command)
        {
            if (!control->decision || control->actor >= s.BRoleAmount || s.Brole[control->actor].Dead ||
                s.Brole[control->actor].Team != 0 || control->turnStart.rnum != s.Brole[control->actor].rnum ||
                control->turnStart.X < 0 || control->turnStart.X >= 64 || control->turnStart.Y < 0 || control->turnStart.Y >= 64)
                return RejectAction("Invalid saved manual battle turn");
        }
    }
    if (s.battleControl || s.battleOperation || s.battleAttack)
    {
        for (int actor = 0; actor < s.BRoleAmount; ++actor)
            if (s.Brole[actor].rnum < 0 || s.Brole[actor].rnum >= s.RoleCount ||
                s.Brole[actor].X < 0 || s.Brole[actor].X >= 64 || s.Brole[actor].Y < 0 || s.Brole[actor].Y >= 64)
                return RejectAction("Invalid saved battle participant");
    }
    return {};
}

ActionResult RestoreGameSave(GameRuntime& game, const GameSavePayload& save)
{
    auto validation = ValidateGameSave(game, save);
    if (!validation.accepted) return validation;
    game.state = *save.state;
    game.legacySaveLineage = save.legacyLineage;
    RebuildWorldEntrances(game);
    game.nowstep = 0;
    game.movetable.clear();
    game.presentationEvents.clear();
    if (game.state.Where == 2 && (game.state.battleControl || game.state.battleOperation))
        game.presentationEvents.emplace_back(BattleStartedEvent{game.state.CurrentBattle, game.state.WarSta.MusicNum,
            game.state.SEMIREAL == 1, CaptureBattleImages(game.state)});
    else game.presentationEvents.emplace_back(SceneRefreshEvent{});
    return {};
}

void WriteGameSave(const GameSavePayload& save, const std::filesystem::path& path)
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

GameSavePayload ReadGameSave(const std::filesystem::path& path)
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
