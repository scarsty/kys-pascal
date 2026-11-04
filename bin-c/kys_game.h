#pragma once

struct GameView;

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
#include <utility>

struct GameRuntime;

// Gameplay commands and outcomes shared by GUI input and MCP.
enum class ActionStatus
{
    Completed,
    Rejected,
    Blocked,
    Canceled,
    Interrupted,
    NoEffect
};

struct ActionResult
{
    bool accepted = true;
    ActionStatus status = ActionStatus::Completed;
    std::string reason;
};

inline ActionResult RejectAction(std::string reason)
{
    return {false, ActionStatus::Rejected, std::move(reason)};
}


enum class BattleAction
{
    Move,
    Attack,
    Poison,
    Detox,
    Medicine,
    Item,
    Wait,
    Status,
    Rest,
    Auto,
    Cancel,
    AiTurn,
    AiBattle,
    Special,
    None
};

struct BattleAutoMode { int actor = 0, mode = 0; };
struct BattleCommand
{
    BattleAction action = BattleAction::Cancel;
    int x = -1, y = -1;
    int magicSlot = -1, item = -1;
    std::vector<BattleAutoMode> autoModes;
};

struct BattleActionInfo
{
    bool available = true;
    std::string reason;
    int range = 0, area = 0, radius = 0, minimumStamina = 0, mpCost = 0;
    bool needsTarget = false;
};

struct BattleTile
{
    int x, y, cost;
};

int OwnedItemQuantity(const GameView& game, int item);
BattleActionInfo EvaluateBattleAction(const GameView& game, int actor, const BattleCommand &command, bool validateTarget = true);
std::vector<BattleTile> ReachableBattleTiles(const GameView& game, int actor);
ActionResult ExecuteBattleCommand(GameRuntime& game, int actor, const BattleCommand &command);

enum class StepMode
{
    Keyboard,
    Path
};
struct StepResult
{
    bool moved = false, event = false, transition = false;
    ActionResult outcome;
};
struct StepAction { int direction; StepMode mode = StepMode::Keyboard; };
enum class GameSetting { ExperienceRate, ProgressBattle, MaximumGrowth, GrowthMode, GrowthPriority };
struct ChangeGameSettingAction { GameSetting setting; int value; };
struct TeleportAction { int x = -1, y = -1, scene = -1; };
struct ReturnToTitleAction {};
ActionResult EvaluateTeleport(const GameView& game, const TeleportAction& action);
ActionResult ExecuteTeleport(GameRuntime& game, const TeleportAction& action);
ActionResult EvaluateGameSetting(const GameView& game, const ChangeGameSettingAction& action);
ActionResult ApplyGameSetting(GameRuntime& game, const ChangeGameSettingAction& action);
struct FaceAction { int direction; };
struct InteractAction { int item = -1; };

void RebuildWorldEntrances(GameRuntime& game);
bool ResolveSceneTransition(GameRuntime& game);
bool CheckEntrance(GameRuntime& game);
ActionResult EvaluateExplorationAction(const GameView& game);
ActionResult EvaluateFacing(const GameView& game, int direction);
ActionResult EvaluateStep(const GameView& game, int direction, StepMode mode);
ActionResult EvaluateInteraction(const GameView& game, int item = -1);
StepResult ExecuteStep(GameRuntime& game, int direction, StepMode mode = StepMode::Keyboard);
ActionResult ExecuteFacing(GameRuntime& game, int direction);
bool WorldTilePassable(const GameView& game, int x, int y);

// Gameplay randomness is owned by the campaign. Growth retains its own
// campaign seed stored in the role records.
int GameRandom(GameRuntime& game);
void SeedGameRandom(GameRuntime& game, uint32_t seed);

struct NavigationResult
{
    bool reached = false;
    std::optional<int> entered_scene, world_steps;
    std::optional<std::string> mode;
    ActionResult outcome;
};
struct StepReport
{
    int moved, requested_steps;
    std::string mode = "native keyboard steps";
    ActionResult outcome;
};
struct FacingResult
{
    int face;
    ActionResult outcome;
};
struct InteractionReport
{
    bool interacted = false;
    int interacted_slot = -1, item = -1;
    std::string mode = "current position and facing";
    ActionResult outcome;
};
struct ItemResult
{
    int used_item;
    ActionResult outcome;
};
enum class PartySkill
{
    Medicine,
    Detox
};
struct UseItemAction
{
    int item = -1, recipient = -1;
    bool replaceExisting = false, acceptTransformation = false;
};
struct UsePartySkillAction { PartySkill skill = PartySkill::Medicine; int actor = -1, recipient = -1; };
struct PartyMemberChoice { int slot, role; std::string name; };
struct ItemRecipientChoice
{
    PartyMemberChoice member;
    ActionResult eligibility;
    bool requiresTransformation = false;
};
struct ItemUseChoices
{
    int item = -1, type = -1, script = -1, event = -1;
    ActionResult availability;
    bool needsRecipient = false, requiresReplacement = false;
    std::vector<ItemRecipientChoice> recipients;
};
struct PartySkillChoices
{
    ActionResult availability;
    std::vector<PartyMemberChoice> members;
};
ItemUseChoices QueryItemUse(const GameView& game, int item);
PartySkillChoices QueryPartySkill(const GameView& game, PartySkill skill);
ActionResult EvaluateItemUse(const GameView& game, const UseItemAction& action);
ActionResult EvaluatePartySkill(const GameView& game, const UsePartySkillAction& action);
ActionResult ExecuteItemUse(GameRuntime& game, const UseItemAction& action);
ActionResult ExecutePartySkill(GameRuntime& game, const UsePartySkillAction& action);

struct PartyActionResult
{
    std::string party_skill, mode = "shared complete party command";
    ActionResult outcome;
};
struct DismissResult
{
    int dismissed;
    ActionResult outcome;
};
struct DebugCommand
{
    int scene = -1, x = -1, y = -1, role = 0, field = -1, value = 0, script = -1;
};
struct DebugResult
{
    std::string shortcut = "DEBUG state mutation / script invocation; excludes normal progression evidence";
    ActionResult outcome;
};

// Initialization and convenience commands call the same procedural game paths.
void InitializeGameFiles(GameRuntime& game, const std::filesystem::path& mod);
NavigationResult NavigateGame(GameRuntime& game, int x, int y);
NavigationResult TravelGame(GameRuntime& game, int scene);
StepReport StepGame(GameRuntime& game, int direction, int count);
InteractionReport ExecuteInteraction(GameRuntime& game, int item = -1);
InteractionReport InteractWithEvent(GameRuntime& game, int slot, int item);
ActionResult EvaluateItemUse(const GameView& game, int item);
DismissResult DismissPartyMember(GameRuntime& game, int role);
DebugResult ExecuteDebugCommand(GameRuntime& game, const DebugCommand& command);
bool ValidAimTarget(const GameView& game, int x, int y, int range);
