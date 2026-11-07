#include "kys_operations.h"
#include "kys_battle_execution.h"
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

void BattleSystem::beginBattleOperation(BattleExecution& game, int battle, int getexp, bool returnToScript, int winJump, int lossJump)
{
    if (data_->battleOperation || data_->battleControl) throw std::runtime_error("A battle is already active");
    const auto validation = validateBattleEntry(game, battle);
    if (!validation.accepted) throw std::runtime_error(validation.reason);
    BattleOperationContinuation operation;
    operation.battle = battle;
    operation.getexp = getexp;
    operation.scriptDepth = game.scriptDepth;
    operation.returnToScript = returnToScript;
    operation.winJump = winJump;
    operation.lossJump = lossJump;
    data_->battleOperation = operation;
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
ActionResult BattleSystem::submitBattleRoster(BattleExecution& game, const AnswerBattleRoster& answer)
{
    const auto validation = validateBattleRoster(game, answer);
    if (!validation.accepted) return validation;
    for (int slot = 0; slot < 6; ++slot)
        if (answer.mask & (1 << slot))
            initialBRole(game, {data_->battleRoleCount++}, {game.state.teamList[slot]}, 0, {data_->battleRecord.TeamX[slot], data_->battleRecord.TeamY[slot]});
    for (int slot = 0; slot < 6; ++slot)
        if (data_->battleRecord.TeamMate[slot] > 0 && !game.campaign.isPartyMember(data_->battleRecord.TeamMate[slot]))
            initialBRole(game, {data_->battleRoleCount++}, {data_->battleRecord.TeamMate[slot]}, 0, {data_->battleRecord.TeamX[slot], data_->battleRecord.TeamY[slot] + 1});
    data_->battleOperation->stage = BattleOperationStage::Enter;
    return {};
}

bool BattleSystem::advanceBattleOperation(BattleExecution& game)
{
    if (!data_->battleOperation) return false;
    auto& operation = *data_->battleOperation;
    switch (operation.stage)
    {
    case BattleOperationStage::Initialize:
        data_->currentBattle = operation.battle;
        data_->battleResult = 0;
        data_->battleRound = 1;
        if (initialBField(game))
        {
            operation.decision = data_->nextBattleDecision++;
            operation.stage = BattleOperationStage::Roster;
        }
        else operation.stage = BattleOperationStage::Enter;
        return true;
    case BattleOperationStage::Roster: return false;
    case BattleOperationStage::Enter:
        game.transfer.location = 2;
        for (int actor = 0; actor < data_->battleRoleCount; ++actor) { data_->battleRoles[actor].AutoMode = 1; data_->battleRoles[actor].BHead = actor; }
        game.presentationEvents.emplace_back(BattleStartedEvent{data_->currentBattle, data_->battleRecord.MusicNum, game.state.semiRealTime == 1, captureBattleScene(game)});
        beginBattleControl();
        operation.stage = BattleOperationStage::Combat;
        return true;
    case BattleOperationStage::Combat:
        if (data_->battleControl) return advanceBattleControl(game);
        operation.stage = BattleOperationStage::Restore;
        return true;
    case BattleOperationStage::Restore:
        restoreRoleStatus(game);
        operation.actor = 0;
        operation.stage = data_->battleResult == 1 || (data_->battleResult == 2 && operation.getexp != 0)
            ? BattleOperationStage::Experience : BattleOperationStage::Finish;
        return true;
    case BattleOperationStage::Experience:
        if (operation.actor < data_->battleRoleCount) awardBattleExperience(game, operation.actor++);
        else { operation.actor = 0; operation.stage = BattleOperationStage::Levels; }
        return true;
    case BattleOperationStage::Levels:
        if (operation.actor >= data_->battleRoleCount) { operation.actor = 0; operation.stage = BattleOperationStage::Books; }
        else if (!advanceBattleLevel(game, operation.actor)) ++operation.actor;
        return true;
    case BattleOperationStage::Books:
        if (operation.actor < data_->battleRoleCount) advanceBattleBook(game, operation.actor++);
        else operation.stage = BattleOperationStage::Finish;
        return true;
    case BattleOperationStage::Finish:
        if (operation.returnToScript)
        {
            game.transfer.returned = BattleScriptReturn{operation.scriptDepth, data_->battleResult == 1, operation.winJump, operation.lossJump};
        }
        game.presentationEvents.emplace_back(BattleFinishedEvent{data_->battleResult,
            game.state.currentScene >= 0 ? game.state.scenes[game.state.currentScene].EntranceMusic : -1});
        game.transfer.location = 1;
        data_->battleOperation.reset();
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
BattleSceneImage BattleSystem::captureBattleScene(const GameView& game)
{
    const auto& state = game.state;
    BattleSceneImage image;
    image.cameraX = state.battleCursorX;
    image.cameraY = state.battleCursorY;
    image.aimX = state.battleAimX;
    image.aimY = state.battleAimY;
    image.actors = captureBattleImages(state);
    image.progress = state.semiRealTime == 1;
    image.map = state.battleRecord.BFieldNum;
    const auto& content = game.content;
    const int offset = image.map > 0 && image.map <= int(content.battleFieldOffsets.size()) ? content.battleFieldOffsets[image.map - 1] / 2 : 0;
    const size_t words = sizeof(BattleMapImage) / sizeof(int16_t);
    if (image.map < 0 || image.map >= int(content.battleFieldOffsets.size()) || offset < 0 || size_t(offset) + words > content.battleFields.size() || std::memcmp(content.battleFields.data() + offset, state.battleField, sizeof(BattleMapImage)) != 0)
    {
        auto terrain = std::make_unique<BattleMapImage>();
        std::memcpy(terrain->tiles, state.battleField, sizeof(terrain->tiles));
        image.terrain = std::move(terrain);
    }
    return image;
}
void BattleSystem::beginBattleControl()
{
    if (data_->battleRoleCount <= 0) throw std::runtime_error("Battle has no participants");
    data_->battleCursorX = data_->battleRoles[0].X;
    data_->battleCursorY = data_->battleRoles[0].Y;
    data_->battleControl = BattleControlContinuation{};
}
ActionResult BattleSystem::interruptBattleAuto()
{
    if (!data_->battleControl) return rejectAction("No active battle controller");
    data_->battleControl->interruptAuto = true;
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
ActionResult BattleSystem::submitBattleCommand(BattleExecution& game, const SubmitBattleAction& action)
{
    auto validation = validateBattleCommand(game, action);
    if (!validation.accepted) return validation;
    auto& control = *data_->battleControl;
    auto& actor = data_->battleRoles[control.actor];
    control.command = action.command;
    control.before = captureBattleImages(game.state);
    ActionResult result;
    if (action.command.action == BattleAction::Cancel)
    {
        if (control.turnStart.rnum == actor.rnum)
        {
            data_->battleField[2][actor.X][actor.Y] = -1;
            actor = control.turnStart;
            data_->battleField[2][actor.X][actor.Y] = control.actor;
        }
        result.status = ActionStatus::Canceled;
    }
    else result = executeBattleCommand(game, control.actor, action.command);
    if (result.accepted) control.stage = BattleControlStage::AfterAction;
    return result;
}
bool BattleSystem::advanceBattleControl(BattleExecution& game)
{
    if (!data_->battleControl) return false;
    auto& control = *data_->battleControl;
    switch (control.stage)
    {
    case BattleControlStage::Cycle:
        calMoveAbility(game);
        if (game.state.semiRealTime == 0) reArrangeBRole(game);
        clearDeadRolePic(game);
        for (int actor = 0; actor < data_->battleRoleCount; ++actor) { data_->battleRoles[actor].Acted = 0; data_->battleRoles[actor].ShowNumber = 0; }
        std::memset(data_->battleField[4], 0, sizeof(data_->battleField[4]));
        control.actor = 0;
        control.stage = game.state.semiRealTime == 1 ? BattleControlStage::Progress : BattleControlStage::Actor;
        return true;
    case BattleControlStage::Progress:
        // One original progress scan is a bounded unit; work budgets do not
        // change the scheduler's clock or skip slower participants.
        for (int actor = 0; actor < data_->battleRoleCount; ++actor)
        {
            data_->battleRoles[actor].RealProgress += data_->battleRoles[actor].RealSpeed;
            if (data_->battleRoles[actor].RealProgress >= 10000)
            {
                data_->battleRoles[actor].RealProgress -= 10000;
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
        if (control.actor >= data_->battleRoleCount || data_->battleResult != 0) { control.stage = BattleControlStage::RoundEnd; return true; }
        game.transfer.actor = control.actor;
        auto& actor = data_->battleRoles[control.actor];
        if (control.interruptAuto) { actor.Auto = 0; control.interruptAuto = false; }
        if (actor.Dead) { actor.Acted = 1; control.stage = BattleControlStage::AfterAction; return true; }
        data_->battleCursorX = actor.X; data_->battleCursorY = actor.Y;
        if (actor.Team == 0 && actor.Auto == 0)
        {
            if (actor.Acted == 0) control.turnStart = actor;
            control.decision = data_->nextBattleDecision++;
            control.stage = BattleControlStage::Command;
        }
        else
        {
            control.command = BattleCommand{BattleAction::AiTurn};
            control.before = captureBattleImages(game.state);
            autoBattle(game, control.actor);
            actor.Acted = 1;
            control.stage = BattleControlStage::AfterAction;
        }
        return true;
    }
    case BattleControlStage::Command: return false;
    case BattleControlStage::AfterAction:
        if (control.restoreAutoAfterAction) { data_->battleRoles[control.actor].Auto = 0; control.restoreAutoAfterAction = false; }
        if (control.command)
        {
            const auto command = *control.command;
            game.presentationEvents.emplace_back(BattleCommandResolvedEvent{control.actor, command,
                command.item >= 0 && command.item < game.state.itemCount && game.state.items[command.item].ItemType == 3,
                std::move(control.before), captureBattleImages(game.state)});
            control.command.reset();
        }
        clearDeadRolePic(game);
        data_->battleResult = battleStatus();
        if (data_->battleRoles[control.actor].Acted == 1)
        {
            ++control.actor;
            control.stage = game.state.semiRealTime == 1 ? BattleControlStage::RoundEnd : BattleControlStage::Actor;
        }
        else control.stage = BattleControlStage::Actor;
        return true;
    case BattleControlStage::RoundEnd:
        ++data_->battleRound;
        calPoiHurtLife(game);
        if (data_->battleResult == 0) control.stage = BattleControlStage::Cycle;
        else data_->battleControl.reset();
        return true;
    }
    return false;
}

bool BattleSystem::advanceBattleAttack(BattleExecution& game)
{
    if (!data_->battleAttack || game.scriptDepth > data_->battleAttack->scriptDepth) return false;
    auto& attack = *data_->battleAttack;
    auto& role = game.state.roles[data_->battleRoles[attack.actor].rnum];
    const auto& rules = battleRules(game);
    switch (attack.stage)
    {
    case BattleAttackStage::Strike:
        if (attack.strike >= rules.strikeCount(role)) { attack.stage = BattleAttackStage::Finish; return true; }
        {
            const int tier = game.campaign.beginStrike(game, data_->battleRoles[attack.actor].rnum, attack.slot, attack.level);
            if (game.state.magics[attack.magic].Unknown[4] > 0) game.transfer.script = ScriptInvocation{game.state.magics[attack.magic].Unknown[4]};
            else attackAction(game, attack.actor, attack.magic, tier);
            attack.stage = BattleAttackStage::Return;
        }
        return true;
    case BattleAttackStage::Return:
        game.campaign.finishStrike(game, data_->battleRoles[attack.actor].rnum, attack.slot);
        ++attack.strike;
        attack.stage = BattleAttackStage::Strike;
        return true;
    case BattleAttackStage::Finish:
        game.campaign.finishAttack(game, data_->battleRoles[attack.actor].rnum);
        data_->battleAttack.reset();
        return true;
    }
    return false;
}

} // namespace kysppc
