#include "kys_script.h"
#include "kys_battle.h"
#include "kys_battle_control.h"
#include "kys_campaign.h"
#include "kys_character.h"
#include "kys_content_io.h"
#include "kys_event.h"
#include "kys_presentation.h"
#include "kys_rule_execution.h"
#include "kys_script_battle.h"
#include "kys_script_campaign.h"
#include "kys_script_memory.h"
#include "kys_text.h"
#include "mods/mod.h"
#include "PotConv.h"
#include "filefunc.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <stdexcept>

namespace kysppc
{

ScriptAdvanceResult ScriptMachine::advanceTournament(ScriptFrame& frame)
{
    auto& tournament = *frame.tournament;
    switch (tournament.stage)
    {
    case TournamentStage::Challenge:
    {
        static constexpr int heads[]{8, 21, 23, 31, 32, 43, 7, 11, 14, 20, 33, 34, 10, 12, 19, 22,
            56, 68, 13, 55, 62, 67, 70, 71, 26, 57, 60, 64, 3, 69};
        const int opponent = random_->next() % 2;
        const int side = random_->next() % 2;
        const int box = random_->next() % 2;
        instruct_1(2854 + tournament.round * 2 + opponent, heads[tournament.round * 2 + opponent], side * 4 + box);
        tournament.stage = TournamentStage::Result;
        return {true, ScriptBattleRequest{102 + tournament.round * 2 + opponent, 0}};
    }
    case TournamentStage::Result:
        if (inputs().state.battle.battleResult != 1)
        {
            instruct_15();
            tournament.stage = TournamentStage::Reward;
        }
        else tournament.stage = TournamentStage::Recover;
        return {true, {}};
    case TournamentStage::Recover:
        instruct_14();
        instruct_13();
        if (tournament.round % 3 == 2)
        {
            instruct_1(2891, 70, 4);
            instruct_12();
            instruct_14();
            instruct_13();
        }
        tournament.stage = ++tournament.round < 15 ? TournamentStage::Challenge : TournamentStage::Reward;
        return {true, {}};
    case TournamentStage::Reward:
        // Preserve the original Where != 3 check, including defeat's Where=4.
        if (inputs().state.control.location != 3 && tournament.rewardLine < 6)
        {
            const int line = tournament.rewardLine++;
            instruct_1(2884 + line, 0, line == 5 ? 1 : 3);
        }
        else
        {
            if (inputs().state.control.location != 3) instruct_2(0x8F, 1);
            frame.tournament.reset();
            ++frame.pc;
        }
        return {true, {}};
    }
    return {};
}

void ScriptMachine::beginScriptShop()
{
    const int shop = random_->next() % 5;
    auto& continuation = data_->scriptContinuation;
    ScriptChoiceDecision decision;
    decision.id = continuation.nextDecision++;
    decision.title = "選購物品";
    decision.width = 1;
    decision.effect = ScriptChoiceEffect::Shop;
    decision.destination = shop;
    for (int slot = 0; slot < 5; ++slot)
        if (inputs().state.campaign.shops[shop].Amount[slot] > 0)
        {
            const int item = inputs().state.campaign.shops[shop].Item[slot];
            if (item < 0 || item >= inputs().state.campaign.itemCount) throw std::runtime_error("Invalid shop item");
            decision.options.push_back(std::format("{:<20s}{:5d}",
                cp950toutf8(inputs().state.campaign.items[item].Name, sizeof(inputs().state.campaign.items[item].Name)), inputs().state.campaign.shops[shop].Price[slot]));
            decision.values.push_back(slot);
        }
    instruct_1(0xB9E, 0x6F, 0);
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
    case 0: return ScriptCampaignAccess(campaign).role(record).Name;
    case 1: return ScriptCampaignAccess(campaign).item(record).Name;
    case 2: return ScriptCampaignAccess(campaign).magic(record).Name;
    case 3: return ScriptCampaignAccess(campaign).scene(record).Name;
    default: throw std::runtime_error("Invalid script name record kind");
    }
}
void requireVariable(int index)
{
    if (index < 0 || index >= 0x8000) throw std::runtime_error("Script variable is out of bounds");
}
bool ScriptMachine::yieldExtendedScriptInput(const std::vector<int>& args)
{
    if (mods::active(inputs()).instruction50UsesItemCheck(args[0])) return false;
    auto& continuation = data_->scriptContinuation;
    auto value = [&](int argument, int bit) { return scriptValue(inputs().state, bit, args[1], args[argument]); };
    switch (args[0])
    {
    case 29:
    {
        if (args[5] != 0) return false;
        const int actor = value(2, 0), range = value(3, 1);
        requireVariable(args[4]);
        if (actor < 0 || actor >= inputs().state.battle.battleRoleCount || range < 0 ||
            inputs().state.battle.battleCursorX < 0 || inputs().state.battle.battleCursorX >= 64 || inputs().state.battle.battleCursorY < 0 || inputs().state.battle.battleCursorY >= 64)
            throw std::runtime_error("Invalid script aim request");
        continuation.decision = ScriptAimDecision{continuation.nextDecision++, actor, range, args[4], inputs().state.battle.battleCursorX, inputs().state.battle.battleCursorY};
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
        events_->emplace_back(DialogueEvent{cp950toutf8(content.c_str()), -1, 0});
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
        if (mods::active(inputs()).eventRequestsNumber(value(2, 0)))
        {
            for (int argument = 0; argument < 4; ++argument) data_->x50[0x7100 + argument] = value(argument + 3, argument + 1);
            continuation.decision = ScriptNumberDecision{continuation.nextDecision++, 0, 32767, 0, 10032, true};
            return true;
        }
        return false;
    case 50:
    {
        const int kind = value(2, 0), record = value(3, 1);
        const int counts[] = {inputs().state.campaign.roleCount, inputs().state.campaign.itemCount, inputs().state.campaign.magicCount, inputs().state.campaign.sceneAmount};
        if (kind < 0 || kind > 3) return false;
        if (record < 0 || record >= counts[kind]) throw std::runtime_error("Invalid script name record");
        const int maximum = value(5, 3);
        const int capacity = kind == 1 ? 20 : 10;
        if (maximum < 0 || maximum > capacity) throw std::runtime_error("Invalid script name length");
        continuation.decision = ScriptTextDecision{continuation.nextDecision++, "請輸入名字：",
            cp950toutf8(scriptName((*campaign_), kind, record), capacity), kind, record, maximum};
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

ActionResult ScriptMachine::validate(const AnswerScriptChoice& reply) const
{
    const auto* decision = std::get_if<ScriptChoiceDecision>(&data_->scriptContinuation.decision);
    if (!decision || decision->id != reply.decision) return rejectAction("No matching pending script decision");
    if (reply.index == -1 && decision->cancelAllowed) return {};
    if (reply.index < 0 || reply.index >= static_cast<int>(decision->options.size())) return rejectAction("Choice is outside the available options");
    return {};
}
ActionResult ScriptMachine::answer(const AnswerScriptChoice& reply)
{
    auto validation = validate(reply);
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
            const int price = inputs().state.campaign.shops[shop].Price[slot];
            if (instruct_31(price, 1, 0) == 1)
            {
                instruct_2(inputs().state.campaign.shops[shop].Item[slot], 1);
                instruct_32(inputs().content.moneyId, -price);
                campaign_->consumeShopStock(shop, slot);
                instruct_1(0xBA0, 0x6F, 0);
            }
            else instruct_1(0xB9F, 0x6F, 0);
        }
        break;
    }
    continuation.frames.back().pc += decision.width;
    continuation.decision = std::monostate{};
    return {};
}
ActionResult ScriptMachine::validate(const AnswerScriptNumber& reply) const
{
    const auto* decision = std::get_if<ScriptNumberDecision>(&data_->scriptContinuation.decision);
    if (!decision || decision->id != reply.decision) return rejectAction("No matching script number decision");
    if (reply.value < decision->minimum || reply.value > decision->maximum) return rejectAction("Number is outside the allowed range");
    return {};
}
ActionResult ScriptMachine::validate(const AnswerScriptKey& reply) const
{
    const auto* decision = std::get_if<ScriptChoiceDecision>(&data_->scriptContinuation.decision);
    if (!decision || decision->id != reply.decision || decision->effect != ScriptChoiceEffect::StoreKey)
        return rejectAction("No matching script key decision");
    if (reply.value < -32768 || reply.value > 32767) return rejectAction("Script key is outside the signed 16-bit range");
    return {};
}
ActionResult ScriptMachine::validate(const AnswerScriptText& reply) const
{
    const auto* decision = std::get_if<ScriptTextDecision>(&data_->scriptContinuation.decision);
    if (!decision || decision->id != reply.decision) return rejectAction("No matching script text decision");
    if (reply.text.size() > 1024) return rejectAction("Script text exceeds the input limit");
    return {};
}
ActionResult ScriptMachine::answer(const AnswerScriptNumber& reply)
{
    auto validation = validate(reply);
    if (!validation.accepted) return validation;
    const auto decision = std::get<ScriptNumberDecision>(data_->scriptContinuation.decision);
    data_->x50[decision.destination] = reply.value;
    if (decision.clearResultFlag) data_->x50[0x7000] = 0;
    data_->scriptContinuation.frames.back().pc += 8;
    data_->scriptContinuation.decision = std::monostate{};
    return {};
}
ActionResult ScriptMachine::answer(const AnswerScriptKey& reply)
{
    auto validation = validate(reply);
    if (!validation.accepted) return validation;
    const auto& decision = std::get<ScriptChoiceDecision>(data_->scriptContinuation.decision);
    data_->x50[decision.destination] = reply.value;
    data_->scriptContinuation.frames.back().pc += decision.width;
    data_->scriptContinuation.decision = std::monostate{};
    return {};
}
ActionResult ScriptMachine::answer(const AnswerScriptText& reply)
{
    auto validation = validate(reply);
    if (!validation.accepted) return validation;
    const auto decision = std::get<ScriptTextDecision>(data_->scriptContinuation.decision);
    if (!reply.cancel)
    {
        const auto text = utf8tocp950(reply.text);
        const auto count = std::min(static_cast<size_t>(decision.maximumBytes), text.size());
        char* destination = scriptName((*campaign_), decision.recordKind, decision.record);
        std::memcpy(destination, text.data(), count);
        if (count < 10) destination[count] = '\0';
    }
    data_->scriptContinuation.frames.back().pc += 8;
    data_->scriptContinuation.decision = std::monostate{};
    return {};
}

bool validScriptAimTarget(const ScriptView& game, const ScriptAimDecision& decision, int x, int y)
{
    return x >= 0 && x < 64 && y >= 0 && y < 64 &&
        std::abs(x - decision.originX) + std::abs(y - decision.originY) <= decision.range && game.state.battle.battleField[3][x][y] >= 0;
}
ActionResult ScriptMachine::validate(const AnswerScriptAim& reply) const
{
    const auto* decision = std::get_if<ScriptAimDecision>(&data_->scriptContinuation.decision);
    if (!decision || decision->id != reply.decision) return rejectAction("No matching script aim decision");
    if (reply.cancel && ((reply.x == -1 && reply.y == -1) ||
        (reply.x == decision->originX && reply.y == decision->originY))) return {};
    return validScriptAimTarget(inputs(), *decision, reply.x, reply.y) ? ActionResult{} : rejectAction("Invalid script aim target");
}
ActionResult ScriptMachine::answer(const AnswerScriptAim& reply)
{
    const auto validation = validate(reply);
    if (!validation.accepted) return validation;
    const auto decision = std::get<ScriptAimDecision>(data_->scriptContinuation.decision);
    battle_->setScriptAim(reply.x < 0 ? decision.originX : reply.x, reply.y < 0 ? decision.originY : reply.y);
    data_->x50[28927] = reply.cancel ? 0 : 1;
    battle_->setAnimationPosition(0, decision.range);
    data_->x50[decision.destination] = inputs().state.battle.battleField[2][inputs().state.battle.battleAimX][inputs().state.battle.battleAimY];
    data_->scriptContinuation.frames.back().pc += 8;
    data_->scriptContinuation.decision = std::monostate{};
    return {true, reply.cancel ? ActionStatus::Canceled : ActionStatus::Completed, {}};
}

ScriptAdvanceResult ScriptMachine::advance()
{
    auto& continuation = data_->scriptContinuation;
    if (continuation.frames.empty() || !std::holds_alternative<std::monostate>(continuation.decision)) return {};
    auto& frame = continuation.frames.back();
    if (frame.tournament) return advanceTournament(frame);
    auto& e = frame.words;
    auto& i = frame.pc;
    const int num = frame.script, len = static_cast<int>(e.size() - 1) * 2;
    if (i < 0 || i >= len / 2 || e[i] < 0) { return {true, finishScriptFrame()}; }
    if (e[i] >= eventWidths.size() || i + eventWidths[e[i]] > len / 2)
        throw std::runtime_error("Invalid/truncated event opcode at script " + std::to_string(num) + " pc " + std::to_string(i));
    events_->emplace_back(ScriptInstructionEvent{num, i, e[i]});
    switch (e[i])
    {
    case 0:
        instruct_0();
        i += 1;
        break;
    case 1:
        events_->emplace_back(DialogueEvent{readTalk(inputs(), e[i + 1]), e[i + 2], e[i + 3]});
        i += 4;
        break;
    case 2:
        instruct_2(e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 3:
    {
        std::vector<int> list(13);
        for (int j = 0; j < 13; j++)
        {
            list[j] = e[i + 1 + j];
        }
        instruct_3(list);
        i += 14;
        break;
    }
    case 4:
        i += instruct_4(inputs().state, e[i + 1], e[i + 2], e[i + 3]);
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
        instruct_8(e[i + 1]);
        i += 2;
        break;
    case 9:
        continuation.decision = ScriptChoiceDecision{continuation.nextDecision++, "是否要求加入？", {"取消", "要求"}, true,
            e[i + 1], e[i + 2], 3};
        return {true, {}};
    case 10:
        instruct_10(e[i + 1]);
        i += 2;
        break;
    case 11:
        continuation.decision = ScriptChoiceDecision{continuation.nextDecision++, mods::active(inputs()).confirmationPrompt(), {" 否", " 是"}, true,
            e[i + 1], e[i + 2], 3};
        return {true, {}};
    case 12:
        instruct_12();
        i += 1;
        break;
    case 13:
        instruct_13();
        i += 1;
        break;
    case 14:
        instruct_14();
        i += 1;
        break;
    case 15:
        instruct_15();
        i += 1;
        return {true, finishScriptFrame()};
    case 16:
        i += instruct_16(inputs().state, e[i + 1], e[i + 2], e[i + 3]);
        i += 4;
        break;
    case 17:
    {
        std::vector<int> list(5);
        for (int j = 0; j < 5; j++)
        {
            list[j] = e[i + 1 + j];
        }
        instruct_17(list);
        i += 6;
        break;
    }
    case 18:
        i += instruct_18(e[i + 1], e[i + 2], e[i + 3]);
        i += 4;
        break;
    case 19:
        instruct_19(e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 20:
        i += instruct_20(inputs().state, e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 21:
        instruct_21(e[i + 1]);
        i += 2;
        break;
    case 22:
        instruct_22();
        i += 1;
        break;
    case 23:
        instruct_23(e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 24:
        instruct_24();
        i += 1;
        break;
    case 25:
        instruct_25(e[i + 1], e[i + 2], e[i + 3], e[i + 4]);
        i += 5;
        break;
    case 26:
        instruct_26(e[i + 1], e[i + 2], e[i + 3], e[i + 4], e[i + 5]);
        i += 6;
        break;
    case 27:
        instruct_27(e[i + 1], e[i + 2], e[i + 3]);
        i += 4;
        break;
    case 28:
        i += instruct_28(inputs().state, e[i + 1], e[i + 2], e[i + 3], e[i + 4], e[i + 5]);
        i += 6;
        break;
    case 29:
        i += instruct_29(e[i + 1], e[i + 2], e[i + 3], e[i + 4], e[i + 5]);
        i += 6;
        break;
    case 30:
        instruct_30(e[i + 1], e[i + 2], e[i + 3], e[i + 4]);
        i += 5;
        break;
    case 31:
        i += instruct_31(e[i + 1], e[i + 2], e[i + 3]);
        i += 4;
        break;
    case 32:
        instruct_32(e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 33:
        instruct_33(e[i + 1], e[i + 2], e[i + 3]);
        i += 4;
        break;
    case 34:
        instruct_34(e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 35:
        instruct_35(e[i + 1], e[i + 2], e[i + 3], e[i + 4]);
        i += 5;
        break;
    case 36:
        i += instruct_36(inputs().state, e[i + 1], e[i + 2], e[i + 3]);
        i += 4;
        break;
    case 37:
        instruct_37(e[i + 1]);
        i += 2;
        break;
    case 38:
        instruct_38(e[i + 1], e[i + 2], e[i + 3], e[i + 4]);
        i += 5;
        break;
    case 39:
        instruct_39(e[i + 1]);
        i += 2;
        break;
    case 40:
        instruct_40(e[i + 1]);
        i += 2;
        break;
    case 41:
        instruct_41(e[i + 1], e[i + 2], e[i + 3]);
        i += 4;
        break;
    case 42:
        i += instruct_42(inputs().state, e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 43:
        i += instruct_43(e[i + 1], e[i + 2], e[i + 3]);
        i += 4;
        break;
    case 44:
        instruct_44(e[i + 1], e[i + 2], e[i + 3], e[i + 4], e[i + 5], e[i + 6]);
        i += 7;
        break;
    case 45:
        instruct_45(e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 46:
        instruct_46(e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 47:
        instruct_47(e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 48:
        instruct_48(e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 49:
        instruct_49(e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 50:
    {
        std::vector<int> list(7);
        for (int j = 0; j < 7; j++)
        {
            list[j] = e[i + 1 + j];
        }
        if (yieldExtendedScriptInput(list)) return {true, {}};
        if (list[0] == 43 && !mods::active(inputs()).instruction50UsesItemCheck(list[0]))
        {
            const int child = scriptValue(inputs().state, 0, list[1], list[2]);
            if (child != 201 && child != 202 && !mods::active(inputs()).eventRequestsNumber(child))
            {
                for (int arg = 0; arg < 4; ++arg)
                    data_->x50[0x7100 + arg] = scriptValue(inputs().state, arg + 1, list[1], list[arg + 3]);
                i += 8;
                transfer_.invocation = ScriptInvocation{child};
                break;
            }
        }
        int p = instruct_50(list);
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
        instruct_51();
        i += 1;
        break;
    case 52:
        instruct_52();
        i += 1;
        break;
    case 53:
        instruct_53();
        i += 1;
        break;
    case 54:
        instruct_54();
        i += 1;
        break;
    case 55:
        i += instruct_55(inputs().state, e[i + 1], e[i + 2], e[i + 3], e[i + 4]);
        i += 5;
        break;
    case 56:
        instruct_56(e[i + 1]);
        i += 2;
        break;
    case 57:
        instruct_57();
        i += 1;
        break;
    case 58:
        frame.tournament = TournamentContinuation{};
        break;
    case 59:
        instruct_59();
        i += 1;
        break;
    case 60:
        i += instruct_60(inputs().state, e[i + 1], e[i + 2], e[i + 3], e[i + 4], e[i + 5]);
        i += 6;
        break;
    case 61:
        i += instruct_61(inputs().state, e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 62:
        instruct_62(e[i + 1], e[i + 2], e[i + 3], e[i + 4], e[i + 5], e[i + 6]);
        i += 7;
        return {true, finishScriptFrame()};
    case 63:
        instruct_63(e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 64:
        beginScriptShop();
        break;
    case 65: i += 1; break;    // NOP
    case 66:
        instruct_66(e[i + 1]);
        i += 2;
        break;
    case 67:
        instruct_67(e[i + 1]);
        i += 2;
        break;
    default: i += 1; break;
    }
    return {true, {}};
}

ScriptMachine::ScriptMachine(const GameContent& content) : content_(content), data_(std::make_unique<ScriptData>()) {}
ScriptMachine::~ScriptMachine() = default;
void ScriptMachine::bind(ScriptView view, Campaign& campaign, GameplayRandom& random,
    std::vector<PresentationEvent>& events, Exploration& exploration, BattleSystem& battle,
    std::chrono::steady_clock::time_point clock)
{
    view_ = std::make_unique<ScriptView>(view); campaign_ = &campaign; random_ = &random;
    events_ = &events; exploration_ = &exploration; battle_ = &battle; clockOrigin_ = clock;
}

void ScriptMachine::resumeBattle(size_t depth, bool victory, int winJump, int lossJump)
{
    if (!depth || data_->scriptContinuation.frames.size() != depth)
        throw std::runtime_error("Battle lost its waiting script frame");
    data_->scriptContinuation.frames.back().pc += victory ? winJump : lossJump;
}
void ScriptMachine::setBattleActor(int actor) { data_->x50[28005] = actor; }

void ScriptMachine::instruct_0()
{
    events_->emplace_back(SceneRefreshEvent{});
}

void ScriptMachine::instruct_1(int talknum, int headnum, int dismode)
{
    events_->emplace_back(DialogueEvent{readTalk(inputs(), talknum), headnum, dismode});
}

void ScriptMachine::instruct_2(int inum, int amount)
{
    campaign_->changeItemQuantity(inum, amount);
    events_->emplace_back(ItemChangeEvent{inum, amount,
        cp950toutf8(inputs().state.campaign.items[inum].Name, sizeof(inputs().state.campaign.items[inum].Name)), inputs().state.control.location == 2});
}

void ScriptMachine::instruct_3(std::vector<int> list)
{
    const ScriptCampaignAccess records((*campaign_));
    if (list[0] == -2)
    {
        list[0] = inputs().state.exploration.currentScene;
    }
    if (list[1] == -2)
    {
        list[1] = inputs().state.control.currentEvent;
    }
    if (list[11] == -2)
    {
        list[11] = records.sceneEvents(list[0])[list[1]][9];
    }
    if (list[12] == -2)
    {
        list[12] = records.sceneEvents(list[0])[list[1]][10];
    }
    if (mods::active(inputs()).clearPreviousEventTile(list[0], inputs().state.exploration.currentScene))
    {
        records.sceneTiles(list[0])[3][records.sceneEvents(list[0])[list[1]][10]][records.sceneEvents(list[0])[list[1]][9]] = -1;
    }
    for (int i = 0; i <= 10; i++)
    {
        if (list[2 + i] != -2)
        {
            records.sceneEvents(list[0])[list[1]][i] = list[2 + i];
        }
    }
    records.sceneTiles(list[0])[3][records.sceneEvents(list[0])[list[1]][10]][records.sceneEvents(list[0])[list[1]][9]] = list[1];
}

void ScriptMachine::instruct_8(int musicnum) { exploration_->setExitMusic(musicnum); }

void ScriptMachine::instruct_10(int rnum)
{
    for (const auto& item : campaign_->addPartyMember(rnum))
        events_->emplace_back(ItemChangeEvent{item.Number, item.Amount,
            cp950toutf8(inputs().state.campaign.items[item.Number].Name, sizeof(inputs().state.campaign.items[item.Number].Name)), inputs().state.control.location == 2});
}

void ScriptMachine::instruct_12()
{
    for (int i = 0; i < 6; i++)
    {
        int rnum = campaign_->view().teamList[i];
        if (rnum >= 0 && !(campaign_->view().roles[rnum].Hurt > 33 || campaign_->view().roles[rnum].Poison > 0))
        {
            campaign_->setRoleStat(rnum, RoleStat::CurrentHP, campaign_->view().roles[rnum].MaxHP);
            campaign_->setRoleStat(rnum, RoleStat::CurrentMP, campaign_->view().roles[rnum].MaxMP);
            campaign_->setRoleStat(rnum, RoleStat::PhyPower, inputs().content.maxPhysicalPower);
            campaign_->setRoleStat(rnum, RoleStat::Hurt, std::max(0, (int)(campaign_->view().roles[rnum].Hurt - 33)));
            campaign_->setRoleStat(rnum, RoleStat::Poison, std::max(0, (int)(campaign_->view().roles[rnum].Poison - 33)));
        }
    }
}

void ScriptMachine::instruct_13()
{
    events_->emplace_back(ScreenFadeEvent{false});
}

void ScriptMachine::instruct_14()
{
    events_->emplace_back(ScreenFadeEvent{true});
}

void ScriptMachine::instruct_15()
{
    transfer_.location = 4;
    events_->emplace_back(GameOverEvent{});
}

void ScriptMachine::instruct_17(std::vector<int> list)
{
    const ScriptCampaignAccess records((*campaign_));
    auto& state = inputs().state;
    if (list[0] == -2)
    {
        list[0] = state.exploration.currentScene;
    }
    records.sceneTiles(list[0])[list[1]][list[3]][list[2]] = list[4];
}

int ScriptMachine::instruct_18(int inum, int jump1, int jump2)
{
    for (int i = 0; i < inputs().content.maxItemAmount; i++)
    {
        if (campaign_->view().inventory[i].Number == inum)
        {
            return jump1;
        }
    }
    return jump2;
}

void ScriptMachine::instruct_19(int x, int y)
{
    exploration_->setScenePosition(y, x);
    exploration_->setCamera(y, x);
    events_->emplace_back(SceneRefreshEvent{});
}

void ScriptMachine::instruct_21(int rnum) { campaign_->removePartyMember(rnum); }

void ScriptMachine::instruct_22()
{

    for (int i = 0; i < 6; i++)
    {
        if (campaign_->view().teamList[i] >= 0)
        {
            campaign_->setRoleStat(campaign_->view().teamList[i], RoleStat::CurrentMP, 0);
        }
    }
}

void ScriptMachine::instruct_23(int rnum, int poison)
{
    campaign_->setRoleStat(rnum, RoleStat::UsePoi, poison);
}

void ScriptMachine::instruct_25(int x1, int y1, int x2, int y2)
{
    events_->emplace_back(SceneAnimationEvent{std::make_unique<SceneImage>(captureSceneImage(inputs().state)), SceneAnimationKind::Camera, y1, x1, y2, x2});
    exploration_->setCamera(y2, x2);
}

void ScriptMachine::instruct_26(int snum, int en, int add1, int add2, int add3)
{
    const ScriptCampaignAccess records((*campaign_));
    if (snum == -2)
    {
        snum = inputs().state.exploration.currentScene;
    }
    records.sceneEvents(snum)[en][2] += add1;
    records.sceneEvents(snum)[en][3] += add2;
    records.sceneEvents(snum)[en][4] += add3;
    if (snum == inputs().state.exploration.currentScene)
    {
        events_->emplace_back(SceneRefreshEvent{});
    }
}

void ScriptMachine::instruct_27(int en, int beginpic, int endpic)
{
    const ScriptCampaignAccess records((*campaign_));
    events_->emplace_back(SceneAnimationEvent{std::make_unique<SceneImage>(captureSceneImage(inputs().state)), SceneAnimationKind::Pictures, 0, 0, 0, 0, {{en, beginpic, endpic, true}}});
    const int finalPicture = std::max(beginpic, endpic + 1);
    if (en == -1) exploration_->setPicture(finalPicture / 2);
    else for (int i = 5; i <= 7; ++i) records.sceneEvents(inputs().state.exploration.currentScene)[en][i] = finalPicture;
}

int ScriptMachine::instruct_29(int rnum, int r1, int r2, int jump1, int jump2)
{
    return mods::active(inputs()).attackRequirementMet(campaign_->view().roles[rnum].Attack, r1, r2) ? jump1 : jump2;
}

void ScriptMachine::instruct_30(int x1, int y1, int x2, int y2)
{
    events_->emplace_back(SceneAnimationEvent{std::make_unique<SceneImage>(captureSceneImage(inputs().state)), SceneAnimationKind::Walk, y1, x1, y2, x2});
    if (x2 != x1) exploration_->setFacing(x2 > x1 ? 1 : 2);
    if (y2 != y1) exploration_->setFacing(y2 > y1 ? 3 : 0);
    exploration_->setScenePosition(y2, x2); exploration_->resetStep();
    exploration_->setCamera(y2, x2);
    exploration_->setPicture(2501 + inputs().state.exploration.sceneFacing * 7);
}

int ScriptMachine::instruct_31(int moneynum, int jump1, int jump2)
{
    for (int i = 0; i < inputs().content.maxItemAmount; i++)
    {
        if (campaign_->view().inventory[i].Number == inputs().content.moneyId && campaign_->view().inventory[i].Amount >= moneynum)
        {
            return jump1;
        }
    }
    return jump2;
}

void ScriptMachine::instruct_32(int inum, int amount) { campaign_->changeItemQuantity(inum, amount); }

void ScriptMachine::instruct_33(int rnum, int magicnum, int dismode)
{
    campaign_->learnMagic(rnum, magicnum);
    if (dismode == 0)
        events_->emplace_back(ScriptNoticeEvent{
            cp950toutf8(campaign_->view().roles[rnum].Name, sizeof(campaign_->view().roles[rnum].Name)), "學會",
            cp950toutf8(campaign_->view().magics[magicnum].Name, sizeof(campaign_->view().magics[magicnum].Name)), {}});
}

void ScriptMachine::instruct_34(int rnum, int iq)
{
    iq = std::min(iq, 100 - campaign_->view().roles[rnum].Aptitude);
    campaign_->changeRoleStat(rnum, RoleStat::Aptitude, iq);
    if (iq > 0) events_->emplace_back(ScriptNoticeEvent{
        cp950toutf8(campaign_->view().roles[rnum].Name, sizeof(campaign_->view().roles[rnum].Name)), "資質增加", {}, iq});
}

void ScriptMachine::instruct_35(int rnum, int magiclistnum, int magicnum, int exp)
{

    if (magiclistnum < 0 || magiclistnum > 9)
    {
        for (int i = 0; i < 10; i++)
        {
            if (campaign_->view().roles[rnum].Magic[i] <= 0)
            {
                campaign_->setMagicSlot(rnum, i, magicnum, exp);
                break;
            }
        }
    }
    else
    {
        campaign_->setMagicSlot(rnum, magiclistnum, magicnum, exp);
    }
}

void ScriptMachine::instruct_37(int ethics)
{

    campaign_->changeRoleStat(0, RoleStat::Ethics, ethics);
    if (campaign_->view().roles[0].Ethics > 100)
    {
        campaign_->setRoleStat(0, RoleStat::Ethics, 100);
    }
    if (campaign_->view().roles[0].Ethics < 0)
    {
        campaign_->setRoleStat(0, RoleStat::Ethics, 0);
    }
}

void ScriptMachine::instruct_38(int snum, int layernum, int oldpic, int newpic)
{
    const ScriptCampaignAccess records((*campaign_));
    if (snum == -2)
    {
        snum = inputs().state.exploration.currentScene;
    }
    for (int i1 = 0; i1 < 64; i1++)
    {
        for (int i2 = 0; i2 < 64; i2++)
        {
            if (records.sceneTiles(snum)[layernum][i1][i2] == oldpic)
            {
                records.sceneTiles(snum)[layernum][i1][i2] = newpic;
            }
        }
    }
    if (snum == inputs().state.exploration.currentScene)
    {
        events_->emplace_back(SceneRefreshEvent{});
    }
}

void ScriptMachine::instruct_39(int snum)
{
    campaign_->setSceneEntryCondition(snum, 0);
}

void ScriptMachine::instruct_40(int director)
{
    exploration_->setFacing(director);
    exploration_->setPicture(2500 + inputs().state.exploration.sceneFacing * 7 + 1);
    events_->emplace_back(SceneRefreshEvent{});
}

void ScriptMachine::instruct_41(int rnum, int inum, int amount) { campaign_->changePersonalItemQuantity(rnum, inum, amount); }

int ScriptMachine::instruct_43(int inum, int jump1, int jump2) { return instruct_18(inum, jump1, jump2); }

void ScriptMachine::instruct_44(int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int endpic2)
{
    const ScriptCampaignAccess records((*campaign_));
    if (enum1 == -1)
    {
        enum1 = inputs().state.control.currentEvent;
    }
    if (enum2 == -1)
    {
        enum2 = inputs().state.control.currentEvent;
    }
    records.sceneTiles(inputs().state.exploration.currentScene)[3][records.sceneEvents(inputs().state.exploration.currentScene)[enum1][10]][records.sceneEvents(inputs().state.exploration.currentScene)[enum1][9]] = enum1;
    records.sceneTiles(inputs().state.exploration.currentScene)[3][records.sceneEvents(inputs().state.exploration.currentScene)[enum2][10]][records.sceneEvents(inputs().state.exploration.currentScene)[enum2][9]] = enum2;
    events_->emplace_back(SceneAnimationEvent{std::make_unique<SceneImage>(captureSceneImage(inputs().state)), SceneAnimationKind::Pictures, 0, 0, 0, 0, {{enum1, beginpic1, endpic1 - beginpic1 + beginpic1}, {enum2, beginpic2, endpic1 - beginpic1 + beginpic2}}});
    int count = std::max(0, endpic1 - beginpic1 + 1);
    records.sceneEvents(inputs().state.exploration.currentScene)[enum1][5] = beginpic1 + count;
    records.sceneEvents(inputs().state.exploration.currentScene)[enum2][5] = beginpic2 + count;
}

void ScriptMachine::instruct_44e(int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int enum3, int beginpic3)
{
    const ScriptCampaignAccess records((*campaign_));
    records.sceneTiles(inputs().state.exploration.currentScene)[3][records.sceneEvents(inputs().state.exploration.currentScene)[enum1][10]][records.sceneEvents(inputs().state.exploration.currentScene)[enum1][9]] = enum1;
    records.sceneTiles(inputs().state.exploration.currentScene)[3][records.sceneEvents(inputs().state.exploration.currentScene)[enum2][10]][records.sceneEvents(inputs().state.exploration.currentScene)[enum2][9]] = enum2;
    records.sceneTiles(inputs().state.exploration.currentScene)[3][records.sceneEvents(inputs().state.exploration.currentScene)[enum3][10]][records.sceneEvents(inputs().state.exploration.currentScene)[enum3][9]] = enum3;
    events_->emplace_back(SceneAnimationEvent{std::make_unique<SceneImage>(captureSceneImage(inputs().state)), SceneAnimationKind::Pictures, 0, 0, 0, 0, {{enum1, beginpic1, endpic1 - beginpic1 + beginpic1}, {enum2, beginpic2, endpic1 - beginpic1 + beginpic2}, {enum3, beginpic3, endpic1 - beginpic1 + beginpic3}}});
    int count = std::max(0, endpic1 - beginpic1 + 1);
    records.sceneEvents(inputs().state.exploration.currentScene)[enum1][5] = beginpic1 + count;
    records.sceneEvents(inputs().state.exploration.currentScene)[enum2][5] = beginpic2 + count;
    records.sceneEvents(inputs().state.exploration.currentScene)[enum3][5] = beginpic3 + count;
}

void ScriptMachine::instruct_45(int rnum, int speed)
{
    campaign_->changeRoleStat(rnum, RoleStat::Speed, speed);
    events_->emplace_back(ScriptNoticeEvent{
        cp950toutf8(campaign_->view().roles[rnum].Name, sizeof(campaign_->view().roles[rnum].Name)), "輕功增加", {}, speed});
}

void ScriptMachine::instruct_46(int rnum, int mp)
{
    campaign_->changeRoleStat(rnum, RoleStat::MaxMP, mp);
    campaign_->setRoleStat(rnum, RoleStat::CurrentMP, campaign_->view().roles[rnum].MaxMP);
    events_->emplace_back(ScriptNoticeEvent{
        cp950toutf8(campaign_->view().roles[rnum].Name, sizeof(campaign_->view().roles[rnum].Name)), "內力增加", {}, mp});
}

void ScriptMachine::instruct_47(int rnum, int attack)
{
    campaign_->changeRoleStat(rnum, RoleStat::Attack, attack);
    events_->emplace_back(ScriptNoticeEvent{
        cp950toutf8(campaign_->view().roles[rnum].Name, sizeof(campaign_->view().roles[rnum].Name)), "武力增加", {}, attack});
}

void ScriptMachine::instruct_48(int rnum, int hp)
{
    campaign_->changeRoleStat(rnum, RoleStat::MaxHP, hp);
    campaign_->setRoleStat(rnum, RoleStat::CurrentHP, campaign_->view().roles[rnum].MaxHP);
    events_->emplace_back(ScriptNoticeEvent{
        cp950toutf8(campaign_->view().roles[rnum].Name, sizeof(campaign_->view().roles[rnum].Name)), "生命增加", {}, hp});
}

void ScriptMachine::instruct_49(int rnum, int mpProportion)
{
    campaign_->setRoleStat(rnum, RoleStat::MPType, mpProportion);
}

int ScriptMachine::instruct_50(std::vector<int> list)
{
    if (mods::active(inputs()).instruction50UsesItemCheck(list[0]))
    {
        int p = 0;
        for (int i = 0; i < 5; i++)
        {
            p += instruct_18(list[i], 1, 0);
        }
        return (p == 5) ? list[5] : list[6];
    }
    return instruct_50e(list[0], list[1], list[2], list[3], list[4], list[5], list[6]);
}

void ScriptMachine::instruct_51() { instruct_1(inputs().content.softstarBeginTalk + random_->next() % inputs().content.softstarNumTalk, 0x72, 0); }

void ScriptMachine::instruct_52()
{
    events_->emplace_back(ScriptNoticeEvent{{}, "你的品德指數為：", {}, campaign_->view().roles[0].Ethics});
}

void ScriptMachine::instruct_53()
{
    events_->emplace_back(ScriptNoticeEvent{{}, "你的聲望指數為：", {}, campaign_->view().roles[0].Repute});
}

void ScriptMachine::instruct_54()
{

    for (int i = 0; i <= 100; i++)
    {
        campaign_->setSceneEntryCondition(i, 0);
    }
    campaign_->setSceneEntryCondition(2, 2);
    campaign_->setSceneEntryCondition(38, 2);
    campaign_->setSceneEntryCondition(75, 1);
    campaign_->setSceneEntryCondition(80, 1);
}

void ScriptMachine::instruct_56(int repute)
{
    campaign_->changeRoleStat(0, RoleStat::Repute, repute);
    if (campaign_->view().roles[0].Repute > 200 && campaign_->view().roles[0].Repute - repute <= 200)
    {
        std::vector<int> list = { 70, 11, 0, 11, 0x3A4, -1, -1, 0x1F20, 0x1F20, 0x1F20, 0, 18, 21 };
        instruct_3(list);
    }
}

void ScriptMachine::instruct_57()
{
    instruct_27(-1, 3832 * 2, 3844 * 2);
    instruct_44e(2, 3845 * 2, 3873 * 2, 3, 3874 * 2, 4, 3903 * 2);
}

void ScriptMachine::instruct_59()
{

    for (int i = 1; i < 6; i++)
    {
        campaign_->clearPartySlot(i);
    }
}

void ScriptMachine::instruct_62(int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int endpic2)
{
    exploration_->setPicture(-1);
    instruct_44(enum1, beginpic1, endpic1, enum2, beginpic2, endpic2);
    transfer_.location = 3;
    endAmi();
}

void ScriptMachine::endAmi()
{
    instruct_14();
    events_->emplace_back(EndingEvent{filefunc::readFileToString(inputs().content.appPath + "list/end.txt")});
}

void ScriptMachine::instruct_63(int rnum, int sexual)
{
    campaign_->setRoleStat(rnum, RoleStat::Sexual, sexual);
}

void ScriptMachine::instruct_66(int musicnum)
{
    events_->emplace_back(MusicEvent{musicnum});
}

void ScriptMachine::instruct_67(int soundNumber)
{
    events_->emplace_back(SoundEvent{soundNumber});
}

int ScriptMachine::instruct_50e(int code, int e1, int e2, int e3, int e4, int e5, int e6)
{
    const ScriptCampaignAccess records((*campaign_));
    ScriptMemoryView memory(*this, *campaign_, *battle_);
    int t1, i, len, i1, i2, x, y, w, h, w1, h1;
    char *p, *p1, *p2;
    std::string str, word, word1;
    switch (code)
    {
    case 0: memory.word(e1) = e2; break;
    case 1:
        t1 = cutRegion(e3 + scriptValue(inputs().state, 0, e1, e4));
        memory.word(t1) = scriptValue(inputs().state, 1, e1, e5);
        if (e2 == 1)
        {
            memory.word(t1) &= 0xFF;
        }
        break;
    case 2:
        t1 = cutRegion(e3 + scriptValue(inputs().state, 0, e1, e4));
        memory.word(e5) = memory.word(t1);
        if (e2 == 1)
        {
            memory.word(t1) &= 0xFF;
        }
        break;
    case 3:
    {
        t1 = scriptValue(inputs().state, 0, e1, e5);
        switch (e2)
        {
        case 0: memory.word(e3) = memory.word(e4) + t1; break;
        case 1: memory.word(e3) = memory.word(e4) - t1; break;
        case 2: memory.word(e3) = memory.word(e4) * t1; break;
        case 3:
            if (t1)
            {
                memory.word(e3) = memory.word(e4) / t1;
            }
            break;
        case 4:
            if (t1)
            {
                memory.word(e3) = memory.word(e4) % t1;
            }
            break;
        case 5:
            if (t1)
            {
                memory.word(e3) = (uint16_t)memory.word(e4) / t1;
            }
            break;
        }
    }
    break;
    case 4:
    {
        memory.word(0x7000) = 0;
        t1 = scriptValue(inputs().state, 0, e1, e4);
        bool ok = false;
        switch (e2)
        {
        case 0: ok = (memory.word(e3) < t1); break;
        case 1: ok = (memory.word(e3) <= t1); break;
        case 2: ok = (memory.word(e3) == t1); break;
        case 3: ok = (memory.word(e3) != t1); break;
        case 4: ok = (memory.word(e3) >= t1); break;
        case 5: ok = (memory.word(e3) > t1); break;
        case 6: ok = true; break;
        case 7: ok = false; break;
        }
        if (!ok)
        {
            memory.word(0x7000) = 1;
        }
    }
    break;
    case 5: memory.clear(); break;
    case 8:
    {    // Read talk to string
        t1 = scriptValue(inputs().state, 0, e1, e2);
        len = 0;
        int offset = 0;
        if (t1 == 0)
        {
            offset = 0;
            len = inputs().content.talkOffsets[0];
        }
        else
        {
            offset = inputs().content.talkOffsets[t1 - 1];
            len = inputs().content.talkOffsets[t1] - offset;
        }
        p = memory.bytes(e3);
        for (i = 0; i < len - 1; i++)
        {
            p[i] = inputs().content.talkBytes[offset + i] ^ 0xFF;
        }
        p[len - 1] = 0;
    }
    break;
    case 9:
    {    // Format the string
        e4 = scriptValue(inputs().state, 0, e1, e4);
        p = memory.bytes(e2);
        p1 = memory.bytes(e3);
        str = std::string(p1);
        char buf[256];
        snprintf(buf, sizeof(buf), str.c_str(), e4);
        str = buf;
        memcpy(p, str.c_str(), str.size() + 1);
    }
    break;
    case 10:
    {    // Get the length of a string
        p = memory.bytes(e1);
        memory.word(e2) = (int16_t)strlen(p);
    }
    break;
    case 11:
    {    // Combine 2 strings
        p = memory.bytes(e1);
        p1 = memory.bytes(e2);
        int len1 = (int)strlen(p1);
        memcpy(p, p1, len1);
        p += len1;
        if (len1 % 2 == 1)
        {
            *p = 0x20;
            p++;
        }
        p1 = memory.bytes(e3);
        int len2 = (int)strlen(p1);
        memcpy(p, p1, len2 + 1);
    }
    break;
    case 12:
    {    // Build a string with spaces
        e3 = scriptValue(inputs().state, 0, e1, e3);
        p = memory.bytes(e2);
        for (i = 0; i <= e3 / 2; i++)
        {
            *p = ' ';
            p++;
        }
        *p = 0;
    }
    break;
    case 16:
    {
        e3 = scriptValue(inputs().state, 0, e1, e3);
        e4 = scriptValue(inputs().state, 1, e1, e4);
        e5 = scriptValue(inputs().state, 2, e1, e5);
        if (e3 >= 0)
        {
            if (auto* field = memory.recordWord(e2, e3, e4)) *field = e5;
        }
    }
    break;
    case 17:
    {
        e3 = scriptValue(inputs().state, 0, e1, e3);
        e4 = scriptValue(inputs().state, 1, e1, e4);
        if (e3 >= 0)
        {
            if (auto* field = memory.recordWord(e2, e3, e4)) memory.word(e5) = *field;
        }
    }
    break;
    case 18:
    {
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        records.party()[e2] = e3;
    }
    break;
    case 19:
    {
        e2 = scriptValue(inputs().state, 0, e1, e2);
        memory.word(e3) = records.party()[e2];
    }
    break;
    case 20:
    {
        e2 = scriptValue(inputs().state, 0, e1, e2);
        memory.word(e3) = 0;
        for (i = 0; i < inputs().content.maxItemAmount; i++)
        {
            if (records.inventory()[i].Number == e2)
            {
                memory.word(e3) = records.inventory()[i].Amount;
                break;
            }
        }
    }
    break;
    case 21:
    {
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        e4 = scriptValue(inputs().state, 2, e1, e4);
        e5 = scriptValue(inputs().state, 3, e1, e5);
        records.sceneEvents(e2)[e3][e4] = e5;
    }
    break;
    case 22:
    {
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        e4 = scriptValue(inputs().state, 2, e1, e4);
        memory.word(e5) = records.sceneEvents(e2)[e3][e4];
    }
    break;
    case 23:
    {
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        e4 = scriptValue(inputs().state, 2, e1, e4);
        e5 = scriptValue(inputs().state, 3, e1, e5);
        e6 = scriptValue(inputs().state, 4, e1, e6);
        records.sceneTiles(e2)[e3][e5][e4] = e6;
    }
    break;
    case 24:
    {
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        e4 = scriptValue(inputs().state, 2, e1, e4);
        e5 = scriptValue(inputs().state, 3, e1, e5);
        memory.word(e6) = records.sceneTiles(e2)[e3][e5][e4];
    }
    break;
    case 25:
    {    // Write memory by address
        e5 = scriptValue(inputs().state, 0, e1, e5);
        e6 = scriptValue(inputs().state, 1, e1, e6);
        t1 = (uint16_t)e3 + (uint16_t)e4 * 0x10000 + (uint16_t)e6;
        i = (uint16_t)e3 + (uint16_t)e4 * 0x10000;
        switch (t1)
        {
        case scriptAddress::sceneX: exploration_->setScenePosition(e5, inputs().state.exploration.sceneY); break;
        case scriptAddress::sceneY: exploration_->setScenePosition(inputs().state.exploration.sceneX, e5); break;
        }
        switch (i)
        {
        case scriptAddress::inventory:
            if (e6 % 4 <= 1)
            {
                records.inventory()[e6 / 4].Number = e5;
            }
            else
            {
                records.inventory()[e6 / 4].Amount = e5;
            }
            break;
        case scriptAddress::palette:
            events_->emplace_back(PaletteWriteEvent{e6, e5});
            break;
        case scriptAddress::scene:
            exploration_->setScene(e5);
            break;
        }
    }
    break;
    case 26:
    {    // Read memory by address
        e6 = scriptValue(inputs().state, 0, e1, e6);
        t1 = (uint16_t)e3 + (uint16_t)e4 * 0x10000 + (uint16_t)e6;
        i = (uint16_t)e3 + (uint16_t)e4 * 0x10000;
        switch (t1)
        {
        case scriptAddress::scene: memory.word(e5) = inputs().state.exploration.currentScene; break;
        case scriptAddress::sceneX: memory.word(e5) = inputs().state.exploration.sceneX; break;
        case scriptAddress::sceneY: memory.word(e5) = inputs().state.exploration.sceneY; break;
        case scriptAddress::worldX: memory.word(e5) = inputs().state.exploration.worldX; break;
        case scriptAddress::worldY: memory.word(e5) = inputs().state.exploration.worldY; break;
        case scriptAddress::alwaysOne: memory.word(e5) = 1; break;
        case scriptAddress::facing: memory.word(e5) = inputs().state.exploration.sceneFacing; break;
        case scriptAddress::scriptWord: memory.word(e5) = memory.word(28100); break;
        case scriptAddress::aimX: memory.word(e5) = inputs().state.battle.battleAimX; break;
        case scriptAddress::aimY: memory.word(e5) = inputs().state.battle.battleAimY; break;
        case scriptAddress::clock: memory.word(e5) = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - clockOrigin_).count() / 55 % 65536; break;
        }
        if (t1 - scriptAddress::inventory >= 0 && t1 - scriptAddress::inventory < 800)
        {
            i = t1 - scriptAddress::inventory;
            if (i % 4 <= 1)
            {
                memory.word(e5) = records.inventory()[i / 4].Number;
            }
            else
            {
                memory.word(e5) = records.inventory()[i / 4].Amount;
            }
        }
        if (t1 >= scriptAddress::battleField && t1 < scriptAddress::battleFieldEnd)
        {
            i = (t1 - scriptAddress::battleField) / 2;
            memory.word(e5) = inputs().state.battle.battleField[2][i % 64][i / 64];
        }
    }
    break;
    case 27:
    {    // Read name to string
        e3 = scriptValue(inputs().state, 0, e1, e3);
        p = memory.bytes(e4);
        if (e3 >= 0)
        {
            p1 = const_cast<char*>(memory.recordName(e2, e3));
            len = std::min(10, (int)strlen(p1));
            memcpy(p, p1, len);
            p += len;
            if (len % 2 == 1)
            {
                *p = 0x20;
                p++;
            }
            *p = 0;
        }
    }
    break;
    case 28: memory.word(e1) = memory.word(28005); break;
    case 29:
    {    // Select aim
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        memory.word(e4) = inputs().state.battle.battleField[2][inputs().state.battle.battleAimX][inputs().state.battle.battleAimY];
    }
    break;
    case 30:
    {    // Read battle properties
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        memory.word(e4) = memory.battleWord(e2, e3);
    }
    break;
    case 31:
    {    // Write battle properties
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        e4 = scriptValue(inputs().state, 2, e1, e4);
        memory.battleWord(e2, e3) = e4;
    }
    break;
    case 32:
    {
        e3 = scriptValue(inputs().state, 0, e1, e3);
        return 655360 * (e3 + 1) + memory.word(e2);
    }
    case 33:
    {    // Draw a string
        e3 = scriptValue(inputs().state, 0, e1, e3);
        e4 = scriptValue(inputs().state, 1, e1, e4);
        e5 = scriptValue(inputs().state, 2, e1, e5);
        p = memory.bytes(e2);
        p1 = p;
        i = 0;
        x = e3;
        y = e4;
        w = 0;
        while ((uint8_t)*p > 0)
        {
            if ((uint8_t)*p == 0x2A)
            {
                *p = 0;
                events_->emplace_back(ScriptTextEvent{cp950toutf8(p1), e3 - 2, e4 + 22 * i - 3, e5 & 0xFF, (e5 & 0xFF00) << 8});
                i++;
                p1 = p + 1;
                w1 = (int)strlen(p1) * 11;
                if (w1 > w)
                {
                    w = w1;
                }
            }
            p++;
        }
        events_->emplace_back(ScriptTextEvent{cp950toutf8(p1), e3 - 2, e4 + 22 * i - 3, e5 & 0xFF, (e5 & 0xFF00) << 8});
        w1 = (int)strlen(p1) * 11;
        if (w1 > w)
        {
            w = w1;
        }
    }
    break;
    case 34:
    {
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        e4 = scriptValue(inputs().state, 2, e1, e4);
        e5 = scriptValue(inputs().state, 3, e1, e5);
        events_->emplace_back(ScriptRectangleEvent{e2, e3, e4, e5});
        //UpdateScreen(screen, e2, e3, e4 + 1, e5 + 1);
    }
    break;
    case 37:
    {
        e2 = scriptValue(inputs().state, 0, e1, e2);
        events_->emplace_back(DelayEvent{e2});
    }
    break;
    case 38:
    {
        e2 = scriptValue(inputs().state, 0, e1, e2);
        memory.word(e3) = random_->next() % e2;
    }
    break;
    case 41:
    {    // Draw a picture
        e3 = scriptValue(inputs().state, 0, e1, e3);
        e4 = scriptValue(inputs().state, 1, e1, e4);
        e5 = scriptValue(inputs().state, 2, e1, e5);
        events_->emplace_back(ScriptPictureEvent{e2, e5, e3, e4,
            mods::active(inputs()).eventUsesWorldPictures(inputs().state.control.location, inputs().state.control.currentEvent)});
    }
    break;
    case 42:
    {    // Change position on world map
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 0, e1, e3);
        exploration_->setWorldPosition(e3, e2);
    }
    break;
    case 43:
    {    // Call another event
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        e4 = scriptValue(inputs().state, 2, e1, e4);
        e5 = scriptValue(inputs().state, 3, e1, e5);
        e6 = scriptValue(inputs().state, 4, e1, e6);
        memory.word(0x7100) = e3;
        memory.word(0x7101) = e4;
        memory.word(0x7102) = e5;
        memory.word(0x7103) = e6;
        if (e2 == 202)
        {
            if (e5 == 0)
            {
                instruct_2(e3, e4);
            }
            else
            {
                instruct_32(e3, e4);
            }
        }
        else if (e2 == 201)
        {
            newTalk(e3, e4, e5, e6 % 100, (e6 % 100) / 10, e6 / 100, 0);
        }
        else
        {
            transfer_.invocation = ScriptInvocation{e2};
        }
    }
    break;
    case 44:
    {    // Play animation
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        e4 = scriptValue(inputs().state, 2, e1, e4);
        battle_->prepareBattleActionAnimation(e2, e3);
        battle_->emitBattleEffect(e2, e4);
    }
    break;
    case 45:
    {    // Show values
        e2 = scriptValue(inputs().state, 0, e1, e2);
        battle_->emitBattleNumbers(e2);
    }
    break;
    case 46:
    {    // Set effect layer
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        e4 = scriptValue(inputs().state, 2, e1, e4);
        e5 = scriptValue(inputs().state, 3, e1, e5);
        e6 = scriptValue(inputs().state, 4, e1, e6);
        ScriptBattleAccess((*battle_)).markRectangle(e2, e3, e2 + e4 - 1, e3 + e5 - 1, e6);
    }
    break;
    case 47: break;    // No need to re-set the pic
    case 48:
    {    // Show some parameters (debug)
        str = "";
        for (i = e1; i < e1 + e2; i++)
        {
            str += "x" + std::to_string(i) + "=" + std::to_string(memory.word(i)) + "\n";
        }
        events_->emplace_back(DialogueEvent{std::move(str)});
    }
    break;
    case 49: break;    // In PE files, you can't call any procedure as your wish
    case 52:
    {    // Judge someone grasp some magic
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        e4 = scriptValue(inputs().state, 2, e1, e4);
        memory.word(0x7000) = 1;
        if (haveMagic(inputs().state, e2, e3, e4))
        {
            memory.word(0x7000) = 0;
        }
    }
    break;
    case 60: break;
    default: break;
    }
    return 0;
}

void ScriptMachine::studyMagic(int rnum, int magicnum, int newmagicnum, int level, int dismode)
{
    instruct_33(rnum, newmagicnum, dismode);
}

void ScriptMachine::newTalk(int headnum, int talknum, int namenum, int place, int showhead, int color, int frame, const std::string& content, const std::string& disname)
{
    std::string text = content;
    if (text.empty())
    {
        if (talknum >= 0) text = readTalk(inputs(), talknum);
        else if (talknum >= -32767) text = reinterpret_cast<const char*>(&inputs().state.scripts.x50[-talknum]);
    }
    std::string name = disname;
    if (name.empty())
    {
        if (namenum > 0) name = readTalk(inputs(), namenum);
        if (namenum == -2)
        {
            const int portrait = headnum >= 412 && headnum <= 429 ? 0 : headnum;
            for (int role = 0; role < inputs().state.campaign.roleCount; ++role)
                if (campaign_->view().roles[role].HeadNum == portrait || (role == 0 && portrait == 0))
                {
                    name = cp950toutf8(campaign_->view().roles[role].Name, sizeof(campaign_->view().roles[role].Name));
                    break;
                }
        }
    }
    text = replaceStr(text, "&&", cp950toutf8(campaign_->view().roles[0].Name, sizeof(campaign_->view().roles[0].Name)));
    text = replaceStr(replaceStr(text, "$$", ""), "%%", "");
    events_->emplace_back(ExtendedDialogueEvent{std::move(text), std::move(name), headnum, place, showhead, color, frame});
}

} // namespace kysppc
