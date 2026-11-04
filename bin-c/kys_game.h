#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
#include <utility>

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

struct BattleCommand
{
    BattleAction action = BattleAction::Cancel;
    int x = -1, y = -1;
    int magicSlot = -1, item = -1;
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

int OwnedItemQuantity(int item);
BattleActionInfo EvaluateBattleAction(int actor, const BattleCommand &command, bool validateTarget = true);
std::vector<BattleTile> ReachableBattleTiles(int actor);
ActionResult ExecuteBattleCommand(int actor, const BattleCommand &command);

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

void RebuildWorldEntrances();
bool StartNewGame();
void BeginScene(bool opening = false);
bool ResolveSceneTransition();
StepResult ExecuteStep(int direction, StepMode mode = StepMode::Keyboard);
ActionResult ExecuteFacing(int direction);
bool WorldTilePassable(int x, int y);

// Gameplay and presentation have independent random streams. Growth retains
// its own campaign seed stored in the role records.
inline uint32_t GameRandomState = 1;
int GameRandom();
int VisualRandom();
void SeedGameRandom(uint32_t seed);
inline int SceneJumpGuardX = -1, SceneJumpGuardY = -1;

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
struct PartyActionResult
{
    std::string party_skill, mode = "native out-of-battle menu and effects";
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
void InitializeGameFiles(const std::filesystem::path& mod);
StartResult CreateGame(uint32_t seed);
NavigationResult NavigateGame(int x, int y);
NavigationResult TravelGame(int scene);
StepReport StepGame(int direction, int count);
FacingResult FaceGame(int direction);
InteractionReport ExecuteInteraction(int item = -1);
InteractionReport InteractWithEvent(int slot, int item);
ActionResult EvaluateItemUse(int item);
ItemResult UseGameItem(int item);
PartyActionResult UsePartySkill(PartySkill skill);
DismissResult DismissPartyMember(int role);
DebugResult ExecuteDebugCommand(const DebugCommand& command);
bool ValidAimTarget(int x, int y, int range);
