#include "kys_runtime.h"
#include "kys_game.h"
#include "kys_character.h"
#include "kys_queries.h"
#include "kys_script.h"
#include "kys_event.h"

namespace
{
bool BeginExplorationEvent(GameRuntime& game, int event, int column, bool allowZero)
{
    auto& state = game.state;
    if (event < 0 || event >= 200) return false;
    const int script = state.DData[state.CurScene][event][column];
    if (script < 0 || (!allowZero && script == 0)) return false;
    PushScriptFrame(game, script);
    auto& frame = state.scriptContinuation.frames.back();
    frame.returnEvent = -1;
    frame.checkSceneTransition = true;
    state.CurEvent = event;
    state.Cx = state.Sx; state.Cy = state.Sy;
    return true;
}
}

ActionResult EvaluateExplorationAction(const GameView& game)
{
    const auto& state = game.state;
    if (state.Where != 0 && state.Where != 1) return RejectAction("Action requires a world or scene");
    if (state.CurEvent >= 0 || HasAutomaticWork(state) || NeedsGameInput(state))
        return RejectAction("Finish the active event or game operation first");
    if (state.Where == 1 && (state.CurScene < 0 || state.CurScene >= state.SceneAmount))
        return RejectAction("Invalid current scene");
    return {};
}
ActionResult EvaluateFacing(const GameView& game, int direction)
{
    if (direction < 0 || direction > 3) return RejectAction("Direction must be 0..3");
    return EvaluateExplorationAction(game);
}
ActionResult EvaluateStep(const GameView& game, int direction, StepMode mode)
{
    if (mode != StepMode::Keyboard && mode != StepMode::Path) return RejectAction("Unknown step mode");
    return EvaluateFacing(game, direction);
}
ActionResult EvaluateInteraction(const GameView& game, int item)
{
    const auto evaluation = EvaluateExplorationAction(game);
    if (!evaluation.accepted) return evaluation;
    if (game.state.Where != 1) return RejectAction("Interaction requires a scene");
    if (game.state.SFace < 0 || game.state.SFace > 3) return RejectAction("Invalid facing");
    return item >= 0 ? EvaluateItemUse(game, UseItemAction{item}) : ActionResult{};
}

void RebuildWorldEntrances(GameRuntime& game)
{
    for (int i = 0; i < 480; i++)
    {
        for (int j = 0; j < 480; j++)
        {
            game.content.Entrance[i][j] = -1;
        }
    }

    for (int i = 0; i < game.state.SceneAmount; i++)
    {
        if (game.state.Rscene[i].MainEntranceX1 >= 0 && game.state.Rscene[i].MainEntranceX1 < 480 && game.state.Rscene[i].MainEntranceY1 >= 0 && game.state.Rscene[i].MainEntranceY1 < 480)
        {
            game.content.Entrance[game.state.Rscene[i].MainEntranceX1][game.state.Rscene[i].MainEntranceY1] = i;
        }
        if (game.state.Rscene[i].MainEntranceX2 >= 0 && game.state.Rscene[i].MainEntranceX2 < 480 && game.state.Rscene[i].MainEntranceY2 >= 0 && game.state.Rscene[i].MainEntranceY2 < 480)
        {
            game.content.Entrance[game.state.Rscene[i].MainEntranceX2][game.state.Rscene[i].MainEntranceY2] = i;
        }
    }

}

bool CheckEntrance(GameRuntime& game)
{
    int x = game.state.Mx, y = game.state.My;
    switch (game.state.MFace)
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
    if (game.content.Entrance[x][y] >= 0 && game.content.Entrance[x][y] < game.state.SceneAmount)
    {
        int snum = game.content.Entrance[x][y];
        if (!CheckCanEnter(game, snum))
        {
            return false;
        }
        instruct_14(game);
        game.state.CurScene = game.content.Entrance[x][y];
        game.state.SFace = game.state.MFace;
        game.state.MFace = 3 - game.state.MFace;
        game.state.SStep = 0;
        game.state.Sx = game.state.Rscene[game.state.CurScene].EntranceX;
        game.state.Sy = game.state.Rscene[game.state.CurScene].EntranceY;
        game.state.SceneJumpGuardX = game.state.SceneJumpGuardY = -1;
        BeginSceneEntry(game);
        return true;
    }
    return false;
}



bool ResolveSceneTransition(GameRuntime& game)
{
    if (game.state.Where != 1) return false;
    const auto& scene = game.state.Rscene[game.state.CurScene];
    for (int i = 0; i < 3; ++i)
    {
        if (game.state.Sx == scene.ExitX[i] && game.state.Sy == scene.ExitY[i])
        {
            instruct_14(game);
            game.state.Where = 0;
            if (scene.ExitMusic > 0) game.presentationEvents.emplace_back(MusicEvent{scene.ExitMusic});
            return true;
        }
    }
    if (game.state.Sx != game.state.SceneJumpGuardX || game.state.Sy != game.state.SceneJumpGuardY)
        game.state.SceneJumpGuardX = game.state.SceneJumpGuardY = -1;
    if (game.state.SceneJumpGuardX >= 0 || game.state.Sx != scene.JumpX1 || game.state.Sy != scene.JumpY1 || scene.JumpScene < 0)
        return false;
    if (scene.JumpScene >= game.state.SceneAmount) throw std::runtime_error("Invalid jump scene");
    instruct_14(game);
    bool worldEntrance = scene.MainEntranceX1 != 0;
    game.state.CurScene = scene.JumpScene;
    const auto& to = game.state.Rscene[game.state.CurScene];
    game.state.Sx = worldEntrance ? to.EntranceX : to.JumpX2;
    game.state.Sy = worldEntrance ? to.EntranceY : to.JumpY2;
    game.state.SceneJumpGuardX = game.state.Sx;
    game.state.SceneJumpGuardY = game.state.Sy;
    BeginSceneEntry(game);
    return true;
}

ActionResult ExecuteFacing(GameRuntime& game, int direction)
{
    const auto evaluation = EvaluateFacing(game, direction);
    if (!evaluation.accepted) return evaluation;
    if (game.state.Where == 0) game.state.MFace = direction;
    else game.state.SFace = direction;
    return {};
}

bool WorldTilePassable(const GameView& game, int x, int y)
{
    return EvaluateWorldStep(game, x, y).passable;
}

StepResult ExecuteStep(GameRuntime& game, int direction, StepMode mode)
{
    const auto validation = EvaluateStep(game, direction, mode);
    if (!validation.accepted) return {false, false, false, validation};
    auto facing = ExecuteFacing(game, direction);
    if (!facing.accepted) return {false, false, false, facing};
    constexpr int dx[] = { -1, 0, 0, 1 }, dy[] = { 0, 1, -1, 0 };
    StepResult result;
    if (game.state.Where == 0)
    {
        int x = game.state.Mx + dx[direction], y = game.state.My + dy[direction];
        const auto tile = EvaluateWorldStep(game, x, y);
        game.state.InShip = tile.inShip;
        result.moved = tile.passable;
        if (result.moved) { game.state.Mx = x; game.state.My = y; }
        result.transition = CheckEntrance(game);
        if (result.transition) result.outcome.status = ActionStatus::Interrupted;
        else if (!result.moved) result.outcome.status = ActionStatus::Blocked;
        return result;
    }
    if (++game.state.SStep >= 7) game.state.SStep = 1;
    int x = game.state.Sx + dx[direction], y = game.state.Sy + dy[direction];
    result.moved = mode == StepMode::Path ? CanWalkInScene(game, game.state.Sx, game.state.Sy, x, y) : CanWalkInScene(game, x, y);
    if (result.moved) { game.state.Sx = x; game.state.Sy = y; }
    game.state.Cx = game.state.Sx;
    game.state.Cy = game.state.Sy;
    if (game.state.CurEvent < 0) game.state.SceneRolePic = game.content.BEGIN_WALKPIC + game.state.SFace * 7 + game.state.SStep;
    int event = game.state.SData[game.state.CurScene][3][game.state.Sx][game.state.Sy];
    result.event = BeginExplorationEvent(game, event, 4, false);
    if (!result.event) result.transition = ResolveSceneTransition(game);
    if (result.event || result.transition) result.outcome.status = ActionStatus::Interrupted;
    else if (!result.moved) result.outcome.status = ActionStatus::Blocked;
    return result;
}

InteractionReport ExecuteInteraction(GameRuntime& game, int item)
{
    InteractionReport result;
    result.item = item;
    result.outcome = EvaluateInteraction(game, item);
    if (!result.outcome.accepted) return result;
    if (game.state.CurEvent < 0) game.state.SceneRolePic = game.content.BEGIN_WALKPIC + game.state.SFace * 7 + game.state.SStep;
    if (item >= 0)
    {
        result.outcome = ExecuteItemUse(game, UseItemAction{item});
        result.interacted = result.outcome.accepted && result.outcome.status == ActionStatus::Completed;
    }
    else
    {
        constexpr int dx[]{-1, 0, 0, 1}, dy[]{0, 1, -1, 0};
        const int x = game.state.Sx + dx[game.state.SFace], y = game.state.Sy + dy[game.state.SFace];
        if (x >= 0 && x < 64 && y >= 0 && y < 64)
            result.interacted = BeginExplorationEvent(game, game.state.SData[game.state.CurScene][3][x][y], 2, true);
    }
    if (!result.interacted && result.outcome.status == ActionStatus::Completed)
        result.outcome = {true, ActionStatus::NoEffect, "Facing tile has no talk trigger"};
    if (!HasAutomaticWork(game.state) && !NeedsGameInput(game.state) && ResolveSceneTransition(game))
        result.outcome.status = ActionStatus::Interrupted;
    return result;
}

ActionResult EvaluateTeleport(const GameView& game, const TeleportAction& action)
{
    auto validation = EvaluateExplorationAction(game);
    if (!validation.accepted) return validation;
    if (game.state.Where != 0) return RejectAction("Teleport starts on the world map");
    if (action.scene < -1 || action.scene >= game.state.SceneAmount) return RejectAction("Invalid teleport scene");
    if (action.scene >= 0)
    {
        const auto& scene = game.state.Rscene[action.scene];
        if (!CheckCanEnter(game, action.scene)) return RejectAction("Entry denied by the scene gate");
        if (scene.EntranceX < 0 || scene.EntranceX >= 64 || scene.EntranceY < 0 || scene.EntranceY >= 64)
            return RejectAction("Invalid scene entrance");
        if (scene.MainEntranceX1 <= 0 || scene.MainEntranceX1 >= 480 || scene.MainEntranceY1 <= 0 || scene.MainEntranceY1 >= 480)
            return RejectAction("Scene has no world entrance");
    }
    else if (action.x < 0 || action.x >= 480 || action.y < 0 || action.y >= 480)
        return RejectAction("Teleport coordinates must be 0..479");
    return {};
}
ActionResult ExecuteTeleport(GameRuntime& game, const TeleportAction& action)
{
    const auto validation = EvaluateTeleport(game, action);
    if (!validation.accepted) return validation;
    if (action.scene < 0)
    {
        game.state.Mx = action.x; game.state.My = action.y;
        return {};
    }
    const auto& scene = game.state.Rscene[action.scene];
    game.state.Mx = scene.MainEntranceX1; game.state.My = scene.MainEntranceY1;
    game.state.CurScene = action.scene;
    game.state.SStep = 0;
    game.state.Sx = scene.EntranceX; game.state.Sy = scene.EntranceY;
    game.state.SceneJumpGuardX = game.state.SceneJumpGuardY = -1;
    instruct_14(game);
    BeginSceneEntry(game);
    return {};
}
