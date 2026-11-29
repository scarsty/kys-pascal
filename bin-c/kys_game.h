#pragma once

#include "kys_types.h"
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
#include <utility>

namespace kysppc
{
struct BattleView;
struct ExplorationView;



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

BattleActionInfo evaluateBattleAction(const BattleView& game, int actor, const BattleCommand &command, bool validateTarget = true);
std::vector<BattleTile> reachableBattleTiles(const BattleView& game, int actor);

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
ActionResult evaluateTeleport(const ExplorationView& game, const TeleportAction& action);
ActionResult evaluateGameSetting(const ExplorationView& game, const ChangeGameSettingAction& action);
struct FaceAction { int direction; };
struct InteractAction { int item = -1; };

ActionResult evaluateExplorationAction(const ExplorationView& game);
ActionResult evaluateFacing(const ExplorationView& game, int direction);
ActionResult evaluateStep(const ExplorationView& game, int direction, StepMode mode);
ActionResult evaluateInteraction(const ExplorationView& game, int item = -1);
bool worldTilePassable(const ExplorationView& game, int x, int y);

// Gameplay randomness is owned by the campaign. Growth retains its own
// campaign seed stored in the role records.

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
ItemUseChoices queryItemUse(const ExplorationView& game, int item);
PartySkillChoices queryPartySkill(const ExplorationView& game, PartySkill skill);
ActionResult evaluateItemUse(const ExplorationView& game, const UseItemAction& action);
ActionResult evaluatePartySkill(const ExplorationView& game, const UsePartySkillAction& action);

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

// Complete commands share the same validation and owner operations.
ActionResult evaluateItemUse(const ExplorationView& game, int item);
bool validAimTarget(const BattleView& game, int x, int y, int range);

} // namespace kysppc
