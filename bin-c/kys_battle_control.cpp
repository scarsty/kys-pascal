#include "kys_operations.h"
#include "kys_runtime.h"
#include "kys_battle_control.h"
#include "kys_battle.h"
#include "kys_event.h"
#include "kys_text.h"
#include "kys_rules.h"
#include "kys_script.h"
#include <cstring>
#include <stdexcept>

namespace kysppc
{

ActionResult validateBattleEntry(const GameView& game, int battle)
{
    const auto& content = game.content;
    if (battle < 0 || battle >= static_cast<int>(content.battles.size())) return rejectAction("Invalid battle record");
    const auto& war = content.battles[battle];
    if (war.BFieldNum < 0 || war.BFieldNum > static_cast<int>(content.battleFieldOffsets.size()))
        return rejectAction("Invalid battle field");
    const int offset = war.BFieldNum ? content.battleFieldOffsets[war.BFieldNum - 1] : 0;
    if (offset < 0 || offset % 2 || static_cast<size_t>(offset / 2) + 8192 > content.battleFields.size())
        return rejectAction("Incomplete battle field");
    auto valid = [&](int role, int x, int y) {
        return role >= 0 && role < game.state.roleCount && x >= 0 && x < 64 && y >= 0 && y < 64;
    };
    bool fixedTeam = false;
    for (int slot = 0; slot < 6; ++slot)
    {
        if (war.AutoTeamMate[slot] >= 0)
        {
            fixedTeam = true;
            if (!valid(war.AutoTeamMate[slot], war.TeamX[slot], war.TeamY[slot])) return rejectAction("Invalid fixed battle participant");
        }
        if (war.TeamMate[slot] > 0 && !valid(war.TeamMate[slot], war.TeamX[slot], war.TeamY[slot] + 1))
            return rejectAction("Invalid additional battle participant");
    }
    if (!fixedTeam)
    {
        bool selectable = false;
        for (int slot = 0; slot < 6; ++slot)
            if (game.state.teamList[slot] >= 0)
            {
                selectable = true;
                if (!valid(game.state.teamList[slot], war.TeamX[slot], war.TeamY[slot])) return rejectAction("Invalid party battle participant");
            }
        if (!selectable) return rejectAction("No party members can enter this battle");
    }
    for (int slot = 0; slot < 20; ++slot)
        if (war.Enemy[slot] >= 0 && !valid(war.Enemy[slot], war.EnemyX[slot], war.EnemyY[slot]))
            return rejectAction("Invalid enemy battle participant");
    return {};
}

void beginBattleOperation(GameRuntime& game, int battle, int getexp, bool returnToScript, int winJump, int lossJump)
{
    if (game.state.battleOperation || game.state.battleControl) throw std::runtime_error("A battle is already active");
    const auto validation = validateBattleEntry(game, battle);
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

std::optional<BattleRosterDecision> queryBattleRoster(const GameView& game)
{
    const auto& operation = game.state.battleOperation;
    if (!operation || operation->stage != BattleOperationStage::Roster) return std::nullopt;
    BattleRosterDecision result{operation->decision};
    for (int slot = 0; slot < 6; ++slot)
    {
        const int role = game.state.teamList[slot];
        if (role >= 0 && role < game.state.roleCount)
            result.entries.push_back({slot, role, cp950toutf8(game.state.roles[role].Name, sizeof(game.state.roles[role].Name))});
    }
    return result;
}
ActionResult validateBattleRoster(const GameView& game, const AnswerBattleRoster& answer)
{
    const auto roster = queryBattleRoster(game);
    if (!roster || roster->id != answer.decision) return rejectAction("No matching battle roster decision");
    int available = 0;
    for (const auto& entry : roster->entries) available |= 1 << entry.slot;
    if (!answer.mask || (answer.mask & ~available)) return rejectAction("Select at least one available party member");
    return {};
}
ActionResult submitBattleRoster(GameRuntime& game, const AnswerBattleRoster& answer)
{
    const auto validation = validateBattleRoster(game, answer);
    if (!validation.accepted) return validation;
    auto& s = game.state;
    for (int slot = 0; slot < 6; ++slot)
        if (answer.mask & (1 << slot))
            initialBRole(game, {s.battleRoleCount++}, {s.teamList[slot]}, 0, {s.battleRecord.TeamX[slot], s.battleRecord.TeamY[slot]});
    for (int slot = 0; slot < 6; ++slot)
        if (s.battleRecord.TeamMate[slot] > 0 && !game.campaign.isPartyMember(s.battleRecord.TeamMate[slot]))
            initialBRole(game, {s.battleRoleCount++}, {s.battleRecord.TeamMate[slot]}, 0, {s.battleRecord.TeamX[slot], s.battleRecord.TeamY[slot] + 1});
    s.battleOperation->stage = BattleOperationStage::Enter;
    return {};
}

bool advanceBattleOperation(GameRuntime& game)
{
    auto& s = game.state;
    if (!s.battleOperation) return false;
    auto& operation = *s.battleOperation;
    switch (operation.stage)
    {
    case BattleOperationStage::Initialize:
        s.currentBattle = operation.battle;
        s.battleResult = 0;
        s.battleRound = 1;
        if (initialBField(game))
        {
            operation.decision = s.nextBattleDecision++;
            operation.stage = BattleOperationStage::Roster;
        }
        else operation.stage = BattleOperationStage::Enter;
        return true;
    case BattleOperationStage::Roster: return false;
    case BattleOperationStage::Enter:
        s.location = 2;
        for (int actor = 0; actor < s.battleRoleCount; ++actor) { s.battleRoles[actor].AutoMode = 1; s.battleRoles[actor].BHead = actor; }
        game.presentationEvents.emplace_back(BattleStartedEvent{s.currentBattle, s.battleRecord.MusicNum, s.semiRealTime == 1, captureBattleScene(game)});
        beginBattleControl(game.state);
        operation.stage = BattleOperationStage::Combat;
        return true;
    case BattleOperationStage::Combat:
        if (s.battleControl) return advanceBattleControl(game);
        operation.stage = BattleOperationStage::Restore;
        return true;
    case BattleOperationStage::Restore:
        restoreRoleStatus(game);
        operation.actor = 0;
        operation.stage = s.battleResult == 1 || (s.battleResult == 2 && operation.getexp != 0)
            ? BattleOperationStage::Experience : BattleOperationStage::Finish;
        return true;
    case BattleOperationStage::Experience:
        if (operation.actor < s.battleRoleCount) awardBattleExperience(game, operation.actor++);
        else { operation.actor = 0; operation.stage = BattleOperationStage::Levels; }
        return true;
    case BattleOperationStage::Levels:
        if (operation.actor >= s.battleRoleCount) { operation.actor = 0; operation.stage = BattleOperationStage::Books; }
        else if (!advanceBattleLevel(game, operation.actor)) ++operation.actor;
        return true;
    case BattleOperationStage::Books:
        if (operation.actor < s.battleRoleCount) advanceBattleBook(game, operation.actor++);
        else operation.stage = BattleOperationStage::Finish;
        return true;
    case BattleOperationStage::Finish:
        if (operation.returnToScript)
        {
            if (!operation.scriptDepth || s.scriptContinuation.frames.size() != operation.scriptDepth)
                throw std::runtime_error("Battle lost its waiting script frame");
            s.scriptContinuation.frames.back().pc += s.battleResult == 1 ? operation.winJump : operation.lossJump;
        }
        game.presentationEvents.emplace_back(BattleFinishedEvent{s.battleResult,
            s.currentScene >= 0 ? s.scenes[s.currentScene].EntranceMusic : -1});
        s.location = 1;
        s.battleOperation.reset();
        return true;
    }
    return false;
}

std::vector<BattleActorImage> captureBattleImages(const GameStateView& state)
{
    std::vector<BattleActorImage> result;
    result.reserve(state.battleRoleCount);
    for (int actor = 0; actor < state.battleRoleCount; ++actor)
        result.push_back({state.battleRoles[actor], state.roles[state.battleRoles[actor].rnum]});
    return result;
}
BattleSceneImage captureBattleScene(GameRuntime& game)
{
    const auto& state = game.state;
    auto map = game.derived.battlePresentationMap.lock();
    if (!map || std::memcmp(map->tiles, state.battleField, sizeof(map->tiles)) != 0)
    {
        auto captured = std::make_shared<BattleMapImage>();
        std::memcpy(captured->tiles, state.battleField, sizeof(captured->tiles));
        map = std::move(captured);
        game.derived.battlePresentationMap = map;
    }
    return {state.battleCursorX, state.battleCursorY, state.battleAimX, state.battleAimY, captureBattleImages(state), std::move(map), state.semiRealTime == 1};
}
void beginBattleControl(GameLiveState& state)
{
    if (state.battleRoleCount <= 0) throw std::runtime_error("Battle has no participants");
    state.battleCursorX = state.battleRoles[0].X;
    state.battleCursorY = state.battleRoles[0].Y;
    state.battleControl = BattleControlContinuation{};
}
ActionResult interruptBattleAuto(GameLiveState& state)
{
    if (!state.battleControl) return rejectAction("No active battle controller");
    state.battleControl->interruptAuto = true;
    return {};
}
ActionResult validateBattleCommand(const GameView& game, const SubmitBattleAction& action)
{
    const auto& control = game.state.battleControl;
    if (!control || control->stage != BattleControlStage::Command || control->decision != action.decision)
        return rejectAction("No matching pending battle turn");
    const auto info = evaluateBattleAction(game, control->actor, action.command);
    return info.available ? ActionResult{} : rejectAction(info.reason);
}
ActionResult submitBattleCommand(GameRuntime& game, const SubmitBattleAction& action)
{
    auto validation = validateBattleCommand(game, action);
    if (!validation.accepted) return validation;
    auto& control = *game.state.battleControl;
    auto& actor = game.state.battleRoles[control.actor];
    control.command = action.command;
    control.before = captureBattleImages(game.state);
    ActionResult result;
    if (action.command.action == BattleAction::Cancel)
    {
        if (control.turnStart.rnum == actor.rnum)
        {
            game.state.battleField[2][actor.X][actor.Y] = -1;
            actor = control.turnStart;
            game.state.battleField[2][actor.X][actor.Y] = control.actor;
        }
        result.status = ActionStatus::Canceled;
    }
    else result = executeBattleCommand(game, control.actor, action.command);
    if (result.accepted) control.stage = BattleControlStage::AfterAction;
    return result;
}
bool advanceBattleControl(GameRuntime& game)
{
    auto& s = game.state;
    if (!s.battleControl) return false;
    auto& control = *s.battleControl;
    switch (control.stage)
    {
    case BattleControlStage::Cycle:
        calMoveAbility(game);
        if (s.semiRealTime == 0) reArrangeBRole(game);
        clearDeadRolePic(game);
        for (int actor = 0; actor < s.battleRoleCount; ++actor) { s.battleRoles[actor].Acted = 0; s.battleRoles[actor].ShowNumber = 0; }
        std::memset(s.battleField[4], 0, sizeof(s.battleField[4]));
        control.actor = 0;
        control.stage = s.semiRealTime == 1 ? BattleControlStage::Progress : BattleControlStage::Actor;
        return true;
    case BattleControlStage::Progress:
        // One original progress scan is a bounded unit; work budgets do not
        // change the scheduler's clock or skip slower participants.
        for (int actor = 0; actor < s.battleRoleCount; ++actor)
        {
            s.battleRoles[actor].RealProgress += s.battleRoles[actor].RealSpeed;
            if (s.battleRoles[actor].RealProgress >= 10000)
            {
                s.battleRoles[actor].RealProgress -= 10000;
                control.actor = actor;
                control.stage = BattleControlStage::Actor;
                break;
            }
        }
        if (control.stage == BattleControlStage::Progress)
            game.presentationEvents.emplace_back(BattleProgressEvent{captureBattleScene(game)});
        return true;
    case BattleControlStage::Actor:
    {
        if (control.actor >= s.battleRoleCount || s.battleResult != 0) { control.stage = BattleControlStage::RoundEnd; return true; }
        s.x50[28005] = control.actor;
        auto& actor = s.battleRoles[control.actor];
        if (control.interruptAuto) { actor.Auto = 0; control.interruptAuto = false; }
        if (actor.Dead) { actor.Acted = 1; control.stage = BattleControlStage::AfterAction; return true; }
        s.battleCursorX = actor.X; s.battleCursorY = actor.Y;
        if (actor.Team == 0 && actor.Auto == 0)
        {
            if (actor.Acted == 0) control.turnStart = actor;
            control.decision = s.nextBattleDecision++;
            control.stage = BattleControlStage::Command;
        }
        else
        {
            control.command = BattleCommand{BattleAction::AiTurn};
            control.before = captureBattleImages(s);
            autoBattle(game, control.actor);
            actor.Acted = 1;
            control.stage = BattleControlStage::AfterAction;
        }
        return true;
    }
    case BattleControlStage::Command: return false;
    case BattleControlStage::AfterAction:
        if (control.restoreAutoAfterAction) { s.battleRoles[control.actor].Auto = 0; control.restoreAutoAfterAction = false; }
        if (control.command)
        {
            const auto command = *control.command;
            game.presentationEvents.emplace_back(BattleCommandResolvedEvent{control.actor, command,
                command.item >= 0 && command.item < s.itemCount && s.items[command.item].ItemType == 3,
                std::move(control.before), captureBattleImages(s)});
            control.command.reset();
        }
        clearDeadRolePic(game);
        s.battleResult = battleStatus(game.state);
        if (s.battleRoles[control.actor].Acted == 1)
        {
            ++control.actor;
            control.stage = s.semiRealTime == 1 ? BattleControlStage::RoundEnd : BattleControlStage::Actor;
        }
        else control.stage = BattleControlStage::Actor;
        return true;
    case BattleControlStage::RoundEnd:
        ++s.battleRound;
        calPoiHurtLife(game);
        if (s.battleResult == 0) control.stage = BattleControlStage::Cycle;
        else s.battleControl.reset();
        return true;
    }
    return false;
}

bool advanceBattleAttack(GameRuntime& game)
{
    auto& s = game.state;
    if (!s.battleAttack || s.scriptContinuation.frames.size() > s.battleAttack->scriptDepth) return false;
    auto& attack = *s.battleAttack;
    auto& role = s.roles[s.battleRoles[attack.actor].rnum];
    const auto& rules = battleRules(game);
    switch (attack.stage)
    {
    case BattleAttackStage::Strike:
        if (attack.strike >= rules.strikeCount(role)) { attack.stage = BattleAttackStage::Finish; return true; }
        {
            const int tier = game.campaign.beginStrike(game, s.battleRoles[attack.actor].rnum, attack.slot, attack.level);
            if (s.magics[attack.magic].Unknown[4] > 0) pushScriptFrame(game, s.magics[attack.magic].Unknown[4]);
            else attackAction(game, attack.actor, attack.magic, tier);
            attack.stage = BattleAttackStage::Return;
        }
        return true;
    case BattleAttackStage::Return:
        game.campaign.finishStrike(game, s.battleRoles[attack.actor].rnum, attack.slot);
        ++attack.strike;
        attack.stage = BattleAttackStage::Strike;
        return true;
    case BattleAttackStage::Finish:
        game.campaign.finishAttack(game, s.battleRoles[attack.actor].rnum);
        s.battleAttack.reset();
        return true;
    }
    return false;
}

} // namespace kysppc
