#include "kys_campaign_legacy.h"
#include "kys_operations.h"
#include "kys_queries.h"
#include "kys_content_io.h"
#include "kys_runtime.h"
#include "kys_game.h"
#include "kys_battle.h"
#include "kys_battle_control.h"
#include "kys_script.h"
#include "kys_effects.h"
#include "kys_text.h"
#include "kys_event.h"
#include "kys_rules.h"
#include "mods/mod.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <stdexcept>
#include <queue>
#include <variant>
#include <type_traits>

namespace kysppc
{

int ownedItemQuantity(const GameView& game, ItemId item)
{
    return game.campaign.itemQuantity(item.value);
}

std::vector<BattleTile> reachableBattleTiles(const GameView& game, int actor)
{
    if (actor < 0 || actor >= game.state.battleRoleCount || game.state.battleRoles[actor].Dead) return {};
    const auto selection = buildBattleSelection(game.state, actor, BattleSelectionMode::Movement, game.state.battleRoles[actor].Step);
    std::vector<BattleTile> out;
    for (int x = 0; x < 64; ++x)
        for (int y = 0; y < 64; ++y)
            if (selection.distance[x][y] > 0 && game.state.battleField[2][x][y] < 0) out.push_back({x, y, selection.distance[x][y]});
    return out;
}

BattleActionInfo evaluateBattleAction(const GameView& game, int actor, const BattleCommand &c, bool validateTarget)
{
    BattleActionInfo info;
    auto reject = [&](const char *reason) {
        info.available = false;
        info.reason = reason;
        return info;
    };
    if (c.action < BattleAction::Move || c.action > BattleAction::None) return reject("Unknown battle action");
    if (actor < 0 || actor >= game.state.battleRoleCount || game.state.battleRoles[actor].Dead) return reject("Choose a living battle actor");
    if (c.x < -1 || c.x >= 64 || c.y < -1 || c.y >= 64) return reject("Battle coordinates must be 0..63");
    if (c.action != BattleAction::Auto && !c.autoModes.empty()) return reject("Auto modes require an auto command");
    std::vector<int> modeActors;
    for (const auto& choice : c.autoModes)
    {
        if (choice.actor < 0 || choice.actor >= game.state.battleRoleCount || game.state.battleRoles[choice.actor].Dead ||
            game.state.battleRoles[choice.actor].Team != 0 || choice.mode < 0 || choice.mode > 3 ||
            std::find(modeActors.begin(), modeActors.end(), choice.actor) != modeActors.end())
            return reject("Choose one valid auto mode per living party actor");
        modeActors.push_back(choice.actor);
    }
    const auto &b = game.state.battleRoles[actor];
    const auto &r = game.state.roles[b.rnum];
    switch (c.action)
    {
    case BattleAction::Move:
        if (b.Step <= 0) return reject("No movement available");
        info.range = b.Step;
        info.needsTarget = true;
        break;
    case BattleAction::Attack: {
        info.minimumStamina = 10;
        int slot = c.magicSlot;
        if (!validateTarget && slot < 0)
            for (int i = 0; i < 10; ++i)
                if (r.Magic[i] > 0)
                {
                    slot = i;
                    break;
                }
        if (slot < 0 || slot >= 10 || r.Magic[slot] <= 0 || r.Magic[slot] >= game.state.magicCount) return reject("Magic slot is unavailable");
        int level = std::clamp<int>(r.MagLevel[slot] / 100, 0, 9);
        const auto &m = game.state.magics[r.Magic[slot]];
        info.range = m.MoveDistance[level];
        info.area = m.AttAreaType;
        info.radius = m.AttDistance[level];
        info.mpCost = battleRules(game).inspectMagic(&r, m, level + 1).mpCost;
        if (info.area < 0 || info.area > 3) return reject("Unknown native attack area");
        info.needsTarget = info.area != 2;
        break;
    }
    case BattleAction::Poison:
        info.minimumStamina = 30;
        if (r.UsePoi <= 0) return reject("Poison needs skill > 0");
        info.range = std::min(r.UsePoi / 15 + 1, 15);
        info.needsTarget = true;
        break;
    case BattleAction::Medicine:
    case BattleAction::Detox: {
        info.minimumStamina = 50;
        int skill = c.action == BattleAction::Medicine ? r.Medicine : r.MedPoi;
        if (skill <= 0) return reject("Medicine/detox needs skill > 0");
        info.range = std::min(skill / 15 + 1, 15);
        info.needsTarget = true;
        break;
    }
    case BattleAction::Item: {
        if (!validateTarget && c.item < 0) break;
        if (c.item < 0 || c.item >= game.state.itemCount) return reject("Invalid item");
        bool owned = ownedItemQuantity(game, {c.item}) > 0;
        if (!owned) return reject("Item is not owned");
        auto type = static_cast<BattleItemCategory>(game.state.items[c.item].ItemType);
        if (type != BattleItemCategory::MedicineOrFood && type != BattleItemCategory::HiddenWeapon) return reject("Battle items must be medicine/food or hidden weapons");
        if (type == BattleItemCategory::HiddenWeapon)
        {
            info.range = r.HidWeapon / 15 + 1;
            // The native scripted-item hook runs before target selection.
            info.needsTarget = game.state.items[c.item].Unknown7 <= 0;
        }
        break;
    }
    case BattleAction::Wait:
        if (game.state.semiRealTime) return reject("Waiting is unavailable in the progress scheduler");
        break;
    case BattleAction::Special:
        if (mods::active(game).battleSpecialEvent() < 0) return reject("This mod has no special battle event");
        break;
    default:
        break;
    }
    if (r.PhyPower < info.minimumStamina) return reject("Stamina below action minimum");
    if (!validateTarget || !info.needsTarget) return info;
    if (c.x < 0 || c.x >= 64 || c.y < 0 || c.y >= 64) return reject("Battle coordinates must be 0..63");
    int distance = std::abs(c.x - b.X) + std::abs(c.y - b.Y);
    if (c.action == BattleAction::Move)
    {
        auto tiles = reachableBattleTiles(game, actor);
        if (std::none_of(tiles.begin(), tiles.end(), [&](const auto &t) { return t.x == c.x && t.y == c.y; }))
            return reject("Unreachable/occupied battle destination");
    }
    else if (c.action == BattleAction::Attack)
    {
        if (info.area == 1 ? distance != 1 : distance > info.range) return reject("Target outside native magic range");
    }
    else
    {
        int target = game.state.battleField[2][c.x][c.y];
        if (target < 0 || game.state.battleRoles[target].Dead) return reject("Target must be a living actor");
        bool friendly = c.action == BattleAction::Medicine || c.action == BattleAction::Detox;
        if ((game.state.battleRoles[target].Team == b.Team) != friendly) return reject("Target on wrong team");
        if (distance > info.range) return reject("Target outside native skill range");
    }
    return info;
}

namespace
{
// The frontend command is a flat transport envelope. Once validated, convert
// it to a payload that only carries fields meaningful for its action.
struct MoveCommand { BattlePosition destination; };
struct AttackCommand { BattlePosition target; MagicSlot slot; };
enum class BattleSkill { Poison, Detox, Medicine };
struct SkillCommand { BattlePosition target; BattleSkill skill; };
struct UseBattleItemCommand { BattlePosition target; ItemId item; };
struct AutoBattleCommand { bool fullBattle; std::vector<BattleAutoMode> modes; };
enum class SimpleBattleAction { Wait, Status, Rest, Cancel, AiTurn, Special, None };
struct SimpleBattleCommand { SimpleBattleAction action; };
using TypedBattleCommand = std::variant<MoveCommand, AttackCommand, SkillCommand,
    UseBattleItemCommand, AutoBattleCommand, SimpleBattleCommand>;

TypedBattleCommand typedBattleCommand(const BattleCommand& command)
{
    const BattlePosition target{command.x, command.y};
    switch (command.action)
    {
    case BattleAction::Move: return MoveCommand{target};
    case BattleAction::Attack: return AttackCommand{target, {command.magicSlot}};
    case BattleAction::Poison: return SkillCommand{target, BattleSkill::Poison};
    case BattleAction::Detox: return SkillCommand{target, BattleSkill::Detox};
    case BattleAction::Medicine: return SkillCommand{target, BattleSkill::Medicine};
    case BattleAction::Item: return UseBattleItemCommand{target, {command.item}};
    case BattleAction::Auto: return AutoBattleCommand{false, command.autoModes};
    case BattleAction::AiBattle: return AutoBattleCommand{true, command.autoModes};
    case BattleAction::Wait: return SimpleBattleCommand{SimpleBattleAction::Wait};
    case BattleAction::Status: return SimpleBattleCommand{SimpleBattleAction::Status};
    case BattleAction::Rest: return SimpleBattleCommand{SimpleBattleAction::Rest};
    case BattleAction::Cancel: return SimpleBattleCommand{SimpleBattleAction::Cancel};
    case BattleAction::AiTurn: return SimpleBattleCommand{SimpleBattleAction::AiTurn};
    case BattleAction::Special: return SimpleBattleCommand{SimpleBattleAction::Special};
    case BattleAction::None: return SimpleBattleCommand{SimpleBattleAction::None};
    }
    // evaluateBattleAction has rejected invalid tags before this conversion.
    return SimpleBattleCommand{SimpleBattleAction::None};
}
BattleAction commandAction(const TypedBattleCommand& command)
{
    return std::visit([](const auto& payload) -> BattleAction {
        using T = std::decay_t<decltype(payload)>;
        if constexpr (std::is_same_v<T, MoveCommand>) return BattleAction::Move;
        else if constexpr (std::is_same_v<T, AttackCommand>) return BattleAction::Attack;
        else if constexpr (std::is_same_v<T, UseBattleItemCommand>) return BattleAction::Item;
        else if constexpr (std::is_same_v<T, AutoBattleCommand>) return payload.fullBattle ? BattleAction::AiBattle : BattleAction::Auto;
        else if constexpr (std::is_same_v<T, SkillCommand>)
        {
            switch (payload.skill)
            {
            case BattleSkill::Poison: return BattleAction::Poison;
            case BattleSkill::Detox: return BattleAction::Detox;
            case BattleSkill::Medicine: return BattleAction::Medicine;
            }
        }
        else
        {
            switch (payload.action)
            {
            case SimpleBattleAction::Wait: return BattleAction::Wait;
            case SimpleBattleAction::Status: return BattleAction::Status;
            case SimpleBattleAction::Rest: return BattleAction::Rest;
            case SimpleBattleAction::Cancel: return BattleAction::Cancel;
            case SimpleBattleAction::AiTurn: return BattleAction::AiTurn;
            case SimpleBattleAction::Special: return BattleAction::Special;
            case SimpleBattleAction::None: return BattleAction::None;
            }
        }
        return BattleAction::None;
    }, command);
}
} // namespace

ActionResult executeBattleCommand(GameRuntime& game, int actor, const BattleCommand &c)
{
    auto info = evaluateBattleAction(game, actor, c);
    if (!info.available) return rejectAction(info.reason);
    if (c.action == BattleAction::Status || c.action == BattleAction::None)
        return {true, c.action == BattleAction::None ? ActionStatus::Canceled : ActionStatus::Completed, {}};
    const auto command = typedBattleCommand(c);
    auto &b = game.state.battleRoles[actor];
    int role = b.rnum;
    game.state.battleCursorX = b.X;
    game.state.battleCursorY = b.Y;
    BattlePosition target{c.x, c.y};
    if (const auto* move = std::get_if<MoveCommand>(&command)) target = move->destination;
    else if (const auto* attack = std::get_if<AttackCommand>(&command)) target = attack->target;
    else if (const auto* skill = std::get_if<SkillCommand>(&command)) target = skill->target;
    else if (const auto* item = std::get_if<UseBattleItemCommand>(&command)) target = item->target;
    game.state.battleAimX = target.x >= 0 ? target.x : game.state.battleCursorX;
    game.state.battleAimY = target.y >= 0 ? target.y : game.state.battleCursorY;
    switch (commandAction(command))
    {
    case BattleAction::Move:
        calCanSelect(game.state, actor, BattleSelectionMode::Movement, b.Step);
        moveBattleActor(game, actor);
        break;
    case BattleAction::Attack: {
        setAnimationPosition(game, info.area, info.range, info.radius);
        b.Acted = 1;
        const auto slot = std::get<AttackCommand>(command).slot.value;
        beginBattleAttack(game.state, actor, slot, game.state.roles[role].Magic[slot], game.state.roles[role].MagLevel[slot] / 100 + 1);
        break;
    }
    case BattleAction::Poison:
        usePoison(game, actor, true);
        break;
    case BattleAction::Detox:
        medPoison(game, actor, true);
        break;
    case BattleAction::Medicine:
        medicine(game, actor, true);
        break;
    case BattleAction::Item: {
        const auto item = std::get<UseBattleItemCommand>(command).item.value;
        game.state.currentItem = item;
        if (game.state.items[item].ItemType == static_cast<int>(BattleItemCategory::MedicineOrFood))
        {
            const auto before = game.state.roles[role];
            game.campaign.applyItem(role, item, 1);
            game.presentationEvents.emplace_back(RoleProgressEvent{RoleProgressKind::Consumed, role, game.state.roles[role], 1,
                cp950toutf8(game.state.items[item].Name, sizeof(game.state.items[item].Name)), before});
            game.campaign.changeItemQuantity(item, -1);
            b.Acted = 1;
        }
        else useHiddenWeapon(game, actor, item, true);
        break;
    }
    case BattleAction::Wait:
        wait(game.state, actor);
        break;
    case BattleAction::Rest:
        rest(game, actor);
        break;
    case BattleAction::Status:
        break;
    case BattleAction::Special:
        pushScriptFrame(game, mods::active(game).battleSpecialEvent());
        break;
    case BattleAction::AiTurn:
        b.Auto = 1;
        autoBattle(game, actor);
        if (game.state.battleControl) game.state.battleControl->restoreAutoAfterAction = true;
        else b.Auto = 0;
        b.Acted = 1;
        break;
    case BattleAction::Auto:
    case BattleAction::AiBattle: {
        const auto& autoCommand = std::get<AutoBattleCommand>(command);
        for (const auto& choice : autoCommand.modes) game.state.battleRoles[choice.actor].AutoMode = choice.mode;
        for (int i = 0; i < game.state.battleRoleCount; ++i)
            if (game.state.battleRoles[i].Team == 0 && !game.state.battleRoles[i].Dead)
                game.state.battleRoles[i].Auto = autoCommand.fullBattle ? 1 : (game.state.battleRoles[i].AutoMode > 0 ? 1 : game.state.battleRoles[i].AutoMode < 0 ? -1 : 0);
        break;
    }
    case BattleAction::Cancel:
        break; // Turn-start movement restoration belongs to the controller.
    case BattleAction::None:
        break;
    }
    return {true, c.action == BattleAction::Cancel || c.action == BattleAction::None ? ActionStatus::Canceled : ActionStatus::Completed, {}};
}

namespace
{
NavigationResult navigateScene(GameRuntime& game, int tx, int ty)
{
    const auto availability = evaluateExplorationAction(game);
    if (!availability.accepted) return {false, {}, {}, {}, availability};
    if (game.state.location != 1) return {false, {}, {}, {}, rejectAction("Scene navigation requires a scene")};
    if (tx < 0 || tx >= 64 || ty < 0 || ty >= 64) return {false, {}, {}, {}, rejectAction("Coordinates must be 0..63")};
    int previous[4096];
    std::fill(std::begin(previous), std::end(previous), -1);
    int start = game.state.sceneX * 64 + game.state.sceneY, goal = tx * 64 + ty;
    std::queue<int> q;
    q.push(start);
    previous[start] = start;
    constexpr int dx[] = {-1, 0, 0, 1}, dy[] = {0, 1, -1, 0};
    while (!q.empty() && previous[goal] < 0)
    {
        int v = q.front();
        q.pop();
        int x = v / 64, y = v % 64;
        for (int d = 0; d < 4; ++d)
        {
            int nx = x + dx[d], ny = y + dy[d];
            if (nx < 0 || nx >= 64 || ny < 0 || ny >= 64)
            {
                continue;
            }
            int n = nx * 64 + ny;
            if (previous[n] < 0 && canWalkInScene(game, x, y, nx, ny))
            {
                previous[n] = v;
                q.push(n);
            }
        }
    }
    if (previous[goal] < 0) return {false, {}, {}, {}, rejectAction("Destination unreachable through native path/height rules")};
    std::vector<int> path;
    for (int v = goal; v != start; v = previous[v])
    {
        path.push_back(v);
    }
    std::reverse(path.begin(), path.end());
    for (int v : path)
    {
        int nx = v / 64, ny = v % 64;
        int direction = nx < game.state.sceneX ? 0 : ny > game.state.sceneY ? 1 : ny < game.state.sceneY ? 2 : 3;
        auto step = executeStep(game, direction, StepMode::Path);
        if (!step.moved || step.transition || step.event) return {false, {}, {}, "native scene path", step.outcome};
    }
    return {true, {}, {}, "native scene path"};
}

NavigationResult navigateWorld(GameRuntime& game, int tx, int ty, int destinationScene = -1)
{
    const auto availability = evaluateExplorationAction(game);
    if (!availability.accepted) return {false, {}, {}, {}, availability};
    if (game.state.location != 0) return {false, {}, {}, {}, rejectAction("World navigation requires the world map")};
    if (tx < 0 || tx >= 480 || ty < 0 || ty >= 480) return {false, {}, {}, {}, rejectAction("World coordinates must be 0..479")};
    constexpr int dx[] = {-1, 0, 0, 1}, dy[] = {0, 1, -1, 0};
    std::vector<int> previous(480 * 480, -1);
    std::queue<int> q;
    int start = game.state.worldX * 480 + game.state.worldY, goal = -1, entryFace = -1;
    previous[start] = start;
    q.push(start);
    while (!q.empty())
    {
        int v = q.front();
        q.pop();
        int x = v / 480, y = v % 480;
        if (destinationScene < 0 && x == tx && y == ty)
        {
            goal = v;
            break;
        }
        if (destinationScene >= 0)
        {
            for (int d = 0; d < 4; ++d)
            {
                int ex = x + dx[d], ey = y + dy[d];
                if (ex >= 0 && ex < 480 && ey >= 0 && ey < 480 && game.derived.entrance[ex][ey] == destinationScene)
                {
                    goal = v;
                    entryFace = d;
                    break;
                }
            }
        }
        if (goal >= 0)
        {
            break;
        }
        for (int d = 0; d < 4; ++d)
        {
            int nx = x + dx[d], ny = y + dy[d];
            if (nx < 0 || nx >= 480 || ny < 0 || ny >= 480)
            {
                continue;
            }
            int n = nx * 480 + ny;
            // Plan around known unselected entrances, just as a player
            // chooses a route around them. Execution still calls the
            // native entry check after every actual keyboard step.
            int ex = nx + dx[d], ey = ny + dy[d];
            int other = ex >= 0 && ex < 480 && ey >= 0 && ey < 480 ? game.derived.entrance[ex][ey] : -1;
            if (other >= 0 && other != destinationScene && checkCanEnter(game, other))
            {
                continue;
            }
            if (previous[n] < 0 && worldTilePassable(game, nx, ny))
            {
                previous[n] = v;
                q.push(n);
            }
        }
    }
    if (goal < 0) return {false, {}, {}, {}, rejectAction("No reachable world approach")};
    std::vector<int> path;
    for (int v = goal; v != start; v = previous[v])
    {
        path.push_back(v);
    }
    std::reverse(path.begin(), path.end());
    int steps = 0;
    for (int v : path)
    {
        int x = v / 480, y = v % 480, d = x < game.state.worldX ? 0 : y > game.state.worldY ? 1 : y < game.state.worldY ? 2 : 3;
        ++steps;
        auto step = executeStep(game, d);
        if (step.transition)
        {
            return {destinationScene >= 0 && game.state.currentScene == destinationScene, game.state.currentScene, steps, "native world approach", step.outcome};
        }
        if (!step.moved) return {false, {}, steps, "native world approach", step.outcome};
    }
    ActionResult outcome;
    std::optional<int> enteredScene;
    if (entryFace >= 0)
    {
        auto step = executeStep(game, entryFace);
        outcome = step.outcome;
        if (step.transition) enteredScene = game.state.currentScene;
        ++steps;
    }
    return {destinationScene >= 0 ? game.state.location == 1 && game.state.currentScene == destinationScene : game.state.location == 0 && game.state.worldX == tx && game.state.worldY == ty,
            enteredScene,
            steps,
            "native world approach",
            outcome};
}

}

InteractionReport interactWithEvent(GameRuntime& game, int slot, int item)
{
    const auto availability = evaluateInteraction(game, item);
    if (!availability.accepted) return {false, slot, item, "approach event", availability};
    if (game.state.location != 1) return {false, slot, item, "approach event", rejectAction("Interaction requires a scene")};
    if (slot < -1 || slot >= 200) return {false, slot, item, "approach event", rejectAction("Invalid event slot")};
    if (item >= 0)
    {
        auto eligibility = evaluateItemUse(game, UseItemAction{item});
        if (!eligibility.accepted) return {false, slot, item, "approach event", eligibility};
    }
    if (slot < 0)
    {
        return executeInteraction(game, item);
    }
    // Approach the closest reachable adjacent tile, using the actual event map.
    int best = 10000, bx = -1, by = -1, ex = -1, ey = -1;
    constexpr int dx[] = {-1, 0, 0, 1}, dy[] = {0, 1, -1, 0};
    // Distances come from a single BFS; no teleporting through blocked objects.
    int dist[64][64];
    std::fill(&dist[0][0], &dist[0][0] + 4096, -1);
    std::queue<TPosition> q;
    q.push({game.state.sceneX, game.state.sceneY});
    dist[game.state.sceneX][game.state.sceneY] = 0;
    while (!q.empty())
    {
        auto p = q.front();
        q.pop();
        for (int d = 0; d < 4; ++d)
        {
            int x = p.x + dx[d], y = p.y + dy[d];
            if (x < 0 || x >= 64 || y < 0 || y >= 64)
            {
                continue;
            }
            if (dist[x][y] < 0 && canWalkInScene(game, p.x, p.y, x, y))
            {
                dist[x][y] = dist[p.x][p.y] + 1;
                q.push({x, y});
            }
        }
    }
    for (int x = 0; x < 64; ++x)
    {
        for (int y = 0; y < 64; ++y)
        {
            if (game.state.sceneTiles[game.state.currentScene][3][x][y] == slot)
            {
                for (int d = 0; d < 4; ++d)
                {
                    int ax = x + dx[d], ay = y + dy[d];
                    if (ax < 0 || ax >= 64 || ay < 0 || ay >= 64)
                    {
                        continue;
                    }
                    if (dist[ax][ay] >= 0 && dist[ax][ay] < best)
                    {
                        best = dist[ax][ay];
                        bx = ax;
                        by = ay;
                        ex = x;
                        ey = y;
                    }
                }
            }
        }
    }
    if (bx < 0) return {false, slot, item, "approach event", rejectAction("No reachable adjacent tile through native path/height rules")};
    auto approach = navigateScene(game, bx, by);
    if (!approach.reached)
    {
        return {false, slot, item, "approach event", approach.outcome};
    }
    executeFacing(game, ex < game.state.sceneX ? 0 : ey > game.state.sceneY ? 1 : ey < game.state.sceneY ? 2 : 3);
    auto result = executeInteraction(game, item);
    result.interacted_slot = slot;
    result.mode = "approach event";
    return result;
}

NavigationResult navigateGame(GameRuntime& game, int x, int y)
{
    return game.state.location == 0 ? navigateWorld(game, x, y) : navigateScene(game, x, y);
}
NavigationResult travelGame(GameRuntime& game, int scene)
{
    if (game.state.location != 0) return {false, {}, {}, {}, rejectAction("Travel starts on world map")};
    if (scene < 0 || scene >= game.state.sceneAmount) return {false, {}, {}, {}, rejectAction("Invalid scene ID")};
    if (!checkCanEnter(game, scene)) return {false, {}, {}, {}, rejectAction("Entry denied by the scene gate")};
    if (game.state.scenes[scene].MainEntranceX1 <= 0 && game.state.scenes[scene].MainEntranceX2 <= 0)
        return {false, {}, {}, {}, rejectAction("Scene has no world entrance; use its linked scene transition")};
    return navigateWorld(game, game.state.scenes[scene].MainEntranceX1, game.state.scenes[scene].MainEntranceY1, scene);
}
StepReport stepGame(GameRuntime& game, int direction, int count)
{
    StepReport result{0, count};
    if (count < 1 || count > 100)
    {
        result.outcome = rejectAction("Step count must be 1..100");
        return result;
    }
    for (int index = 0; index < count; ++index)
    {
        auto step = executeStep(game, direction);
        result.outcome = step.outcome;
        result.moved += step.moved;
        if (!step.moved || step.event || step.transition) break;
    }
    return result;
}
DismissResult dismissPartyMember(GameRuntime& game, int role)
{
    DismissResult result{role};
    result.outcome = evaluateExplorationAction(game);
    if (!result.outcome.accepted) return result;
    if ((game.state.location != 0 && game.state.location != 1) || role <= 0 || role >= game.state.roleCount || !game.campaign.isPartyMember(role))
    {
        result.outcome = rejectAction("Choose a non-protagonist party member outside battle");
        return result;
    }
    auto leave = std::find(std::begin(game.content.leaveList), std::end(game.content.leaveList), role);
    if (leave == std::end(game.content.leaveList)) result.outcome = rejectAction("Role has no native leave event");
    else
    {
        pushScriptFrame(game, game.content.beginLeaveEvent + static_cast<int>(leave - std::begin(game.content.leaveList)) * 2);
        game.state.scriptContinuation.frames.back().returnEvent = -1;
        game.state.scriptContinuation.frames.back().checkSceneTransition = true;
    }
    return result;
}
DebugResult executeDebugCommand(GameRuntime& game, const DebugCommand &command)
{
    const auto availability = evaluateExplorationAction(game);
    if (!availability.accepted) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", availability};
    int scene = command.scene == -1 ? game.state.currentScene : command.scene;
    if (!(scene >= 0 && scene < game.state.sceneAmount)) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", rejectAction("Invalid scene")};
    int x = command.x == -1 ? game.state.scenes[scene].EntranceX : command.x;
    int y = command.y == -1 ? game.state.scenes[scene].EntranceY : command.y;
    if (!(x >= 0 && x < 64 && y >= 0 && y < 64)) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", rejectAction("Invalid coordinates")};
    if (!(command.role >= 0 && command.role < game.state.roleCount)) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", rejectAction("Invalid role")};
    if (!(command.field >= -1 && command.field < static_cast<int>(std::size(game.state.roles[0].Data)) && command.value >= -32768 &&
                command.value <= 32767)) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", rejectAction("Invalid role field/value")};
    if (!(command.script >= -1 && command.script < static_cast<int>(game.content.scriptOffsets.size()))) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", rejectAction("Invalid script")};
    game.state.currentScene = scene;
    game.state.location = 1;
    game.state.sceneX = x;
    game.state.sceneY = y;
    game.state.cameraX = x;
    game.state.cameraY = y;
    game.state.sceneJumpGuardX = game.state.sceneJumpGuardY = -1;
    if (command.field >= 0) LegacyCampaignAccess(game.campaign).role(command.role).Data[command.field] = command.value;
    if (command.script >= 0) pushScriptFrame(game, command.script);
    return {};
}
bool validAimTarget(const GameView& game, int x, int y, int range)
{
    return x >= 0 && x < 64 && y >= 0 && y < 64 && std::abs(x - game.state.battleCursorX) + std::abs(y - game.state.battleCursorY) <= range && game.state.battleField[3][x][y] >= 0;
}

int gameRandom(GameLiveState& state)
{
    state.gameRandomState = state.gameRandomState * 1664525u + 1013904223u;
    return static_cast<int>(state.gameRandomState >> 1);
}

void seedGameRandom(GameLiveState& state, uint32_t seed) { state.gameRandomState = seed; }

} // namespace kysppc
