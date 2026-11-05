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
struct BattleActorImage { TBattleRole actor; TRole role; };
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
struct BattleCommandResolvedEvent
{
    int actor;
    BattleCommand command;
    bool consumable = false;
    std::vector<BattleActorImage> before, after;
};
struct BattleMapImage { int16_t tiles[2][64][64]{}; };
struct BattleSceneImage
{
    int cameraX = 0, cameraY = 0, aimX = 0, aimY = 0;
    std::vector<BattleActorImage> actors;
    std::shared_ptr<const BattleMapImage> map;
    bool progress = false;
};
struct BattleCaptionEvent { BattleSceneImage scene; std::string text; };
struct BattleActionAnimationEvent
{
    BattleSceneImage scene;
    int actor, begin, end, soundAt, sound;
};
struct BattleEffectCell { int x, y, delay; };
struct BattleEffectEvent
{
    BattleSceneImage scene;
    int actor, effect, forTeam;
    std::vector<BattleEffectCell> cells;
};
struct BattleNumbersEvent { BattleSceneImage scene; int mode; };
struct BattleActorReadyEvent { BattleSceneImage scene; int actor; };
struct BattleMovementEvent
{
    int actor = 0;
    std::vector<TPosition> path;
    BattleSceneImage scene;
};
struct BattleDeathsEvent { BattleSceneImage scene; };
struct BattleProgressEvent { BattleSceneImage scene; };
struct BattleStartedEvent { int battle, music; bool progress; BattleSceneImage scene; };
struct BattleFinishedEvent { int result, music; };
enum class RoleProgressKind { Experience, Level, Practice, Crafted, Consumed };
struct RoleProgressEvent
{
    RoleProgressKind kind;
    int roleId;
    TRole role;
    int amount = 0;
    std::string item;
    std::optional<TRole> before;
    bool acknowledge = true;
};
struct PartySkillEffectEvent { PartySkill skill; int recipient; TRole role; int amount, injury; };
struct DialogueEvent { std::string text; int head = -1, mode = 0; };
struct ScriptInstructionEvent { int script, pc, opcode; };
struct SceneRefreshEvent {};
struct SceneEnteredEvent { int scene; };
struct IntroductionEvent { std::string text; };
struct ItemChangeEvent { int item, amount; std::string name; bool inBattle; };
struct ScreenFadeEvent { bool out; };
struct MusicEvent { int track; };
struct GameOverEvent {};
struct SoundEvent { int sound; };
struct DelayEvent { int milliseconds; };
struct PaletteWriteEvent { int offset, value; };
struct ScriptTextEvent { std::string text; int x, y, foreground, background; bool update = true; };
struct ScriptRectangleEvent { int x, y, width, height; };
struct ScriptPictureEvent { int kind, picture, x, y; bool world; };
struct ScriptNoticeEvent { std::string name, label, detail; std::optional<int> amount; };
struct ExtendedDialogueEvent { std::string text, name; int head, place, showHead, color, frame; };
struct EndingEvent { std::string text; };
struct SceneImage
{
    int scene = -1, x = 0, y = 0, cameraX = 0, cameraY = 0;
    int face = 0, step = 0, picture = 0, event = -1;
    int16_t tiles[6][64][64]{};
    int16_t objects[200][11]{};
};
enum class SceneAnimationKind { Camera, Walk, Pictures };
struct SceneSpriteAnimation { int event, begin, end; bool fullRange = false; };
struct SceneAnimationEvent
{
    std::shared_ptr<const SceneImage> scene;
    SceneAnimationKind kind;
    int fromX = 0, fromY = 0, toX = 0, toY = 0;
    std::vector<SceneSpriteAnimation> sprites;
};
using PresentationEvent = std::variant<DialogueEvent, ScriptInstructionEvent, SceneRefreshEvent, SceneEnteredEvent, IntroductionEvent,
    BattleMovementEvent, BattleDeathsEvent, BattleProgressEvent, BattleStartedEvent, BattleFinishedEvent, RoleProgressEvent,
    ItemChangeEvent, ScreenFadeEvent, GameOverEvent, BattleCaptionEvent, BattleActionAnimationEvent,
    BattleEffectEvent, BattleNumbersEvent, BattleActorReadyEvent, BattleCommandResolvedEvent, PartySkillEffectEvent, MusicEvent,
    SoundEvent, DelayEvent, PaletteWriteEvent, ScriptTextEvent, ScriptRectangleEvent, ScriptPictureEvent, ScriptNoticeEvent,
    ExtendedDialogueEvent, EndingEvent, SceneAnimationEvent>;

struct InvokeScriptAction { int script; };
struct AnswerScriptChoice { uint64_t decision; int index; };
struct AnswerScriptNumber { uint64_t decision; int value; };
struct AnswerScriptKey { uint64_t decision; int value; };
struct AnswerScriptText { uint64_t decision; std::string text; bool cancel = false; };
struct AnswerScriptAim { uint64_t decision; int x = -1, y = -1; bool cancel = false; };
struct BeginNewGameAction { uint32_t seed = 1; };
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

struct GameState;
bool hasAutomaticWork(const GameState& state);
bool needsGameInput(const GameState& state);

} // namespace kysppc
