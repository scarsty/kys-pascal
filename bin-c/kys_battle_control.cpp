#include "kys_runtime.h"
#include "kys_battle_control.h"
#include "kys_battle.h"
#include "kys_event.h"
#include "kys_text.h"
#include "kys_rules.h"
#include "kys_script.h"
#include <cstring>
#include <stdexcept>

ActionResult ValidateBattleEntry(const GameRuntime& game, int battle)
{
    const auto& content = game.content;
    if (battle < 0 || battle >= static_cast<int>(content.battles.size())) return RejectAction("Invalid battle record");
    const auto& war = content.battles[battle];
    if (war.BFieldNum < 0 || war.BFieldNum > static_cast<int>(content.battleFieldOffsets.size()))
        return RejectAction("Invalid battle field");
    const int offset = war.BFieldNum ? content.battleFieldOffsets[war.BFieldNum - 1] : 0;
    if (offset < 0 || offset % 2 || static_cast<size_t>(offset / 2) + 8192 > content.battleFields.size())
        return RejectAction("Incomplete battle field");
    auto valid = [&](int role, int x, int y) {
        return role >= 0 && role < game.state.RoleCount && x >= 0 && x < 64 && y >= 0 && y < 64;
    };
    bool fixedTeam = false;
    for (int slot = 0; slot < 6; ++slot)
    {
        if (war.AutoTeamMate[slot] >= 0)
        {
            fixedTeam = true;
            if (!valid(war.AutoTeamMate[slot], war.TeamX[slot], war.TeamY[slot])) return RejectAction("Invalid fixed battle participant");
        }
        if (war.TeamMate[slot] > 0 && !valid(war.TeamMate[slot], war.TeamX[slot], war.TeamY[slot] + 1))
            return RejectAction("Invalid additional battle participant");
    }
    if (!fixedTeam)
    {
        bool selectable = false;
        for (int slot = 0; slot < 6; ++slot)
            if (game.state.TeamList[slot] >= 0)
            {
                selectable = true;
                if (!valid(game.state.TeamList[slot], war.TeamX[slot], war.TeamY[slot])) return RejectAction("Invalid party battle participant");
            }
        if (!selectable) return RejectAction("No party members can enter this battle");
    }
    for (int slot = 0; slot < 20; ++slot)
        if (war.Enemy[slot] >= 0 && !valid(war.Enemy[slot], war.EnemyX[slot], war.EnemyY[slot]))
            return RejectAction("Invalid enemy battle participant");
    return {};
}

void BeginBattleOperation(GameRuntime& game, int battle, int getexp, bool returnToScript, int winJump, int lossJump)
{
    if (game.state.battleOperation || game.state.battleControl) throw std::runtime_error("A battle is already active");
    const auto validation = ValidateBattleEntry(game, battle);
    if (!validation.accepted) throw std::runtime_error(validation.reason);
    BattleOperationContinuation operation;
    operation.battle = battle;
    operation.getexp = getexp;
    operation.scriptDepth = game.state.scriptContinuation.frames.size();
    operation.returnToScript = returnToScript;
    operation.winJump = winJump;
    operation.lossJump = lossJump;
    game.state.battleOperation = operation;
}

std::optional<BattleRosterDecision> QueryBattleRoster(const GameRuntime& game)
{
    const auto& operation = game.state.battleOperation;
    if (!operation || operation->stage != BattleOperationStage::Roster) return std::nullopt;
    BattleRosterDecision result{operation->decision};
    for (int slot = 0; slot < 6; ++slot)
    {
        const int role = game.state.TeamList[slot];
        if (role >= 0 && role < game.state.RoleCount)
            result.entries.push_back({slot, role, cp950toutf8(game.state.Rrole[role].Name, sizeof(game.state.Rrole[role].Name))});
    }
    return result;
}
ActionResult ValidateBattleRoster(const GameRuntime& game, const AnswerBattleRoster& answer)
{
    const auto roster = QueryBattleRoster(game);
    if (!roster || roster->id != answer.decision) return RejectAction("No matching battle roster decision");
    int available = 0;
    for (const auto& entry : roster->entries) available |= 1 << entry.slot;
    if (!answer.mask || (answer.mask & ~available)) return RejectAction("Select at least one available party member");
    return {};
}
ActionResult SubmitBattleRoster(GameRuntime& game, const AnswerBattleRoster& answer)
{
    const auto validation = ValidateBattleRoster(game, answer);
    if (!validation.accepted) return validation;
    auto& s = game.state;
    for (int slot = 0; slot < 6; ++slot)
        if (answer.mask & (1 << slot))
            InitialBRole(game, s.BRoleAmount++, s.TeamList[slot], 0, s.WarSta.TeamX[slot], s.WarSta.TeamY[slot]);
    for (int slot = 0; slot < 6; ++slot)
        if (s.WarSta.TeamMate[slot] > 0 && instruct_16(game, s.WarSta.TeamMate[slot], 1, 0) == 0)
            InitialBRole(game, s.BRoleAmount++, s.WarSta.TeamMate[slot], 0, s.WarSta.TeamX[slot], s.WarSta.TeamY[slot] + 1);
    s.battleOperation->stage = BattleOperationStage::Enter;
    return {};
}

bool AdvanceBattleOperation(GameRuntime& game)
{
    auto& s = game.state;
    if (!s.battleOperation) return false;
    auto& operation = *s.battleOperation;
    switch (operation.stage)
    {
    case BattleOperationStage::Initialize:
        s.CurrentBattle = operation.battle;
        s.BattleResult = 0;
        s.BattleRound = 1;
        if (InitialBField(game))
        {
            operation.decision = s.nextBattleDecision++;
            operation.stage = BattleOperationStage::Roster;
        }
        else operation.stage = BattleOperationStage::Enter;
        return true;
    case BattleOperationStage::Roster: return false;
    case BattleOperationStage::Enter:
        s.Where = 2;
        for (int actor = 0; actor < s.BRoleAmount; ++actor) { s.Brole[actor].AutoMode = 1; s.Brole[actor].BHead = actor; }
        game.presentationEvents.emplace_back(BattleStartedEvent{s.CurrentBattle, s.WarSta.MusicNum, s.SEMIREAL == 1, CaptureBattleScene(game)});
        BeginBattleControl(game);
        operation.stage = BattleOperationStage::Combat;
        return true;
    case BattleOperationStage::Combat:
        if (s.battleControl) return AdvanceBattleControl(game);
        operation.stage = BattleOperationStage::Restore;
        return true;
    case BattleOperationStage::Restore:
        RestoreRoleStatus(game);
        operation.actor = 0;
        operation.stage = s.BattleResult == 1 || (s.BattleResult == 2 && operation.getexp != 0)
            ? BattleOperationStage::Experience : BattleOperationStage::Finish;
        return true;
    case BattleOperationStage::Experience:
        if (operation.actor < s.BRoleAmount) AwardBattleExperience(game, operation.actor++);
        else { operation.actor = 0; operation.stage = BattleOperationStage::Levels; }
        return true;
    case BattleOperationStage::Levels:
        if (operation.actor >= s.BRoleAmount) { operation.actor = 0; operation.stage = BattleOperationStage::Books; }
        else if (!AdvanceBattleLevel(game, operation.actor)) ++operation.actor;
        return true;
    case BattleOperationStage::Books:
        if (operation.actor < s.BRoleAmount) AdvanceBattleBook(game, operation.actor++);
        else operation.stage = BattleOperationStage::Finish;
        return true;
    case BattleOperationStage::Finish:
        if (operation.returnToScript)
        {
            if (!operation.scriptDepth || s.scriptContinuation.frames.size() != operation.scriptDepth)
                throw std::runtime_error("Battle lost its waiting script frame");
            s.scriptContinuation.frames.back().pc += s.BattleResult == 1 ? operation.winJump : operation.lossJump;
        }
        game.presentationEvents.emplace_back(BattleFinishedEvent{s.BattleResult,
            s.CurScene >= 0 ? s.Rscene[s.CurScene].EntranceMusic : -1});
        s.Where = 1;
        s.battleOperation.reset();
        return true;
    }
    return false;
}

std::vector<BattleActorImage> CaptureBattleImages(const GameState& state)
{
    std::vector<BattleActorImage> result;
    result.reserve(state.BRoleAmount);
    for (int actor = 0; actor < state.BRoleAmount; ++actor)
        result.push_back({state.Brole[actor], state.Rrole[state.Brole[actor].rnum]});
    return result;
}
BattleSceneImage CaptureBattleScene(GameRuntime& game)
{
    const auto& state = game.state;
    auto map = game.battlePresentationMap.lock();
    if (!map || std::memcmp(map->tiles, state.BField, sizeof(map->tiles)) != 0)
    {
        auto captured = std::make_shared<BattleMapImage>();
        std::memcpy(captured->tiles, state.BField, sizeof(captured->tiles));
        map = std::move(captured);
        game.battlePresentationMap = map;
    }
    return {state.Bx, state.By, state.Ax, state.Ay, CaptureBattleImages(state), std::move(map), state.SEMIREAL == 1};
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
    control.command = action.command;
    control.before = CaptureBattleImages(game.state);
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
            game.presentationEvents.emplace_back(BattleProgressEvent{CaptureBattleScene(game)});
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
            control.decision = s.nextBattleDecision++;
            control.stage = BattleControlStage::Command;
        }
        else
        {
            control.command = BattleCommand{BattleAction::AiTurn};
            control.before = CaptureBattleImages(s);
            AutoBattle(game, control.actor);
            actor.Acted = 1;
            control.stage = BattleControlStage::AfterAction;
        }
        return true;
    }
    case BattleControlStage::Command: return false;
    case BattleControlStage::AfterAction:
        if (control.restoreAutoAfterAction) { s.Brole[control.actor].Auto = 0; control.restoreAutoAfterAction = false; }
        if (control.command)
        {
            const auto command = *control.command;
            game.presentationEvents.emplace_back(BattleCommandResolvedEvent{control.actor, command,
                command.item >= 0 && command.item < s.ItemCount && s.Ritem[command.item].ItemType == 3,
                std::move(control.before), CaptureBattleImages(s)});
            control.command.reset();
        }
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

bool AdvanceBattleAttack(GameRuntime& game)
{
    auto& s = game.state;
    if (!s.battleAttack || s.scriptContinuation.frames.size() > s.battleAttack->scriptDepth) return false;
    auto& attack = *s.battleAttack;
    auto& role = s.Rrole[s.Brole[attack.actor].rnum];
    const auto& rules = BattleRules(game);
    switch (attack.stage)
    {
    case BattleAttackStage::Strike:
        if (attack.strike >= rules.strikeCount(role)) { attack.stage = BattleAttackStage::Finish; return true; }
        {
            const int tier = rules.beginStrike(game, role, attack.slot, attack.level);
            if (s.Rmagic[attack.magic].Unknown[4] > 0) PushScriptFrame(game, s.Rmagic[attack.magic].Unknown[4]);
            else AttackAction(game, attack.actor, attack.magic, tier);
            attack.stage = BattleAttackStage::Return;
        }
        return true;
    case BattleAttackStage::Return:
        rules.finishStrike(game, role, attack.slot);
        ++attack.strike;
        attack.stage = BattleAttackStage::Strike;
        return true;
    case BattleAttackStage::Finish:
        rules.finishAttack(role);
        s.battleAttack.reset();
        return true;
    }
    return false;
}
