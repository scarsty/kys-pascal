#pragma once

#include <cstdint>
#include <deque>
#include <optional>
#include <memory>
#include <string>
#include <variant>
#include <vector>
#include "kys_records.h"
#include "kys_game.h"
#include "kys_battle_image.h"

namespace kysppc
{

enum class TournamentStage { Challenge, Result, Recover, Reward };
struct TournamentContinuation { TournamentStage stage = TournamentStage::Challenge; int round = 0, rewardLine = 0; };
struct ScriptFrame
{
    int script = -1;
    int pc = 0;
    // Includes the historical synthetic terminator. Opcode 50 modifies this
    // frame's copy, so continuation/save must retain the words themselves.
    std::vector<int16_t> words;
    std::optional<TournamentContinuation> tournament;
    std::optional<int> returnEvent;
    bool checkSceneTransition = false;
};
enum class ScriptChoiceEffect { Branch, StoreIndex, StoreKey, YesNoFlag, Shop };
struct ScriptChoiceDecision
{
    uint64_t id = 0;
    std::string title;
    std::vector<std::string> options;
    bool cancelAllowed = true;
    int yesJump = 0, noJump = 0, width = 0;
    ScriptChoiceEffect effect = ScriptChoiceEffect::Branch;
    int destination = 0;
    std::vector<int> values;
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
struct ScriptAimDecision
{
    uint64_t id = 0;
    int actor = 0, range = 0, destination = 0, originX = 0, originY = 0;
};
using ScriptDecision = std::variant<std::monostate, ScriptChoiceDecision, ScriptNumberDecision, ScriptTextDecision, ScriptAimDecision>;
struct ScriptContinuation
{
    std::deque<ScriptFrame> frames;
    ScriptDecision decision;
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
    uint64_t decision = 0;
    bool interruptAuto = false;
    bool restoreAutoAfterAction = false;
    std::optional<BattleCommand> command;
    std::vector<BattleActorImage> before;
};
enum class BattleAttackStage { Strike, Return, Finish };
struct BattleAttackContinuation
{
    int actor = 0, slot = 0, magic = 0, level = 1, strike = 0;
    size_t scriptDepth = 0;
    BattleAttackStage stage = BattleAttackStage::Strike;
};
enum class BattleOperationStage { Initialize, Roster, Enter, Combat, Restore, Experience, Levels, Books, Finish };
struct BattleOperationContinuation
{
    BattleOperationStage stage = BattleOperationStage::Initialize;
    int battle = 0, getexp = 0, actor = 0;
    uint64_t decision = 0;
    size_t scriptDepth = 0;
    bool returnToScript = false;
    int winJump = 0, lossJump = 0;
};
struct BattleRosterEntry { int slot, role; std::string name; };
struct BattleRosterDecision { uint64_t id; std::vector<BattleRosterEntry> entries; };
struct CharacterNameDecision { uint64_t id; std::string initial; };
struct StartingStatsDecision { uint64_t id; bool fixedStats; };
struct BattleCommandDecision { uint64_t id; int actor; };
using PendingDecision = std::variant<std::monostate, ScriptChoiceDecision, ScriptNumberDecision, ScriptTextDecision,
    ScriptAimDecision, CharacterNameDecision, StartingStatsDecision, BattleRosterDecision, BattleCommandDecision>;
struct GameState;
struct GameStateView;
bool hasAutomaticWork(const GameStateView& state);
bool needsGameInput(const GameStateView& state);

} // namespace kysppc
