#include "kys_battle.h"
#include "kys_battle_control.h"
#include "kys_campaign.h"
#include "kys_event.h"
#include "kys_queries.h"
#include "kys_rule_execution.h"
#include "kys_rules.h"
#include "kys_script.h"
#include "kys_text.h"
#include "mods/mod.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <stdexcept>
#include <string>
#include <vector>

namespace kysppc
{

bool BattleSystem::initialBField()
{
    const auto validation = validateBattleEntry(inputs(), data_->currentBattle);
    if (!validation.accepted) throw std::runtime_error(validation.reason);
    data_->battleRecord = inputs().content.battles[data_->currentBattle];
    const int field = data_->battleRecord.BFieldNum;
    const int offset = field ? inputs().content.battleFieldOffsets[field - 1] / 2 : 0;
    std::memcpy(data_->battleField[0], inputs().content.battleFields.data() + offset, 64 * 64 * 2 * sizeof(int16_t));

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
            initialBRole({data_->battleRoleCount}, {data_->battleRecord.AutoTeamMate[i]}, 0, {x, y});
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
            initialBRole({data_->battleRoleCount}, {data_->battleRecord.Enemy[i]}, 1, {x, y});
            data_->battleRoleCount++;
        }
    }
    return result;
}

void BattleSystem::initialBRole(BattleActorIndex actor, RoleId role, int team, BattlePosition position)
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
    data_->battleRoles[i].RealProgress = random_.next() % 7000;
}

void BattleSystem::calMoveAbility()
{
    for (int i = 0; i < data_->battleRoleCount; i++)
    {
        int rnum = data_->battleRoles[i].rnum;
        int addspeed = 0;
        if (inputs().state.campaign.roles[rnum].Equip[0] >= 0)
        {
            addspeed += inputs().state.campaign.items[inputs().state.campaign.roles[rnum].Equip[0]].AddSpeed;
        }
        if (inputs().state.campaign.roles[rnum].Equip[1] >= 0)
        {
            addspeed += inputs().state.campaign.items[inputs().state.campaign.roles[rnum].Equip[1]].AddSpeed;
        }
        data_->battleRoles[i].Step = (inputs().state.campaign.roles[rnum].Speed + addspeed) / 15;
        if (data_->battleRoles[i].Step > 15)
        {
            data_->battleRoles[i].Step = 15;
        }
        if (inputs().state.campaign.semiRealTime == 1)
        {
            data_->battleRoles[i].RealSpeed = (int)((inputs().state.campaign.roles[rnum].Speed + addspeed) / (log10((double)inputs().content.maxProList[44 - 43]) - 1)) - inputs().state.campaign.roles[rnum].Hurt / 10 - inputs().state.campaign.roles[rnum].Poison / 30;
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

void BattleSystem::reArrangeBRole()
{
    for (int i1 = 0; i1 < data_->battleRoleCount - 1; i1++)
    {
        for (int i2 = i1 + 1; i2 < data_->battleRoleCount; i2++)
        {
            // Keep the baseline tie-break draw order explicit across owner changes.
            const int leftTie = random_.next() % 10;
            const int rightTie = random_.next() % 10;
            if (inputs().state.campaign.roles[data_->battleRoles[i1].rnum].Speed * 10 + leftTie < inputs().state.campaign.roles[data_->battleRoles[i2].rnum].Speed * 10 + rightTie)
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

bool BattleSystem::moveBattleActor(int bnum)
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
        BattleMovementEvent movement{bnum, {{data_->battleCursorX, data_->battleCursorY}}, captureBattleScene()};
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
        events_.emplace_back(std::move(movement));
    }
    return result;
}

void BattleSystem::calCanSelect(int bnum, BattleSelectionMode mode, int step)
{
    auto selection = buildBattleSelection(inputs().state, bnum, mode, step);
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

void BattleSystem::attackAction(int bnum, int mnum, int level)
{
    emitBattleCaption(mnum);
    prepareBattleActionAnimation(bnum, inputs().state.campaign.magics[mnum].MagicType, mnum);
    emitBattleEffect(bnum, inputs().state.campaign.magics[mnum].AmiNum);
    calHurtRole(bnum, mnum, level);
    emitBattleNumbers(inputs().state.campaign.magics[mnum].HurtType);
}

void BattleSystem::emitBattleCaption(int record, int mode)
{
    const auto text = mode == 1 ? cp950toutf8(inputs().state.campaign.items[record].Name, sizeof(inputs().state.campaign.items[record].Name))
        : cp950toutf8(inputs().state.campaign.magics[record].Name, sizeof(inputs().state.campaign.magics[record].Name));
    events_.emplace_back(BattleCaptionEvent{captureBattleScene(), text});
}

void BattleSystem::setAnimationPosition(int mode, int step, int range)
{
    setAnimationPosition2(data_->battleCursorX, data_->battleCursorY, data_->battleAimX, data_->battleAimY, mode, step, range);
}

void BattleSystem::setAnimationPosition2(int bx1, int by1, int ax1, int ay1, int mode, int step, int range)
{
    const auto mask = buildBattleEffectMask(inputs().state, bx1, by1, ax1, ay1, mode, step, range);
    std::memcpy(data_->battleField[4], mask.cells, sizeof(mask.cells));
}

void BattleSystem::emitBattleEffect(int actor, int effect, int forTeam)
{
    data_->battleRoles[actor].Pic = 0;
    if (effect < 0 || effect >= std::size(inputs().content.effectList)) return;
    BattleEffectEvent event{captureBattleScene(), actor, effect, forTeam};
    for (int x = 0; x < 64; ++x)
        for (int y = 0; y < 64; ++y)
            if (data_->battleField[4][x][y] > 0) event.cells.push_back({x, y, data_->battleField[4][x][y]});
    events_.emplace_back(std::move(event));
}

void BattleSystem::calHurtRole(int bnum, int mnum, int level)
{
    battleRules(policy()).resolveMagic(*this, bnum, mnum, level);
}

int BattleSystem::calHurtValue(int bnum1, int bnum2, int mnum, int level)
{
    return battleRules(policy()).hpDamage(*this, bnum1, bnum2, mnum, level);
}

int BattleSystem::calHurtValue2(int bnum1, int bnum2, int mnum, int level)
{
    int result = calHurtValue(bnum1, bnum2, mnum, level);
    if (result >= inputs().state.campaign.roles[data_->battleRoles[bnum2].rnum].CurrentHP)
    {
        result = result * 3 / 2;
    }
    if (inputs().state.campaign.magics[mnum].HurtType == 1)
    {
        result = inputs().state.campaign.magics[mnum].HurtMP[level - 1] * 3 / 2;
    }
    return result;
}

void BattleSystem::emitBattleNumbers(int mode)
{
    events_.emplace_back(BattleNumbersEvent{captureBattleScene(), mode});
    for (int actor = 0; actor < data_->battleRoleCount; ++actor) data_->battleRoles[actor].ShowNumber = -1;
}

void BattleSystem::calPoiHurtLife()
{
    for (int i = 0; i < data_->battleRoleCount; ++i)
    {
        data_->battleRoles[i].ShowNumber = -1;
        battleRules(policy()).roundEnd(*this, i);
    }
}

void BattleSystem::clearDeadRolePic()
{
    // Pascal: 先检查是否有HP<=0的存活角色需要播放撤退效果
    bool needeffect = false;
    for (int i = 0; i < data_->battleRoleCount; i++)
    {
        if (inputs().state.campaign.roles[data_->battleRoles[i].rnum].CurrentHP <= 0 && data_->battleRoles[i].Dead == 0)
        {
            needeffect = true;
            break;
        }
    }
    if (needeffect) events_.emplace_back(BattleDeathsEvent{captureBattleScene()});
    // 设置Dead并清除位置
    for (int i = 0; i < data_->battleRoleCount; i++)
    {
        if (inputs().state.campaign.roles[data_->battleRoles[i].rnum].CurrentHP <= 0)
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

void BattleSystem::restoreRoleStatus()
{
    for (int i = 0; i < data_->battleRoleCount; i++)
    {
        int rnum = data_->battleRoles[i].rnum;
        // 我方恢复部分生命、内力；敌方恢复全部
        if (data_->battleRoles[i].Team == 0)
        {
            campaign_.setRoleStat(rnum, RoleStat::CurrentHP, inputs().state.campaign.roles[rnum].CurrentHP + inputs().state.campaign.roles[rnum].MaxHP / 2);
            if (inputs().state.campaign.roles[rnum].CurrentHP <= 0)
            {
                campaign_.setRoleStat(rnum, RoleStat::CurrentHP, 1);
            }
            if (inputs().state.campaign.roles[rnum].CurrentHP > inputs().state.campaign.roles[rnum].MaxHP)
            {
                campaign_.setRoleStat(rnum, RoleStat::CurrentHP, inputs().state.campaign.roles[rnum].MaxHP);
            }
            campaign_.setRoleStat(rnum, RoleStat::CurrentMP, inputs().state.campaign.roles[rnum].CurrentMP + inputs().state.campaign.roles[rnum].MaxMP / 20);
            if (inputs().state.campaign.roles[rnum].CurrentMP > inputs().state.campaign.roles[rnum].MaxMP)
            {
                campaign_.setRoleStat(rnum, RoleStat::CurrentMP, inputs().state.campaign.roles[rnum].MaxMP);
            }
            campaign_.setRoleStat(rnum, RoleStat::PhyPower, inputs().state.campaign.roles[rnum].PhyPower + inputs().content.maxPhysicalPower / 10);
            if (inputs().state.campaign.roles[rnum].PhyPower > inputs().content.maxPhysicalPower)
            {
                campaign_.setRoleStat(rnum, RoleStat::PhyPower, inputs().content.maxPhysicalPower);
            }
        }
        else
        {
            campaign_.setRoleStat(rnum, RoleStat::Hurt, 0);
            campaign_.setRoleStat(rnum, RoleStat::Poison, 0);
            campaign_.setRoleStat(rnum, RoleStat::CurrentHP, inputs().state.campaign.roles[rnum].MaxHP);
            campaign_.setRoleStat(rnum, RoleStat::CurrentMP, inputs().state.campaign.roles[rnum].MaxMP);
            campaign_.setRoleStat(rnum, RoleStat::PhyPower, inputs().content.maxPhysicalPower * 9 / 10);
        }
    }
}

void BattleSystem::awardBattleExperience(int i)
{
    const int pmax = 65535;
    const int amount = calRNum(inputs().state, 0);
    int rnum = data_->battleRoles[i].rnum;
    int basicvalue = data_->battleRoles[i].ExpGot;
    int p = std::min(inputs().state.campaign.roles[rnum].Exp + basicvalue, pmax);
    campaign_.setRoleStat(rnum, RoleStat::Exp, p);
    p = std::min(inputs().state.campaign.roles[rnum].ExpForBook + basicvalue / 5 * 4, pmax);
    campaign_.setRoleStat(rnum, RoleStat::ExpForBook, p);
    p = std::min(inputs().state.campaign.roles[rnum].ExpForMakeItem + basicvalue / 5 * 3, pmax);
    campaign_.setRoleStat(rnum, RoleStat::ExpForMakeItem, p);

    if (amount > 0)
    {
        basicvalue = data_->battleRecord.ExpGot / amount;
    }
    else
    {
        basicvalue = 0;
    }
    basicvalue = (int)(basicvalue * inputs().state.campaign.expRate);
    if (data_->battleRoles[i].Team == 0 && data_->battleRoles[i].Dead == 0)
    {
        p = std::min(inputs().state.campaign.roles[rnum].Exp + basicvalue, pmax);
        campaign_.setRoleStat(rnum, RoleStat::Exp, p);
        p = std::min(inputs().state.campaign.roles[rnum].ExpForBook + basicvalue / 5 * 4, pmax);
        campaign_.setRoleStat(rnum, RoleStat::ExpForBook, p);
        p = std::min(inputs().state.campaign.roles[rnum].ExpForMakeItem + basicvalue / 5 * 3, pmax);
        campaign_.setRoleStat(rnum, RoleStat::ExpForMakeItem, p);
        events_.emplace_back(RoleProgressEvent{RoleProgressKind::Experience, rnum,
            inputs().state.campaign.roles[rnum], data_->battleRoles[i].ExpGot + basicvalue});
    }
}

bool BattleSystem::advanceBattleLevel(int actor)
{
    const int role = data_->battleRoles[actor].rnum;
    const int levels = campaign_.advanceRoleLevels(role);
    if (levels > 0 && data_->battleRoles[actor].Team == 0)
        events_.emplace_back(RoleProgressEvent{RoleProgressKind::Level, role, inputs().state.campaign.roles[role], levels});
    return levels > 0;
}

void BattleSystem::advanceBattleBook(int i)
{
    int rnum = data_->battleRoles[i].rnum;
    int inum = inputs().state.campaign.roles[rnum].PracticeBook;
    if (inum < 0)
    {
        return;
    }
    int mnum = inputs().state.campaign.items[inum].Magic;
    int mlevel = 0;
    if (mnum > 0)
    {
        for (int m = 0; m < 10; m++)
        {
            if (inputs().state.campaign.roles[rnum].Magic[m] == mnum)
            {
                mlevel = inputs().state.campaign.roles[rnum].MagLevel[m] / 100 + 1;
                break;
            }
        }
    }
    int ap = 7 - inputs().state.campaign.roles[rnum].Aptitude / 15;
    int times = 0;
    // 如果可以练出武功则计算次数
    if (mnum > 0)
    {
        int p = 0;
        while (mlevel < 10)
        {
            int needexp = mlevel * inputs().state.campaign.items[inum].NeedExp * ap;
            if (mlevel == 0)
            {
                needexp = inputs().state.campaign.items[inum].NeedExp * ap;
            }
            if (inputs().state.campaign.roles[rnum].ExpForBook >= needexp && mlevel < 10)
            {
                campaign_.changeRoleStat(rnum, RoleStat::ExpForBook, -(needexp));
                campaign_.learnMagic(rnum, mnum);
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
            const auto before = inputs().state.campaign.roles[rnum];
            campaign_.applyItem(rnum, inum, times);
            events_.emplace_back(RoleProgressEvent{RoleProgressKind::Practice, rnum,
                inputs().state.campaign.roles[rnum], times, cp950toutf8(inputs().state.campaign.items[inum].Name, sizeof(inputs().state.campaign.items[inum].Name)), before});
        }
    }
    else
    {
        // 无武功的书：直接消耗经验吃
        int needexp_val = std::max(1, inputs().state.campaign.items[inum].NeedExp * ap);
        times = inputs().state.campaign.roles[rnum].ExpForBook / needexp_val;
        if (times > 0)
        {
            const auto before = inputs().state.campaign.roles[rnum];
            int actual = campaign_.applyItem(rnum, inum, times);
            events_.emplace_back(RoleProgressEvent{RoleProgressKind::Practice, rnum,
                inputs().state.campaign.roles[rnum], actual, cp950toutf8(inputs().state.campaign.items[inum].Name, sizeof(inputs().state.campaign.items[inum].Name)), before});
            campaign_.changeRoleStat(rnum, RoleStat::ExpForBook, -(inputs().state.campaign.items[inum].NeedExp * ap * actual));
        }
    }
    // 是否能够炼出物品
    if (inputs().state.campaign.roles[rnum].ExpForMakeItem >= inputs().state.campaign.items[inum].NeedExpForItem
        && inputs().state.campaign.items[inum].NeedExpForItem > 0
        && data_->battleRoles[i].Team == 0)
    {
        int p2 = 0;
        for (int i2 = 0; i2 < 5; i2++)
        {
            if (inputs().state.campaign.items[inum].GetItem[i2] >= 0)
            {
                p2++;
            }
        }
        p2 = random_.next() % std::max(1, p2);
        int needitem = inputs().state.campaign.items[inum].NeedMaterial;
        if (inputs().state.campaign.items[inum].GetItem[p2] >= 0)
        {
            int needitemamount = inputs().state.campaign.items[inum].NeedMatAmount[p2];
            int itemamount = 0;
            for (int i2 = 0; i2 < inputs().content.maxItemAmount; i2++)
            {
                if (inputs().state.campaign.inventory[i2].Number == needitem)
                {
                    itemamount = inputs().state.campaign.inventory[i2].Amount;
                    break;
                }
            }
            if (needitemamount <= itemamount)
            {
                const int item = inputs().state.campaign.items[inum].GetItem[p2];
                const int quantity = 1 + random_.next() % 5;
                campaign_.changeItemQuantity(item, quantity);
                events_.emplace_back(RoleProgressEvent{RoleProgressKind::Crafted, rnum,
                    inputs().state.campaign.roles[rnum], quantity, cp950toutf8(inputs().state.campaign.items[item].Name, sizeof(inputs().state.campaign.items[item].Name))});
                campaign_.changeItemQuantity(needitem, -needitemamount);
                campaign_.setRoleStat(rnum, RoleStat::ExpForMakeItem, 0);
            }
        }
    }
}

int calRNum(BattleStateView state, int team)
{
    int cnt = 0;
    for (int i = 0; i < state.battle.battleRoleCount; i++)
    {
        if (state.battle.battleRoles[i].Team == team && state.battle.battleRoles[i].Dead == 0)
        {
            cnt++;
        }
    }
    return cnt;
}

void BattleSystem::prepareBattleActionAnimation(int bnum, int mode, int mnum)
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

    if (inputs().state.campaign.roles[rnum].AmiFrameNum[mode] > 0)
    {
        int beginPic = 0;
        for (int i = 0; i < 5; i++)
        {
            if (i >= mode)
            {
                break;
            }
            beginPic += inputs().state.campaign.roles[rnum].AmiFrameNum[i] * 4;
        }
        beginPic += data_->battleRoles[bnum].Face * inputs().state.campaign.roles[rnum].AmiFrameNum[mode];
        int endPic = beginPic + inputs().state.campaign.roles[rnum].AmiFrameNum[mode] - 1;
        if (beginPic < 0 || beginPic > endPic)
        {
            beginPic = 0;
            endPic = 0;
        }

        data_->battleRoles[bnum].Pic = endPic;
        events_.emplace_back(BattleActionAnimationEvent{captureBattleScene(), bnum, beginPic, endPic,
            beginPic + inputs().state.campaign.roles[rnum].SoundDelay[mode] - 1, mnum >= 0 ? inputs().state.campaign.magics[mnum].SoundNum : -1});
    }
}

void BattleSystem::usePoison(int bnum, bool targeted)
{
    int rnum = data_->battleRoles[bnum].rnum;
    int poi = inputs().state.campaign.roles[rnum].UsePoi;
    int step = poi / 15 + 1;
    if (step > 15)
    {
        step = 15;
    }
    calCanSelect(bnum, BattleSelectionMode::TargetInRange, step);
    bool select = targeted;
    if (!targeted)
    {
        // AI选择: 选防毒最低且未满毒的敌人
        int minDefPoi = 99;
        for (int i = 0; i < data_->battleRoleCount; i++)
        {
            if (data_->battleRoles[i].Dead == 0 && data_->battleRoles[i].Team != data_->battleRoles[bnum].Team)
            {
                if (inputs().state.campaign.roles[data_->battleRoles[i].rnum].DefPoi <= minDefPoi && inputs().state.campaign.roles[data_->battleRoles[i].rnum].Poison < 99 && data_->battleField[3][data_->battleRoles[i].X][data_->battleRoles[i].Y] >= 0)
                {
                    minDefPoi = inputs().state.campaign.roles[data_->battleRoles[i].rnum].DefPoi;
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
        campaign_.paySkillCost(rnum, BattleSkill::Poison);
        int bnum1 = data_->battleField[2][data_->battleAimX][data_->battleAimY];
        if (data_->battleRoles[bnum1].Team != data_->battleRoles[bnum].Team)
        {
            int rnum1 = data_->battleRoles[bnum1].rnum;
            int addpoi = campaign_.poison(rnum, rnum1);
            battleRules(policy()).awardSkillExperience(*this, bnum, bnum1, addpoi);
            data_->battleRoles[bnum1].ShowNumber = addpoi;
            setAnimationPosition(0, 0);
            prepareBattleActionAnimation(bnum, 0);
            emitBattleEffect(bnum, 30, 0);
            emitBattleNumbers(2);
        }
    }
}

void BattleSystem::medicine(int bnum, bool targeted)
{
    int rnum = data_->battleRoles[bnum].rnum;
    int med = inputs().state.campaign.roles[rnum].Medicine;
    int step = med / 15 + 1;
    if (step > 15)
    {
        step = 15;
    }
    calCanSelect(bnum, BattleSelectionMode::TargetInRange, step);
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
        campaign_.paySkillCost(rnum, BattleSkill::Medicine);
        int bnum1 = data_->battleField[2][data_->battleAimX][data_->battleAimY];
        if (data_->battleRoles[bnum1].Team == data_->battleRoles[bnum].Team)
        {
            int rnum1 = data_->battleRoles[bnum1].rnum;
            int addlife = campaign_.heal(rnum, rnum1);
            data_->battleRoles[bnum1].ShowNumber = addlife;
            battleRules(policy()).awardSkillExperience(*this, bnum, bnum1, addlife);
            setAnimationPosition(0, 0);
            prepareBattleActionAnimation(bnum, 0);
            emitBattleEffect(bnum, 0, 1);
            emitBattleNumbers(3);
        }
    }
}

void BattleSystem::medPoison(int bnum, bool targeted)
{
    int rnum = data_->battleRoles[bnum].rnum;
    int medpoi = inputs().state.campaign.roles[rnum].MedPoi;
    int step = medpoi / 15 + 1;
    if (step > 15)
    {
        step = 15;
    }
    calCanSelect(bnum, BattleSelectionMode::TargetInRange, step);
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
        campaign_.paySkillCost(rnum, BattleSkill::Detox);
        int bnum1 = data_->battleField[2][data_->battleAimX][data_->battleAimY];
        if (data_->battleRoles[bnum1].Team == data_->battleRoles[bnum].Team)
        {
            int rnum1 = data_->battleRoles[bnum1].rnum;
            int minuspoi = campaign_.detox(rnum, rnum1);
            data_->battleRoles[bnum1].ShowNumber = minuspoi;
            battleRules(policy()).awardSkillExperience(*this, bnum, bnum1, minuspoi);
            setAnimationPosition(0, 0);
            prepareBattleActionAnimation(bnum, 0);
            emitBattleEffect(bnum, 36, 1);
            emitBattleNumbers(4);
        }
    }
}

void BattleSystem::useHiddenWeapon(int bnum, int inum, bool targeted)
{
    int rnum = data_->battleRoles[bnum].rnum;
    int hidden = inputs().state.campaign.roles[rnum].HidWeapon;
    int step = hidden / 15 + 1;
    calCanSelect(bnum, BattleSelectionMode::TargetInRange, step);
    bool select = targeted;
    int eventnum = (inum < 0) ? -1 : inputs().state.campaign.items[inum].Unknown7;
    if (eventnum > 0)
    {
        transfer_.script = ScriptInvocation{eventnum};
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
            for (int i = 0; i < inputs().content.maxItemAmount; i++)
            {
                if (inputs().state.campaign.inventory[i].Amount > 0 && inputs().state.campaign.inventory[i].Number >= 0)
                {
                    if (inputs().state.campaign.items[inputs().state.campaign.inventory[i].Number].ItemType == 4 && inputs().state.campaign.items[inputs().state.campaign.inventory[i].Number].AddCurrentHP < maxhurt)
                    {
                        maxhurt = inputs().state.campaign.items[inputs().state.campaign.inventory[i].Number].AddCurrentHP;
                        inum = inputs().state.campaign.inventory[i].Number;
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
                if (inputs().state.campaign.roles[rnum].TakingItemAmount[i] > 0 && inputs().state.campaign.roles[rnum].TakingItem[i] >= 0)
                {
                    int itemNum = inputs().state.campaign.roles[rnum].TakingItem[i];
                    if (inputs().state.campaign.items[itemNum].ItemType == 4 && inputs().state.campaign.items[itemNum].AddCurrentHP < maxhurt)
                    {
                        maxhurt = inputs().state.campaign.items[itemNum].AddCurrentHP;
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
                campaign_.changeItemQuantity(inum, -1);
            }
            else
            {
                campaign_.changePersonalItemQuantity(rnum, inum, -1);
            }

            int bnum1 = data_->battleField[2][data_->battleAimX][data_->battleAimY];
            if (data_->battleRoles[bnum1].Team != data_->battleRoles[bnum].Team)
            {
                int hurt = battleRules(policy()).hiddenWeapon(*this, bnum, bnum1, inputs().state.campaign.items[inum]);
                data_->battleRoles[bnum1].ShowNumber = hurt;
                setAnimationPosition(0, 0);
                emitBattleCaption(inum, 1);
                prepareBattleActionAnimation(bnum, 0);
                emitBattleEffect(bnum, inputs().state.campaign.items[inum].AmiNum);
                emitBattleNumbers(0);
            }
        }
    }
}

void BattleSystem::rest(int bnum)
{
    data_->battleRoles[bnum].Acted = 1;
    battleRules(policy()).rest(*this, bnum);
}

// ---- AI ----

void BattleSystem::autoBattle(int bnum)
{
    int rnum = data_->battleRoles[bnum].rnum;
    events_.emplace_back(BattleActorReadyEvent{captureBattleScene(), bnum});

    if (((data_->battleRoles[bnum].Team == 0) && (data_->battleRoles[bnum].AutoMode == 2)) || (data_->battleRoles[bnum].Team != 0))
    {
        if (data_->battleRoles[bnum].Acted != 1 && inputs().state.campaign.roles[rnum].CurrentHP < inputs().state.campaign.roles[rnum].MaxHP / 5)
        {
            if (random_.next() % 100 < 70)
            {
                if (inputs().state.campaign.roles[rnum].Medicine >= 50 && inputs().state.campaign.roles[rnum].PhyPower >= 50 && random_.next() % 100 < 50)
                {
                    medicine(bnum);
                }
                else
                {
                    autoUseItem(bnum, &TItem::AddCurrentHP);
                }
            }
        }

        if (data_->battleRoles[bnum].Acted != 1 && inputs().state.campaign.roles[rnum].CurrentMP < inputs().state.campaign.roles[rnum].MaxMP / 5)
        {
            if (random_.next() % 100 < 60)
            {
                autoUseItem(bnum, &TItem::AddCurrentMP);
            }
        }

        if (data_->battleRoles[bnum].Acted != 1 && inputs().state.campaign.roles[rnum].PhyPower < 20)
        {
            if (random_.next() % 100 < 80)
            {
                autoUseItem(bnum, &TItem::AddPhyPower);
            }
        }
    }

    if (((data_->battleRoles[bnum].Team == 0) && (data_->battleRoles[bnum].AutoMode == 2)) || (data_->battleRoles[bnum].Team != 0))
    {
        int moveX = data_->battleAimX;
        int moveY = data_->battleAimY;
        int targetX = -1;
        int targetY = -1;

        if (data_->battleRoles[bnum].Acted != 1 && inputs().state.campaign.roles[rnum].Medicine > 50 && inputs().state.campaign.roles[rnum].PhyPower >= 70)
        {
            if (random_.next() % 100 < 50)
            {
                const auto choice = nearestMoveByPro({{bnum}, TargetTeam::Ally, 0, 17, PropertyPreference::Lowest, TargetCondition::NeedsHealing});
                moveX = choice.move.x;
                moveY = choice.move.y;
                targetX = choice.target.x;
                targetY = choice.target.y;
                if (targetX != -1)
                {
                    data_->battleAimX = moveX;
                    data_->battleAimY = moveY;
                    moveBattleActor(bnum);
                    data_->battleAimX = targetX;
                    data_->battleAimY = targetY;
                    medicine(bnum);
                }
            }
        }

        if (data_->battleRoles[bnum].Acted != 1 && inputs().state.campaign.roles[rnum].MedPoi > 50 && inputs().state.campaign.roles[rnum].PhyPower >= 70)
        {
            if (random_.next() % 100 < 50)
            {
                const auto choice = nearestMoveByPro({{bnum}, TargetTeam::Ally, 0, 20, PropertyPreference::Highest, TargetCondition::NeedsDetox});
                moveX = choice.move.x;
                moveY = choice.move.y;
                targetX = choice.target.x;
                targetY = choice.target.y;
                if (targetX != -1)
                {
                    data_->battleAimX = moveX;
                    data_->battleAimY = moveY;
                    moveBattleActor(bnum);
                    data_->battleAimX = targetX;
                    data_->battleAimY = targetY;
                    medPoison(bnum);
                }
            }
        }

        if (data_->battleRoles[bnum].Acted != 1 && inputs().state.campaign.roles[rnum].UsePoi > inputs().state.campaign.roles[rnum].Attack && inputs().state.campaign.roles[rnum].PhyPower >= 60)
        {
            if (random_.next() % 100 < 50)
            {
                const auto choice = nearestMoveByPro({{bnum}, TargetTeam::Enemy, std::min(inputs().state.campaign.roles[rnum].UsePoi / 15 + 1, 15), 49, PropertyPreference::Lowest, TargetCondition::Any});
                moveX = choice.move.x;
                moveY = choice.move.y;
                targetX = choice.target.x;
                targetY = choice.target.y;
                if (targetX != -1)
                {
                    data_->battleAimX = moveX;
                    data_->battleAimY = moveY;
                    moveBattleActor(bnum);
                    data_->battleAimX = targetX;
                    data_->battleAimY = targetY;
                    usePoison(bnum);
                }
            }
        }
    }

    // 暗器：HidWeapon > Attack 或没有攻击武功时使用暗器
    // 适用于策略型(AutoMode==2)、全攻型(AutoMode==1)及敌方
    if ((((data_->battleRoles[bnum].Team == 0) && ((data_->battleRoles[bnum].AutoMode == 1) || (data_->battleRoles[bnum].AutoMode == 2))) || (data_->battleRoles[bnum].Team != 0))
        && data_->battleRoles[bnum].Acted != 1 && inputs().state.campaign.roles[rnum].HidWeapon > 0 && inputs().state.campaign.roles[rnum].PhyPower >= 30)
    {
        bool hasNoMagic = true;
        for (int i = 0; i < 10; i++)
        {
            if (inputs().state.campaign.roles[rnum].Magic[i] > 0)
            {
                hasNoMagic = false;
                break;
            }
        }
        if (inputs().state.campaign.roles[rnum].HidWeapon > inputs().state.campaign.roles[rnum].Attack || hasNoMagic)
        {
            int moveX = data_->battleAimX, moveY = data_->battleAimY, targetX = -1, targetY = -1;
            const auto choice = nearestMoveByPro({{bnum}, TargetTeam::Enemy, 1, 17, PropertyPreference::Lowest, TargetCondition::Any});
            moveX = choice.move.x;
            moveY = choice.move.y;
            targetX = choice.target.x;
            targetY = choice.target.y;
            if (targetX != -1)
            {
                data_->battleAimX = moveX;
                data_->battleAimY = moveY;
                moveBattleActor(bnum);
                data_->battleAimX = targetX;
                data_->battleAimY = targetY;
                useHiddenWeapon(bnum, -1);
            }
        }
    }

    if ((((data_->battleRoles[bnum].Team == 0) && ((data_->battleRoles[bnum].AutoMode == 1) || (data_->battleRoles[bnum].AutoMode == 2))) || (data_->battleRoles[bnum].Team != 0))
        && data_->battleRoles[bnum].Acted != 1 && inputs().state.campaign.roles[rnum].PhyPower >= 10)
    {
        calCanSelect(bnum, BattleSelectionMode::Movement, data_->battleRoles[bnum].Step);
        int curBx1 = -1, curBy1 = -1, curAx1 = -1, curAy1 = -1;
        int curMnum = -1, curMaxHurt = 0, curlevel = 0, chosenMagicIndex = -1;
        for (int magicIndex = 0; magicIndex < 10; magicIndex++)
        {
            int mnum = inputs().state.campaign.roles[rnum].Magic[magicIndex];
            if (mnum > 0)
            {
                int level = inputs().state.campaign.roles[rnum].MagLevel[magicIndex] / 100 + 1;
                if (inputs().state.campaign.roles[rnum].CurrentMP < inputs().state.campaign.magics[mnum].NeedMP * ((level + 1) / 2))
                {
                    level = (inputs().state.campaign.roles[rnum].CurrentMP / inputs().state.campaign.magics[mnum].NeedMP) * 2;
                }
                if (level > 10)
                {
                    level = 10;
                }
                if (level <= 0)
                {
                    level = 1;
                }
                const auto choice = tryMoveAttack({{bnum}, mnum, level});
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
            moveBattleActor(bnum);
            data_->battleAimX = curAx1;
            data_->battleAimY = curAy1;
            setAnimationPosition(inputs().state.campaign.magics[curMnum].AttAreaType, inputs().state.campaign.magics[curMnum].MoveDistance[curlevel - 1], inputs().state.campaign.magics[curMnum].AttDistance[curlevel - 1]);
            data_->battleRoles[bnum].Acted = 1;
            beginBattleAttack(scriptDepth(), bnum, chosenMagicIndex, curMnum, curlevel);
        }
    }

    if (data_->battleRoles[bnum].Acted != 1)
    {
        if (((data_->battleRoles[bnum].Team == 0) && ((data_->battleRoles[bnum].AutoMode == 1) || (data_->battleRoles[bnum].AutoMode == 2))) || (data_->battleRoles[bnum].Team != 0))
        {
            const auto choice = nearestMoveByPro({{bnum}, TargetTeam::Enemy, 1, 0, PropertyPreference::Nearest, TargetCondition::Any});
            data_->battleAimX = choice.move.x;
            data_->battleAimY = choice.move.y;
            moveBattleActor(bnum);
        }
        rest(bnum);
    }
}

void BattleSystem::autoUseItem(int bnum, int16_t TItem::*field)
{
    int rnum = data_->battleRoles[bnum].rnum;
    int p = -1;
    int temp = 10;

    if (data_->battleRoles[bnum].Team != 0)
    {
        for (int i = 0; i < 4; i++)
        {
            if (inputs().state.campaign.roles[rnum].TakingItem[i] >= 0)
            {
                if (inputs().state.campaign.items[inputs().state.campaign.roles[rnum].TakingItem[i]].*field > temp)
                {
                    temp = inputs().state.campaign.items[inputs().state.campaign.roles[rnum].TakingItem[i]].*field;
                    p = i;
                }
            }
        }
    }
    else
    {
        for (int i = 0; i < inputs().content.maxItemAmount; i++)
        {
            if (inputs().state.campaign.inventory[i].Amount > 0 && inputs().state.campaign.items[inputs().state.campaign.inventory[i].Number].ItemType == 3)
            {
                if (inputs().state.campaign.items[inputs().state.campaign.inventory[i].Number].*field > temp)
                {
                    temp = inputs().state.campaign.items[inputs().state.campaign.inventory[i].Number].*field;
                    p = i;
                }
            }
        }
    }

    if (p >= 0)
    {
        int inum = (data_->battleRoles[bnum].Team != 0) ? inputs().state.campaign.roles[rnum].TakingItem[p] : inputs().state.campaign.inventory[p].Number;
        const auto before = inputs().state.campaign.roles[rnum];
        campaign_.applyItem(rnum, inum, 1);
        events_.emplace_back(RoleProgressEvent{RoleProgressKind::Consumed, rnum, inputs().state.campaign.roles[rnum], 1,
            cp950toutf8(inputs().state.campaign.items[inum].Name, sizeof(inputs().state.campaign.items[inum].Name)), before, false});
        if (data_->battleRoles[bnum].Team != 0)
        {
            campaign_.changePersonalItemQuantity(rnum, inputs().state.campaign.roles[rnum].TakingItem[p], -1);
        }
        else
        {
            campaign_.changeItemQuantity(inputs().state.campaign.inventory[p].Number, -1);
        }
        data_->battleRoles[bnum].Acted = 1;
    }
}

AttackSearchResult BattleSystem::tryMoveAttack(const AttackSearch& search)
{
    const int bnum = search.actor.value, mnum = search.magicId, level = search.level;
    AttackSearchResult result;
    int step = data_->battleRoles[bnum].Step;

    int aimHurt[64][64];
    memset(aimHurt, 0xFF, sizeof(aimHurt));

    int areaType = inputs().state.campaign.magics[mnum].AttAreaType;
    int distance = inputs().state.campaign.magics[mnum].MoveDistance[level - 1];
    int range = inputs().state.campaign.magics[mnum].AttDistance[level - 1];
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
                            setAnimationPosition2(curX, curY, i1, i2, areaType, distance, range);
                        }

                        int temphurt = 0;
                        if ((areaType == 0 || areaType == 3) && aimHurt[i1][i2] >= 0)
                        {
                            if (aimHurt[i1][i2] > 0)
                            {
                                temphurt = aimHurt[i1][i2] + random_.next() % 5 - random_.next() % 5;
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
                                    temphurt += calHurtValue2(bnum, i, mnum, level);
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

MovementSearchResult BattleSystem::nearestMoveByPro(const MovementSearch& search)
{
    const int bnum = search.actor.value;
    const int prolist = search.property;
    int keepDis = search.distance;
    const auto preference = search.preference;
    MovementSearchResult result;
    calCanSelect(bnum, BattleSelectionMode::Movement, data_->battleRoles[bnum].Step);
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

    if (preference != PropertyPreference::Nearest && prolist >= 0 && prolist < (int)(sizeof(inputs().state.campaign.roles[0].Data) / sizeof(inputs().state.campaign.roles[0].Data[0])))
    {
        for (int i = 0; i < data_->battleRoleCount; i++)
        {
            int rnum = data_->battleRoles[i].rnum;
            bool teamMatch = (search.team == TargetTeam::Enemy) ? myteam != data_->battleRoles[i].Team : myteam == data_->battleRoles[i].Team;
            if (teamMatch && data_->battleRoles[i].Dead == 0 && inputs().state.campaign.roles[rnum].Data[prolist] * (preference == PropertyPreference::Highest ? 1 : -1) > tempPro * (preference == PropertyPreference::Highest ? 1 : -1))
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
                        check = (inputs().state.campaign.roles[rnum].CurrentHP < inputs().state.campaign.roles[rnum].MaxHP * 2 / 3);
                        break;
                    case TargetCondition::NeedsDetox:
                        check = (inputs().state.campaign.roles[rnum].Poison > 33);
                        break;
                    }
                    if (check)
                    {
                        aimX = data_->battleRoles[i].X;
                        aimY = data_->battleRoles[i].Y;
                        tempPro = inputs().state.campaign.roles[rnum].Data[prolist];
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

ActionResult BattleSystem::executeBattleCommand(int actor, const BattleCommand &c)
{
    auto info = evaluateBattleAction(inputs(), actor, c);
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
        calCanSelect(actor, BattleSelectionMode::Movement, b.Step);
        moveBattleActor(actor);
        break;
    case BattleAction::Attack: {
        setAnimationPosition(info.area, info.range, info.radius);
        b.Acted = 1;
        const auto slot = std::get<AttackCommand>(command).slot.value;
        beginBattleAttack(scriptDepth(), actor, slot, inputs().state.campaign.roles[role].Magic[slot], inputs().state.campaign.roles[role].MagLevel[slot] / 100 + 1);
        break;
    }
    case BattleAction::Poison:
        usePoison(actor, true);
        break;
    case BattleAction::Detox:
        medPoison(actor, true);
        break;
    case BattleAction::Medicine:
        medicine(actor, true);
        break;
    case BattleAction::Item: {
        const auto item = std::get<UseBattleItemCommand>(command).item.value;
        transfer_.item = item;
        if (inputs().state.campaign.items[item].ItemType == static_cast<int>(BattleItemCategory::MedicineOrFood))
        {
            const auto before = inputs().state.campaign.roles[role];
            campaign_.applyItem(role, item, 1);
            events_.emplace_back(RoleProgressEvent{RoleProgressKind::Consumed, role, inputs().state.campaign.roles[role], 1,
                cp950toutf8(inputs().state.campaign.items[item].Name, sizeof(inputs().state.campaign.items[item].Name)), before});
            campaign_.changeItemQuantity(item, -1);
            b.Acted = 1;
        }
        else useHiddenWeapon(actor, item, true);
        break;
    }
    case BattleAction::Wait:
        wait(actor);
        break;
    case BattleAction::Rest:
        rest(actor);
        break;
    case BattleAction::Status:
        break;
    case BattleAction::Special:
        transfer_.script = ScriptInvocation{mods::active(policy()).battleSpecialEvent()};
        break;
    case BattleAction::AiTurn:
        b.Auto = 1;
        autoBattle(actor);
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
void BattleSystem::bind(BattleView view, ScriptMachine& scripts)
{
    view_ = std::make_unique<BattleView>(view); scripts_ = &scripts;
}
RuleExecution BattleSystem::policy() const { return {inputs(), random_}; }
size_t BattleSystem::scriptDepth() const { return scripts_->view().scriptContinuation.frames.size(); }
bool BattleSystem::blocksScript(size_t depth) const
{
    return (data_->battleOperation && depth <= data_->battleOperation->scriptDepth) ||
        (data_->battleAttack && depth <= data_->battleAttack->scriptDepth);
}
BattleSystem::~BattleSystem() = default;
void BattleSystem::reset()
{
    *data_ = {};
    transfer_ = {};
}
void BattleSystem::setScriptAim(int x, int y) { data_->battleAimX = x; data_->battleAimY = y; }

void BattleSystem::beginBattleOperation(int battle, int getexp, bool returnToScript, int winJump, int lossJump)
{
    if (data_->battleOperation || data_->battleControl) throw std::runtime_error("A battle is already active");
    const auto validation = validateBattleEntry(inputs(), battle);
    if (!validation.accepted) throw std::runtime_error(validation.reason);
    BattleOperationContinuation operation;
    operation.battle = battle;
    operation.getexp = getexp;
    operation.scriptDepth = scriptDepth();
    operation.returnToScript = returnToScript;
    operation.winJump = winJump;
    operation.lossJump = lossJump;
    data_->battleOperation = operation;
}

ActionResult BattleSystem::submitBattleRoster(const AnswerBattleRoster& answer)
{
    const auto validation = validateBattleRoster(inputs(), answer);
    if (!validation.accepted) return validation;
    for (int slot = 0; slot < 6; ++slot)
        if (answer.mask & (1 << slot))
            initialBRole({data_->battleRoleCount++}, {inputs().state.campaign.teamList[slot]}, 0, {data_->battleRecord.TeamX[slot], data_->battleRecord.TeamY[slot]});
    for (int slot = 0; slot < 6; ++slot)
        if (data_->battleRecord.TeamMate[slot] > 0 && !campaign_.isPartyMember(data_->battleRecord.TeamMate[slot]))
            initialBRole({data_->battleRoleCount++}, {data_->battleRecord.TeamMate[slot]}, 0, {data_->battleRecord.TeamX[slot], data_->battleRecord.TeamY[slot] + 1});
    data_->battleOperation->stage = BattleOperationStage::Enter;
    return {};
}

bool BattleSystem::advanceBattleOperation()
{
    if (!data_->battleOperation) return false;
    auto& operation = *data_->battleOperation;
    switch (operation.stage)
    {
    case BattleOperationStage::Initialize:
        data_->currentBattle = operation.battle;
        data_->battleResult = 0;
        data_->battleRound = 1;
        if (initialBField())
        {
            operation.decision = data_->nextBattleDecision++;
            operation.stage = BattleOperationStage::Roster;
        }
        else operation.stage = BattleOperationStage::Enter;
        return true;
    case BattleOperationStage::Roster: return false;
    case BattleOperationStage::Enter:
        transfer_.location = 2;
        for (int actor = 0; actor < data_->battleRoleCount; ++actor) { data_->battleRoles[actor].AutoMode = 1; data_->battleRoles[actor].BHead = actor; }
        events_.emplace_back(BattleStartedEvent{data_->currentBattle, data_->battleRecord.MusicNum, inputs().state.campaign.semiRealTime == 1, captureBattleScene()});
        beginBattleControl();
        operation.stage = BattleOperationStage::Combat;
        return true;
    case BattleOperationStage::Combat:
        if (data_->battleControl) return advanceBattleControl();
        operation.stage = BattleOperationStage::Restore;
        return true;
    case BattleOperationStage::Restore:
        restoreRoleStatus();
        operation.actor = 0;
        operation.stage = data_->battleResult == 1 || (data_->battleResult == 2 && operation.getexp != 0)
            ? BattleOperationStage::Experience : BattleOperationStage::Finish;
        return true;
    case BattleOperationStage::Experience:
        if (operation.actor < data_->battleRoleCount) awardBattleExperience(operation.actor++);
        else { operation.actor = 0; operation.stage = BattleOperationStage::Levels; }
        return true;
    case BattleOperationStage::Levels:
        if (operation.actor >= data_->battleRoleCount) { operation.actor = 0; operation.stage = BattleOperationStage::Books; }
        else if (!advanceBattleLevel(operation.actor)) ++operation.actor;
        return true;
    case BattleOperationStage::Books:
        if (operation.actor < data_->battleRoleCount) advanceBattleBook(operation.actor++);
        else operation.stage = BattleOperationStage::Finish;
        return true;
    case BattleOperationStage::Finish:
        if (operation.returnToScript)
        {
            transfer_.returned = BattleScriptReturn{operation.scriptDepth, data_->battleResult == 1, operation.winJump, operation.lossJump};
        }
        events_.emplace_back(BattleFinishedEvent{data_->battleResult,
            inputs().state.exploration.currentScene >= 0 ? inputs().state.campaign.scenes[inputs().state.exploration.currentScene].EntranceMusic : -1});
        transfer_.location = 1;
        data_->battleOperation.reset();
        return true;
    }
    return false;
}

BattleSceneImage BattleSystem::captureBattleScene()
{
    const auto& state = inputs().state;
    BattleSceneImage image;
    image.cameraX = state.battle.battleCursorX;
    image.cameraY = state.battle.battleCursorY;
    image.aimX = state.battle.battleAimX;
    image.aimY = state.battle.battleAimY;
    image.actors = captureBattleImages(state);
    image.progress = state.campaign.semiRealTime == 1;
    image.map = state.battle.battleRecord.BFieldNum;
    const auto& content = inputs().content;
    const int offset = image.map > 0 && image.map <= int(content.battleFieldOffsets.size()) ? content.battleFieldOffsets[image.map - 1] / 2 : 0;
    const size_t words = sizeof(BattleMapImage) / sizeof(int16_t);
    if (image.map < 0 || image.map >= int(content.battleFieldOffsets.size()) || offset < 0 || size_t(offset) + words > content.battleFields.size() || std::memcmp(content.battleFields.data() + offset, state.battle.battleField, sizeof(BattleMapImage)) != 0)
    {
        auto terrain = std::make_unique<BattleMapImage>();
        std::memcpy(terrain->tiles, state.battle.battleField, sizeof(terrain->tiles));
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

ActionResult BattleSystem::submitBattleCommand(const SubmitBattleAction& action)
{
    auto validation = validateBattleCommand(inputs(), action);
    if (!validation.accepted) return validation;
    auto& control = *data_->battleControl;
    auto& actor = data_->battleRoles[control.actor];
    control.command = action.command;
    control.before = captureBattleImages(inputs().state);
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
    else result = executeBattleCommand(control.actor, action.command);
    if (result.accepted) control.stage = BattleControlStage::AfterAction;
    return result;
}

bool BattleSystem::advanceBattleControl()
{
    if (!data_->battleControl) return false;
    auto& control = *data_->battleControl;
    switch (control.stage)
    {
    case BattleControlStage::Cycle:
        calMoveAbility();
        if (inputs().state.campaign.semiRealTime == 0) reArrangeBRole();
        clearDeadRolePic();
        for (int actor = 0; actor < data_->battleRoleCount; ++actor) { data_->battleRoles[actor].Acted = 0; data_->battleRoles[actor].ShowNumber = 0; }
        std::memset(data_->battleField[4], 0, sizeof(data_->battleField[4]));
        control.actor = 0;
        control.stage = inputs().state.campaign.semiRealTime == 1 ? BattleControlStage::Progress : BattleControlStage::Actor;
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
            events_.emplace_back(BattleProgressEvent{captureBattleScene()});
        return true;
    case BattleControlStage::Actor:
    {
        if (control.actor >= data_->battleRoleCount || data_->battleResult != 0) { control.stage = BattleControlStage::RoundEnd; return true; }
        transfer_.actor = control.actor;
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
            control.before = captureBattleImages(inputs().state);
            autoBattle(control.actor);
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
            events_.emplace_back(BattleCommandResolvedEvent{control.actor, command,
                command.item >= 0 && command.item < inputs().state.campaign.itemCount && inputs().state.campaign.items[command.item].ItemType == 3,
                std::move(control.before), captureBattleImages(inputs().state)});
            control.command.reset();
        }
        clearDeadRolePic();
        data_->battleResult = battleStatus();
        if (data_->battleRoles[control.actor].Acted == 1)
        {
            ++control.actor;
            control.stage = inputs().state.campaign.semiRealTime == 1 ? BattleControlStage::RoundEnd : BattleControlStage::Actor;
        }
        else control.stage = BattleControlStage::Actor;
        return true;
    case BattleControlStage::RoundEnd:
        ++data_->battleRound;
        calPoiHurtLife();
        if (data_->battleResult == 0) control.stage = BattleControlStage::Cycle;
        else data_->battleControl.reset();
        return true;
    }
    return false;
}

bool BattleSystem::advanceBattleAttack()
{
    if (!data_->battleAttack || scriptDepth() > data_->battleAttack->scriptDepth) return false;
    auto& attack = *data_->battleAttack;
    auto& role = inputs().state.campaign.roles[data_->battleRoles[attack.actor].rnum];
    const auto& rules = battleRules(policy());
    switch (attack.stage)
    {
    case BattleAttackStage::Strike:
        if (attack.strike >= rules.strikeCount(role)) { attack.stage = BattleAttackStage::Finish; return true; }
        {
            const int tier = campaign_.beginStrike(data_->battleRoles[attack.actor].rnum, attack.slot, attack.level);
            if (inputs().state.campaign.magics[attack.magic].Unknown[4] > 0) transfer_.script = ScriptInvocation{inputs().state.campaign.magics[attack.magic].Unknown[4]};
            else attackAction(attack.actor, attack.magic, tier);
            attack.stage = BattleAttackStage::Return;
        }
        return true;
    case BattleAttackStage::Return:
        campaign_.finishStrike(data_->battleRoles[attack.actor].rnum, attack.slot);
        ++attack.strike;
        attack.stage = BattleAttackStage::Strike;
        return true;
    case BattleAttackStage::Finish:
        campaign_.finishAttack(data_->battleRoles[attack.actor].rnum);
        data_->battleAttack.reset();
        return true;
    }
    return false;
}

} // namespace kysppc
