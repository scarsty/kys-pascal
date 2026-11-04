#pragma once

#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <variant>
#include <vector>
#include "kys_records.h"
#include "kys_game.h"

struct ScriptFrame
{
    int script = -1;
    int pc = 0;
    // Includes the historical synthetic terminator. Opcode 50 modifies this
    // frame's copy, so continuation/save must retain the words themselves.
    std::vector<int16_t> words;
};
enum class ScriptChoiceEffect { Branch, StoreIndex, StoreKey, YesNoFlag };
struct ScriptChoiceDecision
{
    uint64_t id = 0;
    std::string title;
    std::vector<std::string> options;
    bool cancelAllowed = true;
    int yesJump = 0, noJump = 0, width = 0;
    ScriptChoiceEffect effect = ScriptChoiceEffect::Branch;
    int destination = 0;
};
struct ScriptNumberDecision
{
    uint64_t id = 0;
    int minimum = 0, maximum = 32767, initial = 0, destination = 0;
    bool clearResultFlag = false;
};
struct ScriptTextDecision
{
    uint64_t id = 0;
    std::string title, initial;
    int recordKind = 0, record = 0, maximumBytes = 9;
};
struct ScriptContinuation
{
    std::deque<ScriptFrame> frames;
    std::optional<ScriptChoiceDecision> decision;
    std::optional<ScriptNumberDecision> number;
    std::optional<ScriptTextDecision> text;
    uint64_t nextDecision = 1;
};
enum class CharacterCreationStage { Name, Roll, Stats, Finish, EnterScene, Opening };
struct CharacterCreationContinuation
{
    CharacterCreationStage stage = CharacterCreationStage::Name;
    uint64_t decision = 1, nextDecision = 2;
    std::string name;
    bool fixedStats = false;
};
enum class SceneEntryStage { Opening, StandingEvent, Complete };
struct SceneEntryContinuation { SceneEntryStage stage = SceneEntryStage::Opening; };
enum class BattleControlStage { Cycle, Progress, Actor, Command, AfterAction, RoundEnd };
struct BattleControlContinuation
{
    BattleControlStage stage = BattleControlStage::Cycle;
    int actor = 0;
    TBattleRole turnStart{};
    uint64_t decision = 0, nextDecision = 1;
    bool interruptAuto = false;
};
struct BattleActorImage { TBattleRole actor; TRole role; };
struct BattleMovementEvent
{
    int actor = 0;
    std::vector<TPosition> path;
    std::vector<BattleActorImage> actors;
};
struct BattleDeathsEvent { std::vector<BattleActorImage> actors; };
struct BattleProgressEvent { std::vector<TBattleRole> actors; };
struct DialogueEvent { std::string text; int head = -1, mode = 0; };
struct ScriptInstructionEvent { int script, pc, opcode; };
struct SceneRefreshEvent {};
struct SceneEnteredEvent { int scene; };
struct IntroductionEvent { std::string text; };
using PresentationEvent = std::variant<DialogueEvent, ScriptInstructionEvent, SceneRefreshEvent, SceneEnteredEvent, IntroductionEvent,
    BattleMovementEvent, BattleDeathsEvent, BattleProgressEvent>;

struct InvokeScriptAction { int script; };
struct AnswerScriptChoice { uint64_t decision; int index; };
struct AnswerScriptNumber { uint64_t decision; int value; };
struct AnswerScriptKey { uint64_t decision; int value; };
struct AnswerScriptText { uint64_t decision; std::string text; bool cancel = false; };
struct BeginNewGameAction { uint32_t seed = 1; };
struct AnswerCharacterName { uint64_t decision; std::string text; bool cancel = false; };
struct AnswerStartingStats { uint64_t decision; bool accept = true; };
struct SubmitBattleAction { uint64_t decision; BattleCommand command; };
struct InterruptBattleAutoAction {};
using GameAction = std::variant<InvokeScriptAction, AnswerScriptChoice, AnswerScriptNumber, AnswerScriptKey, AnswerScriptText,
    BeginNewGameAction, AnswerCharacterName, AnswerStartingStats, SubmitBattleAction, InterruptBattleAutoAction>;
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
};
