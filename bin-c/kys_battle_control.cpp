#include "kys_battle_control.h"
#include "kys_content.h"
#include "kys_queries.h"
#include "kys_text.h"
#include "kys_view.h"

#include <algorithm>
#include <cmath>

namespace kysppc
{

ActionResult validateBattleEntry(const BattleView& game, int battle)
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
        return role >= 0 && role < game.state.campaign.roleCount && x >= 0 && x < 64 && y >= 0 && y < 64;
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
            if (game.state.campaign.teamList[slot] >= 0)
            {
                selectable = true;
                if (!valid(game.state.campaign.teamList[slot], war.TeamX[slot], war.TeamY[slot])) return rejectAction("Invalid party battle participant");
            }
        if (!selectable) return rejectAction("No party members can enter this battle");
    }
    for (int slot = 0; slot < 20; ++slot)
        if (war.Enemy[slot] >= 0 && !valid(war.Enemy[slot], war.EnemyX[slot], war.EnemyY[slot]))
            return rejectAction("Invalid enemy battle participant");
    return {};
}

std::optional<BattleRosterDecision> queryBattleRoster(const BattleView& game)
{
    const auto& operation = game.state.battle.battleOperation;
    if (!operation || operation->stage != BattleOperationStage::Roster) return std::nullopt;
    BattleRosterDecision result{operation->decision};
    for (int slot = 0; slot < 6; ++slot)
    {
        const int role = game.state.campaign.teamList[slot];
        if (role >= 0 && role < game.state.campaign.roleCount)
            result.entries.push_back({slot, role, cp950toutf8(game.state.campaign.roles[role].Name, sizeof(game.state.campaign.roles[role].Name))});
    }
    return result;
}
ActionResult validateBattleRoster(const BattleView& game, const AnswerBattleRoster& answer)
{
    const auto roster = queryBattleRoster(game);
    if (!roster || roster->id != answer.decision) return rejectAction("No matching battle roster decision");
    int available = 0;
    for (const auto& entry : roster->entries) available |= 1 << entry.slot;
    if (!answer.mask || (answer.mask & ~available)) return rejectAction("Select at least one available party member");
    return {};
}

std::vector<BattleActorImage> captureBattleImages(BattleStateView state)
{
    std::vector<BattleActorImage> result;
    result.reserve(state.battle.battleRoleCount);
    for (int actor = 0; actor < state.battle.battleRoleCount; ++actor)
        result.push_back({state.battle.battleRoles[actor], state.campaign.roles[state.battle.battleRoles[actor].rnum]});
    return result;
}

ActionResult validateBattleCommand(const BattleView& game, const SubmitBattleAction& action)
{
    const auto& control = game.state.battle.battleControl;
    if (!control || control->stage != BattleControlStage::Command || control->decision != action.decision)
        return rejectAction("No matching pending battle turn");
    const auto info = evaluateBattleAction(game, control->actor, action.command);
    return info.available ? ActionResult{} : rejectAction(info.reason);
}

} // namespace kysppc
