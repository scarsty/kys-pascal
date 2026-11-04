#include "kys_runtime.h"
#include "kys_script.h"
#include "kys_draw.h"
#include "kys_engine.h"
#include "kys_event.h"
#include "kys_frontend.h"
#include "kys_battle_control.h"
#include "kys_character.h"
#include "kys_main.h"
#include "mods/mod.h"
#include <cstring>
#include <stdexcept>

namespace
{
void FinishScriptFrame(GameRuntime& game)
{
    game.state.scriptContinuation.frames.pop_back();
    game.state.NeedRefreshScene = 1;
    game.presentationEvents.emplace_back(SceneRefreshEvent{});
}
char* ScriptName(GameState& state, int kind, int record)
{
    switch (kind)
    {
    case 0: return state.Rrole[record].Name;
    case 1: return state.Ritem[record].Name;
    case 2: return state.Rmagic[record].Name;
    case 3: return state.Rscene[record].Name;
    default: throw std::runtime_error("Invalid script name record kind");
    }
}
void RequireVariable(int index)
{
    if (index < 0 || index >= 0x8000) throw std::runtime_error("Script variable is out of bounds");
}
bool YieldExtendedScriptInput(GameRuntime& game, const std::vector<int>& args)
{
    if (mods::Active(game).instruction50UsesItemCheck(args[0])) return false;
    auto& continuation = game.state.scriptContinuation;
    auto value = [&](int argument, int bit) { return e_GetValue(game, bit, args[1], args[argument]); };
    switch (args[0])
    {
    case 35:
        RequireVariable(args[1]);
        continuation.decision = ScriptChoiceDecision{continuation.nextDecision++, "Script key input",
            {"Enter", "Escape", "Left", "Right", "Up", "Down", "Y", "N"}, true,
            0, 0, 8, ScriptChoiceEffect::StoreKey, args[1]};
        return true;
    case 36:
    {
        RequireVariable(args[2]);
        // Splitting '*' into lines historically writes NULs into x50. Preserve
        // those writes even though text drawing now belongs to presentation.
        char* text = reinterpret_cast<char*>(&game.state.x50[args[2]]);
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
        RequireVariable(args[3]); RequireVariable(args[4]);
        if (count < 1 || args[3] + count > 0x8000) throw std::runtime_error("Invalid script menu size");
        std::vector<std::string> options;
        for (int index = 0; index < count; ++index)
        {
            const int start = game.state.x50[args[3] + index];
            RequireVariable(start);
            options.push_back(cp950toutf8(reinterpret_cast<const char*>(&game.state.x50[start]), (0x8000 - start) * 2));
        }
        continuation.decision = ScriptChoiceDecision{continuation.nextDecision++, "menu", std::move(options), true,
            0, 0, 8, ScriptChoiceEffect::StoreIndex, args[4]};
        return true;
    }
    case 43:
        if (mods::Active(game).eventRequestsNumber(value(2, 0)))
        {
            for (int argument = 0; argument < 4; ++argument) game.state.x50[0x7100 + argument] = value(argument + 3, argument + 1);
            continuation.number = ScriptNumberDecision{continuation.nextDecision++, 0, 32767, 0, 10032, true};
            return true;
        }
        return false;
    case 50:
    {
        const int kind = value(2, 0), record = value(3, 1);
        const int counts[] = {game.state.RoleCount, game.state.ItemCount, game.state.MagicCount, game.state.SceneAmount};
        if (kind < 0 || kind > 3) return false;
        if (record < 0 || record >= counts[kind]) throw std::runtime_error("Invalid script name record");
        const int maximum = value(5, 3);
        const int capacity = kind == 1 ? 20 : 10;
        if (maximum < 0 || maximum > capacity) throw std::runtime_error("Invalid script name length");
        continuation.text = ScriptTextDecision{continuation.nextDecision++, "請輸入名字：",
            cp950toutf8(ScriptName(game.state, kind, record), capacity), kind, record, maximum};
        return true;
    }
    case 51:
        RequireVariable(args[1]);
        continuation.number = ScriptNumberDecision{continuation.nextDecision++, 0, 32767, 0, args[1], false};
        return true;
    default: return false;
    }
}
}

void PushScriptFrame(GameRuntime& game, int num)
{
#ifdef __EMSCRIPTEN__
    if (game.content.KIdx.empty())
    {
        LoadIdxGrp(game, game.content.AppPath + "resource/kdef.idx", game.content.AppPath + "resource/kdef.grp", game.content.KIdx, game.content.KDef);
        LoadIdxGrp(game, game.content.AppPath + "resource/talk.idx", game.content.AppPath + "resource/talk.grp", game.content.TIdx, game.content.TDef);
    }
#endif
    if (num < 0 || num >= static_cast<int>(game.content.KIdx.size()))
        throw std::runtime_error("Invalid event script: " + std::to_string(num));
    const int offset = num == 0 ? 0 : game.content.KIdx[num - 1];
    const int len = game.content.KIdx[num] - offset;
    if (offset < 0 || len < 0 || len % 2 || static_cast<size_t>(offset) + len > game.content.KDef.size())
        throw std::runtime_error("Invalid event byte range: script " + std::to_string(num));
    ScriptFrame frame{num, 0, std::vector<int16_t>(len / 2 + 1, 0)};
    if (len) std::memcpy(frame.words.data(), game.content.KDef.data() + offset, len);
    game.state.scriptContinuation.frames.push_back(std::move(frame));
    game.state.SStep = 0;
    game.state.SceneRolePic = game.content.BEGIN_WALKPIC + game.state.SFace * 7;
    game.state.NeedRefreshScene = 0;
}

ActionResult ValidateScriptAnswer(const GameRuntime& game, const AnswerScriptChoice& reply)
{
    const auto& decision = game.state.scriptContinuation.decision;
    if (!decision || decision->id != reply.decision) return RejectAction("No matching pending script decision");
    if (reply.index == -1 && decision->cancelAllowed) return {};
    if (reply.index < 0 || reply.index >= static_cast<int>(decision->options.size())) return RejectAction("Choice is outside the available options");
    return {};
}
ActionResult SubmitScriptAnswer(GameRuntime& game, const AnswerScriptChoice& reply)
{
    auto validation = ValidateScriptAnswer(game, reply);
    if (!validation.accepted) return validation;
    auto& continuation = game.state.scriptContinuation;
    const auto decision = *continuation.decision;
    switch (decision.effect)
    {
    case ScriptChoiceEffect::Branch:
        continuation.frames.back().pc += reply.index == 1 ? decision.yesJump : decision.noJump;
        break;
    case ScriptChoiceEffect::StoreIndex: game.state.x50[decision.destination] = reply.index + 1; break;
    case ScriptChoiceEffect::YesNoFlag: game.state.x50[decision.destination] = reply.index == 1 ? 0 : 1; break;
    case ScriptChoiceEffect::StoreKey:
    {
        // Pascal-compatible key values, independent of SDL's key constants.
        static constexpr int keys[]{13, 27, 154, 156, 158, 152, 'y', 'n'};
        game.state.x50[decision.destination] = keys[reply.index < 0 ? 1 : reply.index];
        break;
    }
    }
    continuation.frames.back().pc += decision.width;
    continuation.decision.reset();
    return {};
}
ActionResult ValidateScriptAnswer(const GameRuntime& game, const AnswerScriptNumber& reply)
{
    const auto& decision = game.state.scriptContinuation.number;
    if (!decision || decision->id != reply.decision) return RejectAction("No matching script number decision");
    if (reply.value < decision->minimum || reply.value > decision->maximum) return RejectAction("Number is outside the allowed range");
    return {};
}
ActionResult ValidateScriptAnswer(const GameRuntime& game, const AnswerScriptKey& reply)
{
    const auto& decision = game.state.scriptContinuation.decision;
    if (!decision || decision->id != reply.decision || decision->effect != ScriptChoiceEffect::StoreKey)
        return RejectAction("No matching script key decision");
    if (reply.value < -32768 || reply.value > 32767) return RejectAction("Script key is outside the legacy key range");
    return {};
}
ActionResult ValidateScriptAnswer(const GameRuntime& game, const AnswerScriptText& reply)
{
    const auto& decision = game.state.scriptContinuation.text;
    if (!decision || decision->id != reply.decision) return RejectAction("No matching script text decision");
    if (reply.text.size() > 1024) return RejectAction("Script text exceeds the input limit");
    return {};
}
ActionResult SubmitScriptAnswer(GameRuntime& game, const AnswerScriptNumber& reply)
{
    auto validation = ValidateScriptAnswer(game, reply);
    if (!validation.accepted) return validation;
    const auto decision = *game.state.scriptContinuation.number;
    game.state.x50[decision.destination] = reply.value;
    if (decision.clearResultFlag) game.state.x50[0x7000] = 0;
    game.state.scriptContinuation.frames.back().pc += 8;
    game.state.scriptContinuation.number.reset();
    return {};
}
ActionResult SubmitScriptAnswer(GameRuntime& game, const AnswerScriptKey& reply)
{
    auto validation = ValidateScriptAnswer(game, reply);
    if (!validation.accepted) return validation;
    const auto& decision = *game.state.scriptContinuation.decision;
    game.state.x50[decision.destination] = reply.value;
    game.state.scriptContinuation.frames.back().pc += decision.width;
    game.state.scriptContinuation.decision.reset();
    return {};
}
ActionResult SubmitScriptAnswer(GameRuntime& game, const AnswerScriptText& reply)
{
    auto validation = ValidateScriptAnswer(game, reply);
    if (!validation.accepted) return validation;
    const auto decision = *game.state.scriptContinuation.text;
    if (!reply.cancel)
    {
        const auto text = utf8tocp950(reply.text);
        const auto count = std::min(static_cast<size_t>(decision.maximumBytes), text.size());
        char* destination = ScriptName(game.state, decision.recordKind, decision.record);
        std::memcpy(destination, text.data(), count);
        if (count < 10) destination[count] = '\0';
    }
    game.state.scriptContinuation.frames.back().pc += 8;
    game.state.scriptContinuation.text.reset();
    return {};
}

bool AdvanceScriptInstruction(GameRuntime& game)
{
    auto& continuation = game.state.scriptContinuation;
    if (continuation.frames.empty() || continuation.decision || continuation.number || continuation.text) return false;
    if (game.state.battleOperation && continuation.frames.size() <= game.state.battleOperation->scriptDepth) return false;
    auto& frame = continuation.frames.back();
    auto& e = frame.words;
    auto& i = frame.pc;
    const int num = frame.script, len = static_cast<int>(e.size() - 1) * 2;
    if (i < 0 || i >= len / 2 || e[i] < 0) { FinishScriptFrame(game); return true; }
    if (e[i] >= EventWidths.size() || i + EventWidths[e[i]] > len / 2)
        throw std::runtime_error("Invalid/truncated event opcode at script " + std::to_string(num) + " pc " + std::to_string(i));
    game.presentationEvents.emplace_back(ScriptInstructionEvent{num, i, e[i]});
    switch (e[i])
    {
    case 0:
        instruct_0(game);
        i += 1;
        break;
    case 1:
        game.presentationEvents.emplace_back(DialogueEvent{ReadTalk(game, e[i + 1]), e[i + 2], e[i + 3]});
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
        i += instruct_4(game, e[i + 1], e[i + 2], e[i + 3]);
        i += 4;
        break;
    case 5:
        continuation.decision = ScriptChoiceDecision{continuation.nextDecision++, "是否與之戰鬥？", {"取消", "戰鬥"}, true,
            e[i + 1], e[i + 2], 3};
        return true;
    case 6:
        BeginBattleOperation(game, e[i + 1], e[i + 4], true, e[i + 2], e[i + 3]);
        i += 5;
        break;
    case 7:
        i += 1;
        FinishScriptFrame(game);
        return true;
    case 8:
        instruct_8(game, e[i + 1]);
        i += 2;
        break;
    case 9:
        continuation.decision = ScriptChoiceDecision{continuation.nextDecision++, "是否要求加入？", {"取消", "要求"}, true,
            e[i + 1], e[i + 2], 3};
        return true;
    case 10:
        instruct_10(game, e[i + 1]);
        i += 2;
        break;
    case 11:
        continuation.decision = ScriptChoiceDecision{continuation.nextDecision++, mods::Active(game).confirmationPrompt(), {" 否", " 是"}, true,
            e[i + 1], e[i + 2], 3};
        return true;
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
        FinishScriptFrame(game);
        return true;
    case 16:
        i += instruct_16(game, e[i + 1], e[i + 2], e[i + 3]);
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
        i += instruct_20(game, e[i + 1], e[i + 2]);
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
        i += instruct_28(game, e[i + 1], e[i + 2], e[i + 3], e[i + 4], e[i + 5]);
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
        i += instruct_36(game, e[i + 1], e[i + 2], e[i + 3]);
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
        i += instruct_42(game, e[i + 1], e[i + 2]);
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
        if (YieldExtendedScriptInput(game, list)) return true;
        if (list[0] == 43 && !mods::Active(game).instruction50UsesItemCheck(list[0]))
        {
            const int child = e_GetValue(game, 0, list[1], list[2]);
            if (child != 201 && child != 202 && !mods::Active(game).eventRequestsNumber(child))
            {
                for (int arg = 0; arg < 4; ++arg)
                    game.state.x50[0x7100 + arg] = e_GetValue(game, arg + 1, list[1], list[arg + 3]);
                i += 8;
                PushScriptFrame(game, child);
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
        i += instruct_55(game, e[i + 1], e[i + 2], e[i + 3], e[i + 4]);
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
        instruct_58(game);
        i += 1;
        break;
    case 59:
        instruct_59(game);
        i += 1;
        break;
    case 60:
        i += instruct_60(game, e[i + 1], e[i + 2], e[i + 3], e[i + 4], e[i + 5]);
        i += 6;
        break;
    case 61:
        i += instruct_61(game, e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 62:
        instruct_62(game, e[i + 1], e[i + 2], e[i + 3], e[i + 4], e[i + 5], e[i + 6]);
        i += 7;
        FinishScriptFrame(game);
        return true;
    case 63:
        instruct_63(game, e[i + 1], e[i + 2]);
        i += 3;
        break;
    case 64:
        instruct_64(game);
        i += 1;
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
    return true;
}

// Temporary adapter driver: the interpreter itself returns at every instruction
// and decision boundary. Exploration/item/battle callers are cut over next.
void CallEvent(GameRuntime& game, int num)
{
    const auto depth = game.state.scriptContinuation.frames.size();
    PushScriptFrame(game, num);
    while (game.state.scriptContinuation.frames.size() > depth)
    {
        DriveLegacyGameStep(game);
    }
}
