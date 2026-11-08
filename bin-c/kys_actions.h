#pragma once

#include "kys_presentation_events.h"
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace kysppc
{
struct InvokeScriptAction { int script; };
struct AnswerScriptChoice { uint64_t decision; int index; };
struct AnswerScriptNumber { uint64_t decision; int value; };
struct AnswerScriptKey { uint64_t decision; int value; };
struct AnswerScriptText { uint64_t decision; std::string text; bool cancel = false; };
struct AnswerScriptAim { uint64_t decision; int x = -1, y = -1; bool cancel = false; };
struct BeginNewGameAction { std::optional<uint32_t> seed; };
struct AnswerCharacterName { uint64_t decision; std::string text; bool cancel = false; };
struct AnswerStartingStats { uint64_t decision; bool accept = true; };
struct SubmitBattleAction { uint64_t decision; BattleCommand command; };
struct InterruptBattleAutoAction {};
struct BeginBattleAction { int battle = 0, getexp = 0; };
struct AnswerBattleRoster { uint64_t decision; int mask; };
using GameAction = std::variant<InvokeScriptAction, AnswerScriptChoice, AnswerScriptNumber, AnswerScriptKey, AnswerScriptText,
    BeginNewGameAction, AnswerCharacterName, AnswerStartingStats, SubmitBattleAction, InterruptBattleAutoAction,
    BeginBattleAction, AnswerBattleRoster, AnswerScriptAim, UseItemAction, UsePartySkillAction, StepAction, FaceAction, InteractAction, TeleportAction, ChangeGameSettingAction, ReturnToTitleAction>;
struct WorkBudget { unsigned instructions = 256; };
enum class WorkState { Idle, Automatic, NeedsInput };
struct AdvanceResult
{
    WorkState state = WorkState::Idle;
    unsigned work = 0;
    std::vector<PresentationEvent> events;
};
struct LegalActions
{
    bool invokeScript = false, answerChoice = false;
    bool newGame = false, answerName = false, answerStats = false;
    bool answerNumber = false, answerText = false;
    bool battleCommand = false;
    bool beginBattle = false, answerBattleRoster = false;
    bool answerAim = false;
    bool useItem = false, partySkill = false;
    bool step = false, face = false, interact = false;
};

} // namespace kysppc
