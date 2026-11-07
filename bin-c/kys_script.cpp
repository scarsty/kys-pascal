#include "kys_campaign_legacy.h"
#include "kys_script_execution.h"
#include "kys_snapshot_fields.h"
#include "kys_script.h"
#include "kys_event.h"
#include "kys_text.h"
#include "kys_battle_control.h"
#include "kys_battle.h"
#include "kys_character.h"
#include "mods/mod.h"
#include <cstring>
#include <stdexcept>
#include <format>

namespace kysppc
{

ScriptAdvanceResult ScriptMachine::advanceTournament(ScriptExecution& game, ScriptFrame& frame)
{
    auto& tournament = *frame.tournament;
    switch (tournament.stage)
    {
    case TournamentStage::Challenge:
    {
        static constexpr int heads[]{8, 21, 23, 31, 32, 43, 7, 11, 14, 20, 33, 34, 10, 12, 19, 22,
            56, 68, 13, 55, 62, 67, 70, 71, 26, 57, 60, 64, 3, 69};
        const int opponent = game.random.next() % 2;
        const int side = game.random.next() % 2;
        const int box = game.random.next() % 2;
        instruct_1(game, 2854 + tournament.round * 2 + opponent, heads[tournament.round * 2 + opponent], side * 4 + box);
        tournament.stage = TournamentStage::Result;
        return {true, ScriptBattleRequest{102 + tournament.round * 2 + opponent, 0}};
    }
    case TournamentStage::Result:
        if (game.state.battleResult != 1)
        {
            instruct_15(game);
            tournament.stage = TournamentStage::Reward;
        }
        else tournament.stage = TournamentStage::Recover;
        return {true, {}};
    case TournamentStage::Recover:
        instruct_14(game);
        instruct_13(game);
        if (tournament.round % 3 == 2)
        {
            instruct_1(game, 2891, 70, 4);
            instruct_12(game);
            instruct_14(game);
            instruct_13(game);
        }
        tournament.stage = ++tournament.round < 15 ? TournamentStage::Challenge : TournamentStage::Reward;
        return {true, {}};
    case TournamentStage::Reward:
        // Preserve the original Where != 3 check, including defeat's Where=4.
        if (game.state.location != 3 && tournament.rewardLine < 6)
        {
            const int line = tournament.rewardLine++;
            instruct_1(game, 2884 + line, 0, line == 5 ? 1 : 3);
        }
        else
        {
            if (game.state.location != 3) instruct_2(game, 0x8F, 1);
            frame.tournament.reset();
            ++frame.pc;
        }
        return {true, {}};
    }
    return {};
}

void ScriptMachine::beginScriptShop(ScriptExecution& game)
{
    const int shop = game.random.next() % 5;
    auto& continuation = data_->scriptContinuation;
    ScriptChoiceDecision decision;
    decision.id = continuation.nextDecision++;
    decision.title = "選購物品";
    decision.width = 1;
    decision.effect = ScriptChoiceEffect::Shop;
    decision.destination = shop;
    for (int slot = 0; slot < 5; ++slot)
        if (game.state.shops[shop].Amount[slot] > 0)
        {
            const int item = game.state.shops[shop].Item[slot];
            if (item < 0 || item >= game.state.itemCount) throw std::runtime_error("Invalid shop item");
            decision.options.push_back(std::format("{:<20s}{:5d}",
                cp950toutf8(game.state.items[item].Name, sizeof(game.state.items[item].Name)), game.state.shops[shop].Price[slot]));
            decision.values.push_back(slot);
        }
    instruct_1(game, 0xB9E, 0x6F, 0);
    if (decision.options.empty()) ++continuation.frames.back().pc;
    else continuation.decision = std::move(decision);
}

ScriptReturned ScriptMachine::finishScriptFrame()
{
    const auto& frame = data_->scriptContinuation.frames.back();
    ScriptReturned result{frame.returnEvent, frame.checkSceneTransition};
    data_->scriptContinuation.frames.pop_back();
    return result;
}

char* scriptName(Campaign& campaign, int kind, int record)
{
    switch (kind)
    {
    case 0: return LegacyCampaignAccess(campaign).role(record).Name;
    case 1: return LegacyCampaignAccess(campaign).item(record).Name;
    case 2: return LegacyCampaignAccess(campaign).magic(record).Name;
    case 3: return LegacyCampaignAccess(campaign).scene(record).Name;
    default: throw std::runtime_error("Invalid script name record kind");
    }
}
void requireVariable(int index)
{
    if (index < 0 || index >= 0x8000) throw std::runtime_error("Script variable is out of bounds");
}
bool ScriptMachine::yieldExtendedScriptInput(ScriptExecution& game, const std::vector<int>& args)
{
    if (mods::active(game).instruction50UsesItemCheck(args[0])) return false;
    auto& continuation = data_->scriptContinuation;
    auto value = [&](int argument, int bit) { return scriptValue(game.state, bit, args[1], args[argument]); };
    switch (args[0])
    {
    case 29:
    {
        if (args[5] != 0) return false;
        const int actor = value(2, 0), range = value(3, 1);
        requireVariable(args[4]);
        if (actor < 0 || actor >= game.state.battleRoleCount || range < 0 ||
            game.state.battleCursorX < 0 || game.state.battleCursorX >= 64 || game.state.battleCursorY < 0 || game.state.battleCursorY >= 64)
            throw std::runtime_error("Invalid script aim request");
        continuation.decision = ScriptAimDecision{continuation.nextDecision++, actor, range, args[4], game.state.battleCursorX, game.state.battleCursorY};
        return true;
    }
    case 35:
        requireVariable(args[1]);
        continuation.decision = ScriptChoiceDecision{continuation.nextDecision++, "Script key input",
            {"Enter", "Escape", "Left", "Right", "Up", "Down", "Y", "N"}, true,
            0, 0, 8, ScriptChoiceEffect::StoreKey, args[1]};
        return true;
    case 36:
    {
        requireVariable(args[2]);
        // Splitting '*' into lines historically writes NULs into x50. Preserve
        // those writes even though text drawing now belongs to presentation.
        char* text = reinterpret_cast<char*>(&data_->x50[args[2]]);
        const size_t capacity = (0x8000 - args[2]) * sizeof(int16_t);
        std::string content;
        for (size_t i = 0; i < capacity && text[i]; ++i)
        {
            if (text[i] == '*') { text[i] = '\0'; content += '\n'; }
            else content += text[i];
        }
        game.presentationEvents.emplace_back(DialogueEvent{cp950toutf8(content.c_str()), -1, 0});
        continuation.decision = ScriptChoiceDecision{continuation.nextDecision++, "Script yes/no", {"No", "Yes"}, true,
            0, 0, 8, ScriptChoiceEffect::YesNoFlag, 0x7000};
        return true;
    }
    case 39:
    case 40:
    {
        const int count = value(2, 0);
        requireVariable(args[3]); requireVariable(args[4]);
        if (count < 1 || args[3] + count > 0x8000) throw std::runtime_error("Invalid script menu size");
        std::vector<std::string> options;
        for (int index = 0; index < count; ++index)
        {
            const int start = data_->x50[args[3] + index];
            requireVariable(start);
            options.push_back(cp950toutf8(reinterpret_cast<const char*>(&data_->x50[start]), (0x8000 - start) * 2));
        }
        continuation.decision = ScriptChoiceDecision{continuation.nextDecision++, "menu", std::move(options), true,
            0, 0, 8, ScriptChoiceEffect::StoreIndex, args[4]};
        return true;
    }
    case 43:
        if (mods::active(game).eventRequestsNumber(value(2, 0)))
        {
            for (int argument = 0; argument < 4; ++argument) data_->x50[0x7100 + argument] = value(argument + 3, argument + 1);
            continuation.decision = ScriptNumberDecision{continuation.nextDecision++, 0, 32767, 0, 10032, true};
            return true;
        }
        return false;
    case 50:
    {
        const int kind = value(2, 0), record = value(3, 1);
        const int counts[] = {game.state.roleCount, game.state.itemCount, game.state.magicCount, game.state.sceneAmount};
        if (kind < 0 || kind > 3) return false;
        if (record < 0 || record >= counts[kind]) throw std::runtime_error("Invalid script name record");
        const int maximum = value(5, 3);
        const int capacity = kind == 1 ? 20 : 10;
        if (maximum < 0 || maximum > capacity) throw std::runtime_error("Invalid script name length");
        continuation.decision = ScriptTextDecision{continuation.nextDecision++, "請輸入名字：",
            cp950toutf8(scriptName(game.campaign, kind, record), capacity), kind, record, maximum};
        return true;
    }
    case 51:
        requireVariable(args[1]);
        continuation.decision = ScriptNumberDecision{continuation.nextDecision++, 0, 32767, 0, args[1], false};
        return true;
    default: return false;
    }
}

void ScriptMachine::invoke(ScriptInvocation request)
{
    const int num = request.script;
    if (num < 0 || num >= static_cast<int>(content_.scriptOffsets.size()))
        throw std::runtime_error("Invalid event script: " + std::to_string(num));
    const int offset = num == 0 ? 0 : content_.scriptOffsets[num - 1];
    const int len = content_.scriptOffsets[num] - offset;
    if (offset < 0 || len < 0 || len % 2 || static_cast<size_t>(offset) + len > content_.scriptBytes.size())
        throw std::runtime_error("Invalid event byte range: script " + std::to_string(num));
    ScriptFrame frame{num, 0, std::vector<int16_t>(len / 2 + 1, 0)};
    frame.returnEvent = request.returnEvent;
    frame.checkSceneTransition = request.checkSceneTransition;
    if (len) std::memcpy(frame.words.data(), content_.scriptBytes.data() + offset, len);
    data_->scriptContinuation.frames.push_back(std::move(frame));
}

ActionResult ScriptMachine::validate(const GameView& game, const AnswerScriptChoice& reply) const
{
    const auto* decision = std::get_if<ScriptChoiceDecision>(&data_->scriptContinuation.decision);
    if (!decision || decision->id != reply.decision) return rejectAction("No matching pending script decision");
    if (reply.index == -1 && decision->cancelAllowed) return {};
    if (reply.index < 0 || reply.index >= static_cast<int>(decision->options.size())) return rejectAction("Choice is outside the available options");
    return {};
}
ActionResult ScriptMachine::answer(ScriptExecution& game, const AnswerScriptChoice& reply)
{
    auto validation = validate(game, reply);
    if (!validation.accepted) return validation;
    auto& continuation = data_->scriptContinuation;
    const auto decision = std::get<ScriptChoiceDecision>(continuation.decision);
    switch (decision.effect)
    {
    case ScriptChoiceEffect::Branch:
        continuation.frames.back().pc += reply.index == 1 ? decision.yesJump : decision.noJump;
        break;
    case ScriptChoiceEffect::StoreIndex: data_->x50[decision.destination] = reply.index + 1; break;
    case ScriptChoiceEffect::YesNoFlag: data_->x50[decision.destination] = reply.index == 1 ? 0 : 1; break;
    case ScriptChoiceEffect::StoreKey:
    {
        // Pascal-compatible key values, independent of SDL's key constants.
        static constexpr int keys[]{13, 27, 154, 156, 158, 152, 'y', 'n'};
        data_->x50[decision.destination] = keys[reply.index < 0 ? 1 : reply.index];
        break;
    }
    case ScriptChoiceEffect::Shop:
        if (reply.index >= 0)
        {
            const int shop = decision.destination, slot = decision.values[reply.index];
            const int price = game.state.shops[shop].Price[slot];
            if (instruct_31(game, price, 1, 0) == 1)
            {
                instruct_2(game, game.state.shops[shop].Item[slot], 1);
                instruct_32(game, game.content.moneyId, -price);
                game.campaign.consumeShopStock(shop, slot);
                instruct_1(game, 0xBA0, 0x6F, 0);
            }
            else instruct_1(game, 0xB9F, 0x6F, 0);
        }
        break;
    }
    continuation.frames.back().pc += decision.width;
    continuation.decision = std::monostate{};
    return {};
}
ActionResult ScriptMachine::validate(const GameView& game, const AnswerScriptNumber& reply) const
{
    const auto* decision = std::get_if<ScriptNumberDecision>(&data_->scriptContinuation.decision);
    if (!decision || decision->id != reply.decision) return rejectAction("No matching script number decision");
    if (reply.value < decision->minimum || reply.value > decision->maximum) return rejectAction("Number is outside the allowed range");
    return {};
}
ActionResult ScriptMachine::validate(const GameView& game, const AnswerScriptKey& reply) const
{
    const auto* decision = std::get_if<ScriptChoiceDecision>(&data_->scriptContinuation.decision);
    if (!decision || decision->id != reply.decision || decision->effect != ScriptChoiceEffect::StoreKey)
        return rejectAction("No matching script key decision");
    if (reply.value < -32768 || reply.value > 32767) return rejectAction("Script key is outside the legacy key range");
    return {};
}
ActionResult ScriptMachine::validate(const GameView& game, const AnswerScriptText& reply) const
{
    const auto* decision = std::get_if<ScriptTextDecision>(&data_->scriptContinuation.decision);
    if (!decision || decision->id != reply.decision) return rejectAction("No matching script text decision");
    if (reply.text.size() > 1024) return rejectAction("Script text exceeds the input limit");
    return {};
}
ActionResult ScriptMachine::answer(ScriptExecution& game, const AnswerScriptNumber& reply)
{
    auto validation = validate(game, reply);
    if (!validation.accepted) return validation;
    const auto decision = std::get<ScriptNumberDecision>(data_->scriptContinuation.decision);
    data_->x50[decision.destination] = reply.value;
    if (decision.clearResultFlag) data_->x50[0x7000] = 0;
    data_->scriptContinuation.frames.back().pc += 8;
    data_->scriptContinuation.decision = std::monostate{};
    return {};
}
ActionResult ScriptMachine::answer(ScriptExecution& game, const AnswerScriptKey& reply)
{
    auto validation = validate(game, reply);
    if (!validation.accepted) return validation;
    const auto& decision = std::get<ScriptChoiceDecision>(data_->scriptContinuation.decision);
    data_->x50[decision.destination] = reply.value;
    data_->scriptContinuation.frames.back().pc += decision.width;
    data_->scriptContinuation.decision = std::monostate{};
    return {};
}
ActionResult ScriptMachine::answer(ScriptExecution& game, const AnswerScriptText& reply)
{
    auto validation = validate(game, reply);
    if (!validation.accepted) return validation;
    const auto decision = std::get<ScriptTextDecision>(data_->scriptContinuation.decision);
    if (!reply.cancel)
    {
        const auto text = utf8tocp950(reply.text);
        const auto count = std::min(static_cast<size_t>(decision.maximumBytes), text.size());
        char* destination = scriptName(game.campaign, decision.recordKind, decision.record);
        std::memcpy(destination, text.data(), count);
        if (count < 10) destination[count] = '\0';
    }
    data_->scriptContinuation.frames.back().pc += 8;
    data_->scriptContinuation.decision = std::monostate{};
    return {};
}

bool validScriptAimTarget(const GameView& game, const ScriptAimDecision& decision, int x, int y)
{
    return x >= 0 && x < 64 && y >= 0 && y < 64 &&
        std::abs(x - decision.originX) + std::abs(y - decision.originY) <= decision.range && game.state.battleField[3][x][y] >= 0;
}
ActionResult ScriptMachine::validate(const GameView& game, const AnswerScriptAim& reply) const
{
    const auto* decision = std::get_if<ScriptAimDecision>(&data_->scriptContinuation.decision);
    if (!decision || decision->id != reply.decision) return rejectAction("No matching script aim decision");
    if (reply.cancel && ((reply.x == -1 && reply.y == -1) ||
        (reply.x == decision->originX && reply.y == decision->originY))) return {};
    return validScriptAimTarget(game, *decision, reply.x, reply.y) ? ActionResult{} : rejectAction("Invalid script aim target");
}
ActionResult ScriptMachine::answer(ScriptExecution& game, const AnswerScriptAim& reply)
{
    const auto validation = validate(game, reply);
    if (!validation.accepted) return validation;
    const auto decision = std::get<ScriptAimDecision>(data_->scriptContinuation.decision);
    game.battle.setScriptAim(reply.x < 0 ? decision.originX : reply.x, reply.y < 0 ? decision.originY : reply.y);
    data_->x50[28927] = reply.cancel ? 0 : 1;
    auto battleInput = game.battle.execution(game, data_->scriptContinuation.frames.size());
    game.battle.setAnimationPosition(battleInput, 0, decision.range);
    data_->x50[decision.destination] = game.state.battleField[2][game.state.battleAimX][game.state.battleAimY];
    data_->scriptContinuation.frames.back().pc += 8;
    data_->scriptContinuation.decision = std::monostate{};
    return {true, reply.cancel ? ActionStatus::Canceled : ActionStatus::Completed, {}};
}

ScriptAdvanceResult ScriptMachine::advance(ScriptExecution& game)
{
    auto& continuation = data_->scriptContinuation;
    if (continuation.frames.empty() || !std::holds_alternative<std::monostate>(continuation.decision)) return {};
    auto& frame = continuation.frames.back();
    if (frame.tournament) return advanceTournament(game, frame);
    auto& e = frame.words;
    auto& i = frame.pc;
    const int num = frame.script, len = static_cast<int>(e.size() - 1) * 2;
    if (i < 0 || i >= len / 2 || e[i] < 0) { return {true, finishScriptFrame()}; }
    if (e[i] >= eventWidths.size() || i + eventWidths[e[i]] > len / 2)
        throw std::runtime_error("Invalid/truncated event opcode at script " + std::to_string(num) + " pc " + std::to_string(i));
    game.presentationEvents.emplace_back(ScriptInstructionEvent{num, i, e[i]});
    switch (e[i])
    {
    case 0:
        instruct_0(game);
        i += 1;
        break;
    case 1:
        game.presentationEvents.emplace_back(DialogueEvent{readTalk(game, e[i + 1]), e[i + 2], e[i + 3]});
        i += 4;
        break;
    case 2:
        instruct_2(game, e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 3:
    {
        std::vector<int> list(13);
        for (int j = 0; j < 13; j++)
        {
            list[j] = e[i + 1 + j];
        }
        instruct_3(game, list);
        i += 14;
        break;
    }
    case 4:
        i += instruct_4(game.state, e[i + 1], e[i + 2], e[i + 3]);
        i += 4;
        break;
    case 5:
        continuation.decision = ScriptChoiceDecision{continuation.nextDecision++, "是否與之戰鬥？", {"取消", "戰鬥"}, true,
            e[i + 1], e[i + 2], 3};
        return {true, {}};
    case 6:
    {
        const ScriptBattleRequest request{e[i + 1], e[i + 4], true, e[i + 2], e[i + 3]};
        i += 5;
        return {true, request};
    }
    case 7:
        i += 1;
        return {true, finishScriptFrame()};
    case 8:
        instruct_8(game, e[i + 1]);
        i += 2;
        break;
    case 9:
        continuation.decision = ScriptChoiceDecision{continuation.nextDecision++, "是否要求加入？", {"取消", "要求"}, true,
            e[i + 1], e[i + 2], 3};
        return {true, {}};
    case 10:
        instruct_10(game, e[i + 1]);
        i += 2;
        break;
    case 11:
        continuation.decision = ScriptChoiceDecision{continuation.nextDecision++, mods::active(game).confirmationPrompt(), {" 否", " 是"}, true,
            e[i + 1], e[i + 2], 3};
        return {true, {}};
    case 12:
        instruct_12(game);
        i += 1;
        break;
    case 13:
        instruct_13(game);
        i += 1;
        break;
    case 14:
        instruct_14(game);
        i += 1;
        break;
    case 15:
        instruct_15(game);
        i += 1;
        return {true, finishScriptFrame()};
    case 16:
        i += instruct_16(game.state, e[i + 1], e[i + 2], e[i + 3]);
        i += 4;
        break;
    case 17:
    {
        std::vector<int> list(5);
        for (int j = 0; j < 5; j++)
        {
            list[j] = e[i + 1 + j];
        }
        instruct_17(game, list);
        i += 6;
        break;
    }
    case 18:
        i += instruct_18(game, e[i + 1], e[i + 2], e[i + 3]);
        i += 4;
        break;
    case 19:
        instruct_19(game, e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 20:
        i += instruct_20(game.state, e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 21:
        instruct_21(game, e[i + 1]);
        i += 2;
        break;
    case 22:
        instruct_22(game);
        i += 1;
        break;
    case 23:
        instruct_23(game, e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 24:
        instruct_24();
        i += 1;
        break;
    case 25:
        instruct_25(game, e[i + 1], e[i + 2], e[i + 3], e[i + 4]);
        i += 5;
        break;
    case 26:
        instruct_26(game, e[i + 1], e[i + 2], e[i + 3], e[i + 4], e[i + 5]);
        i += 6;
        break;
    case 27:
        instruct_27(game, e[i + 1], e[i + 2], e[i + 3]);
        i += 4;
        break;
    case 28:
        i += instruct_28(game.state, e[i + 1], e[i + 2], e[i + 3], e[i + 4], e[i + 5]);
        i += 6;
        break;
    case 29:
        i += instruct_29(game, e[i + 1], e[i + 2], e[i + 3], e[i + 4], e[i + 5]);
        i += 6;
        break;
    case 30:
        instruct_30(game, e[i + 1], e[i + 2], e[i + 3], e[i + 4]);
        i += 5;
        break;
    case 31:
        i += instruct_31(game, e[i + 1], e[i + 2], e[i + 3]);
        i += 4;
        break;
    case 32:
        instruct_32(game, e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 33:
        instruct_33(game, e[i + 1], e[i + 2], e[i + 3]);
        i += 4;
        break;
    case 34:
        instruct_34(game, e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 35:
        instruct_35(game, e[i + 1], e[i + 2], e[i + 3], e[i + 4]);
        i += 5;
        break;
    case 36:
        i += instruct_36(game.state, e[i + 1], e[i + 2], e[i + 3]);
        i += 4;
        break;
    case 37:
        instruct_37(game, e[i + 1]);
        i += 2;
        break;
    case 38:
        instruct_38(game, e[i + 1], e[i + 2], e[i + 3], e[i + 4]);
        i += 5;
        break;
    case 39:
        instruct_39(game, e[i + 1]);
        i += 2;
        break;
    case 40:
        instruct_40(game, e[i + 1]);
        i += 2;
        break;
    case 41:
        instruct_41(game, e[i + 1], e[i + 2], e[i + 3]);
        i += 4;
        break;
    case 42:
        i += instruct_42(game.state, e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 43:
        i += instruct_43(game, e[i + 1], e[i + 2], e[i + 3]);
        i += 4;
        break;
    case 44:
        instruct_44(game, e[i + 1], e[i + 2], e[i + 3], e[i + 4], e[i + 5], e[i + 6]);
        i += 7;
        break;
    case 45:
        instruct_45(game, e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 46:
        instruct_46(game, e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 47:
        instruct_47(game, e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 48:
        instruct_48(game, e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 49:
        instruct_49(game, e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 50:
    {
        std::vector<int> list(7);
        for (int j = 0; j < 7; j++)
        {
            list[j] = e[i + 1 + j];
        }
        if (yieldExtendedScriptInput(game, list)) return {true, {}};
        if (list[0] == 43 && !mods::active(game).instruction50UsesItemCheck(list[0]))
        {
            const int child = scriptValue(game.state, 0, list[1], list[2]);
            if (child != 201 && child != 202 && !mods::active(game).eventRequestsNumber(child))
            {
                for (int arg = 0; arg < 4; ++arg)
                    data_->x50[0x7100 + arg] = scriptValue(game.state, arg + 1, list[1], list[arg + 3]);
                i += 8;
                game.transfer.invocation = ScriptInvocation{child};
                break;
            }
        }
        int p = instruct_50(game, list);
        i += 8;
        if (p < 622592)
        {
            i += p;
        }
        else
        {
            auto target = i + ((static_cast<int64_t>(p) + 32768) / 655360) - 1;
            if (target < 0 || target >= len / 2)
            {
                throw std::runtime_error("Invalid event mutation target at script " + std::to_string(num) + " pc " + std::to_string(i - 8));
            }
            e[target] = p % 655360;
        }
        break;
    }
    case 51:
        instruct_51(game);
        i += 1;
        break;
    case 52:
        instruct_52(game);
        i += 1;
        break;
    case 53:
        instruct_53(game);
        i += 1;
        break;
    case 54:
        instruct_54(game);
        i += 1;
        break;
    case 55:
        i += instruct_55(game.state, e[i + 1], e[i + 2], e[i + 3], e[i + 4]);
        i += 5;
        break;
    case 56:
        instruct_56(game, e[i + 1]);
        i += 2;
        break;
    case 57:
        instruct_57(game);
        i += 1;
        break;
    case 58:
        frame.tournament = TournamentContinuation{};
        break;
    case 59:
        instruct_59(game);
        i += 1;
        break;
    case 60:
        i += instruct_60(game.state, e[i + 1], e[i + 2], e[i + 3], e[i + 4], e[i + 5]);
        i += 6;
        break;
    case 61:
        i += instruct_61(game.state, e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 62:
        instruct_62(game, e[i + 1], e[i + 2], e[i + 3], e[i + 4], e[i + 5], e[i + 6]);
        i += 7;
        return {true, finishScriptFrame()};
    case 63:
        instruct_63(game, e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 64:
        beginScriptShop(game);
        break;
    case 65: i += 1; break;    // NOP
    case 66:
        instruct_66(game, e[i + 1]);
        i += 2;
        break;
    case 67:
        instruct_67(game, e[i + 1]);
        i += 2;
        break;
    default: i += 1; break;
    }
    return {true, {}};
}

ScriptMachine::ScriptMachine(const GameContent& content) : content_(content), data_(std::make_unique<ScriptData>()) {}
ScriptMachine::~ScriptMachine() = default;
void ScriptMachine::restore(const GameState& snapshot)
{
    copySnapshotField(data_->x50, snapshot.x50);
    data_->scriptContinuation = snapshot.scriptContinuation;
}
void ScriptMachine::resumeBattle(size_t depth, bool victory, int winJump, int lossJump)
{
    if (!depth || data_->scriptContinuation.frames.size() != depth)
        throw std::runtime_error("Battle lost its waiting script frame");
    data_->scriptContinuation.frames.back().pc += victory ? winJump : lossJump;
}
void ScriptMachine::setBattleActor(int actor) { data_->x50[28005] = actor; }

} // namespace kysppc
