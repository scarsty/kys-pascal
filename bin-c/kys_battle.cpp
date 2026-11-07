#include "kys_operations.h"
#include "kys_queries.h"
#include "kys_battle_execution.h"
#include "kys_snapshot_fields.h"
#include "kys_text.h"
// kys_battle.cpp - 战斗系统实现
// 对应 kys_battle.pas

#include "kys_battle.h"
#include "kys_battle_control.h"
#include "kys_script.h"
#include "kys_event.h"
#include "kys_effects.h"
#include "kys_rules.h"
#include "mods/mod.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>
#include <vector>
#include <stdexcept>

namespace kysppc
{

bool BattleSystem::initialBField(BattleExecution& game)
{
    const auto validation = validateBattleEntry(game, data_->currentBattle);
    if (!validation.accepted) throw std::runtime_error(validation.reason);
    data_->battleRecord = game.content.battles[data_->currentBattle];
    const int field = data_->battleRecord.BFieldNum;
    const int offset = field ? game.content.battleFieldOffsets[field - 1] / 2 : 0;
    std::memcpy(data_->battleField[0], game.content.battleFields.data() + offset, 64 * 64 * 2 * sizeof(int16_t));

    for (int i1 = 0; i1 < 64; i1++)
    {
        for (int i2 = 0; i2 < 64; i2++)
        {
            data_->battleField[2][i1][i2] = -1;
        }
    }
    data_->battleRoleCount = 0;
    bool result = true;

    for (int i = 0; i < 6; i++)
    {
        int x = data_->battleRecord.TeamX[i], y = data_->battleRecord.TeamY[i];
        if (data_->battleRecord.AutoTeamMate[i] >= 0)
        {
            initialBRole(game, {data_->battleRoleCount}, {data_->battleRecord.AutoTeamMate[i]}, 0, {x, y});
            data_->battleRoleCount++;
        }
    }
    if (data_->battleRoleCount > 0)
    {
        result = false;
    }

    for (int i = 0; i < 20; i++)
    {
        int x = data_->battleRecord.EnemyX[i], y = data_->battleRecord.EnemyY[i];
        if (data_->battleRecord.Enemy[i] >= 0)
        {
            initialBRole(game, {data_->battleRoleCount}, {data_->battleRecord.Enemy[i]}, 1, {x, y});
            data_->battleRoleCount++;
        }
    }
    return result;
}

void BattleSystem::initialBRole(BattleExecution& game, BattleActorIndex actor, RoleId role, int team, BattlePosition position)
{
    const int i = actor.value, rnum = role.value, x = position.x, y = position.y;
    if (i < 0 || i >= 200)
    {
        return;
    }
    data_->battleRoles[i].rnum = rnum;
    data_->battleRoles[i].Team = team;
    data_->battleRoles[i].Y = y;
    data_->battleRoles[i].X = x;
    data_->battleRoles[i].Face = (team == 0) ? 2 : 1;
    data_->battleRoles[i].Dead = 0;
    data_->battleRoles[i].Step = 0;
    data_->battleRoles[i].Acted = 0;
    data_->battleRoles[i].ExpGot = 0;
    data_->battleRoles[i].Auto = 0;
    data_->battleRoles[i].RealSpeed = 0;
    data_->battleRoles[i].RealProgress = game.random.next() % 7000;
}

void BattleSystem::calMoveAbility(BattleExecution& game)
{
    for (int i = 0; i < data_->battleRoleCount; i++)
    {
        int rnum = data_->battleRoles[i].rnum;
        int addspeed = 0;
        if (game.state.roles[rnum].Equip[0] >= 0)
        {
            addspeed += game.state.items[game.state.roles[rnum].Equip[0]].AddSpeed;
        }
        if (game.state.roles[rnum].Equip[1] >= 0)
        {
            addspeed += game.state.items[game.state.roles[rnum].Equip[1]].AddSpeed;
        }
        data_->battleRoles[i].Step = (game.state.roles[rnum].Speed + addspeed) / 15;
        if (data_->battleRoles[i].Step > 15)
        {
            data_->battleRoles[i].Step = 15;
        }
        if (game.state.semiRealTime == 1)
        {
            data_->battleRoles[i].RealSpeed = (int)((game.state.roles[rnum].Speed + addspeed) / (log10((double)game.content.maxProList[44 - 43]) - 1)) - game.state.roles[rnum].Hurt / 10 - game.state.roles[rnum].Poison / 30;
            if (data_->battleRoles[i].RealSpeed > 200)
            {
                data_->battleRoles[i].RealSpeed = 200 + (data_->battleRoles[i].RealSpeed - 200) / 3;
            }
            if (data_->battleRoles[i].Step > 7)
            {
                data_->battleRoles[i].Step = 7;
            }
        }
    }
}

void BattleSystem::reArrangeBRole(BattleExecution& game)
{
    for (int i1 = 0; i1 < data_->battleRoleCount - 1; i1++)
    {
        for (int i2 = i1 + 1; i2 < data_->battleRoleCount; i2++)
        {
            // Keep the baseline tie-break draw order explicit across owner changes.
            const int leftTie = game.random.next() % 10;
            const int rightTie = game.random.next() % 10;
            if (game.state.roles[data_->battleRoles[i1].rnum].Speed * 10 + leftTie < game.state.roles[data_->battleRoles[i2].rnum].Speed * 10 + rightTie)
            {
                std::swap(data_->battleRoles[i1], data_->battleRoles[i2]);
            }
        }
    }
    for (int i1 = 0; i1 < 64; i1++)
    {
        for (int i2 = 0; i2 < 64; i2++)
        {
            data_->battleField[2][i1][i2] = -1;
        }
    }
    for (int i = 0; i < data_->battleRoleCount; i++)
    {
        data_->battleField[2][data_->battleRoles[i].X][data_->battleRoles[i].Y] = (data_->battleRoles[i].Dead == 0) ? i : -1;
    }
}

int BattleSystem::battleStatus()
{
    int sum0 = 0, sum1 = 0;
    for (int i = 0; i < data_->battleRoleCount; i++)
    {
        if (data_->battleRoles[i].Team == 0 && data_->battleRoles[i].Dead == 0)
        {
            sum0++;
        }
        if (data_->battleRoles[i].Team == 1 && data_->battleRoles[i].Dead == 0)
        {
            sum1++;
        }
    }
    if (sum0 > 0 && sum1 > 0)
    {
        return 0;
    }
    if (sum1 == 0)
    {
        return 1;
    }
    return 2;
}

bool BattleSystem::moveBattleActor(BattleExecution& game, int bnum)
{
    bool result = abs(data_->battleAimX - data_->battleCursorX) + abs(data_->battleAimY - data_->battleCursorY) > 0;
    if (data_->battleField[3][data_->battleAimX][data_->battleAimY] > 0)
    {
        int xinc[] = { 0, 1, -1, 0, 0 }, yinc[] = { 0, 0, 0, 1, -1 };
        int16_t linebx[4097], lineby[4097];
        linebx[0] = data_->battleCursorX;
        lineby[0] = data_->battleCursorY;
        linebx[data_->battleField[3][data_->battleAimX][data_->battleAimY]] = data_->battleAimX;
        lineby[data_->battleField[3][data_->battleAimX][data_->battleAimY]] = data_->battleAimY;
        int a = data_->battleField[3][data_->battleAimX][data_->battleAimY] - 1;
        while (a >= 0)
        {
            bool seekError = true;
            for (int i = 1; i <= 4; i++)
            {
                int tx = linebx[a + 1] + xinc[i], ty = lineby[a + 1] + yinc[i];
                if (tx >= 0 && tx < 64 && ty >= 0 && ty < 64 && data_->battleField[3][tx][ty] == data_->battleField[3][linebx[a + 1]][lineby[a + 1]] - 1)
                {
                    linebx[a] = tx;
                    lineby[a] = ty;
                    seekError = false;
                    // Equal-distance paths may enter an enemy's adjacency.
                    // Prefer a predecessor that can be traversed without
                    // stopping, as in Pascal MoveAmination.
                    if (data_->battleField[7][tx][ty] == 0 || (data_->battleField[7][tx][ty] == 1 && tx == data_->battleAimX && ty == data_->battleAimY))
                    {
                        break;
                    }
                }
            }
            if (seekError)
            {
                return false;
            }
            a--;
        }
        BattleMovementEvent movement{bnum, {{data_->battleCursorX, data_->battleCursorY}}, captureBattleScene(game)};
        int j = 1;
        while (true)
        {
            if (data_->battleRoles[bnum].Step == 0 || (data_->battleCursorX == data_->battleAimX && data_->battleCursorY == data_->battleAimY))
            {
                break;
            }
            if (linebx[j] > data_->battleCursorX && lineby[j] == data_->battleCursorY)
            {
                data_->battleRoles[bnum].Face = 3;
            }
            else if (linebx[j] < data_->battleCursorX && lineby[j] == data_->battleCursorY)
            {
                data_->battleRoles[bnum].Face = 0;
            }
            else if (linebx[j] == data_->battleCursorX && lineby[j] < data_->battleCursorY)
            {
                data_->battleRoles[bnum].Face = 2;
            }
            else
            {
                data_->battleRoles[bnum].Face = 1;
            }
            if (data_->battleField[2][data_->battleCursorX][data_->battleCursorY] == bnum)
            {
                data_->battleField[2][data_->battleCursorX][data_->battleCursorY] = -1;
            }
            data_->battleCursorX = linebx[j];
            data_->battleCursorY = lineby[j];
            if (data_->battleField[2][data_->battleCursorX][data_->battleCursorY] == -1)
            {
                data_->battleField[2][data_->battleCursorX][data_->battleCursorY] = bnum;
            }
            j++;
            data_->battleRoles[bnum].Step--;
            movement.path.push_back({data_->battleCursorX, data_->battleCursorY});
        }
        data_->battleRoles[bnum].X = data_->battleCursorX;
        data_->battleRoles[bnum].Y = data_->battleCursorY;
        data_->battleField[2][data_->battleCursorX][data_->battleCursorY] = bnum;
        data_->battleRoles[bnum].Acted = 2;
        game.presentationEvents.emplace_back(std::move(movement));
    }
    return result;
}

void BattleSystem::calCanSelect(const GameStateView& state, int bnum, BattleSelectionMode mode, int step)
{
    auto selection = buildBattleSelection(state, bnum, mode, step);
    std::memcpy(data_->battleField[3], selection.distance, sizeof(selection.distance));
    if (mode == BattleSelectionMode::Movement)
    {
        std::memcpy(data_->battleField[6], selection.initialRange, sizeof(selection.initialRange));
        std::memcpy(data_->battleField[7], selection.adjacent, sizeof(selection.adjacent));
    }
}

void BattleSystem::beginBattleAttack(size_t scriptDepth, int bnum, int i, int mnum, int level)
{
    int rnum = data_->battleRoles[bnum].rnum;
    if (i < 0 || i >= 10 || data_->battleRoles[bnum].Acted != 1)
    {
        return;
    }
    if (data_->battleAttack) throw std::runtime_error("A battle attack is already executing");
    data_->battleAttack = BattleAttackContinuation{bnum, i, mnum, level, 0,
        scriptDepth, BattleAttackStage::Strike};
}

void BattleSystem::attackAction(BattleExecution& game, int bnum, int mnum, int level)
{
    emitBattleCaption(game, mnum);
    prepareBattleActionAnimation(game, bnum, game.state.magics[mnum].MagicType, mnum);
    emitBattleEffect(game, bnum, game.state.magics[mnum].AmiNum);
    calHurtRole(game, bnum, mnum, level);
    emitBattleNumbers(game, game.state.magics[mnum].HurtType);
}

void BattleSystem::emitBattleCaption(BattleExecution& game, int record, int mode)
{
    const auto text = mode == 1 ? cp950toutf8(game.state.items[record].Name, sizeof(game.state.items[record].Name))
        : cp950toutf8(game.state.magics[record].Name, sizeof(game.state.magics[record].Name));
    game.presentationEvents.emplace_back(BattleCaptionEvent{captureBattleScene(game), text});
}

void BattleSystem::setAnimationPosition(BattleExecution& game, int mode, int step, int range)
{
    setAnimationPosition2(game.state, data_->battleCursorX, data_->battleCursorY, data_->battleAimX, data_->battleAimY, mode, step, range);
}

void BattleSystem::setAnimationPosition2(const GameStateView& state, int bx1, int by1, int ax1, int ay1, int mode, int step, int range)
{
    const auto mask = buildBattleEffectMask(state, bx1, by1, ax1, ay1, mode, step, range);
    std::memcpy(data_->battleField[4], mask.cells, sizeof(mask.cells));
}

void BattleSystem::emitBattleEffect(BattleExecution& game, int actor, int effect, int forTeam)
{
    data_->battleRoles[actor].Pic = 0;
    if (effect < 0 || effect >= std::size(game.content.effectList)) return;
    BattleEffectEvent event{captureBattleScene(game), actor, effect, forTeam};
    for (int x = 0; x < 64; ++x)
        for (int y = 0; y < 64; ++y)
            if (data_->battleField[4][x][y] > 0) event.cells.push_back({x, y, data_->battleField[4][x][y]});
    game.presentationEvents.emplace_back(std::move(event));
}

void BattleSystem::calHurtRole(BattleExecution& game, int bnum, int mnum, int level)
{
    battleRules(game).resolveMagic(game, bnum, mnum, level);
}

int BattleSystem::calHurtValue(BattleExecution& game, int bnum1, int bnum2, int mnum, int level)
{
    return battleRules(game).hpDamage(game, bnum1, bnum2, mnum, level);
}

int BattleSystem::calHurtValue2(BattleExecution& game, int bnum1, int bnum2, int mnum, int level)
{
    int result = calHurtValue(game, bnum1, bnum2, mnum, level);
    if (result >= game.state.roles[data_->battleRoles[bnum2].rnum].CurrentHP)
    {
        result = result * 3 / 2;
    }
    if (game.state.magics[mnum].HurtType == 1)
    {
        result = game.state.magics[mnum].HurtMP[level - 1] * 3 / 2;
    }
    return result;
}

void BattleSystem::emitBattleNumbers(BattleExecution& game, int mode)
{
    game.presentationEvents.emplace_back(BattleNumbersEvent{captureBattleScene(game), mode});
    for (int actor = 0; actor < data_->battleRoleCount; ++actor) data_->battleRoles[actor].ShowNumber = -1;
}

void BattleSystem::calPoiHurtLife(BattleExecution& game)
{
    for (int i = 0; i < data_->battleRoleCount; ++i)
    {
        data_->battleRoles[i].ShowNumber = -1;
        battleRules(game).roundEnd(game, i);
    }
}

void BattleSystem::clearDeadRolePic(BattleExecution& game)
{
    // Pascal: 先检查是否有HP<=0的存活角色需要播放撤退效果
    bool needeffect = false;
    for (int i = 0; i < data_->battleRoleCount; i++)
    {
        if (game.state.roles[data_->battleRoles[i].rnum].CurrentHP <= 0 && data_->battleRoles[i].Dead == 0)
        {
            needeffect = true;
            break;
        }
    }
    if (needeffect) game.presentationEvents.emplace_back(BattleDeathsEvent{captureBattleScene(game)});
    // 设置Dead并清除位置
    for (int i = 0; i < data_->battleRoleCount; i++)
    {
        if (game.state.roles[data_->battleRoles[i].rnum].CurrentHP <= 0)
        {
            data_->battleRoles[i].Dead = 1;
            data_->battleField[2][data_->battleRoles[i].X][data_->battleRoles[i].Y] = -1;
        }
    }
    // 刷新BField[2]
    for (int i = 0; i < data_->battleRoleCount; i++)
    {
        if (data_->battleRoles[i].Dead == 0)
        {
            data_->battleField[2][data_->battleRoles[i].X][data_->battleRoles[i].Y] = i;
        }
    }
}

void BattleSystem::wait(int bnum)
{
    data_->battleRoles[bnum].Acted = 0;
    data_->battleRoles[data_->battleRoleCount] = data_->battleRoles[bnum];

    for (int i = bnum; i < data_->battleRoleCount; i++)
    {
        data_->battleRoles[i] = data_->battleRoles[i + 1];
    }

    for (int i = 0; i < data_->battleRoleCount; i++)
    {
        if (data_->battleRoles[i].Dead == 0)
        {
            data_->battleField[2][data_->battleRoles[i].X][data_->battleRoles[i].Y] = i;
        }
        else
        {
            data_->battleField[2][data_->battleRoles[i].X][data_->battleRoles[i].Y] = -1;
        }
    }
}

void BattleSystem::restoreRoleStatus(BattleExecution& game)
{
    for (int i = 0; i < data_->battleRoleCount; i++)
    {
        int rnum = data_->battleRoles[i].rnum;
        // 我方恢复部分生命、内力；敌方恢复全部
        if (data_->battleRoles[i].Team == 0)
        {
            game.campaign.setRoleStat(rnum, RoleStat::CurrentHP, game.state.roles[rnum].CurrentHP + game.state.roles[rnum].MaxHP / 2);
            if (game.state.roles[rnum].CurrentHP <= 0)
            {
                game.campaign.setRoleStat(rnum, RoleStat::CurrentHP, 1);
            }
            if (game.state.roles[rnum].CurrentHP > game.state.roles[rnum].MaxHP)
            {
                game.campaign.setRoleStat(rnum, RoleStat::CurrentHP, game.state.roles[rnum].MaxHP);
            }
            game.campaign.setRoleStat(rnum, RoleStat::CurrentMP, game.state.roles[rnum].CurrentMP + game.state.roles[rnum].MaxMP / 20);
            if (game.state.roles[rnum].CurrentMP > game.state.roles[rnum].MaxMP)
            {
                game.campaign.setRoleStat(rnum, RoleStat::CurrentMP, game.state.roles[rnum].MaxMP);
            }
            game.campaign.setRoleStat(rnum, RoleStat::PhyPower, game.state.roles[rnum].PhyPower + game.content.maxPhysicalPower / 10);
            if (game.state.roles[rnum].PhyPower > game.content.maxPhysicalPower)
            {
                game.campaign.setRoleStat(rnum, RoleStat::PhyPower, game.content.maxPhysicalPower);
            }
        }
        else
        {
            game.campaign.setRoleStat(rnum, RoleStat::Hurt, 0);
            game.campaign.setRoleStat(rnum, RoleStat::Poison, 0);
            game.campaign.setRoleStat(rnum, RoleStat::CurrentHP, game.state.roles[rnum].MaxHP);
            game.campaign.setRoleStat(rnum, RoleStat::CurrentMP, game.state.roles[rnum].MaxMP);
            game.campaign.setRoleStat(rnum, RoleStat::PhyPower, game.content.maxPhysicalPower * 9 / 10);
        }
    }
}

void BattleSystem::awardBattleExperience(BattleExecution& game, int i)
{
    const int pmax = 65535;
    const int amount = calRNum(game.state, 0);
    int rnum = data_->battleRoles[i].rnum;
    int basicvalue = data_->battleRoles[i].ExpGot;
    int p = std::min(game.state.roles[rnum].Exp + basicvalue, pmax);
    game.campaign.setRoleStat(rnum, RoleStat::Exp, p);
    p = std::min(game.state.roles[rnum].ExpForBook + basicvalue / 5 * 4, pmax);
    game.campaign.setRoleStat(rnum, RoleStat::ExpForBook, p);
    p = std::min(game.state.roles[rnum].ExpForMakeItem + basicvalue / 5 * 3, pmax);
    game.campaign.setRoleStat(rnum, RoleStat::ExpForMakeItem, p);

    if (amount > 0)
    {
        basicvalue = data_->battleRecord.ExpGot / amount;
    }
    else
    {
        basicvalue = 0;
    }
    basicvalue = (int)(basicvalue * game.state.expRate);
    if (data_->battleRoles[i].Team == 0 && data_->battleRoles[i].Dead == 0)
    {
        p = std::min(game.state.roles[rnum].Exp + basicvalue, pmax);
        game.campaign.setRoleStat(rnum, RoleStat::Exp, p);
        p = std::min(game.state.roles[rnum].ExpForBook + basicvalue / 5 * 4, pmax);
        game.campaign.setRoleStat(rnum, RoleStat::ExpForBook, p);
        p = std::min(game.state.roles[rnum].ExpForMakeItem + basicvalue / 5 * 3, pmax);
        game.campaign.setRoleStat(rnum, RoleStat::ExpForMakeItem, p);
        game.presentationEvents.emplace_back(RoleProgressEvent{RoleProgressKind::Experience, rnum,
            game.state.roles[rnum], data_->battleRoles[i].ExpGot + basicvalue});
    }
}

bool BattleSystem::advanceBattleLevel(BattleExecution& game, int actor)
{
    const int role = data_->battleRoles[actor].rnum;
    const int levels = game.campaign.advanceRoleLevels(game, role);
    if (levels > 0 && data_->battleRoles[actor].Team == 0)
        game.presentationEvents.emplace_back(RoleProgressEvent{RoleProgressKind::Level, role, game.state.roles[role], levels});
    return levels > 0;
}

void BattleSystem::advanceBattleBook(BattleExecution& game, int i)
{
    int rnum = data_->battleRoles[i].rnum;
    int inum = game.state.roles[rnum].PracticeBook;
    if (inum < 0)
    {
        return;
    }
    int mnum = game.state.items[inum].Magic;
    int mlevel = 0;
    if (mnum > 0)
    {
        for (int m = 0; m < 10; m++)
        {
            if (game.state.roles[rnum].Magic[m] == mnum)
            {
                mlevel = game.state.roles[rnum].MagLevel[m] / 100 + 1;
                break;
            }
        }
    }
    int ap = 7 - game.state.roles[rnum].Aptitude / 15;
    int times = 0;
    // 如果可以练出武功则计算次数
    if (mnum > 0)
    {
        int p = 0;
        while (mlevel < 10)
        {
            int needexp = mlevel * game.state.items[inum].NeedExp * ap;
            if (mlevel == 0)
            {
                needexp = game.state.items[inum].NeedExp * ap;
            }
            if (game.state.roles[rnum].ExpForBook >= needexp && mlevel < 10)
            {
                game.campaign.changeRoleStat(rnum, RoleStat::ExpForBook, -(needexp));
                game.campaign.learnMagic(rnum, mnum);
                mlevel++;
                times++;
            }
            else
            {
                break;
            }
            p++;
            if (p >= 10 || mlevel > 10)
            {
                break;
            }
        }
        if (times > 0)
        {
            const auto before = game.state.roles[rnum];
            game.campaign.applyItem(rnum, inum, times);
            game.presentationEvents.emplace_back(RoleProgressEvent{RoleProgressKind::Practice, rnum,
                game.state.roles[rnum], times, cp950toutf8(game.state.items[inum].Name, sizeof(game.state.items[inum].Name)), before});
        }
    }
    else
    {
        // 无武功的书：直接消耗经验吃
        int needexp_val = std::max(1, game.state.items[inum].NeedExp * ap);
        times = game.state.roles[rnum].ExpForBook / needexp_val;
        if (times > 0)
        {
            const auto before = game.state.roles[rnum];
            int actual = game.campaign.applyItem(rnum, inum, times);
            game.presentationEvents.emplace_back(RoleProgressEvent{RoleProgressKind::Practice, rnum,
                game.state.roles[rnum], actual, cp950toutf8(game.state.items[inum].Name, sizeof(game.state.items[inum].Name)), before});
            game.campaign.changeRoleStat(rnum, RoleStat::ExpForBook, -(game.state.items[inum].NeedExp * ap * actual));
        }
    }
    // 是否能够炼出物品
    if (game.state.roles[rnum].ExpForMakeItem >= game.state.items[inum].NeedExpForItem
        && game.state.items[inum].NeedExpForItem > 0
        && data_->battleRoles[i].Team == 0)
    {
        int p2 = 0;
        for (int i2 = 0; i2 < 5; i2++)
        {
            if (game.state.items[inum].GetItem[i2] >= 0)
            {
                p2++;
            }
        }
        p2 = game.random.next() % std::max(1, p2);
        int needitem = game.state.items[inum].NeedMaterial;
        if (game.state.items[inum].GetItem[p2] >= 0)
        {
            int needitemamount = game.state.items[inum].NeedMatAmount[p2];
            int itemamount = 0;
            for (int i2 = 0; i2 < game.content.maxItemAmount; i2++)
            {
                if (game.state.inventory[i2].Number == needitem)
                {
                    itemamount = game.state.inventory[i2].Amount;
                    break;
                }
            }
            if (needitemamount <= itemamount)
            {
                const int item = game.state.items[inum].GetItem[p2];
                const int quantity = 1 + game.random.next() % 5;
                game.campaign.changeItemQuantity(item, quantity);
                game.presentationEvents.emplace_back(RoleProgressEvent{RoleProgressKind::Crafted, rnum,
                    game.state.roles[rnum], quantity, cp950toutf8(game.state.items[item].Name, sizeof(game.state.items[item].Name))});
                game.campaign.changeItemQuantity(needitem, -needitemamount);
                game.campaign.setRoleStat(rnum, RoleStat::ExpForMakeItem, 0);
            }
        }
    }
}

int calRNum(const GameStateView& state, int team)
{
    int cnt = 0;
    for (int i = 0; i < state.battleRoleCount; i++)
    {
        if (state.battleRoles[i].Team == team && state.battleRoles[i].Dead == 0)
        {
            cnt++;
        }
    }
    return cnt;
}

void BattleSystem::prepareBattleActionAnimation(BattleExecution& game, int bnum, int mode, int mnum)
{
    if (mode < 0 || mode >= 5) throw std::runtime_error("Invalid battle animation mode");
    int rnum = data_->battleRoles[bnum].rnum;

    // 方向至少朝向一个将被打中的敌人
    int ax1 = data_->battleAimX, ay1 = data_->battleAimY;
    for (int i = 0; i < data_->battleRoleCount; i++)
    {
        if (data_->battleRoles[i].Team != data_->battleRoles[bnum].Team && data_->battleRoles[i].Dead == 0 && data_->battleField[4][data_->battleRoles[i].X][data_->battleRoles[i].Y] > 0)
        {
            ax1 = data_->battleRoles[i].X;
            ay1 = data_->battleRoles[i].Y;
            break;
        }
    }
    int d1 = ax1 - data_->battleCursorX, d2 = ay1 - data_->battleCursorY;
    int dm = abs(d1) - abs(d2);
    if (d1 != 0 || d2 != 0)
    {
        if (dm >= 0)
        {
            if (d1 < 0)
            {
                data_->battleRoles[bnum].Face = 0;
            }
            else
            {
                data_->battleRoles[bnum].Face = 3;
            }
        }
        else
        {
            if (d2 < 0)
            {
                data_->battleRoles[bnum].Face = 2;
            }
            else
            {
                data_->battleRoles[bnum].Face = 1;
            }
        }
    }

    if (game.state.roles[rnum].AmiFrameNum[mode] > 0)
    {
        int beginPic = 0;
        for (int i = 0; i < 5; i++)
        {
            if (i >= mode)
            {
                break;
            }
            beginPic += game.state.roles[rnum].AmiFrameNum[i] * 4;
        }
        beginPic += data_->battleRoles[bnum].Face * game.state.roles[rnum].AmiFrameNum[mode];
        int endPic = beginPic + game.state.roles[rnum].AmiFrameNum[mode] - 1;
        if (beginPic < 0 || beginPic > endPic)
        {
            beginPic = 0;
            endPic = 0;
        }

        data_->battleRoles[bnum].Pic = endPic;
        game.presentationEvents.emplace_back(BattleActionAnimationEvent{captureBattleScene(game), bnum, beginPic, endPic,
            beginPic + game.state.roles[rnum].SoundDelay[mode] - 1, mnum >= 0 ? game.state.magics[mnum].SoundNum : -1});
    }
}

void BattleSystem::usePoison(BattleExecution& game, int bnum, bool targeted)
{
    int rnum = data_->battleRoles[bnum].rnum;
    int poi = game.state.roles[rnum].UsePoi;
    int step = poi / 15 + 1;
    if (step > 15)
    {
        step = 15;
    }
    calCanSelect(game.state, bnum, BattleSelectionMode::TargetInRange, step);
    bool select = targeted;
    if (!targeted)
    {
        // AI选择: 选防毒最低且未满毒的敌人
        int minDefPoi = 99;
        for (int i = 0; i < data_->battleRoleCount; i++)
        {
            if (data_->battleRoles[i].Dead == 0 && data_->battleRoles[i].Team != data_->battleRoles[bnum].Team)
            {
                if (game.state.roles[data_->battleRoles[i].rnum].DefPoi <= minDefPoi && game.state.roles[data_->battleRoles[i].rnum].Poison < 99 && data_->battleField[3][data_->battleRoles[i].X][data_->battleRoles[i].Y] >= 0)
                {
                    minDefPoi = game.state.roles[data_->battleRoles[i].rnum].DefPoi;
                    select = true;
                    data_->battleAimX = data_->battleRoles[i].X;
                    data_->battleAimY = data_->battleRoles[i].Y;
                }
            }
        }
    }
    if (data_->battleField[2][data_->battleAimX][data_->battleAimY] >= 0 && select)
    {
        data_->battleRoles[bnum].Acted = 1;
        game.campaign.paySkillCost(game, rnum, BattleSkill::Poison);
        int bnum1 = data_->battleField[2][data_->battleAimX][data_->battleAimY];
        if (data_->battleRoles[bnum1].Team != data_->battleRoles[bnum].Team)
        {
            int rnum1 = data_->battleRoles[bnum1].rnum;
            int addpoi = game.campaign.poison(game, rnum, rnum1);
            battleRules(game).awardSkillExperience(game, bnum, bnum1, addpoi);
            data_->battleRoles[bnum1].ShowNumber = addpoi;
            setAnimationPosition(game, 0, 0);
            prepareBattleActionAnimation(game, bnum, 0);
            emitBattleEffect(game, bnum, 30, 0);
            emitBattleNumbers(game, 2);
        }
    }
}

void BattleSystem::medicine(BattleExecution& game, int bnum, bool targeted)
{
    int rnum = data_->battleRoles[bnum].rnum;
    int med = game.state.roles[rnum].Medicine;
    int step = med / 15 + 1;
    if (step > 15)
    {
        step = 15;
    }
    calCanSelect(game.state, bnum, BattleSelectionMode::TargetInRange, step);
    bool select = targeted;
    if (!targeted)
    {
        if (data_->battleField[3][data_->battleAimX][data_->battleAimY] >= 0)
        {
            select = true;
        }
    }
    if (data_->battleField[2][data_->battleAimX][data_->battleAimY] >= 0 && select)
    {
        data_->battleRoles[bnum].Acted = 1;
        game.campaign.paySkillCost(game, rnum, BattleSkill::Medicine);
        int bnum1 = data_->battleField[2][data_->battleAimX][data_->battleAimY];
        if (data_->battleRoles[bnum1].Team == data_->battleRoles[bnum].Team)
        {
            int rnum1 = data_->battleRoles[bnum1].rnum;
            int addlife = effectMedcine(game, rnum, rnum1);
            data_->battleRoles[bnum1].ShowNumber = addlife;
            battleRules(game).awardSkillExperience(game, bnum, bnum1, addlife);
            setAnimationPosition(game, 0, 0);
            prepareBattleActionAnimation(game, bnum, 0);
            emitBattleEffect(game, bnum, 0, 1);
            emitBattleNumbers(game, 3);
        }
    }
}

void BattleSystem::medPoison(BattleExecution& game, int bnum, bool targeted)
{
    int rnum = data_->battleRoles[bnum].rnum;
    int medpoi = game.state.roles[rnum].MedPoi;
    int step = medpoi / 15 + 1;
    if (step > 15)
    {
        step = 15;
    }
    calCanSelect(game.state, bnum, BattleSelectionMode::TargetInRange, step);
    bool select = targeted;
    if (!targeted)
    {
        if (data_->battleField[3][data_->battleAimX][data_->battleAimY] >= 0)
        {
            select = true;
        }
    }
    if (data_->battleField[2][data_->battleAimX][data_->battleAimY] >= 0 && select)
    {
        data_->battleRoles[bnum].Acted = 1;
        game.campaign.paySkillCost(game, rnum, BattleSkill::Detox);
        int bnum1 = data_->battleField[2][data_->battleAimX][data_->battleAimY];
        if (data_->battleRoles[bnum1].Team == data_->battleRoles[bnum].Team)
        {
            int rnum1 = data_->battleRoles[bnum1].rnum;
            int minuspoi = effectMedPoison(game, rnum, rnum1);
            data_->battleRoles[bnum1].ShowNumber = minuspoi;
            battleRules(game).awardSkillExperience(game, bnum, bnum1, minuspoi);
            setAnimationPosition(game, 0, 0);
            prepareBattleActionAnimation(game, bnum, 0);
            emitBattleEffect(game, bnum, 36, 1);
            emitBattleNumbers(game, 4);
        }
    }
}

void BattleSystem::useHiddenWeapon(BattleExecution& game, int bnum, int inum, bool targeted)
{
    int rnum = data_->battleRoles[bnum].rnum;
    int hidden = game.state.roles[rnum].HidWeapon;
    int step = hidden / 15 + 1;
    calCanSelect(game.state, bnum, BattleSelectionMode::TargetInRange, step);
    bool select = targeted;
    int eventnum = (inum < 0) ? -1 : game.state.items[inum].Unknown7;
    if (eventnum > 0)
    {
        game.transfer.script = ScriptInvocation{eventnum};
        return;
    }

    if (!targeted && data_->battleField[3][data_->battleAimX][data_->battleAimY] >= 0)
    {
        select = true;
    }

    if (data_->battleField[2][data_->battleAimX][data_->battleAimY] >= 0 && select && data_->battleRoles[data_->battleField[2][data_->battleAimX][data_->battleAimY]].Team != data_->battleRoles[bnum].Team)
    {
        if (data_->battleRoles[bnum].Team == 0 && data_->battleRoles[bnum].Auto != 0)
        {
            inum = -1;
            int maxhurt = 0;
            for (int i = 0; i < game.content.maxItemAmount; i++)
            {
                if (game.state.inventory[i].Amount > 0 && game.state.inventory[i].Number >= 0)
                {
                    if (game.state.items[game.state.inventory[i].Number].ItemType == 4 && game.state.items[game.state.inventory[i].Number].AddCurrentHP < maxhurt)
                    {
                        maxhurt = game.state.items[game.state.inventory[i].Number].AddCurrentHP;
                        inum = game.state.inventory[i].Number;
                    }
                }
            }
        }
        if (data_->battleRoles[bnum].Team != 0)
        {
            inum = -1;
            int maxhurt = 0;
            for (int i = 0; i < 4; i++)
            {
                if (game.state.roles[rnum].TakingItemAmount[i] > 0 && game.state.roles[rnum].TakingItem[i] >= 0)
                {
                    int itemNum = game.state.roles[rnum].TakingItem[i];
                    if (game.state.items[itemNum].ItemType == 4 && game.state.items[itemNum].AddCurrentHP < maxhurt)
                    {
                        maxhurt = game.state.items[itemNum].AddCurrentHP;
                        inum = itemNum;
                    }
                }
            }
        }

        if (inum >= 0)
        {
            data_->battleRoles[bnum].Acted = 1;
            if (data_->battleRoles[bnum].Team == 0)
            {
                game.campaign.changeItemQuantity(inum, -1);
            }
            else
            {
                game.campaign.changePersonalItemQuantity(rnum, inum, -1);
            }

            int bnum1 = data_->battleField[2][data_->battleAimX][data_->battleAimY];
            if (data_->battleRoles[bnum1].Team != data_->battleRoles[bnum].Team)
            {
                int hurt = battleRules(game).hiddenWeapon(game, bnum, bnum1, game.state.items[inum]);
                data_->battleRoles[bnum1].ShowNumber = hurt;
                setAnimationPosition(game, 0, 0);
                emitBattleCaption(game, inum, 1);
                prepareBattleActionAnimation(game, bnum, 0);
                emitBattleEffect(game, bnum, game.state.items[inum].AmiNum);
                emitBattleNumbers(game, 0);
            }
        }
    }
}

void BattleSystem::rest(BattleExecution& game, int bnum)
{
    data_->battleRoles[bnum].Acted = 1;
    battleRules(game).rest(game, bnum);
}

// ---- AI ----

void BattleSystem::autoBattle(BattleExecution& game, int bnum)
{
    int rnum = data_->battleRoles[bnum].rnum;
    game.presentationEvents.emplace_back(BattleActorReadyEvent{captureBattleScene(game), bnum});

    if (((data_->battleRoles[bnum].Team == 0) && (data_->battleRoles[bnum].AutoMode == 2)) || (data_->battleRoles[bnum].Team != 0))
    {
        if (data_->battleRoles[bnum].Acted != 1 && game.state.roles[rnum].CurrentHP < game.state.roles[rnum].MaxHP / 5)
        {
            if (game.random.next() % 100 < 70)
            {
                if (game.state.roles[rnum].Medicine >= 50 && game.state.roles[rnum].PhyPower >= 50 && game.random.next() % 100 < 50)
                {
                    medicine(game, bnum);
                }
                else
                {
                    autoUseItem(game, bnum, &TItem::AddCurrentHP);
                }
            }
        }

        if (data_->battleRoles[bnum].Acted != 1 && game.state.roles[rnum].CurrentMP < game.state.roles[rnum].MaxMP / 5)
        {
            if (game.random.next() % 100 < 60)
            {
                autoUseItem(game, bnum, &TItem::AddCurrentMP);
            }
        }

        if (data_->battleRoles[bnum].Acted != 1 && game.state.roles[rnum].PhyPower < 20)
        {
            if (game.random.next() % 100 < 80)
            {
                autoUseItem(game, bnum, &TItem::AddPhyPower);
            }
        }
    }

    if (((data_->battleRoles[bnum].Team == 0) && (data_->battleRoles[bnum].AutoMode == 2)) || (data_->battleRoles[bnum].Team != 0))
    {
        int moveX = data_->battleAimX;
        int moveY = data_->battleAimY;
        int targetX = -1;
        int targetY = -1;

        if (data_->battleRoles[bnum].Acted != 1 && game.state.roles[rnum].Medicine > 50 && game.state.roles[rnum].PhyPower >= 70)
        {
            if (game.random.next() % 100 < 50)
            {
                const auto choice = nearestMoveByPro(game, {{bnum}, TargetTeam::Ally, 0, 17, PropertyPreference::Lowest, TargetCondition::NeedsHealing});
                moveX = choice.move.x;
                moveY = choice.move.y;
                targetX = choice.target.x;
                targetY = choice.target.y;
                if (targetX != -1)
                {
                    data_->battleAimX = moveX;
                    data_->battleAimY = moveY;
                    moveBattleActor(game, bnum);
                    data_->battleAimX = targetX;
                    data_->battleAimY = targetY;
                    medicine(game, bnum);
                }
            }
        }

        if (data_->battleRoles[bnum].Acted != 1 && game.state.roles[rnum].MedPoi > 50 && game.state.roles[rnum].PhyPower >= 70)
        {
            if (game.random.next() % 100 < 50)
            {
                const auto choice = nearestMoveByPro(game, {{bnum}, TargetTeam::Ally, 0, 20, PropertyPreference::Highest, TargetCondition::NeedsDetox});
                moveX = choice.move.x;
                moveY = choice.move.y;
                targetX = choice.target.x;
                targetY = choice.target.y;
                if (targetX != -1)
                {
                    data_->battleAimX = moveX;
                    data_->battleAimY = moveY;
                    moveBattleActor(game, bnum);
                    data_->battleAimX = targetX;
                    data_->battleAimY = targetY;
                    medPoison(game, bnum);
                }
            }
        }

        if (data_->battleRoles[bnum].Acted != 1 && game.state.roles[rnum].UsePoi > game.state.roles[rnum].Attack && game.state.roles[rnum].PhyPower >= 60)
        {
            if (game.random.next() % 100 < 50)
            {
                const auto choice = nearestMoveByPro(game, {{bnum}, TargetTeam::Enemy, std::min(game.state.roles[rnum].UsePoi / 15 + 1, 15), 49, PropertyPreference::Lowest, TargetCondition::Any});
                moveX = choice.move.x;
                moveY = choice.move.y;
                targetX = choice.target.x;
                targetY = choice.target.y;
                if (targetX != -1)
                {
                    data_->battleAimX = moveX;
                    data_->battleAimY = moveY;
                    moveBattleActor(game, bnum);
                    data_->battleAimX = targetX;
                    data_->battleAimY = targetY;
                    usePoison(game, bnum);
                }
            }
        }
    }

    // 暗器：HidWeapon > Attack 或没有攻击武功时使用暗器
    // 适用于策略型(AutoMode==2)、全攻型(AutoMode==1)及敌方
    if ((((data_->battleRoles[bnum].Team == 0) && ((data_->battleRoles[bnum].AutoMode == 1) || (data_->battleRoles[bnum].AutoMode == 2))) || (data_->battleRoles[bnum].Team != 0))
        && data_->battleRoles[bnum].Acted != 1 && game.state.roles[rnum].HidWeapon > 0 && game.state.roles[rnum].PhyPower >= 30)
    {
        bool hasNoMagic = true;
        for (int i = 0; i < 10; i++)
        {
            if (game.state.roles[rnum].Magic[i] > 0)
            {
                hasNoMagic = false;
                break;
            }
        }
        if (game.state.roles[rnum].HidWeapon > game.state.roles[rnum].Attack || hasNoMagic)
        {
            int moveX = data_->battleAimX, moveY = data_->battleAimY, targetX = -1, targetY = -1;
            const auto choice = nearestMoveByPro(game, {{bnum}, TargetTeam::Enemy, 1, 17, PropertyPreference::Lowest, TargetCondition::Any});
            moveX = choice.move.x;
            moveY = choice.move.y;
            targetX = choice.target.x;
            targetY = choice.target.y;
            if (targetX != -1)
            {
                data_->battleAimX = moveX;
                data_->battleAimY = moveY;
                moveBattleActor(game, bnum);
                data_->battleAimX = targetX;
                data_->battleAimY = targetY;
                useHiddenWeapon(game, bnum, -1);
            }
        }
    }

    if ((((data_->battleRoles[bnum].Team == 0) && ((data_->battleRoles[bnum].AutoMode == 1) || (data_->battleRoles[bnum].AutoMode == 2))) || (data_->battleRoles[bnum].Team != 0))
        && data_->battleRoles[bnum].Acted != 1 && game.state.roles[rnum].PhyPower >= 10)
    {
        calCanSelect(game.state, bnum, BattleSelectionMode::Movement, data_->battleRoles[bnum].Step);
        int curBx1 = -1, curBy1 = -1, curAx1 = -1, curAy1 = -1;
        int curMnum = -1, curMaxHurt = 0, curlevel = 0, chosenMagicIndex = -1;
        for (int magicIndex = 0; magicIndex < 10; magicIndex++)
        {
            int mnum = game.state.roles[rnum].Magic[magicIndex];
            if (mnum > 0)
            {
                int level = game.state.roles[rnum].MagLevel[magicIndex] / 100 + 1;
                if (game.state.roles[rnum].CurrentMP < game.state.magics[mnum].NeedMP * ((level + 1) / 2))
                {
                    level = (game.state.roles[rnum].CurrentMP / game.state.magics[mnum].NeedMP) * 2;
                }
                if (level > 10)
                {
                    level = 10;
                }
                if (level <= 0)
                {
                    level = 1;
                }
                const auto choice = tryMoveAttack(game, {{bnum}, mnum, level});
                if (choice.damage > curMaxHurt)
                {
                    curBx1 = choice.move.x;
                    curBy1 = choice.move.y;
                    curAx1 = choice.target.x;
                    curAy1 = choice.target.y;
                    curMnum = mnum;
                    curlevel = level;
                    curMaxHurt = choice.damage;
                    chosenMagicIndex = magicIndex;
                }
            }
        }

        if (curMaxHurt > 0)
        {
            data_->battleAimX = curBx1;
            data_->battleAimY = curBy1;
            moveBattleActor(game, bnum);
            data_->battleAimX = curAx1;
            data_->battleAimY = curAy1;
            setAnimationPosition(game, game.state.magics[curMnum].AttAreaType, game.state.magics[curMnum].MoveDistance[curlevel - 1], game.state.magics[curMnum].AttDistance[curlevel - 1]);
            data_->battleRoles[bnum].Acted = 1;
            beginBattleAttack(game.scriptDepth, bnum, chosenMagicIndex, curMnum, curlevel);
        }
    }

    if (data_->battleRoles[bnum].Acted != 1)
    {
        if (((data_->battleRoles[bnum].Team == 0) && ((data_->battleRoles[bnum].AutoMode == 1) || (data_->battleRoles[bnum].AutoMode == 2))) || (data_->battleRoles[bnum].Team != 0))
        {
            const auto choice = nearestMoveByPro(game, {{bnum}, TargetTeam::Enemy, 1, 0, PropertyPreference::Nearest, TargetCondition::Any});
            data_->battleAimX = choice.move.x;
            data_->battleAimY = choice.move.y;
            moveBattleActor(game, bnum);
        }
        rest(game, bnum);
    }
}

void BattleSystem::autoUseItem(BattleExecution& game, int bnum, int16_t TItem::*field)
{
    int rnum = data_->battleRoles[bnum].rnum;
    int p = -1;
    int temp = 10;

    if (data_->battleRoles[bnum].Team != 0)
    {
        for (int i = 0; i < 4; i++)
        {
            if (game.state.roles[rnum].TakingItem[i] >= 0)
            {
                if (game.state.items[game.state.roles[rnum].TakingItem[i]].*field > temp)
                {
                    temp = game.state.items[game.state.roles[rnum].TakingItem[i]].*field;
                    p = i;
                }
            }
        }
    }
    else
    {
        for (int i = 0; i < game.content.maxItemAmount; i++)
        {
            if (game.state.inventory[i].Amount > 0 && game.state.items[game.state.inventory[i].Number].ItemType == 3)
            {
                if (game.state.items[game.state.inventory[i].Number].*field > temp)
                {
                    temp = game.state.items[game.state.inventory[i].Number].*field;
                    p = i;
                }
            }
        }
    }

    if (p >= 0)
    {
        int inum = (data_->battleRoles[bnum].Team != 0) ? game.state.roles[rnum].TakingItem[p] : game.state.inventory[p].Number;
        const auto before = game.state.roles[rnum];
        game.campaign.applyItem(rnum, inum, 1);
        game.presentationEvents.emplace_back(RoleProgressEvent{RoleProgressKind::Consumed, rnum, game.state.roles[rnum], 1,
            cp950toutf8(game.state.items[inum].Name, sizeof(game.state.items[inum].Name)), before, false});
        if (data_->battleRoles[bnum].Team != 0)
        {
            game.campaign.changePersonalItemQuantity(rnum, game.state.roles[rnum].TakingItem[p], -1);
        }
        else
        {
            game.campaign.changeItemQuantity(game.state.inventory[p].Number, -1);
        }
        data_->battleRoles[bnum].Acted = 1;
    }
}

AttackSearchResult BattleSystem::tryMoveAttack(BattleExecution& game, const AttackSearch& search)
{
    const int bnum = search.actor.value, mnum = search.magicId, level = search.level;
    AttackSearchResult result;
    int step = data_->battleRoles[bnum].Step;

    int aimHurt[64][64];
    memset(aimHurt, 0xFF, sizeof(aimHurt));

    int areaType = game.state.magics[mnum].AttAreaType;
    int distance = game.state.magics[mnum].MoveDistance[level - 1];
    int range = game.state.magics[mnum].AttDistance[level - 1];
    int myteam = data_->battleRoles[bnum].Team;

    for (int curX = 0; curX < 64; curX++)
    {
        for (int curY = 0; curY < 64; curY++)
        {
            if (data_->battleField[static_cast<int>(BattleLayer::Selection)][curX][curY] >= 0 && data_->battleField[static_cast<int>(BattleLayer::Selection)][curX][curY] <= step)
            {
                int dis = 0;
                switch (areaType)
                {
                case 0:
                case 3:
                    dis = distance;
                    break;
                case 1:
                    dis = 1;
                    break;
                case 2:
                    dis = 0;
                    break;
                default:
                    break;
                }

                for (int i1 = std::max(curX - dis, 0); i1 <= std::min(curX + dis, 63); i1++)
                {
                    int dis0 = abs(i1 - curX);
                    for (int i2 = std::max(curY - dis + dis0, 0); i2 <= std::min(curY + dis - dis0, 63); i2++)
                    {
                        if (areaType != 3)
                        {
                            setAnimationPosition2(game.state, curX, curY, i1, i2, areaType, distance, range);
                        }

                        int temphurt = 0;
                        if ((areaType == 0 || areaType == 3) && aimHurt[i1][i2] >= 0)
                        {
                            if (aimHurt[i1][i2] > 0)
                            {
                                temphurt = aimHurt[i1][i2] + game.random.next() % 5 - game.random.next() % 5;
                            }
                        }
                        else
                        {
                            for (int i = 0; i < data_->battleRoleCount; i++)
                            {
                                if (data_->battleRoles[i].Team != myteam && data_->battleRoles[i].Dead == 0
                                    && (((areaType != 3) && (data_->battleField[static_cast<int>(BattleLayer::Effect)][data_->battleRoles[i].X][data_->battleRoles[i].Y] > 0))
                                        || ((areaType == 3) && (abs(i1 - data_->battleRoles[i].X) <= range) && (abs(i2 - data_->battleRoles[i].Y) <= range))))
                                {
                                    temphurt += calHurtValue2(game, bnum, i, mnum, level);
                                }
                            }
                            aimHurt[i1][i2] = temphurt;
                        }

                        if (temphurt > result.damage)
                        {
                            result.damage = temphurt;
                            result.move.x = curX;
                            result.move.y = curY;
                            result.target.x = i1;
                            result.target.y = i2;
                        }
                    }
                }
            }
        }
    }
    return result;
}

MovementSearchResult BattleSystem::nearestMoveByPro(BattleExecution& game, const MovementSearch& search)
{
    const int bnum = search.actor.value;
    const int prolist = search.property;
    int keepDis = search.distance;
    const auto preference = search.preference;
    MovementSearchResult result;
    calCanSelect(game.state, bnum, BattleSelectionMode::Movement, data_->battleRoles[bnum].Step);
    int myteam = data_->battleRoles[bnum].Team;
    int mindis = 9999;
    int tempPro = (preference == PropertyPreference::Lowest) ? 10000 : 0;
    bool select = false;
    if (keepDis < 0)
    {
        keepDis = 0;
    }

    result.move.x = data_->battleCursorX;
    result.move.y = data_->battleCursorY;
    int aimX = -1;
    int aimY = -1;

    if (preference != PropertyPreference::Nearest && prolist >= 0 && prolist < (int)(sizeof(game.state.roles[0].Data) / sizeof(game.state.roles[0].Data[0])))
    {
        for (int i = 0; i < data_->battleRoleCount; i++)
        {
            int rnum = data_->battleRoles[i].rnum;
            bool teamMatch = (search.team == TargetTeam::Enemy) ? myteam != data_->battleRoles[i].Team : myteam == data_->battleRoles[i].Team;
            if (teamMatch && data_->battleRoles[i].Dead == 0 && game.state.roles[rnum].Data[prolist] * (preference == PropertyPreference::Highest ? 1 : -1) > tempPro * (preference == PropertyPreference::Highest ? 1 : -1))
            {
                if (abs(data_->battleRoles[i].X - data_->battleCursorX) + abs(data_->battleRoles[i].Y - data_->battleCursorY) <= keepDis + data_->battleRoles[bnum].Step)
                {
                    bool check = false;
                    switch (search.condition)
                    {
                    case TargetCondition::Any:
                        check = true;
                        break;
                    case TargetCondition::NeedsHealing:
                        check = (game.state.roles[rnum].CurrentHP < game.state.roles[rnum].MaxHP * 2 / 3);
                        break;
                    case TargetCondition::NeedsDetox:
                        check = (game.state.roles[rnum].Poison > 33);
                        break;
                    }
                    if (check)
                    {
                        aimX = data_->battleRoles[i].X;
                        aimY = data_->battleRoles[i].Y;
                        tempPro = game.state.roles[rnum].Data[prolist];
                        select = true;
                    }
                }
            }
        }
    }

    if (!select && search.condition == TargetCondition::Any)
    {
        for (int i = 0; i < data_->battleRoleCount; i++)
        {
            bool teamMatch = (search.team == TargetTeam::Enemy) ? myteam != data_->battleRoles[i].Team : myteam == data_->battleRoles[i].Team;
            if (teamMatch && data_->battleRoles[i].Dead == 0)
            {
                int tempdis = abs(data_->battleRoles[i].X - data_->battleCursorX) + abs(data_->battleRoles[i].Y - data_->battleCursorY);
                if (tempdis < mindis)
                {
                    mindis = tempdis;
                    aimX = data_->battleRoles[i].X;
                    aimY = data_->battleRoles[i].Y;
                }
            }
        }
    }

    if (aimX >= 0)
    {
        keepDis = std::min(keepDis, abs(data_->battleCursorX - aimX) + abs(data_->battleCursorY - aimY) + data_->battleRoles[bnum].Step);
        mindis = 9999;
        for (int curX = 0; curX < 64; curX++)
        {
            for (int curY = 0; curY < 64; curY++)
            {
                if (data_->battleField[static_cast<int>(BattleLayer::Selection)][curX][curY] >= 0)
                {
                    int tempdis = abs(curX - aimX) + abs(curY - aimY);
                    if (tempdis < mindis && tempdis >= keepDis)
                    {
                        mindis = tempdis;
                        result.move.x = curX;
                        result.move.y = curY;
                    }
                }
            }
        }
    }
    result.target.x = aimX;
    result.target.y = aimY;
    return result;
}


namespace
{
// The frontend command is a flat transport envelope. Once validated, convert
// it to a payload that only carries fields meaningful for its action.
struct MoveCommand { BattlePosition destination; };
struct AttackCommand { BattlePosition target; MagicSlot slot; };
enum class BattleSkill { Poison, Detox, Medicine };
struct SkillCommand { BattlePosition target; BattleSkill skill; };
struct UseBattleItemCommand { BattlePosition target; ItemId item; };
struct AutoBattleCommand { bool fullBattle; std::vector<BattleAutoMode> modes; };
enum class SimpleBattleAction { Wait, Status, Rest, Cancel, AiTurn, Special, None };
struct SimpleBattleCommand { SimpleBattleAction action; };
using TypedBattleCommand = std::variant<MoveCommand, AttackCommand, SkillCommand,
    UseBattleItemCommand, AutoBattleCommand, SimpleBattleCommand>;

TypedBattleCommand typedBattleCommand(const BattleCommand& command)
{
    const BattlePosition target{command.x, command.y};
    switch (command.action)
    {
    case BattleAction::Move: return MoveCommand{target};
    case BattleAction::Attack: return AttackCommand{target, {command.magicSlot}};
    case BattleAction::Poison: return SkillCommand{target, BattleSkill::Poison};
    case BattleAction::Detox: return SkillCommand{target, BattleSkill::Detox};
    case BattleAction::Medicine: return SkillCommand{target, BattleSkill::Medicine};
    case BattleAction::Item: return UseBattleItemCommand{target, {command.item}};
    case BattleAction::Auto: return AutoBattleCommand{false, command.autoModes};
    case BattleAction::AiBattle: return AutoBattleCommand{true, command.autoModes};
    case BattleAction::Wait: return SimpleBattleCommand{SimpleBattleAction::Wait};
    case BattleAction::Status: return SimpleBattleCommand{SimpleBattleAction::Status};
    case BattleAction::Rest: return SimpleBattleCommand{SimpleBattleAction::Rest};
    case BattleAction::Cancel: return SimpleBattleCommand{SimpleBattleAction::Cancel};
    case BattleAction::AiTurn: return SimpleBattleCommand{SimpleBattleAction::AiTurn};
    case BattleAction::Special: return SimpleBattleCommand{SimpleBattleAction::Special};
    case BattleAction::None: return SimpleBattleCommand{SimpleBattleAction::None};
    }
    // evaluateBattleAction has rejected invalid tags before this conversion.
    return SimpleBattleCommand{SimpleBattleAction::None};
}
BattleAction commandAction(const TypedBattleCommand& command)
{
    return std::visit([](const auto& payload) -> BattleAction {
        using T = std::decay_t<decltype(payload)>;
        if constexpr (std::is_same_v<T, MoveCommand>) return BattleAction::Move;
        else if constexpr (std::is_same_v<T, AttackCommand>) return BattleAction::Attack;
        else if constexpr (std::is_same_v<T, UseBattleItemCommand>) return BattleAction::Item;
        else if constexpr (std::is_same_v<T, AutoBattleCommand>) return payload.fullBattle ? BattleAction::AiBattle : BattleAction::Auto;
        else if constexpr (std::is_same_v<T, SkillCommand>)
        {
            switch (payload.skill)
            {
            case BattleSkill::Poison: return BattleAction::Poison;
            case BattleSkill::Detox: return BattleAction::Detox;
            case BattleSkill::Medicine: return BattleAction::Medicine;
            }
        }
        else
        {
            switch (payload.action)
            {
            case SimpleBattleAction::Wait: return BattleAction::Wait;
            case SimpleBattleAction::Status: return BattleAction::Status;
            case SimpleBattleAction::Rest: return BattleAction::Rest;
            case SimpleBattleAction::Cancel: return BattleAction::Cancel;
            case SimpleBattleAction::AiTurn: return BattleAction::AiTurn;
            case SimpleBattleAction::Special: return BattleAction::Special;
            case SimpleBattleAction::None: return BattleAction::None;
            }
        }
        return BattleAction::None;
    }, command);
}
} // namespace

ActionResult BattleSystem::executeBattleCommand(BattleExecution& game, int actor, const BattleCommand &c)
{
    auto info = evaluateBattleAction(game, actor, c);
    if (!info.available) return rejectAction(info.reason);
    if (c.action == BattleAction::Status || c.action == BattleAction::None)
        return {true, c.action == BattleAction::None ? ActionStatus::Canceled : ActionStatus::Completed, {}};
    const auto command = typedBattleCommand(c);
    auto &b = data_->battleRoles[actor];
    int role = b.rnum;
    data_->battleCursorX = b.X;
    data_->battleCursorY = b.Y;
    BattlePosition target{c.x, c.y};
    if (const auto* move = std::get_if<MoveCommand>(&command)) target = move->destination;
    else if (const auto* attack = std::get_if<AttackCommand>(&command)) target = attack->target;
    else if (const auto* skill = std::get_if<SkillCommand>(&command)) target = skill->target;
    else if (const auto* item = std::get_if<UseBattleItemCommand>(&command)) target = item->target;
    data_->battleAimX = target.x >= 0 ? target.x : data_->battleCursorX;
    data_->battleAimY = target.y >= 0 ? target.y : data_->battleCursorY;
    switch (commandAction(command))
    {
    case BattleAction::Move:
        calCanSelect(game.state, actor, BattleSelectionMode::Movement, b.Step);
        moveBattleActor(game, actor);
        break;
    case BattleAction::Attack: {
        setAnimationPosition(game, info.area, info.range, info.radius);
        b.Acted = 1;
        const auto slot = std::get<AttackCommand>(command).slot.value;
        beginBattleAttack(game.scriptDepth, actor, slot, game.state.roles[role].Magic[slot], game.state.roles[role].MagLevel[slot] / 100 + 1);
        break;
    }
    case BattleAction::Poison:
        usePoison(game, actor, true);
        break;
    case BattleAction::Detox:
        medPoison(game, actor, true);
        break;
    case BattleAction::Medicine:
        medicine(game, actor, true);
        break;
    case BattleAction::Item: {
        const auto item = std::get<UseBattleItemCommand>(command).item.value;
        game.transfer.item = item;
        if (game.state.items[item].ItemType == static_cast<int>(BattleItemCategory::MedicineOrFood))
        {
            const auto before = game.state.roles[role];
            game.campaign.applyItem(role, item, 1);
            game.presentationEvents.emplace_back(RoleProgressEvent{RoleProgressKind::Consumed, role, game.state.roles[role], 1,
                cp950toutf8(game.state.items[item].Name, sizeof(game.state.items[item].Name)), before});
            game.campaign.changeItemQuantity(item, -1);
            b.Acted = 1;
        }
        else useHiddenWeapon(game, actor, item, true);
        break;
    }
    case BattleAction::Wait:
        wait(actor);
        break;
    case BattleAction::Rest:
        rest(game, actor);
        break;
    case BattleAction::Status:
        break;
    case BattleAction::Special:
        game.transfer.script = ScriptInvocation{mods::active(game).battleSpecialEvent()};
        break;
    case BattleAction::AiTurn:
        b.Auto = 1;
        autoBattle(game, actor);
        if (data_->battleControl) data_->battleControl->restoreAutoAfterAction = true;
        else b.Auto = 0;
        b.Acted = 1;
        break;
    case BattleAction::Auto:
    case BattleAction::AiBattle: {
        const auto& autoCommand = std::get<AutoBattleCommand>(command);
        for (const auto& choice : autoCommand.modes) data_->battleRoles[choice.actor].AutoMode = choice.mode;
        for (int i = 0; i < data_->battleRoleCount; ++i)
            if (data_->battleRoles[i].Team == 0 && !data_->battleRoles[i].Dead)
                data_->battleRoles[i].Auto = autoCommand.fullBattle ? 1 : (data_->battleRoles[i].AutoMode > 0 ? 1 : data_->battleRoles[i].AutoMode < 0 ? -1 : 0);
        break;
    }
    case BattleAction::Cancel:
        break; // Turn-start movement restoration belongs to the controller.
    case BattleAction::None:
        break;
    }
    return {true, c.action == BattleAction::Cancel || c.action == BattleAction::None ? ActionStatus::Canceled : ActionStatus::Completed, {}};
}


BattleSystem::BattleSystem(Campaign& campaign, GameplayRandom& random, std::vector<PresentationEvent>& events)
    : campaign_(campaign), random_(random), events_(events), data_(std::make_unique<BattleData>()) {}
BattleExecution BattleSystem::execution(GameView view, size_t scriptDepth)
{
    return {view, campaign_, *this, random_, events_, scriptDepth};
}
bool BattleSystem::blocksScript(size_t depth) const
{
    return (data_->battleOperation && depth <= data_->battleOperation->scriptDepth) ||
        (data_->battleAttack && depth <= data_->battleAttack->scriptDepth);
}
BattleSystem::~BattleSystem() = default;
void BattleSystem::resetPresentationCache() { presentationMap_.reset(); }
void BattleSystem::setScriptAim(int x, int y) { data_->battleAimX = x; data_->battleAimY = y; }
void BattleSystem::restore(const GameState& snapshot)
{
#define KYS_CAMPAIGN_FIELD(name)
#define KYS_TRANSIENT_FIELD(name)
#define KYS_BATTLE_FIELD(name) copySnapshotField(data_->name, snapshot.name);
#include "kys_state_fields.inc"
#undef KYS_CAMPAIGN_FIELD
#undef KYS_TRANSIENT_FIELD
#undef KYS_BATTLE_FIELD
}
} // namespace kysppc
