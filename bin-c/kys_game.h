#pragma once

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

int OwnedItemQuantity(const GameRuntime& game, int item);
BattleActionInfo EvaluateBattleAction(const GameRuntime& game, int actor, const BattleCommand &command, bool validateTarget = true);
std::vector<BattleTile> ReachableBattleTiles(const GameRuntime& game, int actor);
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
struct FaceAction { int direction; };
struct InteractAction { int item = -1; };

void RebuildWorldEntrances(GameRuntime& game);
bool StartNewGame(GameRuntime& game);
void BeginScene(GameRuntime& game, bool opening = false);
bool ResolveSceneTransition(GameRuntime& game);
bool CheckEntrance(GameRuntime& game);
ActionResult EvaluateExplorationAction(const GameRuntime& game);
ActionResult EvaluateFacing(const GameRuntime& game, int direction);
ActionResult EvaluateStep(const GameRuntime& game, int direction, StepMode mode);
ActionResult EvaluateInteraction(const GameRuntime& game, int item = -1);
StepResult ExecuteStep(GameRuntime& game, int direction, StepMode mode = StepMode::Keyboard);
ActionResult ExecuteFacing(GameRuntime& game, int direction);
bool WorldTilePassable(const GameRuntime& game, int x, int y);

// Gameplay and presentation have independent random streams. Growth retains
// its own campaign seed stored in the role records.
int GameRandom(GameRuntime& game);
int VisualRandom();
void SeedGameRandom(GameRuntime& game, uint32_t seed);

struct StartResult
{
    bool started = false;
    int mod = 0;
    ActionResult outcome;
};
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
ItemUseChoices QueryItemUse(const GameRuntime& game, int item);
PartySkillChoices QueryPartySkill(const GameRuntime& game, PartySkill skill);
ActionResult EvaluateItemUse(const GameRuntime& game, const UseItemAction& action);
ActionResult EvaluatePartySkill(const GameRuntime& game, const UsePartySkillAction& action);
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
StartResult CreateGame(GameRuntime& game, uint32_t seed);
NavigationResult NavigateGame(GameRuntime& game, int x, int y);
NavigationResult TravelGame(GameRuntime& game, int scene);
StepReport StepGame(GameRuntime& game, int direction, int count);
FacingResult FaceGame(GameRuntime& game, int direction);
InteractionReport ExecuteInteraction(GameRuntime& game, int item = -1);
InteractionReport InteractWithEvent(GameRuntime& game, int slot, int item);
ActionResult EvaluateItemUse(const GameRuntime& game, int item);
DismissResult DismissPartyMember(GameRuntime& game, int role);
DebugResult ExecuteDebugCommand(GameRuntime& game, const DebugCommand& command);
bool ValidAimTarget(const GameRuntime& game, int x, int y, int range);
