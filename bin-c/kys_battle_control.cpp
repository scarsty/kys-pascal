#include "kys_runtime.h"
#include "kys_battle_control.h"
#include "kys_battle.h"
#include <cstring>
#include <stdexcept>

std::vector<BattleActorImage> CaptureBattleImages(const GameState& state)
{
    std::vector<BattleActorImage> result;
    result.reserve(state.BRoleAmount);
    for (int actor = 0; actor < state.BRoleAmount; ++actor)
        result.push_back({state.Brole[actor], state.Rrole[state.Brole[actor].rnum]});
    return result;
}
void BeginBattleControl(GameRuntime& game)
{
    if (game.state.BRoleAmount <= 0) throw std::runtime_error("Battle has no participants");
    game.state.Bx = game.state.Brole[0].X;
    game.state.By = game.state.Brole[0].Y;
    game.state.battleControl = BattleControlContinuation{};
}
ActionResult InterruptBattleAuto(GameRuntime& game)
{
    if (!game.state.battleControl) return RejectAction("No active battle controller");
    game.state.battleControl->interruptAuto = true;
    return {};
}
ActionResult ValidateBattleCommand(const GameRuntime& game, const SubmitBattleAction& action)
{
    const auto& control = game.state.battleControl;
    if (!control || control->stage != BattleControlStage::Command || control->decision != action.decision)
        return RejectAction("No matching pending battle turn");
    const auto info = EvaluateBattleAction(game, control->actor, action.command);
    return info.available ? ActionResult{} : RejectAction(info.reason);
}
ActionResult SubmitBattleCommand(GameRuntime& game, const SubmitBattleAction& action)
{
    auto validation = ValidateBattleCommand(game, action);
    if (!validation.accepted) return validation;
    auto& control = *game.state.battleControl;
    auto& actor = game.state.Brole[control.actor];
    ActionResult result;
    if (action.command.action == BattleAction::Cancel)
    {
        if (control.turnStart.rnum == actor.rnum)
        {
            game.state.BField[2][actor.X][actor.Y] = -1;
            actor = control.turnStart;
            game.state.BField[2][actor.X][actor.Y] = control.actor;
        }
        result.status = ActionStatus::Canceled;
    }
    else result = ExecuteBattleCommand(game, control.actor, action.command);
    if (result.accepted) control.stage = BattleControlStage::AfterAction;
    return result;
}
bool AdvanceBattleControl(GameRuntime& game)
{
    auto& s = game.state;
    if (!s.battleControl) return false;
    auto& control = *s.battleControl;
    switch (control.stage)
    {
    case BattleControlStage::Cycle:
        CalMoveAbility(game);
        if (s.SEMIREAL == 0) ReArrangeBRole(game);
        ClearDeadRolePic(game);
        for (int actor = 0; actor < s.BRoleAmount; ++actor) { s.Brole[actor].Acted = 0; s.Brole[actor].ShowNumber = 0; }
        std::memset(s.BField[4], 0, sizeof(s.BField[4]));
        control.actor = 0;
        control.stage = s.SEMIREAL == 1 ? BattleControlStage::Progress : BattleControlStage::Actor;
        return true;
    case BattleControlStage::Progress:
        // One original progress scan is a bounded unit; work budgets do not
        // change the scheduler's clock or skip slower participants.
        for (int actor = 0; actor < s.BRoleAmount; ++actor)
        {
            s.Brole[actor].RealProgress += s.Brole[actor].RealSpeed;
            if (s.Brole[actor].RealProgress >= 10000)
            {
                s.Brole[actor].RealProgress -= 10000;
                control.actor = actor;
                control.stage = BattleControlStage::Actor;
                break;
            }
        }
        if (control.stage == BattleControlStage::Progress)
            game.presentationEvents.emplace_back(BattleProgressEvent{std::vector<TBattleRole>(s.Brole, s.Brole + s.BRoleAmount)});
        return true;
    case BattleControlStage::Actor:
    {
        if (control.actor >= s.BRoleAmount || s.BattleResult != 0) { control.stage = BattleControlStage::RoundEnd; return true; }
        s.x50[28005] = control.actor;
        auto& actor = s.Brole[control.actor];
        if (control.interruptAuto) { actor.Auto = 0; control.interruptAuto = false; }
        if (actor.Dead) { actor.Acted = 1; control.stage = BattleControlStage::AfterAction; return true; }
        s.Bx = actor.X; s.By = actor.Y;
        if (actor.Team == 0 && actor.Auto == 0)
        {
            if (actor.Acted == 0) control.turnStart = actor;
            control.decision = control.nextDecision++;
            control.stage = BattleControlStage::Command;
        }
        else { AutoBattle(game, control.actor); actor.Acted = 1; control.stage = BattleControlStage::AfterAction; }
        return true;
    }
    case BattleControlStage::Command: return false;
    case BattleControlStage::AfterAction:
        ClearDeadRolePic(game);
        s.BattleResult = BattleStatus(game);
        if (s.Brole[control.actor].Acted == 1)
        {
            ++control.actor;
            control.stage = s.SEMIREAL == 1 ? BattleControlStage::RoundEnd : BattleControlStage::Actor;
        }
        else control.stage = BattleControlStage::Actor;
        return true;
    case BattleControlStage::RoundEnd:
        ++s.BattleRound;
        CalPoiHurtLife(game);
        if (s.BattleResult == 0) control.stage = BattleControlStage::Cycle;
        else s.battleControl.reset();
        return true;
    }
    return false;
}
