#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
#include <utility>

namespace kysppc
{
struct GameState;
struct GameView;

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

inline ActionResult rejectAction(std::string reason)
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

int ownedItemQuantity(const GameView& game, int item);
BattleActionInfo evaluateBattleAction(const GameView& game, int actor, const BattleCommand &command, bool validateTarget = true);
std::vector<BattleTile> reachableBattleTiles(const GameView& game, int actor);
ActionResult executeBattleCommand(GameRuntime& game, int actor, const BattleCommand &command);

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
ActionResult evaluateTeleport(const GameView& game, const TeleportAction& action);
ActionResult executeTeleport(GameRuntime& game, const TeleportAction& action);
ActionResult evaluateGameSetting(const GameView& game, const ChangeGameSettingAction& action);
ActionResult applyGameSetting(GameRuntime& game, const ChangeGameSettingAction& action);
struct FaceAction { int direction; };
struct InteractAction { int item = -1; };

void rebuildWorldEntrances(GameRuntime& game);
bool resolveSceneTransition(GameRuntime& game);
bool checkEntrance(GameRuntime& game);
ActionResult evaluateExplorationAction(const GameView& game);
ActionResult evaluateFacing(const GameView& game, int direction);
ActionResult evaluateStep(const GameView& game, int direction, StepMode mode);
ActionResult evaluateInteraction(const GameView& game, int item = -1);
StepResult executeStep(GameRuntime& game, int direction, StepMode mode = StepMode::Keyboard);
ActionResult executeFacing(GameRuntime& game, int direction);
bool worldTilePassable(const GameView& game, int x, int y);

// Gameplay randomness is owned by the campaign. Growth retains its own
// campaign seed stored in the role records.
int gameRandom(GameState& state);
void seedGameRandom(GameState& state, uint32_t seed);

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
ItemUseChoices queryItemUse(const GameView& game, int item);
PartySkillChoices queryPartySkill(const GameView& game, PartySkill skill);
ActionResult evaluateItemUse(const GameView& game, const UseItemAction& action);
ActionResult evaluatePartySkill(const GameView& game, const UsePartySkillAction& action);
ActionResult executeItemUse(GameRuntime& game, const UseItemAction& action);
ActionResult executePartySkill(GameRuntime& game, const UsePartySkillAction& action);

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
void initializeGameFiles(GameRuntime& game, const std::filesystem::path& mod);
NavigationResult navigateGame(GameRuntime& game, int x, int y);
NavigationResult travelGame(GameRuntime& game, int scene);
StepReport stepGame(GameRuntime& game, int direction, int count);
InteractionReport executeInteraction(GameRuntime& game, int item = -1);
InteractionReport interactWithEvent(GameRuntime& game, int slot, int item);
ActionResult evaluateItemUse(const GameView& game, int item);
DismissResult dismissPartyMember(GameRuntime& game, int role);
DebugResult executeDebugCommand(GameRuntime& game, const DebugCommand& command);
bool validAimTarget(const GameView& game, int x, int y, int range);

} // namespace kysppc
