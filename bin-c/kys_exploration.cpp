#include "kys_presentation.h"
#include "kys_exploration.h"
#include "kys_rule_execution.h"
#include "kys_campaign.h"
#include "kys_content.h"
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

bool Exploration::beginEvent(int event, int column, bool allowZero)
{
    if (event < 0 || event >= 200) return false;
    const int script = inputs().state.campaign.sceneEvents[data_->currentScene][event][column];
    if (script < 0 || (!allowZero && script == 0)) return false;
    transfer_.script = ScriptInvocation{script, -1, true};

    transfer_.event = event;
    data_->cameraX = data_->sceneX; data_->cameraY = data_->sceneY;
    return true;
}

ActionResult evaluateExplorationAction(const ExplorationView& game)
{
    const auto& state = game.state;
    if (game.state.control.location != 0 && game.state.control.location != 1) return rejectAction("Action requires a world or scene");
    if (game.state.control.currentEvent >= 0 || hasAutomaticWork(state) || needsGameInput(state))
        return rejectAction("Finish the active event or game operation first");
    if (game.state.control.location == 1 && (game.state.exploration.currentScene < 0 || game.state.exploration.currentScene >= game.state.campaign.sceneAmount))
        return rejectAction("Invalid current scene");
    return {};
}
ActionResult evaluateFacing(const ExplorationView& game, int direction)
{
    if (direction < 0 || direction > 3) return rejectAction("Direction must be 0..3");
    return evaluateExplorationAction(game);
}
ActionResult evaluateStep(const ExplorationView& game, int direction, StepMode mode)
{
    if (mode != StepMode::Keyboard && mode != StepMode::Path) return rejectAction("Unknown step mode");
    return evaluateFacing(game, direction);
}
ActionResult evaluateInteraction(const ExplorationView& game, int item)
{
    const auto evaluation = evaluateExplorationAction(game);
    if (!evaluation.accepted) return evaluation;
    if (game.state.control.location != 1) return rejectAction("Interaction requires a scene");
    if (game.state.exploration.sceneFacing < 0 || game.state.exploration.sceneFacing > 3) return rejectAction("Invalid facing");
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

bool Exploration::checkEntrance()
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
    if (data_->entrance[x][y] >= 0 && data_->entrance[x][y] < inputs().state.campaign.sceneAmount)
    {
        int snum = data_->entrance[x][y];
        if (!checkCanEnter(inputs(), snum))
        {
            return false;
        }
        events_->emplace_back(ScreenFadeEvent{true});
        data_->currentScene = data_->entrance[x][y];
        data_->sceneFacing = data_->worldFacing;
        data_->worldFacing = 3 - data_->worldFacing;
        data_->sceneStep = 0;
        data_->sceneX = inputs().state.campaign.scenes[data_->currentScene].EntranceX;
        data_->sceneY = inputs().state.campaign.scenes[data_->currentScene].EntranceY;
        data_->sceneJumpGuardX = data_->sceneJumpGuardY = -1;
        beginEntry();
        return true;
    }
    return false;
}

bool Exploration::resolveTransition()
{
    if (inputs().state.control.location != 1) return false;
    const auto& scene = inputs().state.campaign.scenes[data_->currentScene];
    for (int i = 0; i < 3; ++i)
    {
        if (data_->sceneX == scene.ExitX[i] && data_->sceneY == scene.ExitY[i])
        {
            events_->emplace_back(ScreenFadeEvent{true});
            transfer_.location = 0;
            if (data_->exitSceneMusicNum > 0) events_->emplace_back(MusicEvent{data_->exitSceneMusicNum});
            return true;
        }
    }
    if (data_->sceneX != data_->sceneJumpGuardX || data_->sceneY != data_->sceneJumpGuardY)
        data_->sceneJumpGuardX = data_->sceneJumpGuardY = -1;
    if (data_->sceneJumpGuardX >= 0 || data_->sceneX != scene.JumpX1 || data_->sceneY != scene.JumpY1 || scene.JumpScene < 0)
        return false;
    if (scene.JumpScene >= inputs().state.campaign.sceneAmount) throw std::runtime_error("Invalid jump scene");
    events_->emplace_back(ScreenFadeEvent{true});
    bool worldEntrance = scene.MainEntranceX1 != 0;
    data_->currentScene = scene.JumpScene;
    const auto& to = inputs().state.campaign.scenes[data_->currentScene];
    data_->sceneX = worldEntrance ? to.EntranceX : to.JumpX2;
    data_->sceneY = worldEntrance ? to.EntranceY : to.JumpY2;
    data_->sceneJumpGuardX = data_->sceneX;
    data_->sceneJumpGuardY = data_->sceneY;
    beginEntry();
    return true;
}

ActionResult Exploration::face(int direction)
{
    const auto evaluation = evaluateFacing(inputs(), direction);
    if (!evaluation.accepted) return evaluation;
    if (inputs().state.control.location == 0) data_->worldFacing = direction;
    else data_->sceneFacing = direction;
    return {};
}

bool worldTilePassable(const ExplorationView& game, int x, int y)
{
    return evaluateWorldStep(game, x, y).passable;
}

StepResult Exploration::step(int direction, StepMode mode)
{
    const auto validation = evaluateStep(inputs(), direction, mode);
    if (!validation.accepted) return {false, false, false, validation};
    auto facing = face(direction);
    if (!facing.accepted) return {false, false, false, facing};
    constexpr int dx[] = { -1, 0, 0, 1 }, dy[] = { 0, 1, -1, 0 };
    StepResult result;
    if (inputs().state.control.location == 0)
    {
        int x = data_->worldX + dx[direction], y = data_->worldY + dy[direction];
        const auto tile = evaluateWorldStep(inputs(), x, y);
        data_->inShip = tile.inShip;
        result.moved = tile.passable;
        if (result.moved) { data_->worldX = x; data_->worldY = y; }
        result.transition = checkEntrance();
        if (result.transition) result.outcome.status = ActionStatus::Interrupted;
        else if (!result.moved) result.outcome.status = ActionStatus::Blocked;
        return result;
    }
    if (++data_->sceneStep >= 7) data_->sceneStep = 1;
    int x = data_->sceneX + dx[direction], y = data_->sceneY + dy[direction];
    result.moved = mode == StepMode::Path ? canWalkInScene(inputs(), data_->sceneX, data_->sceneY, x, y) : canWalkInScene(inputs(), x, y);
    if (result.moved) { data_->sceneX = x; data_->sceneY = y; }
    data_->cameraX = data_->sceneX;
    data_->cameraY = data_->sceneY;
    if (inputs().state.control.currentEvent < 0) data_->sceneRolePic = inputs().content.beginWalkPic + data_->sceneFacing * 7 + data_->sceneStep;
    int event = inputs().state.campaign.sceneTiles[data_->currentScene][3][data_->sceneX][data_->sceneY];
    result.event = beginEvent(event, 4, false);
    if (!result.event) result.transition = resolveTransition();
    if (result.event || result.transition) result.outcome.status = ActionStatus::Interrupted;
    else if (!result.moved) result.outcome.status = ActionStatus::Blocked;
    return result;
}

InteractionReport Exploration::interact(int item)
{
    InteractionReport result;
    result.item = item;
    result.outcome = evaluateInteraction(inputs(), item);
    if (!result.outcome.accepted) return result;
    if (inputs().state.control.currentEvent < 0) data_->sceneRolePic = inputs().content.beginWalkPic + data_->sceneFacing * 7 + data_->sceneStep;
    if (item >= 0)
    {
        transfer_.item = UseItemAction{item};
    }
    else
    {
        constexpr int dx[]{-1, 0, 0, 1}, dy[]{0, 1, -1, 0};
        const int x = data_->sceneX + dx[data_->sceneFacing], y = data_->sceneY + dy[data_->sceneFacing];
        if (x >= 0 && x < 64 && y >= 0 && y < 64)
            result.interacted = beginEvent(inputs().state.campaign.sceneTiles[data_->currentScene][3][x][y], 2, true);
    }
    return result;
}

ActionResult evaluateTeleport(const ExplorationView& game, const TeleportAction& action)
{
    auto validation = evaluateExplorationAction(game);
    if (!validation.accepted) return validation;
    if (game.state.control.location != 0) return rejectAction("Teleport starts on the world map");
    if (action.scene < -1 || action.scene >= game.state.campaign.sceneAmount) return rejectAction("Invalid teleport scene");
    if (action.scene >= 0)
    {
        const auto& scene = game.state.campaign.scenes[action.scene];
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
ActionResult Exploration::teleport(const TeleportAction& action)
{
    const auto validation = evaluateTeleport(inputs(), action);
    if (!validation.accepted) return validation;
    if (action.scene < 0)
    {
        data_->worldX = action.x; data_->worldY = action.y;
        return {};
    }
    const auto& scene = inputs().state.campaign.scenes[action.scene];
    data_->worldX = scene.MainEntranceX1; data_->worldY = scene.MainEntranceY1;
    data_->currentScene = action.scene;
    data_->sceneStep = 0;
    data_->sceneX = scene.EntranceX; data_->sceneY = scene.EntranceY;
    data_->sceneJumpGuardX = data_->sceneJumpGuardY = -1;
    events_->emplace_back(ScreenFadeEvent{true});
    beginEntry();
    return {};
}

void Exploration::beginEntry(bool opening)
{
    setScene(data_->currentScene);
    transfer_.location = 1;
    transfer_.event = -1;
    data_->cameraX = data_->sceneX; data_->cameraY = data_->sceneY;
    // These animation record words are script-visible and belong to simulation.
    campaign_.initializeSceneAnimation(data_->currentScene);
    data_->sceneEntry = SceneEntryContinuation{};
    events_->emplace_back(SceneRefreshEvent{});
    if (opening)
    {
        data_->sceneX = inputs().content.beginSx; data_->sceneY = inputs().content.beginSy;
        data_->cameraX = data_->sceneX; data_->cameraY = data_->sceneY; data_->sceneRolePic = 3445;
        transfer_.event = inputs().content.beginEvent;
        transfer_.script = ScriptInvocation{inputs().content.beginEvent};
    }
}
bool Exploration::advanceEntry(bool scriptsActive)
{
    if (!data_->sceneEntry || scriptsActive) return false;
    if (data_->sceneEntry->stage == SceneEntryStage::Opening)
    {
        transfer_.event = -1;
        data_->sceneStep = 0;
        data_->sceneRolePic = inputs().content.beginWalkPic + data_->sceneFacing * 7;
        events_->emplace_back(SceneEnteredEvent{data_->currentScene});
        data_->sceneEntry->stage = SceneEntryStage::StandingEvent;
    }
    else if (data_->sceneEntry->stage == SceneEntryStage::StandingEvent)
    {
        data_->sceneEntry->stage = SceneEntryStage::Complete;
        int event = inputs().state.campaign.sceneTiles[data_->currentScene][3][data_->sceneX][data_->sceneY];
        if (event >= 0 && inputs().state.campaign.sceneEvents[data_->currentScene][event][4] > 0)
        {
            transfer_.event = event;
            data_->cameraX = data_->sceneX; data_->cameraY = data_->sceneY;
            transfer_.script = ScriptInvocation{inputs().state.campaign.sceneEvents[data_->currentScene][event][4]};
        }
    }
    else { transfer_.event = -1; data_->sceneEntry.reset(); resolveTransition(); }
    return true;
}


NavigationResult Exploration::navigateScene(int tx, int ty)
{
    const auto availability = evaluateExplorationAction(inputs());
    if (!availability.accepted) return {false, {}, {}, {}, availability};
    if (inputs().state.control.location != 1) return {false, {}, {}, {}, rejectAction("Scene navigation requires a scene")};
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
            if (previous[n] < 0 && canWalkInScene(inputs(), x, y, nx, ny))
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
        auto step = this->step(direction, StepMode::Path);
        if (!step.moved || step.transition || step.event) return {false, {}, {}, "native scene path", step.outcome};
    }
    return {true, {}, {}, "native scene path"};
}

NavigationResult Exploration::navigateWorld(int tx, int ty, int destinationScene)
{
    const auto availability = evaluateExplorationAction(inputs());
    if (!availability.accepted) return {false, {}, {}, {}, availability};
    if (inputs().state.control.location != 0) return {false, {}, {}, {}, rejectAction("World navigation requires the world map")};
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
            if (other >= 0 && other != destinationScene && checkCanEnter(inputs(), other))
            {
                continue;
            }
            if (previous[n] < 0 && worldTilePassable(inputs(), nx, ny))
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
        auto step = this->step(d);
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
        auto step = this->step(entryFace);
        outcome = step.outcome;
        if (step.transition) enteredScene = data_->currentScene;
        ++steps;
    }
    return {destinationScene >= 0 ? transfer_.location.value_or(inputs().state.control.location) == 1 && data_->currentScene == destinationScene : inputs().state.control.location == 0 && data_->worldX == tx && data_->worldY == ty,
            enteredScene,
            steps,
            "native world approach",
            outcome};
}

InteractionReport Exploration::approachEvent(int slot, int item)
{
    const auto availability = evaluateInteraction(inputs(), item);
    if (!availability.accepted) return {false, slot, item, "approach event", availability};
    if (inputs().state.control.location != 1) return {false, slot, item, "approach event", rejectAction("Interaction requires a scene")};
    if (slot < -1 || slot >= 200) return {false, slot, item, "approach event", rejectAction("Invalid event slot")};
    if (item >= 0)
    {
        auto eligibility = evaluateItemUse(inputs(), UseItemAction{item});
        if (!eligibility.accepted) return {false, slot, item, "approach event", eligibility};
    }
    if (slot < 0)
    {
        return interact(item);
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
            if (dist[x][y] < 0 && canWalkInScene(inputs(), p.x, p.y, x, y))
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
            if (inputs().state.campaign.sceneTiles[data_->currentScene][3][x][y] == slot)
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
    auto approach = navigateScene(bx, by);
    if (!approach.reached)
    {
        return {false, slot, item, "approach event", approach.outcome};
    }
    face(ex < data_->sceneX ? 0 : ey > data_->sceneY ? 1 : ey < data_->sceneY ? 2 : 3);
    auto result = interact(item);
    result.interacted_slot = slot;
    result.mode = "approach event";
    return result;
}

NavigationResult Exploration::navigate(int x, int y)
{
    return inputs().state.control.location == 0 ? navigateWorld(x, y) : navigateScene(x, y);
}
NavigationResult Exploration::travel(int scene)
{
    if (inputs().state.control.location != 0) return {false, {}, {}, {}, rejectAction("Travel starts on world map")};
    if (scene < 0 || scene >= inputs().state.campaign.sceneAmount) return {false, {}, {}, {}, rejectAction("Invalid scene ID")};
    if (!checkCanEnter(inputs(), scene)) return {false, {}, {}, {}, rejectAction("Entry denied by the scene gate")};
    if (inputs().state.campaign.scenes[scene].MainEntranceX1 <= 0 && inputs().state.campaign.scenes[scene].MainEntranceX2 <= 0)
        return {false, {}, {}, {}, rejectAction("Scene has no world entrance; use its linked scene transition")};
    return navigateWorld(inputs().state.campaign.scenes[scene].MainEntranceX1, inputs().state.campaign.scenes[scene].MainEntranceY1, scene);
}
StepReport Exploration::steps(int direction, int count)
{
    StepReport result{0, count};
    if (count < 1 || count > 100)
    {
        result.outcome = rejectAction("Step count must be 1..100");
        return result;
    }
    for (int index = 0; index < count; ++index)
    {
        auto step = this->step(direction);
        result.outcome = step.outcome;
        result.moved += step.moved;
        if (!step.moved || step.event || step.transition) break;
    }
    return result;
}

Exploration::Exploration(const GameContent& content, Campaign& campaign)
    : content_(content), campaign_(campaign), data_(std::make_unique<ExplorationData>()) {}
Exploration::~Exploration() = default;
void Exploration::bind(ExplorationView view, std::vector<PresentationEvent>& events)
{
    view_ = std::make_unique<ExplorationView>(view); events_ = &events;
}

void Exploration::setScenePosition(int x, int y) { data_->sceneX = x; data_->sceneY = y; }
void Exploration::setWorldPosition(int x, int y) { data_->worldX = x; data_->worldY = y; }
void Exploration::setCamera(int x, int y) { data_->cameraX = x; data_->cameraY = y; }
void Exploration::setFacing(int facing) { data_->sceneFacing = facing; }
void Exploration::setPicture(int picture) { data_->sceneRolePic = picture; }
void Exploration::setScene(int scene)
{
    data_->currentScene = scene;
    data_->exitSceneMusicNum = scene >= 0 && scene < campaign_.view().sceneAmount ? campaign_.view().scenes[scene].ExitMusic : 0;
}
void Exploration::setExitMusic(int music) { data_->exitSceneMusicNum = music; }
void Exploration::resetStep() { data_->sceneStep = 0; }
void Exploration::resetEntry() { data_->sceneEntry.reset(); }
void Exploration::resetJumpGuard() { data_->sceneJumpGuardX = data_->sceneJumpGuardY = -1; }
void Exploration::prepareScript()
{
    data_->sceneStep = 0;
    data_->sceneRolePic = content_.beginWalkPic + data_->sceneFacing * 7;
}

} // namespace kysppc
