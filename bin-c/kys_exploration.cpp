#include "kys_presentation.h"
#include "kys_runtime.h"
#include "kys_game.h"
#include "kys_character.h"
#include "kys_queries.h"
#include "kys_script.h"
#include "kys_event.h"

namespace kysppc
{

namespace
{
bool beginExplorationEvent(GameRuntime& game, int event, int column, bool allowZero)
{
    auto& state = game.state;
    if (event < 0 || event >= 200) return false;
    const int script = state.sceneEvents[state.currentScene][event][column];
    if (script < 0 || (!allowZero && script == 0)) return false;
    pushScriptFrame(game, script);
    auto& frame = state.scriptContinuation.frames.back();
    frame.returnEvent = -1;
    frame.checkSceneTransition = true;
    state.currentEvent = event;
    state.cameraX = state.sceneX; state.cameraY = state.sceneY;
    return true;
}
}

ActionResult evaluateExplorationAction(const GameView& game)
{
    const auto& state = game.state;
    if (state.location != 0 && state.location != 1) return rejectAction("Action requires a world or scene");
    if (state.currentEvent >= 0 || hasAutomaticWork(state) || needsGameInput(state))
        return rejectAction("Finish the active event or game operation first");
    if (state.location == 1 && (state.currentScene < 0 || state.currentScene >= state.sceneAmount))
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

void rebuildWorldEntrances(GameRuntime& game)
{
    for (int i = 0; i < 480; i++)
    {
        for (int j = 0; j < 480; j++)
        {
            game.content.entrance[i][j] = -1;
        }
    }

    for (int i = 0; i < game.state.sceneAmount; i++)
    {
        if (game.state.scenes[i].MainEntranceX1 >= 0 && game.state.scenes[i].MainEntranceX1 < 480 && game.state.scenes[i].MainEntranceY1 >= 0 && game.state.scenes[i].MainEntranceY1 < 480)
        {
            game.content.entrance[game.state.scenes[i].MainEntranceX1][game.state.scenes[i].MainEntranceY1] = i;
        }
        if (game.state.scenes[i].MainEntranceX2 >= 0 && game.state.scenes[i].MainEntranceX2 < 480 && game.state.scenes[i].MainEntranceY2 >= 0 && game.state.scenes[i].MainEntranceY2 < 480)
        {
            game.content.entrance[game.state.scenes[i].MainEntranceX2][game.state.scenes[i].MainEntranceY2] = i;
        }
    }

}

bool checkEntrance(GameRuntime& game)
{
    int x = game.state.worldX, y = game.state.worldY;
    switch (game.state.worldFacing)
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
    if (game.content.entrance[x][y] >= 0 && game.content.entrance[x][y] < game.state.sceneAmount)
    {
        int snum = game.content.entrance[x][y];
        if (!checkCanEnter(game, snum))
        {
            return false;
        }
        fadeScreenOut(game);
        game.state.currentScene = game.content.entrance[x][y];
        game.state.sceneFacing = game.state.worldFacing;
        game.state.worldFacing = 3 - game.state.worldFacing;
        game.state.sceneStep = 0;
        game.state.sceneX = game.state.scenes[game.state.currentScene].EntranceX;
        game.state.sceneY = game.state.scenes[game.state.currentScene].EntranceY;
        game.state.sceneJumpGuardX = game.state.sceneJumpGuardY = -1;
        beginSceneEntry(game);
        return true;
    }
    return false;
}

bool resolveSceneTransition(GameRuntime& game)
{
    if (game.state.location != 1) return false;
    const auto& scene = game.state.scenes[game.state.currentScene];
    for (int i = 0; i < 3; ++i)
    {
        if (game.state.sceneX == scene.ExitX[i] && game.state.sceneY == scene.ExitY[i])
        {
            fadeScreenOut(game);
            game.state.location = 0;
            if (scene.ExitMusic > 0) game.presentationEvents.emplace_back(MusicEvent{scene.ExitMusic});
            return true;
        }
    }
    if (game.state.sceneX != game.state.sceneJumpGuardX || game.state.sceneY != game.state.sceneJumpGuardY)
        game.state.sceneJumpGuardX = game.state.sceneJumpGuardY = -1;
    if (game.state.sceneJumpGuardX >= 0 || game.state.sceneX != scene.JumpX1 || game.state.sceneY != scene.JumpY1 || scene.JumpScene < 0)
        return false;
    if (scene.JumpScene >= game.state.sceneAmount) throw std::runtime_error("Invalid jump scene");
    fadeScreenOut(game);
    bool worldEntrance = scene.MainEntranceX1 != 0;
    game.state.currentScene = scene.JumpScene;
    const auto& to = game.state.scenes[game.state.currentScene];
    game.state.sceneX = worldEntrance ? to.EntranceX : to.JumpX2;
    game.state.sceneY = worldEntrance ? to.EntranceY : to.JumpY2;
    game.state.sceneJumpGuardX = game.state.sceneX;
    game.state.sceneJumpGuardY = game.state.sceneY;
    beginSceneEntry(game);
    return true;
}

ActionResult executeFacing(GameRuntime& game, int direction)
{
    const auto evaluation = evaluateFacing(game, direction);
    if (!evaluation.accepted) return evaluation;
    if (game.state.location == 0) game.state.worldFacing = direction;
    else game.state.sceneFacing = direction;
    return {};
}

bool worldTilePassable(const GameView& game, int x, int y)
{
    return evaluateWorldStep(game, x, y).passable;
}

StepResult executeStep(GameRuntime& game, int direction, StepMode mode)
{
    const auto validation = evaluateStep(game, direction, mode);
    if (!validation.accepted) return {false, false, false, validation};
    auto facing = executeFacing(game, direction);
    if (!facing.accepted) return {false, false, false, facing};
    constexpr int dx[] = { -1, 0, 0, 1 }, dy[] = { 0, 1, -1, 0 };
    StepResult result;
    if (game.state.location == 0)
    {
        int x = game.state.worldX + dx[direction], y = game.state.worldY + dy[direction];
        const auto tile = evaluateWorldStep(game, x, y);
        game.state.inShip = tile.inShip;
        result.moved = tile.passable;
        if (result.moved) { game.state.worldX = x; game.state.worldY = y; }
        result.transition = checkEntrance(game);
        if (result.transition) result.outcome.status = ActionStatus::Interrupted;
        else if (!result.moved) result.outcome.status = ActionStatus::Blocked;
        return result;
    }
    if (++game.state.sceneStep >= 7) game.state.sceneStep = 1;
    int x = game.state.sceneX + dx[direction], y = game.state.sceneY + dy[direction];
    result.moved = mode == StepMode::Path ? canWalkInScene(game, game.state.sceneX, game.state.sceneY, x, y) : canWalkInScene(game, x, y);
    if (result.moved) { game.state.sceneX = x; game.state.sceneY = y; }
    game.state.cameraX = game.state.sceneX;
    game.state.cameraY = game.state.sceneY;
    if (game.state.currentEvent < 0) game.state.sceneRolePic = game.content.beginWalkPic + game.state.sceneFacing * 7 + game.state.sceneStep;
    int event = game.state.sceneTiles[game.state.currentScene][3][game.state.sceneX][game.state.sceneY];
    result.event = beginExplorationEvent(game, event, 4, false);
    if (!result.event) result.transition = resolveSceneTransition(game);
    if (result.event || result.transition) result.outcome.status = ActionStatus::Interrupted;
    else if (!result.moved) result.outcome.status = ActionStatus::Blocked;
    return result;
}

InteractionReport executeInteraction(GameRuntime& game, int item)
{
    InteractionReport result;
    result.item = item;
    result.outcome = evaluateInteraction(game, item);
    if (!result.outcome.accepted) return result;
    if (game.state.currentEvent < 0) game.state.sceneRolePic = game.content.beginWalkPic + game.state.sceneFacing * 7 + game.state.sceneStep;
    if (item >= 0)
    {
        result.outcome = executeItemUse(game, UseItemAction{item});
        result.interacted = result.outcome.accepted && result.outcome.status == ActionStatus::Completed;
    }
    else
    {
        constexpr int dx[]{-1, 0, 0, 1}, dy[]{0, 1, -1, 0};
        const int x = game.state.sceneX + dx[game.state.sceneFacing], y = game.state.sceneY + dy[game.state.sceneFacing];
        if (x >= 0 && x < 64 && y >= 0 && y < 64)
            result.interacted = beginExplorationEvent(game, game.state.sceneTiles[game.state.currentScene][3][x][y], 2, true);
    }
    if (!result.interacted && result.outcome.status == ActionStatus::Completed)
        result.outcome = {true, ActionStatus::NoEffect, "Facing tile has no talk trigger"};
    if (!hasAutomaticWork(game.state) && !needsGameInput(game.state) && resolveSceneTransition(game))
        result.outcome.status = ActionStatus::Interrupted;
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
ActionResult executeTeleport(GameRuntime& game, const TeleportAction& action)
{
    const auto validation = evaluateTeleport(game, action);
    if (!validation.accepted) return validation;
    if (action.scene < 0)
    {
        game.state.worldX = action.x; game.state.worldY = action.y;
        return {};
    }
    const auto& scene = game.state.scenes[action.scene];
    game.state.worldX = scene.MainEntranceX1; game.state.worldY = scene.MainEntranceY1;
    game.state.currentScene = action.scene;
    game.state.sceneStep = 0;
    game.state.sceneX = scene.EntranceX; game.state.sceneY = scene.EntranceY;
    game.state.sceneJumpGuardX = game.state.sceneJumpGuardY = -1;
    fadeScreenOut(game);
    beginSceneEntry(game);
    return {};
}

} // namespace kysppc
