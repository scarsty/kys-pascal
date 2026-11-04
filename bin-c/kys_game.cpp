#include "kys_queries.h"
#include "kys_content_io.h"
#include "kys_runtime.h"
#include "kys_game.h"
#include "kys_battle.h"
#include "kys_battle_control.h"
#include "kys_script.h"
#include "kys_main.h"
#include "kys_engine.h"
#include "kys_event.h"
#include "kys_rules.h"
#include "kys_frontend.h"
#include "mods/mod.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <stdexcept>
#include <queue>

int OwnedItemQuantity(const GameRuntime& game, int item)
{
    for (const auto& entry : game.state.RItemList)
        if (entry.Number == item) return entry.Amount;
    return 0;
}

std::vector<BattleTile> ReachableBattleTiles(const GameRuntime& game, int actor)
{
    if (actor < 0 || actor >= game.state.BRoleAmount || game.state.Brole[actor].Dead) return {};
    const auto selection = BuildBattleSelection(game.state, actor, 0, game.state.Brole[actor].Step);
    std::vector<BattleTile> out;
    for (int x = 0; x < 64; ++x)
        for (int y = 0; y < 64; ++y)
            if (selection.distance[x][y] > 0 && game.state.BField[2][x][y] < 0) out.push_back({x, y, selection.distance[x][y]});
    return out;
}

BattleActionInfo EvaluateBattleAction(const GameRuntime& game, int actor, const BattleCommand &c, bool validateTarget)
{
    BattleActionInfo info;
    auto reject = [&](const char *reason) {
        info.available = false;
        info.reason = reason;
        return info;
    };
    if (c.action < BattleAction::Move || c.action > BattleAction::None) return reject("Unknown battle action");
    if (actor < 0 || actor >= game.state.BRoleAmount || game.state.Brole[actor].Dead) return reject("Choose a living battle actor");
    if (c.x < -1 || c.x >= 64 || c.y < -1 || c.y >= 64) return reject("Battle coordinates must be 0..63");
    if (c.action != BattleAction::Auto && !c.autoModes.empty()) return reject("Auto modes require an auto command");
    std::vector<int> modeActors;
    for (const auto& choice : c.autoModes)
    {
        if (choice.actor < 0 || choice.actor >= game.state.BRoleAmount || game.state.Brole[choice.actor].Dead ||
            game.state.Brole[choice.actor].Team != 0 || choice.mode < 0 || choice.mode > 3 ||
            std::find(modeActors.begin(), modeActors.end(), choice.actor) != modeActors.end())
            return reject("Choose one valid auto mode per living party actor");
        modeActors.push_back(choice.actor);
    }
    const auto &b = game.state.Brole[actor];
    const auto &r = game.state.Rrole[b.rnum];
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
        if (slot < 0 || slot >= 10 || r.Magic[slot] <= 0 || r.Magic[slot] >= game.state.MagicCount) return reject("Magic slot is unavailable");
        int level = std::clamp<int>(r.MagLevel[slot] / 100, 0, 9);
        const auto &m = game.state.Rmagic[r.Magic[slot]];
        info.range = m.MoveDistance[level];
        info.area = m.AttAreaType;
        info.radius = m.AttDistance[level];
        info.mpCost = BattleRules(game).inspectMagic(&r, m, level + 1).mpCost;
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
        if (c.item < 0 || c.item >= game.state.ItemCount) return reject("Invalid item");
        bool owned = OwnedItemQuantity(game, c.item) > 0;
        if (!owned) return reject("Item is not owned");
        int type = game.state.Ritem[c.item].ItemType;
        if (type != 3 && type != 4) return reject("Battle items must be medicine/food or hidden weapons");
        if (type == 4)
        {
            info.range = r.HidWeapon / 15 + 1;
            // The native scripted-item hook runs before target selection.
            info.needsTarget = game.state.Ritem[c.item].Unknown7 <= 0;
        }
        break;
    }
    case BattleAction::Wait:
        if (game.state.SEMIREAL) return reject("Waiting is unavailable in the progress scheduler");
        break;
    case BattleAction::Special:
        if (mods::Active(game).battleSpecialEvent() < 0) return reject("This mod has no special battle event");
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
        auto tiles = ReachableBattleTiles(game, actor);
        if (std::none_of(tiles.begin(), tiles.end(), [&](const auto &t) { return t.x == c.x && t.y == c.y; }))
            return reject("Unreachable/occupied battle destination");
    }
    else if (c.action == BattleAction::Attack)
    {
        if (info.area == 1 ? distance != 1 : distance > info.range) return reject("Target outside native magic range");
    }
    else
    {
        int target = game.state.BField[2][c.x][c.y];
        if (target < 0 || game.state.Brole[target].Dead) return reject("Target must be a living actor");
        bool friendly = c.action == BattleAction::Medicine || c.action == BattleAction::Detox;
        if ((game.state.Brole[target].Team == b.Team) != friendly) return reject("Target on wrong team");
        if (distance > info.range) return reject("Target outside native skill range");
    }
    return info;
}

ActionResult ExecuteBattleCommand(GameRuntime& game, int actor, const BattleCommand &c)
{
    auto info = EvaluateBattleAction(game, actor, c);
    if (!info.available) return RejectAction(info.reason);
    if (c.action == BattleAction::Status || c.action == BattleAction::None)
        return {true, c.action == BattleAction::None ? ActionStatus::Canceled : ActionStatus::Completed, {}};
    auto &b = game.state.Brole[actor];
    int role = b.rnum;
    game.state.Bx = b.X;
    game.state.By = b.Y;
    game.state.Ax = c.x >= 0 ? c.x : game.state.Bx;
    game.state.Ay = c.y >= 0 ? c.y : game.state.By;
    switch (c.action)
    {
    case BattleAction::Move:
        CalCanSelect(game, actor, 0, b.Step);
        MoveBattleActor(game, actor);
        break;
    case BattleAction::Attack:
        SetAnimationPosition(game, info.area, info.range, info.radius);
        b.Acted = 1;
        BeginBattleAttack(game, actor, c.magicSlot, game.state.Rrole[role].Magic[c.magicSlot], game.state.Rrole[role].MagLevel[c.magicSlot] / 100 + 1);
        break;
    case BattleAction::Poison:
        UsePoison(game, actor, true);
        break;
    case BattleAction::Detox:
        MedPoison(game, actor, true);
        break;
    case BattleAction::Medicine:
        Medicine(game, actor, true);
        break;
    case BattleAction::Item:
        game.state.CurItem = c.item;
        if (game.state.Ritem[c.item].ItemType == 3)
        {
            const auto before = game.state.Rrole[role];
            EatOneItem(game, role, c.item, 1, 0);
            game.presentationEvents.emplace_back(RoleProgressEvent{RoleProgressKind::Consumed, role, game.state.Rrole[role], 1,
                cp950toutf8(game.state.Ritem[c.item].Name, sizeof(game.state.Ritem[c.item].Name)), before});
            instruct_32(game, c.item, -1);
            b.Acted = 1;
        }
        else UseHiddenWeapon(game, actor, c.item, true);
        break;
    case BattleAction::Wait:
        Wait(game, actor);
        break;
    case BattleAction::Rest:
        Rest(game, actor);
        break;
    case BattleAction::Status:
        break;
    case BattleAction::Special:
        PushScriptFrame(game, mods::Active(game).battleSpecialEvent());
        break;
    case BattleAction::AiTurn:
        b.Auto = 1;
        AutoBattle(game, actor);
        if (game.state.battleControl) game.state.battleControl->restoreAutoAfterAction = true;
        else b.Auto = 0;
        b.Acted = 1;
        break;
    case BattleAction::Auto:
    case BattleAction::AiBattle:
        for (const auto& choice : c.autoModes) game.state.Brole[choice.actor].AutoMode = choice.mode;
        for (int i = 0; i < game.state.BRoleAmount; ++i)
            if (game.state.Brole[i].Team == 0 && !game.state.Brole[i].Dead)
                game.state.Brole[i].Auto = c.action == BattleAction::AiBattle ? 1 : (game.state.Brole[i].AutoMode > 0 ? 1 : game.state.Brole[i].AutoMode < 0 ? -1 : 0);
        break;
    case BattleAction::Cancel:
        break; // Turn-start movement restoration belongs to the controller.
    case BattleAction::None:
        break;
    }
    return {true, c.action == BattleAction::Cancel || c.action == BattleAction::None ? ActionStatus::Canceled : ActionStatus::Completed, {}};
}

namespace
{
NavigationResult NavigateScene(GameRuntime& game, int tx, int ty)
{
    if (game.state.Where != 1) return {false, {}, {}, {}, RejectAction("Scene navigation requires a scene")};
    if (tx < 0 || tx >= 64 || ty < 0 || ty >= 64) return {false, {}, {}, {}, RejectAction("Coordinates must be 0..63")};
    int previous[4096];
    std::fill(std::begin(previous), std::end(previous), -1);
    int start = game.state.Sx * 64 + game.state.Sy, goal = tx * 64 + ty;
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
            if (previous[n] < 0 && CanWalkInScene(game, x, y, nx, ny))
            {
                previous[n] = v;
                q.push(n);
            }
        }
    }
    if (previous[goal] < 0) return {false, {}, {}, {}, RejectAction("Destination unreachable through native path/height rules")};
    std::vector<int> path;
    for (int v = goal; v != start; v = previous[v])
    {
        path.push_back(v);
    }
    std::reverse(path.begin(), path.end());
    for (int v : path)
    {
        int nx = v / 64, ny = v % 64;
        int direction = nx < game.state.Sx ? 0 : ny > game.state.Sy ? 1 : ny < game.state.Sy ? 2 : 3;
        auto step = ExecuteStep(game, direction, StepMode::Path);
        if (!step.moved || step.transition || step.event) return {false, {}, {}, "native scene path", step.outcome};
    }
    return {true, {}, {}, "native scene path"};
}

NavigationResult NavigateWorld(GameRuntime& game, int tx, int ty, int destinationScene = -1)
{
    if (game.state.Where != 0) return {false, {}, {}, {}, RejectAction("World navigation requires the world map")};
    if (tx < 0 || tx >= 480 || ty < 0 || ty >= 480) return {false, {}, {}, {}, RejectAction("World coordinates must be 0..479")};
    constexpr int dx[] = {-1, 0, 0, 1}, dy[] = {0, 1, -1, 0};
    std::vector<int> previous(480 * 480, -1);
    std::queue<int> q;
    int start = game.state.Mx * 480 + game.state.My, goal = -1, entryFace = -1;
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
                if (ex >= 0 && ex < 480 && ey >= 0 && ey < 480 && game.content.Entrance[ex][ey] == destinationScene)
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
            int other = ex >= 0 && ex < 480 && ey >= 0 && ey < 480 ? game.content.Entrance[ex][ey] : -1;
            if (other >= 0 && other != destinationScene && CheckCanEnter(game, other))
            {
                continue;
            }
            if (previous[n] < 0 && WorldTilePassable(game, nx, ny))
            {
                previous[n] = v;
                q.push(n);
            }
        }
    }
    if (goal < 0) return {false, {}, {}, {}, RejectAction("No reachable world approach")};
    std::vector<int> path;
    for (int v = goal; v != start; v = previous[v])
    {
        path.push_back(v);
    }
    std::reverse(path.begin(), path.end());
    int steps = 0;
    for (int v : path)
    {
        int x = v / 480, y = v % 480, d = x < game.state.Mx ? 0 : y > game.state.My ? 1 : y < game.state.My ? 2 : 3;
        ++steps;
        auto step = ExecuteStep(game, d);
        if (step.transition)
        {
            return {destinationScene >= 0 && game.state.CurScene == destinationScene, game.state.CurScene, steps, "native world approach", step.outcome};
        }
        if (!step.moved) return {false, {}, steps, "native world approach", step.outcome};
    }
    ActionResult outcome;
    std::optional<int> enteredScene;
    if (entryFace >= 0)
    {
        auto step = ExecuteStep(game, entryFace);
        outcome = step.outcome;
        if (step.transition) enteredScene = game.state.CurScene;
        ++steps;
    }
    return {destinationScene >= 0 ? game.state.Where == 1 && game.state.CurScene == destinationScene : game.state.Where == 0 && game.state.Mx == tx && game.state.My == ty,
            enteredScene,
            steps,
            "native world approach",
            outcome};
}

}

InteractionReport InteractWithEvent(GameRuntime& game, int slot, int item)
{
    if (game.state.Where != 1) return {false, slot, item, "approach event", RejectAction("Interaction requires a scene")};
    if (slot < -1 || slot >= 200) return {false, slot, item, "approach event", RejectAction("Invalid event slot")};
    if (item >= 0)
    {
        auto eligibility = EvaluateItemUse(game, item);
        if (!eligibility.accepted) return {false, slot, item, "approach event", eligibility};
    }
    if (slot < 0)
    {
        return ExecuteInteraction(game, item);
    }
    // Approach the closest reachable adjacent tile, using the actual event map.
    int best = 10000, bx = -1, by = -1, ex = -1, ey = -1;
    constexpr int dx[] = {-1, 0, 0, 1}, dy[] = {0, 1, -1, 0};
    // Distances come from a single BFS; no teleporting through blocked objects.
    int dist[64][64];
    std::fill(&dist[0][0], &dist[0][0] + 4096, -1);
    std::queue<TPosition> q;
    q.push({game.state.Sx, game.state.Sy});
    dist[game.state.Sx][game.state.Sy] = 0;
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
            if (dist[x][y] < 0 && CanWalkInScene(game, p.x, p.y, x, y))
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
            if (game.state.SData[game.state.CurScene][3][x][y] == slot)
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
    if (bx < 0) return {false, slot, item, "approach event", RejectAction("No reachable adjacent tile through native path/height rules")};
    auto approach = NavigateScene(game, bx, by);
    if (!approach.reached)
    {
        return {false, slot, item, "approach event", approach.outcome};
    }
    ExecuteFacing(game, ex < game.state.Sx ? 0 : ey > game.state.Sy ? 1 : ey < game.state.Sy ? 2 : 3);
    auto result = ExecuteInteraction(game, item);
    result.interacted_slot = slot;
    result.mode = "approach event";
    return result;
}

void InitializeGameFiles(GameRuntime& game, const std::filesystem::path& mod)
{
    game.content.AppPath = std::filesystem::absolute(mod).generic_string() + "/";
    game.content.AppPathCommon = game.content.AppPath;
    ReadGameplayContent(game);
}
StartResult CreateGame(GameRuntime& game, uint32_t seed)
{
    SeedGameRandom(game, seed);
    if (!StartNewGame(game)) return {false, game.content.MODVersion, {true, ActionStatus::Canceled, "Character creation canceled"}};
    return {true, game.content.MODVersion};
}
NavigationResult NavigateGame(GameRuntime& game, int x, int y)
{
    return game.state.Where == 0 ? NavigateWorld(game, x, y) : NavigateScene(game, x, y);
}
NavigationResult TravelGame(GameRuntime& game, int scene)
{
    if (game.state.Where != 0) return {false, {}, {}, {}, RejectAction("Travel starts on world map")};
    if (scene < 0 || scene >= game.state.SceneAmount) return {false, {}, {}, {}, RejectAction("Invalid scene ID")};
    if (!CheckCanEnter(game, scene)) return {false, {}, {}, {}, RejectAction("Entry denied by the scene gate")};
    if (game.state.Rscene[scene].MainEntranceX1 <= 0 && game.state.Rscene[scene].MainEntranceX2 <= 0)
        return {false, {}, {}, {}, RejectAction("Scene has no world entrance; use its linked scene transition")};
    return NavigateWorld(game, game.state.Rscene[scene].MainEntranceX1, game.state.Rscene[scene].MainEntranceY1, scene);
}
StepReport StepGame(GameRuntime& game, int direction, int count)
{
    StepReport result{0, count};
    if (count < 1 || count > 100)
    {
        result.outcome = RejectAction("Step count must be 1..100");
        return result;
    }
    for (int index = 0; index < count; ++index)
    {
        auto step = ExecuteStep(game, direction);
        result.outcome = step.outcome;
        result.moved += step.moved;
        if (!step.moved || step.event || step.transition) break;
    }
    return result;
}
FacingResult FaceGame(GameRuntime& game, int direction)
{
    return {direction, ExecuteFacing(game, direction)};
}
ActionResult EvaluateItemUse(const GameRuntime& game, int item)
{
    if (game.state.Where != 0 && game.state.Where != 1) return RejectAction("Item use requires world/scene");
    if (item < 0 || item >= game.state.ItemCount || OwnedItemQuantity(game, item) <= 0) return RejectAction("Item is not owned");
    return {};
}
ItemResult UseGameItem(GameRuntime& game, int item)
{
    return {item, UseItem(game, item)};
}
PartyActionResult UsePartySkill(GameRuntime& game, PartySkill skill)
{
    PartyActionResult result{skill == PartySkill::Medicine ? "medicine" : "detox"};
    if (game.state.Where != 0 && game.state.Where != 1) result.outcome = RejectAction("Party skills require world/scene");
    else result.outcome = skill == PartySkill::Medicine ? MenuMedcine(game) : MenuMedPoison(game);
    return result;
}
DismissResult DismissPartyMember(GameRuntime& game, int role)
{
    DismissResult result{role};
    if ((game.state.Where != 0 && game.state.Where != 1) || role <= 0 || role >= game.state.RoleCount || instruct_16(game, role, 1, 0) != 1)
    {
        result.outcome = RejectAction("Choose a non-protagonist party member outside battle");
        return result;
    }
    auto leave = std::find(std::begin(game.content.LeaveList), std::end(game.content.LeaveList), role);
    if (leave == std::end(game.content.LeaveList)) result.outcome = RejectAction("Role has no native leave event");
    else CallEvent(game, game.content.BEGIN_LEAVE_EVENT + static_cast<int>(leave - std::begin(game.content.LeaveList)) * 2);
    return result;
}
DebugResult ExecuteDebugCommand(GameRuntime& game, const DebugCommand &command)
{
    int scene = command.scene == -1 ? game.state.CurScene : command.scene;
    if (!(scene >= 0 && scene < game.state.SceneAmount)) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", RejectAction("Invalid scene")};
    int x = command.x == -1 ? game.state.Rscene[scene].EntranceX : command.x;
    int y = command.y == -1 ? game.state.Rscene[scene].EntranceY : command.y;
    if (!(x >= 0 && x < 64 && y >= 0 && y < 64)) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", RejectAction("Invalid coordinates")};
    if (!(command.role >= 0 && command.role < game.state.RoleCount)) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", RejectAction("Invalid role")};
    if (!(command.field >= -1 && command.field < static_cast<int>(std::size(game.state.Rrole[0].Data)) && command.value >= -32768 &&
                command.value <= 32767)) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", RejectAction("Invalid role field/value")};
    if (!(command.script >= -1 && command.script < static_cast<int>(game.content.KIdx.size()))) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", RejectAction("Invalid script")};
    game.state.CurScene = scene;
    game.state.Where = 1;
    game.state.Sx = x;
    game.state.Sy = y;
    game.state.Cx = x;
    game.state.Cy = y;
    game.state.SceneJumpGuardX = game.state.SceneJumpGuardY = -1;
    if (command.field >= 0) game.state.Rrole[command.role].Data[command.field] = command.value;
    if (command.script >= 0) CallEvent(game, command.script);
    return {};
}
bool ValidAimTarget(const GameRuntime& game, int x, int y, int range)
{
    return x >= 0 && x < 64 && y >= 0 && y < 64 && std::abs(x - game.state.Bx) + std::abs(y - game.state.By) <= range && game.state.BField[3][x][y] >= 0;
}
