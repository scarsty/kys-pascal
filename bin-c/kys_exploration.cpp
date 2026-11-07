#include "kys_presentation.h"
#include "kys_exploration.h"
#include "kys_campaign.h"
#include "kys_content.h"
#include "kys_snapshot_fields.h"
#include "kys_game.h"
#include "kys_character.h"
#include "kys_queries.h"
#include "kys_script.h"
#include "kys_event.h"
#include <queue>
#include <algorithm>
#include <stdexcept>

namespace kysppc
{

bool Exploration::beginEvent(ExplorationExecution& game, int event, int column, bool allowZero)
{
    if (event < 0 || event >= 200) return false;
    const int script = game.state.sceneEvents[data_->currentScene][event][column];
    if (script < 0 || (!allowZero && script == 0)) return false;
    game.transfer.script = ScriptInvocation{script, -1, true};

    game.transfer.event = event;
    data_->cameraX = data_->sceneX; data_->cameraY = data_->sceneY;
    return true;
}

ActionResult evaluateExplorationAction(const GameView& game)
{
    const auto& state = game.state;
    if (game.state.location != 0 && game.state.location != 1) return rejectAction("Action requires a world or scene");
    if (game.state.currentEvent >= 0 || hasAutomaticWork(state) || needsGameInput(state))
        return rejectAction("Finish the active event or game operation first");
    if (game.state.location == 1 && (game.state.currentScene < 0 || game.state.currentScene >= game.state.sceneAmount))
        return rejectAction("Invalid current scene");
    return {};
}
ActionResult evaluateFacing(const GameView& game, int direction)
{
    if (direction < 0 || direction > 3) return rejectAction("Direction must be 0..3");
    return evaluateExplorationAction(game);
}
ActionResult evaluateStep(const GameView& game, int direction, StepMode mode)
{
    if (mode != StepMode::Keyboard && mode != StepMode::Path) return rejectAction("Unknown step mode");
    return evaluateFacing(game, direction);
}
ActionResult evaluateInteraction(const GameView& game, int item)
{
    const auto evaluation = evaluateExplorationAction(game);
    if (!evaluation.accepted) return evaluation;
    if (game.state.location != 1) return rejectAction("Interaction requires a scene");
    if (game.state.sceneFacing < 0 || game.state.sceneFacing > 3) return rejectAction("Invalid facing");
    return item >= 0 ? evaluateItemUse(game, UseItemAction{item}) : ActionResult{};
}

void Exploration::rebuildEntrances()
{
    for (int i = 0; i < 480; i++)
    {
        for (int j = 0; j < 480; j++)
        {
            data_->entrance[i][j] = -1;
        }
    }

    for (int i = 0; i < campaign_.view().sceneAmount; i++)
    {
        if (campaign_.view().scenes[i].MainEntranceX1 >= 0 && campaign_.view().scenes[i].MainEntranceX1 < 480 && campaign_.view().scenes[i].MainEntranceY1 >= 0 && campaign_.view().scenes[i].MainEntranceY1 < 480)
        {
            data_->entrance[campaign_.view().scenes[i].MainEntranceX1][campaign_.view().scenes[i].MainEntranceY1] = i;
        }
        if (campaign_.view().scenes[i].MainEntranceX2 >= 0 && campaign_.view().scenes[i].MainEntranceX2 < 480 && campaign_.view().scenes[i].MainEntranceY2 >= 0 && campaign_.view().scenes[i].MainEntranceY2 < 480)
        {
            data_->entrance[campaign_.view().scenes[i].MainEntranceX2][campaign_.view().scenes[i].MainEntranceY2] = i;
        }
    }

}

bool Exploration::checkEntrance(ExplorationExecution& game)
{
    int x = data_->worldX, y = data_->worldY;
    switch (data_->worldFacing)
    {
    case 0: x = x - 1; break;
    case 1: y = y + 1; break;
    case 2: y = y - 1; break;
    case 3: x = x + 1; break;
    }
    if (x < 0 || x >= 480 || y < 0 || y >= 480)
    {
        return false;
    }
    if (data_->entrance[x][y] >= 0 && data_->entrance[x][y] < game.state.sceneAmount)
    {
        int snum = data_->entrance[x][y];
        if (!checkCanEnter(game, snum))
        {
            return false;
        }
        game.presentationEvents.emplace_back(ScreenFadeEvent{true});
        data_->currentScene = data_->entrance[x][y];
        data_->sceneFacing = data_->worldFacing;
        data_->worldFacing = 3 - data_->worldFacing;
        data_->sceneStep = 0;
        data_->sceneX = game.state.scenes[data_->currentScene].EntranceX;
        data_->sceneY = game.state.scenes[data_->currentScene].EntranceY;
        data_->sceneJumpGuardX = data_->sceneJumpGuardY = -1;
        beginEntry(game);
        return true;
    }
    return false;
}

bool Exploration::resolveTransition(ExplorationExecution& game)
{
    if (game.state.location != 1) return false;
    const auto& scene = game.state.scenes[data_->currentScene];
    for (int i = 0; i < 3; ++i)
    {
        if (data_->sceneX == scene.ExitX[i] && data_->sceneY == scene.ExitY[i])
        {
            game.presentationEvents.emplace_back(ScreenFadeEvent{true});
            game.transfer.location = 0;
            if (scene.ExitMusic > 0) game.presentationEvents.emplace_back(MusicEvent{scene.ExitMusic});
            return true;
        }
    }
    if (data_->sceneX != data_->sceneJumpGuardX || data_->sceneY != data_->sceneJumpGuardY)
        data_->sceneJumpGuardX = data_->sceneJumpGuardY = -1;
    if (data_->sceneJumpGuardX >= 0 || data_->sceneX != scene.JumpX1 || data_->sceneY != scene.JumpY1 || scene.JumpScene < 0)
        return false;
    if (scene.JumpScene >= game.state.sceneAmount) throw std::runtime_error("Invalid jump scene");
    game.presentationEvents.emplace_back(ScreenFadeEvent{true});
    bool worldEntrance = scene.MainEntranceX1 != 0;
    data_->currentScene = scene.JumpScene;
    const auto& to = game.state.scenes[data_->currentScene];
    data_->sceneX = worldEntrance ? to.EntranceX : to.JumpX2;
    data_->sceneY = worldEntrance ? to.EntranceY : to.JumpY2;
    data_->sceneJumpGuardX = data_->sceneX;
    data_->sceneJumpGuardY = data_->sceneY;
    beginEntry(game);
    return true;
}

ActionResult Exploration::face(ExplorationExecution& game, int direction)
{
    const auto evaluation = evaluateFacing(game, direction);
    if (!evaluation.accepted) return evaluation;
    if (game.state.location == 0) data_->worldFacing = direction;
    else data_->sceneFacing = direction;
    return {};
}

bool worldTilePassable(const GameView& game, int x, int y)
{
    return evaluateWorldStep(game, x, y).passable;
}

StepResult Exploration::step(ExplorationExecution& game, int direction, StepMode mode)
{
    const auto validation = evaluateStep(game, direction, mode);
    if (!validation.accepted) return {false, false, false, validation};
    auto facing = face(game, direction);
    if (!facing.accepted) return {false, false, false, facing};
    constexpr int dx[] = { -1, 0, 0, 1 }, dy[] = { 0, 1, -1, 0 };
    StepResult result;
    if (game.state.location == 0)
    {
        int x = data_->worldX + dx[direction], y = data_->worldY + dy[direction];
        const auto tile = evaluateWorldStep(game, x, y);
        data_->inShip = tile.inShip;
        result.moved = tile.passable;
        if (result.moved) { data_->worldX = x; data_->worldY = y; }
        result.transition = checkEntrance(game);
        if (result.transition) result.outcome.status = ActionStatus::Interrupted;
        else if (!result.moved) result.outcome.status = ActionStatus::Blocked;
        return result;
    }
    if (++data_->sceneStep >= 7) data_->sceneStep = 1;
    int x = data_->sceneX + dx[direction], y = data_->sceneY + dy[direction];
    result.moved = mode == StepMode::Path ? canWalkInScene(game, data_->sceneX, data_->sceneY, x, y) : canWalkInScene(game, x, y);
    if (result.moved) { data_->sceneX = x; data_->sceneY = y; }
    data_->cameraX = data_->sceneX;
    data_->cameraY = data_->sceneY;
    if (game.state.currentEvent < 0) data_->sceneRolePic = game.content.beginWalkPic + data_->sceneFacing * 7 + data_->sceneStep;
    int event = game.state.sceneTiles[data_->currentScene][3][data_->sceneX][data_->sceneY];
    result.event = beginEvent(game, event, 4, false);
    if (!result.event) result.transition = resolveTransition(game);
    if (result.event || result.transition) result.outcome.status = ActionStatus::Interrupted;
    else if (!result.moved) result.outcome.status = ActionStatus::Blocked;
    return result;
}

InteractionReport Exploration::interact(ExplorationExecution& game, int item)
{
    InteractionReport result;
    result.item = item;
    result.outcome = evaluateInteraction(game, item);
    if (!result.outcome.accepted) return result;
    if (game.state.currentEvent < 0) data_->sceneRolePic = game.content.beginWalkPic + data_->sceneFacing * 7 + data_->sceneStep;
    if (item >= 0)
    {
        game.transfer.item = UseItemAction{item};
    }
    else
    {
        constexpr int dx[]{-1, 0, 0, 1}, dy[]{0, 1, -1, 0};
        const int x = data_->sceneX + dx[data_->sceneFacing], y = data_->sceneY + dy[data_->sceneFacing];
        if (x >= 0 && x < 64 && y >= 0 && y < 64)
            result.interacted = beginEvent(game, game.state.sceneTiles[data_->currentScene][3][x][y], 2, true);
    }
    return result;
}

ActionResult evaluateTeleport(const GameView& game, const TeleportAction& action)
{
    auto validation = evaluateExplorationAction(game);
    if (!validation.accepted) return validation;
    if (game.state.location != 0) return rejectAction("Teleport starts on the world map");
    if (action.scene < -1 || action.scene >= game.state.sceneAmount) return rejectAction("Invalid teleport scene");
    if (action.scene >= 0)
    {
        const auto& scene = game.state.scenes[action.scene];
        if (!checkCanEnter(game, action.scene)) return rejectAction("Entry denied by the scene gate");
        if (scene.EntranceX < 0 || scene.EntranceX >= 64 || scene.EntranceY < 0 || scene.EntranceY >= 64)
            return rejectAction("Invalid scene entrance");
        if (scene.MainEntranceX1 <= 0 || scene.MainEntranceX1 >= 480 || scene.MainEntranceY1 <= 0 || scene.MainEntranceY1 >= 480)
            return rejectAction("Scene has no world entrance");
    }
    else if (action.x < 0 || action.x >= 480 || action.y < 0 || action.y >= 480)
        return rejectAction("Teleport coordinates must be 0..479");
    return {};
}
ActionResult Exploration::teleport(ExplorationExecution& game, const TeleportAction& action)
{
    const auto validation = evaluateTeleport(game, action);
    if (!validation.accepted) return validation;
    if (action.scene < 0)
    {
        data_->worldX = action.x; data_->worldY = action.y;
        return {};
    }
    const auto& scene = game.state.scenes[action.scene];
    data_->worldX = scene.MainEntranceX1; data_->worldY = scene.MainEntranceY1;
    data_->currentScene = action.scene;
    data_->sceneStep = 0;
    data_->sceneX = scene.EntranceX; data_->sceneY = scene.EntranceY;
    data_->sceneJumpGuardX = data_->sceneJumpGuardY = -1;
    game.presentationEvents.emplace_back(ScreenFadeEvent{true});
    beginEntry(game);
    return {};
}

void Exploration::beginEntry(ExplorationExecution& game, bool opening)
{
    game.transfer.location = 1;
    game.transfer.event = -1;
    data_->cameraX = data_->sceneX; data_->cameraY = data_->sceneY;
    // These animation record words are script-visible and belong to simulation.
    campaign_.initializeSceneAnimation(data_->currentScene);
    data_->sceneEntry = SceneEntryContinuation{};
    game.presentationEvents.emplace_back(SceneRefreshEvent{});
    if (opening)
    {
        data_->sceneX = game.content.beginSx; data_->sceneY = game.content.beginSy;
        data_->cameraX = data_->sceneX; data_->cameraY = data_->sceneY; data_->sceneRolePic = 3445;
        game.transfer.event = game.content.beginEvent;
        game.transfer.script = ScriptInvocation{game.content.beginEvent};
    }
}
bool Exploration::advanceEntry(ExplorationExecution& game, bool scriptsActive)
{
    if (!data_->sceneEntry || scriptsActive) return false;
    if (data_->sceneEntry->stage == SceneEntryStage::Opening)
    {
        game.transfer.event = -1;
        data_->sceneStep = 0;
        data_->sceneRolePic = game.content.beginWalkPic + data_->sceneFacing * 7;
        game.presentationEvents.emplace_back(SceneEnteredEvent{data_->currentScene});
        data_->sceneEntry->stage = SceneEntryStage::StandingEvent;
    }
    else if (data_->sceneEntry->stage == SceneEntryStage::StandingEvent)
    {
        data_->sceneEntry->stage = SceneEntryStage::Complete;
        int event = game.state.sceneTiles[data_->currentScene][3][data_->sceneX][data_->sceneY];
        if (event >= 0 && game.state.sceneEvents[data_->currentScene][event][4] > 0)
        {
            game.transfer.event = event;
            data_->cameraX = data_->sceneX; data_->cameraY = data_->sceneY;
            game.transfer.script = ScriptInvocation{game.state.sceneEvents[data_->currentScene][event][4]};
        }
    }
    else { game.transfer.event = -1; data_->sceneEntry.reset(); resolveTransition(game); }
    return true;
}


NavigationResult Exploration::navigateScene(ExplorationExecution& game, int tx, int ty)
{
    const auto availability = evaluateExplorationAction(game);
    if (!availability.accepted) return {false, {}, {}, {}, availability};
    if (game.state.location != 1) return {false, {}, {}, {}, rejectAction("Scene navigation requires a scene")};
    if (tx < 0 || tx >= 64 || ty < 0 || ty >= 64) return {false, {}, {}, {}, rejectAction("Coordinates must be 0..63")};
    int previous[4096];
    std::fill(std::begin(previous), std::end(previous), -1);
    int start = data_->sceneX * 64 + data_->sceneY, goal = tx * 64 + ty;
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
        int direction = nx < data_->sceneX ? 0 : ny > data_->sceneY ? 1 : ny < data_->sceneY ? 2 : 3;
        auto step = this->step(game, direction, StepMode::Path);
        if (!step.moved || step.transition || step.event) return {false, {}, {}, "native scene path", step.outcome};
    }
    return {true, {}, {}, "native scene path"};
}

NavigationResult Exploration::navigateWorld(ExplorationExecution& game, int tx, int ty, int destinationScene)
{
    const auto availability = evaluateExplorationAction(game);
    if (!availability.accepted) return {false, {}, {}, {}, availability};
    if (game.state.location != 0) return {false, {}, {}, {}, rejectAction("World navigation requires the world map")};
    if (tx < 0 || tx >= 480 || ty < 0 || ty >= 480) return {false, {}, {}, {}, rejectAction("World coordinates must be 0..479")};
    constexpr int dx[] = {-1, 0, 0, 1}, dy[] = {0, 1, -1, 0};
    std::vector<int> previous(480 * 480, -1);
    std::queue<int> q;
    int start = data_->worldX * 480 + data_->worldY, goal = -1, entryFace = -1;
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
                if (ex >= 0 && ex < 480 && ey >= 0 && ey < 480 && data_->entrance[ex][ey] == destinationScene)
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
            int other = ex >= 0 && ex < 480 && ey >= 0 && ey < 480 ? data_->entrance[ex][ey] : -1;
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
        int x = v / 480, y = v % 480, d = x < data_->worldX ? 0 : y > data_->worldY ? 1 : y < data_->worldY ? 2 : 3;
        ++steps;
        auto step = this->step(game, d);
        if (step.transition)
        {
            return {destinationScene >= 0 && data_->currentScene == destinationScene, data_->currentScene, steps, "native world approach", step.outcome};
        }
        if (!step.moved) return {false, {}, steps, "native world approach", step.outcome};
    }
    ActionResult outcome;
    std::optional<int> enteredScene;
    if (entryFace >= 0)
    {
        auto step = this->step(game, entryFace);
        outcome = step.outcome;
        if (step.transition) enteredScene = data_->currentScene;
        ++steps;
    }
    return {destinationScene >= 0 ? game.transfer.location.value_or(game.state.location) == 1 && data_->currentScene == destinationScene : game.state.location == 0 && data_->worldX == tx && data_->worldY == ty,
            enteredScene,
            steps,
            "native world approach",
            outcome};
}

InteractionReport Exploration::approachEvent(ExplorationExecution& game, int slot, int item)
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
        return interact(game, item);
    }
    // Approach the closest reachable adjacent tile, using the actual event map.
    int best = 10000, bx = -1, by = -1, ex = -1, ey = -1;
    constexpr int dx[] = {-1, 0, 0, 1}, dy[] = {0, 1, -1, 0};
    // Distances come from a single BFS; no teleporting through blocked objects.
    int dist[64][64];
    std::fill(&dist[0][0], &dist[0][0] + 4096, -1);
    std::queue<TPosition> q;
    q.push({data_->sceneX, data_->sceneY});
    dist[data_->sceneX][data_->sceneY] = 0;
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
            if (game.state.sceneTiles[data_->currentScene][3][x][y] == slot)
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
    face(game, ex < data_->sceneX ? 0 : ey > data_->sceneY ? 1 : ey < data_->sceneY ? 2 : 3);
    auto result = interact(game, item);
    result.interacted_slot = slot;
    result.mode = "approach event";
    return result;
}

NavigationResult Exploration::navigate(ExplorationExecution& game, int x, int y)
{
    return game.state.location == 0 ? navigateWorld(game, x, y) : navigateScene(game, x, y);
}
NavigationResult Exploration::travel(ExplorationExecution& game, int scene)
{
    if (game.state.location != 0) return {false, {}, {}, {}, rejectAction("Travel starts on world map")};
    if (scene < 0 || scene >= game.state.sceneAmount) return {false, {}, {}, {}, rejectAction("Invalid scene ID")};
    if (!checkCanEnter(game, scene)) return {false, {}, {}, {}, rejectAction("Entry denied by the scene gate")};
    if (game.state.scenes[scene].MainEntranceX1 <= 0 && game.state.scenes[scene].MainEntranceX2 <= 0)
        return {false, {}, {}, {}, rejectAction("Scene has no world entrance; use its linked scene transition")};
    return navigateWorld(game, game.state.scenes[scene].MainEntranceX1, game.state.scenes[scene].MainEntranceY1, scene);
}
StepReport Exploration::steps(ExplorationExecution& game, int direction, int count)
{
    StepReport result{0, count};
    if (count < 1 || count > 100)
    {
        result.outcome = rejectAction("Step count must be 1..100");
        return result;
    }
    for (int index = 0; index < count; ++index)
    {
        auto step = this->step(game, direction);
        result.outcome = step.outcome;
        result.moved += step.moved;
        if (!step.moved || step.event || step.transition) break;
    }
    return result;
}

Exploration::Exploration(const GameContent& content, Campaign& campaign)
    : content_(content), campaign_(campaign), data_(std::make_unique<ExplorationData>()) {}
Exploration::~Exploration() = default;
void Exploration::restore(const GameState& snapshot)
{
#define KYS_CAMPAIGN_FIELD(name)
#define KYS_TRANSIENT_FIELD(name)
#define KYS_EXPLORATION_FIELD(name) copySnapshotField(data_->name, snapshot.name);
#include "kys_state_fields.inc"
#undef KYS_CAMPAIGN_FIELD
#undef KYS_TRANSIENT_FIELD
#undef KYS_EXPLORATION_FIELD
}
void Exploration::setScenePosition(int x, int y) { data_->sceneX = x; data_->sceneY = y; }
void Exploration::setWorldPosition(int x, int y) { data_->worldX = x; data_->worldY = y; }
void Exploration::setCamera(int x, int y) { data_->cameraX = x; data_->cameraY = y; }
void Exploration::setFacing(int facing) { data_->sceneFacing = facing; }
void Exploration::setPicture(int picture) { data_->sceneRolePic = picture; }
void Exploration::setRefresh(int refresh) { data_->needRefreshScene = refresh; }
void Exploration::setScene(int scene) { data_->currentScene = scene; }
void Exploration::setExitMusic(int music) { data_->exitSceneMusicNum = music; }
void Exploration::resetStep() { data_->sceneStep = 0; }
void Exploration::resetEntry() { data_->sceneEntry.reset(); }
void Exploration::resetJumpGuard() { data_->sceneJumpGuardX = data_->sceneJumpGuardY = -1; }
void Exploration::prepareScript()
{
    data_->sceneStep = 0;
    data_->sceneRolePic = content_.beginWalkPic + data_->sceneFacing * 7;
    data_->needRefreshScene = 0;
}

} // namespace kysppc
