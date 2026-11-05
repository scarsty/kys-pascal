#include "kys_operations.h"
#include "kys_queries.h"
#include "kys_runtime.h"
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

bool initialBField(GameRuntime& game)
{
    const auto validation = validateBattleEntry(game, game.state.currentBattle);
    if (!validation.accepted) throw std::runtime_error(validation.reason);
    game.state.battleRecord = game.content.battles[game.state.currentBattle];
    const int field = game.state.battleRecord.BFieldNum;
    const int offset = field ? game.content.battleFieldOffsets[field - 1] / 2 : 0;
    std::memcpy(game.state.battleField[0], game.content.battleFields.data() + offset, 64 * 64 * 2 * sizeof(int16_t));

    for (int i1 = 0; i1 < 64; i1++)
    {
        for (int i2 = 0; i2 < 64; i2++)
        {
            game.state.battleField[2][i1][i2] = -1;
        }
    }
    game.state.battleRoleCount = 0;
    bool result = true;

    for (int i = 0; i < 6; i++)
    {
        int x = game.state.battleRecord.TeamX[i], y = game.state.battleRecord.TeamY[i];
        if (game.state.battleRecord.AutoTeamMate[i] >= 0)
        {
            initialBRole(game, game.state.battleRoleCount, game.state.battleRecord.AutoTeamMate[i], 0, x, y);
            game.state.battleRoleCount++;
        }
    }
    if (game.state.battleRoleCount > 0)
    {
        result = false;
    }

    for (int i = 0; i < 20; i++)
    {
        int x = game.state.battleRecord.EnemyX[i], y = game.state.battleRecord.EnemyY[i];
        if (game.state.battleRecord.Enemy[i] >= 0)
        {
            initialBRole(game, game.state.battleRoleCount, game.state.battleRecord.Enemy[i], 1, x, y);
            game.state.battleRoleCount++;
        }
    }
    return result;
}

void initialBRole(GameRuntime& game, int i, int rnum, int team, int x, int y)
{
    if (i < 0 || i >= 200)
    {
        return;
    }
    game.state.battleRoles[i].rnum = rnum;
    game.state.battleRoles[i].Team = team;
    game.state.battleRoles[i].Y = y;
    game.state.battleRoles[i].X = x;
    game.state.battleRoles[i].Face = (team == 0) ? 2 : 1;
    game.state.battleRoles[i].Dead = 0;
    game.state.battleRoles[i].Step = 0;
    game.state.battleRoles[i].Acted = 0;
    game.state.battleRoles[i].ExpGot = 0;
    game.state.battleRoles[i].Auto = 0;
    game.state.battleRoles[i].RealSpeed = 0;
    game.state.battleRoles[i].RealProgress = gameRandom(game.state) % 7000;
}

void calMoveAbility(GameRuntime& game)
{
    for (int i = 0; i < game.state.battleRoleCount; i++)
    {
        int rnum = game.state.battleRoles[i].rnum;
        int addspeed = 0;
        if (game.state.roles[rnum].Equip[0] >= 0)
        {
            addspeed += game.state.items[game.state.roles[rnum].Equip[0]].AddSpeed;
        }
        if (game.state.roles[rnum].Equip[1] >= 0)
        {
            addspeed += game.state.items[game.state.roles[rnum].Equip[1]].AddSpeed;
        }
        game.state.battleRoles[i].Step = (game.state.roles[rnum].Speed + addspeed) / 15;
        if (game.state.battleRoles[i].Step > 15)
        {
            game.state.battleRoles[i].Step = 15;
        }
        if (game.state.semiRealTime == 1)
        {
            game.state.battleRoles[i].RealSpeed = (int)((game.state.roles[rnum].Speed + addspeed) / (log10((double)game.content.maxProList[44 - 43]) - 1)) - game.state.roles[rnum].Hurt / 10 - game.state.roles[rnum].Poison / 30;
            if (game.state.battleRoles[i].RealSpeed > 200)
            {
                game.state.battleRoles[i].RealSpeed = 200 + (game.state.battleRoles[i].RealSpeed - 200) / 3;
            }
            if (game.state.battleRoles[i].Step > 7)
            {
                game.state.battleRoles[i].Step = 7;
            }
        }
    }
}

void reArrangeBRole(GameRuntime& game)
{
    for (int i1 = 0; i1 < game.state.battleRoleCount - 1; i1++)
    {
        for (int i2 = i1 + 1; i2 < game.state.battleRoleCount; i2++)
        {
            if (game.state.roles[game.state.battleRoles[i1].rnum].Speed * 10 + gameRandom(game.state) % 10 < game.state.roles[game.state.battleRoles[i2].rnum].Speed * 10 + gameRandom(game.state) % 10)
            {
                std::swap(game.state.battleRoles[i1], game.state.battleRoles[i2]);
            }
        }
    }
    for (int i1 = 0; i1 < 64; i1++)
    {
        for (int i2 = 0; i2 < 64; i2++)
        {
            game.state.battleField[2][i1][i2] = -1;
        }
    }
    for (int i = 0; i < game.state.battleRoleCount; i++)
    {
        game.state.battleField[2][game.state.battleRoles[i].X][game.state.battleRoles[i].Y] = (game.state.battleRoles[i].Dead == 0) ? i : -1;
    }
}

int battleStatus(GameState& state)
{
    int sum0 = 0, sum1 = 0;
    for (int i = 0; i < state.battleRoleCount; i++)
    {
        if (state.battleRoles[i].Team == 0 && state.battleRoles[i].Dead == 0)
        {
            sum0++;
        }
        if (state.battleRoles[i].Team == 1 && state.battleRoles[i].Dead == 0)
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

bool moveBattleActor(GameRuntime& game, int bnum)
{
    bool result = abs(game.state.battleAimX - game.state.battleCursorX) + abs(game.state.battleAimY - game.state.battleCursorY) > 0;
    if (game.state.battleField[3][game.state.battleAimX][game.state.battleAimY] > 0)
    {
        int xinc[] = { 0, 1, -1, 0, 0 }, yinc[] = { 0, 0, 0, 1, -1 };
        int16_t linebx[4097], lineby[4097];
        linebx[0] = game.state.battleCursorX;
        lineby[0] = game.state.battleCursorY;
        linebx[game.state.battleField[3][game.state.battleAimX][game.state.battleAimY]] = game.state.battleAimX;
        lineby[game.state.battleField[3][game.state.battleAimX][game.state.battleAimY]] = game.state.battleAimY;
        int a = game.state.battleField[3][game.state.battleAimX][game.state.battleAimY] - 1;
        while (a >= 0)
        {
            bool seekError = true;
            for (int i = 1; i <= 4; i++)
            {
                int tx = linebx[a + 1] + xinc[i], ty = lineby[a + 1] + yinc[i];
                if (tx >= 0 && tx < 64 && ty >= 0 && ty < 64 && game.state.battleField[3][tx][ty] == game.state.battleField[3][linebx[a + 1]][lineby[a + 1]] - 1)
                {
                    linebx[a] = tx;
                    lineby[a] = ty;
                    seekError = false;
                    // Equal-distance paths may enter an enemy's adjacency.
                    // Prefer a predecessor that can be traversed without
                    // stopping, as in Pascal MoveAmination.
                    if (game.state.battleField[7][tx][ty] == 0 || (game.state.battleField[7][tx][ty] == 1 && tx == game.state.battleAimX && ty == game.state.battleAimY))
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
        BattleMovementEvent movement{bnum, {{game.state.battleCursorX, game.state.battleCursorY}}, captureBattleScene(game)};
        int j = 1;
        while (true)
        {
            if (game.state.battleRoles[bnum].Step == 0 || (game.state.battleCursorX == game.state.battleAimX && game.state.battleCursorY == game.state.battleAimY))
            {
                break;
            }
            if (linebx[j] > game.state.battleCursorX && lineby[j] == game.state.battleCursorY)
            {
                game.state.battleRoles[bnum].Face = 3;
            }
            else if (linebx[j] < game.state.battleCursorX && lineby[j] == game.state.battleCursorY)
            {
                game.state.battleRoles[bnum].Face = 0;
            }
            else if (linebx[j] == game.state.battleCursorX && lineby[j] < game.state.battleCursorY)
            {
                game.state.battleRoles[bnum].Face = 2;
            }
            else
            {
                game.state.battleRoles[bnum].Face = 1;
            }
            if (game.state.battleField[2][game.state.battleCursorX][game.state.battleCursorY] == bnum)
            {
                game.state.battleField[2][game.state.battleCursorX][game.state.battleCursorY] = -1;
            }
            game.state.battleCursorX = linebx[j];
            game.state.battleCursorY = lineby[j];
            if (game.state.battleField[2][game.state.battleCursorX][game.state.battleCursorY] == -1)
            {
                game.state.battleField[2][game.state.battleCursorX][game.state.battleCursorY] = bnum;
            }
            j++;
            game.state.battleRoles[bnum].Step--;
            movement.path.push_back({game.state.battleCursorX, game.state.battleCursorY});
        }
        game.state.battleRoles[bnum].X = game.state.battleCursorX;
        game.state.battleRoles[bnum].Y = game.state.battleCursorY;
        game.state.battleField[2][game.state.battleCursorX][game.state.battleCursorY] = bnum;
        game.state.battleRoles[bnum].Acted = 2;
        game.presentationEvents.emplace_back(std::move(movement));
    }
    return result;
}

void calCanSelect(GameState& state, int bnum, int mode, int step)
{
    auto selection = buildBattleSelection(state, bnum, mode, step);
    std::memcpy(state.battleField[3], selection.distance, sizeof(selection.distance));
    if (mode == 0)
    {
        std::memcpy(state.battleField[6], selection.initialRange, sizeof(selection.initialRange));
        std::memcpy(state.battleField[7], selection.adjacent, sizeof(selection.adjacent));
    }
}

void beginBattleAttack(GameState& state, int bnum, int i, int mnum, int level)
{
    int rnum = state.battleRoles[bnum].rnum;
    if (i < 0 || i >= 10 || state.battleRoles[bnum].Acted != 1)
    {
        return;
    }
    if (state.battleAttack) throw std::runtime_error("A battle attack is already executing");
    state.battleAttack = BattleAttackContinuation{bnum, i, mnum, level, 0,
        state.scriptContinuation.frames.size(), BattleAttackStage::Strike};
}

void attackAction(GameRuntime& game, int bnum, int mnum, int level)
{
    emitBattleCaption(game, mnum);
    prepareBattleActionAnimation(game, bnum, game.state.magics[mnum].MagicType, mnum);
    emitBattleEffect(game, bnum, game.state.magics[mnum].AmiNum);
    calHurtRole(game, bnum, mnum, level);
    emitBattleNumbers(game, game.state.magics[mnum].HurtType);
}

void emitBattleCaption(GameRuntime& game, int record, int mode)
{
    const auto text = mode == 1 ? cp950toutf8(game.state.items[record].Name, sizeof(game.state.items[record].Name))
        : cp950toutf8(game.state.magics[record].Name, sizeof(game.state.magics[record].Name));
    game.presentationEvents.emplace_back(BattleCaptionEvent{captureBattleScene(game), text});
}

void setAnimationPosition(GameRuntime& game, int mode, int step, int range)
{
    setAnimationPosition2(game.state, game.state.battleCursorX, game.state.battleCursorY, game.state.battleAimX, game.state.battleAimY, mode, step, range);
}

void setAnimationPosition2(GameState& state, int bx1, int by1, int ax1, int ay1, int mode, int step, int range)
{
    const auto mask = buildBattleEffectMask(state, bx1, by1, ax1, ay1, mode, step, range);
    std::memcpy(state.battleField[4], mask.cells, sizeof(mask.cells));
}

void emitBattleEffect(GameRuntime& game, int actor, int effect, int forTeam)
{
    game.state.battleRoles[actor].Pic = 0;
    if (effect < 0 || effect >= std::size(game.content.effectList)) return;
    BattleEffectEvent event{captureBattleScene(game), actor, effect, forTeam};
    for (int x = 0; x < 64; ++x)
        for (int y = 0; y < 64; ++y)
            if (game.state.battleField[4][x][y] > 0) event.cells.push_back({x, y, game.state.battleField[4][x][y]});
    game.presentationEvents.emplace_back(std::move(event));
}

void calHurtRole(GameRuntime& game, int bnum, int mnum, int level)
{
    battleRules(game).resolveMagic(game, bnum, mnum, level);
}

int calHurtValue(GameRuntime& game, int bnum1, int bnum2, int mnum, int level)
{
    return battleRules(game).hpDamage(game, bnum1, bnum2, mnum, level);
}

int calHurtValue2(GameRuntime& game, int bnum1, int bnum2, int mnum, int level)
{
    int result = calHurtValue(game, bnum1, bnum2, mnum, level);
    if (result >= game.state.roles[game.state.battleRoles[bnum2].rnum].CurrentHP)
    {
        result = result * 3 / 2;
    }
    if (game.state.magics[mnum].HurtType == 1)
    {
        result = game.state.magics[mnum].HurtMP[level - 1] * 3 / 2;
    }
    return result;
}

void emitBattleNumbers(GameRuntime& game, int mode)
{
    game.presentationEvents.emplace_back(BattleNumbersEvent{captureBattleScene(game), mode});
    for (int actor = 0; actor < game.state.battleRoleCount; ++actor) game.state.battleRoles[actor].ShowNumber = -1;
}

void calPoiHurtLife(GameRuntime& game)
{
    for (int i = 0; i < game.state.battleRoleCount; ++i)
    {
        game.state.battleRoles[i].ShowNumber = -1;
        battleRules(game).roundEnd(game, i);
    }
}

void clearDeadRolePic(GameRuntime& game)
{
    // Pascal: 先检查是否有HP<=0的存活角色需要播放撤退效果
    bool needeffect = false;
    for (int i = 0; i < game.state.battleRoleCount; i++)
    {
        if (game.state.roles[game.state.battleRoles[i].rnum].CurrentHP <= 0 && game.state.battleRoles[i].Dead == 0)
        {
            needeffect = true;
            break;
        }
    }
    if (needeffect) game.presentationEvents.emplace_back(BattleDeathsEvent{captureBattleScene(game)});
    // 设置Dead并清除位置
    for (int i = 0; i < game.state.battleRoleCount; i++)
    {
        if (game.state.roles[game.state.battleRoles[i].rnum].CurrentHP <= 0)
        {
            game.state.battleRoles[i].Dead = 1;
            game.state.battleField[2][game.state.battleRoles[i].X][game.state.battleRoles[i].Y] = -1;
        }
    }
    // 刷新BField[2]
    for (int i = 0; i < game.state.battleRoleCount; i++)
    {
        if (game.state.battleRoles[i].Dead == 0)
        {
            game.state.battleField[2][game.state.battleRoles[i].X][game.state.battleRoles[i].Y] = i;
        }
    }
}

void wait(GameState& state, int bnum)
{
    state.battleRoles[bnum].Acted = 0;
    state.battleRoles[state.battleRoleCount] = state.battleRoles[bnum];

    for (int i = bnum; i < state.battleRoleCount; i++)
    {
        state.battleRoles[i] = state.battleRoles[i + 1];
    }

    for (int i = 0; i < state.battleRoleCount; i++)
    {
        if (state.battleRoles[i].Dead == 0)
        {
            state.battleField[2][state.battleRoles[i].X][state.battleRoles[i].Y] = i;
        }
        else
        {
            state.battleField[2][state.battleRoles[i].X][state.battleRoles[i].Y] = -1;
        }
    }
}

void restoreRoleStatus(GameRuntime& game)
{
    for (int i = 0; i < game.state.battleRoleCount; i++)
    {
        int rnum = game.state.battleRoles[i].rnum;
        // 我方恢复部分生命、内力；敌方恢复全部
        if (game.state.battleRoles[i].Team == 0)
        {
            game.state.roles[rnum].CurrentHP = game.state.roles[rnum].CurrentHP + game.state.roles[rnum].MaxHP / 2;
            if (game.state.roles[rnum].CurrentHP <= 0)
            {
                game.state.roles[rnum].CurrentHP = 1;
            }
            if (game.state.roles[rnum].CurrentHP > game.state.roles[rnum].MaxHP)
            {
                game.state.roles[rnum].CurrentHP = game.state.roles[rnum].MaxHP;
            }
            game.state.roles[rnum].CurrentMP = game.state.roles[rnum].CurrentMP + game.state.roles[rnum].MaxMP / 20;
            if (game.state.roles[rnum].CurrentMP > game.state.roles[rnum].MaxMP)
            {
                game.state.roles[rnum].CurrentMP = game.state.roles[rnum].MaxMP;
            }
            game.state.roles[rnum].PhyPower = game.state.roles[rnum].PhyPower + game.content.maxPhysicalPower / 10;
            if (game.state.roles[rnum].PhyPower > game.content.maxPhysicalPower)
            {
                game.state.roles[rnum].PhyPower = game.content.maxPhysicalPower;
            }
        }
        else
        {
            game.state.roles[rnum].Hurt = 0;
            game.state.roles[rnum].Poison = 0;
            game.state.roles[rnum].CurrentHP = game.state.roles[rnum].MaxHP;
            game.state.roles[rnum].CurrentMP = game.state.roles[rnum].MaxMP;
            game.state.roles[rnum].PhyPower = game.content.maxPhysicalPower * 9 / 10;
        }
    }
}

void awardBattleExperience(GameRuntime& game, int i)
{
    const int pmax = 65535;
    const int amount = calRNum(game.state, 0);
    int rnum = game.state.battleRoles[i].rnum;
    int basicvalue = game.state.battleRoles[i].ExpGot;
    int p = std::min(game.state.roles[rnum].Exp + basicvalue, pmax);
    game.state.roles[rnum].Exp = p;
    p = std::min(game.state.roles[rnum].ExpForBook + basicvalue / 5 * 4, pmax);
    game.state.roles[rnum].ExpForBook = p;
    p = std::min(game.state.roles[rnum].ExpForMakeItem + basicvalue / 5 * 3, pmax);
    game.state.roles[rnum].ExpForMakeItem = p;

    if (amount > 0)
    {
        basicvalue = game.state.battleRecord.ExpGot / amount;
    }
    else
    {
        basicvalue = 0;
    }
    basicvalue = (int)(basicvalue * game.state.expRate);
    if (game.state.battleRoles[i].Team == 0 && game.state.battleRoles[i].Dead == 0)
    {
        p = std::min(game.state.roles[rnum].Exp + basicvalue, pmax);
        game.state.roles[rnum].Exp = p;
        p = std::min(game.state.roles[rnum].ExpForBook + basicvalue / 5 * 4, pmax);
        game.state.roles[rnum].ExpForBook = p;
        p = std::min(game.state.roles[rnum].ExpForMakeItem + basicvalue / 5 * 3, pmax);
        game.state.roles[rnum].ExpForMakeItem = p;
        game.presentationEvents.emplace_back(RoleProgressEvent{RoleProgressKind::Experience, rnum,
            game.state.roles[rnum], game.state.battleRoles[i].ExpGot + basicvalue});
    }
}

bool advanceBattleLevel(GameRuntime& game, int actor)
{
    const int role = game.state.battleRoles[actor].rnum;
    const int levels = advanceRoleLevels(game, game.state.roles[role]);
    if (levels > 0 && game.state.battleRoles[actor].Team == 0)
        game.presentationEvents.emplace_back(RoleProgressEvent{RoleProgressKind::Level, role, game.state.roles[role], levels});
    return levels > 0;
}

void advanceBattleBook(GameRuntime& game, int i)
{
    int rnum = game.state.battleRoles[i].rnum;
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
                game.state.roles[rnum].ExpForBook -= needexp;
                learnMagic(game.state, rnum, mnum);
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
            eatOneItem(game, rnum, inum, times);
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
            int actual = eatOneItem(game, rnum, inum, times);
            game.presentationEvents.emplace_back(RoleProgressEvent{RoleProgressKind::Practice, rnum,
                game.state.roles[rnum], actual, cp950toutf8(game.state.items[inum].Name, sizeof(game.state.items[inum].Name)), before});
            game.state.roles[rnum].ExpForBook -= game.state.items[inum].NeedExp * ap * actual;
        }
    }
    // 是否能够炼出物品
    if (game.state.roles[rnum].ExpForMakeItem >= game.state.items[inum].NeedExpForItem
        && game.state.items[inum].NeedExpForItem > 0
        && game.state.battleRoles[i].Team == 0)
    {
        int p2 = 0;
        for (int i2 = 0; i2 < 5; i2++)
        {
            if (game.state.items[inum].GetItem[i2] >= 0)
            {
                p2++;
            }
        }
        p2 = gameRandom(game.state) % std::max(1, p2);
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
                const int quantity = 1 + gameRandom(game.state) % 5;
                changeInventoryQuantity(game, item, quantity);
                game.presentationEvents.emplace_back(RoleProgressEvent{RoleProgressKind::Crafted, rnum,
                    game.state.roles[rnum], quantity, cp950toutf8(game.state.items[item].Name, sizeof(game.state.items[item].Name))});
                changeInventoryQuantity(game, needitem, -needitemamount);
                game.state.roles[rnum].ExpForMakeItem = 0;
            }
        }
    }
}

int calRNum(const GameState& state, int team)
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

void prepareBattleActionAnimation(GameRuntime& game, int bnum, int mode, int mnum)
{
    if (mode < 0 || mode >= 5) throw std::runtime_error("Invalid battle animation mode");
    int rnum = game.state.battleRoles[bnum].rnum;

    // 方向至少朝向一个将被打中的敌人
    int ax1 = game.state.battleAimX, ay1 = game.state.battleAimY;
    for (int i = 0; i < game.state.battleRoleCount; i++)
    {
        if (game.state.battleRoles[i].Team != game.state.battleRoles[bnum].Team && game.state.battleRoles[i].Dead == 0 && game.state.battleField[4][game.state.battleRoles[i].X][game.state.battleRoles[i].Y] > 0)
        {
            ax1 = game.state.battleRoles[i].X;
            ay1 = game.state.battleRoles[i].Y;
            break;
        }
    }
    int d1 = ax1 - game.state.battleCursorX, d2 = ay1 - game.state.battleCursorY;
    int dm = abs(d1) - abs(d2);
    if (d1 != 0 || d2 != 0)
    {
        if (dm >= 0)
        {
            if (d1 < 0)
            {
                game.state.battleRoles[bnum].Face = 0;
            }
            else
            {
                game.state.battleRoles[bnum].Face = 3;
            }
        }
        else
        {
            if (d2 < 0)
            {
                game.state.battleRoles[bnum].Face = 2;
            }
            else
            {
                game.state.battleRoles[bnum].Face = 1;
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
        beginPic += game.state.battleRoles[bnum].Face * game.state.roles[rnum].AmiFrameNum[mode];
        int endPic = beginPic + game.state.roles[rnum].AmiFrameNum[mode] - 1;
        if (beginPic < 0 || beginPic > endPic)
        {
            beginPic = 0;
            endPic = 0;
        }

        game.state.battleRoles[bnum].Pic = endPic;
        game.presentationEvents.emplace_back(BattleActionAnimationEvent{captureBattleScene(game), bnum, beginPic, endPic,
            beginPic + game.state.roles[rnum].SoundDelay[mode] - 1, mnum >= 0 ? game.state.magics[mnum].SoundNum : -1});
    }
}

void usePoison(GameRuntime& game, int bnum, bool targeted)
{
    int rnum = game.state.battleRoles[bnum].rnum;
    int poi = game.state.roles[rnum].UsePoi;
    int step = poi / 15 + 1;
    if (step > 15)
    {
        step = 15;
    }
    calCanSelect(game.state, bnum, 1, step);
    bool select = targeted;
    if (!targeted)
    {
        // AI选择: 选防毒最低且未满毒的敌人
        int minDefPoi = 99;
        for (int i = 0; i < game.state.battleRoleCount; i++)
        {
            if (game.state.battleRoles[i].Dead == 0 && game.state.battleRoles[i].Team != game.state.battleRoles[bnum].Team)
            {
                if (game.state.roles[game.state.battleRoles[i].rnum].DefPoi <= minDefPoi && game.state.roles[game.state.battleRoles[i].rnum].Poison < 99 && game.state.battleField[3][game.state.battleRoles[i].X][game.state.battleRoles[i].Y] >= 0)
                {
                    minDefPoi = game.state.roles[game.state.battleRoles[i].rnum].DefPoi;
                    select = true;
                    game.state.battleAimX = game.state.battleRoles[i].X;
                    game.state.battleAimY = game.state.battleRoles[i].Y;
                }
            }
        }
    }
    if (game.state.battleField[2][game.state.battleAimX][game.state.battleAimY] >= 0 && select)
    {
        game.state.battleRoles[bnum].Acted = 1;
        battleRules(game).paySkillCost(game, game.state.roles[rnum], BattleSkill::Poison);
        int bnum1 = game.state.battleField[2][game.state.battleAimX][game.state.battleAimY];
        if (game.state.battleRoles[bnum1].Team != game.state.battleRoles[bnum].Team)
        {
            int rnum1 = game.state.battleRoles[bnum1].rnum;
            int addpoi = battleRules(game).poison(game, game.state.roles[rnum], game.state.roles[rnum1]);
            battleRules(game).awardSkillExperience(game, bnum, bnum1, addpoi);
            game.state.battleRoles[bnum1].ShowNumber = addpoi;
            setAnimationPosition(game, 0, 0);
            prepareBattleActionAnimation(game, bnum, 0);
            emitBattleEffect(game, bnum, 30, 0);
            emitBattleNumbers(game, 2);
        }
    }
}

void medicine(GameRuntime& game, int bnum, bool targeted)
{
    int rnum = game.state.battleRoles[bnum].rnum;
    int med = game.state.roles[rnum].Medicine;
    int step = med / 15 + 1;
    if (step > 15)
    {
        step = 15;
    }
    calCanSelect(game.state, bnum, 1, step);
    bool select = targeted;
    if (!targeted)
    {
        if (game.state.battleField[3][game.state.battleAimX][game.state.battleAimY] >= 0)
        {
            select = true;
        }
    }
    if (game.state.battleField[2][game.state.battleAimX][game.state.battleAimY] >= 0 && select)
    {
        game.state.battleRoles[bnum].Acted = 1;
        battleRules(game).paySkillCost(game, game.state.roles[rnum], BattleSkill::Medicine);
        int bnum1 = game.state.battleField[2][game.state.battleAimX][game.state.battleAimY];
        if (game.state.battleRoles[bnum1].Team == game.state.battleRoles[bnum].Team)
        {
            int rnum1 = game.state.battleRoles[bnum1].rnum;
            int addlife = effectMedcine(game, rnum, rnum1);
            game.state.battleRoles[bnum1].ShowNumber = addlife;
            battleRules(game).awardSkillExperience(game, bnum, bnum1, addlife);
            setAnimationPosition(game, 0, 0);
            prepareBattleActionAnimation(game, bnum, 0);
            emitBattleEffect(game, bnum, 0, 1);
            emitBattleNumbers(game, 3);
        }
    }
}

void medPoison(GameRuntime& game, int bnum, bool targeted)
{
    int rnum = game.state.battleRoles[bnum].rnum;
    int medpoi = game.state.roles[rnum].MedPoi;
    int step = medpoi / 15 + 1;
    if (step > 15)
    {
        step = 15;
    }
    calCanSelect(game.state, bnum, 1, step);
    bool select = targeted;
    if (!targeted)
    {
        if (game.state.battleField[3][game.state.battleAimX][game.state.battleAimY] >= 0)
        {
            select = true;
        }
    }
    if (game.state.battleField[2][game.state.battleAimX][game.state.battleAimY] >= 0 && select)
    {
        game.state.battleRoles[bnum].Acted = 1;
        battleRules(game).paySkillCost(game, game.state.roles[rnum], BattleSkill::Detox);
        int bnum1 = game.state.battleField[2][game.state.battleAimX][game.state.battleAimY];
        if (game.state.battleRoles[bnum1].Team == game.state.battleRoles[bnum].Team)
        {
            int rnum1 = game.state.battleRoles[bnum1].rnum;
            int minuspoi = effectMedPoison(game, rnum, rnum1);
            game.state.battleRoles[bnum1].ShowNumber = minuspoi;
            battleRules(game).awardSkillExperience(game, bnum, bnum1, minuspoi);
            setAnimationPosition(game, 0, 0);
            prepareBattleActionAnimation(game, bnum, 0);
            emitBattleEffect(game, bnum, 36, 1);
            emitBattleNumbers(game, 4);
        }
    }
}

void useHiddenWeapon(GameRuntime& game, int bnum, int inum, bool targeted)
{
    int rnum = game.state.battleRoles[bnum].rnum;
    int hidden = game.state.roles[rnum].HidWeapon;
    int step = hidden / 15 + 1;
    calCanSelect(game.state, bnum, 1, step);
    bool select = targeted;
    int eventnum = (inum < 0) ? -1 : game.state.items[inum].Unknown7;
    if (eventnum > 0)
    {
        pushScriptFrame(game, eventnum);
        return;
    }

    if (!targeted && game.state.battleField[3][game.state.battleAimX][game.state.battleAimY] >= 0)
    {
        select = true;
    }

    if (game.state.battleField[2][game.state.battleAimX][game.state.battleAimY] >= 0 && select && game.state.battleRoles[game.state.battleField[2][game.state.battleAimX][game.state.battleAimY]].Team != game.state.battleRoles[bnum].Team)
    {
        if (game.state.battleRoles[bnum].Team == 0 && game.state.battleRoles[bnum].Auto != 0)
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
        if (game.state.battleRoles[bnum].Team != 0)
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
            game.state.battleRoles[bnum].Acted = 1;
            if (game.state.battleRoles[bnum].Team == 0)
            {
                changeInventoryQuantity(game, inum, -1);
            }
            else
            {
                changePersonalItemQuantity(game, rnum, inum, -1);
            }

            int bnum1 = game.state.battleField[2][game.state.battleAimX][game.state.battleAimY];
            if (game.state.battleRoles[bnum1].Team != game.state.battleRoles[bnum].Team)
            {
                int hurt = battleRules(game).hiddenWeapon(game, bnum, bnum1, game.state.items[inum]);
                game.state.battleRoles[bnum1].ShowNumber = hurt;
                setAnimationPosition(game, 0, 0);
                emitBattleCaption(game, inum, 1);
                prepareBattleActionAnimation(game, bnum, 0);
                emitBattleEffect(game, bnum, game.state.items[inum].AmiNum);
                emitBattleNumbers(game, 0);
            }
        }
    }
}

void rest(GameRuntime& game, int bnum)
{
    game.state.battleRoles[bnum].Acted = 1;
    battleRules(game).rest(game, bnum);
}

// ---- AI ----

void autoBattle(GameRuntime& game, int bnum)
{
    int rnum = game.state.battleRoles[bnum].rnum;
    game.presentationEvents.emplace_back(BattleActorReadyEvent{captureBattleScene(game), bnum});

    if (((game.state.battleRoles[bnum].Team == 0) && (game.state.battleRoles[bnum].AutoMode == 2)) || (game.state.battleRoles[bnum].Team != 0))
    {
        if (game.state.battleRoles[bnum].Acted != 1 && game.state.roles[rnum].CurrentHP < game.state.roles[rnum].MaxHP / 5)
        {
            if (gameRandom(game.state) % 100 < 70)
            {
                if (game.state.roles[rnum].Medicine >= 50 && game.state.roles[rnum].PhyPower >= 50 && gameRandom(game.state) % 100 < 50)
                {
                    medicine(game, bnum);
                }
                else
                {
                    autoUseItem(game, bnum, &TItem::AddCurrentHP);
                }
            }
        }

        if (game.state.battleRoles[bnum].Acted != 1 && game.state.roles[rnum].CurrentMP < game.state.roles[rnum].MaxMP / 5)
        {
            if (gameRandom(game.state) % 100 < 60)
            {
                autoUseItem(game, bnum, &TItem::AddCurrentMP);
            }
        }

        if (game.state.battleRoles[bnum].Acted != 1 && game.state.roles[rnum].PhyPower < 20)
        {
            if (gameRandom(game.state) % 100 < 80)
            {
                autoUseItem(game, bnum, &TItem::AddPhyPower);
            }
        }
    }

    if (((game.state.battleRoles[bnum].Team == 0) && (game.state.battleRoles[bnum].AutoMode == 2)) || (game.state.battleRoles[bnum].Team != 0))
    {
        int moveX = game.state.battleAimX;
        int moveY = game.state.battleAimY;
        int targetX = -1;
        int targetY = -1;

        if (game.state.battleRoles[bnum].Acted != 1 && game.state.roles[rnum].Medicine > 50 && game.state.roles[rnum].PhyPower >= 70)
        {
            if (gameRandom(game.state) % 100 < 50)
            {
                nearestMoveByPro(game, moveX, moveY, targetX, targetY, bnum, 1, 0, 17, -1, 1);
                if (targetX != -1)
                {
                    game.state.battleAimX = moveX;
                    game.state.battleAimY = moveY;
                    moveBattleActor(game, bnum);
                    game.state.battleAimX = targetX;
                    game.state.battleAimY = targetY;
                    medicine(game, bnum);
                }
            }
        }

        if (game.state.battleRoles[bnum].Acted != 1 && game.state.roles[rnum].MedPoi > 50 && game.state.roles[rnum].PhyPower >= 70)
        {
            if (gameRandom(game.state) % 100 < 50)
            {
                nearestMoveByPro(game, moveX, moveY, targetX, targetY, bnum, 1, 0, 20, 1, 2);
                if (targetX != -1)
                {
                    game.state.battleAimX = moveX;
                    game.state.battleAimY = moveY;
                    moveBattleActor(game, bnum);
                    game.state.battleAimX = targetX;
                    game.state.battleAimY = targetY;
                    medPoison(game, bnum);
                }
            }
        }

        if (game.state.battleRoles[bnum].Acted != 1 && game.state.roles[rnum].UsePoi > game.state.roles[rnum].Attack && game.state.roles[rnum].PhyPower >= 60)
        {
            if (gameRandom(game.state) % 100 < 50)
            {
                nearestMoveByPro(game, moveX, moveY, targetX, targetY, bnum, 0, std::min(game.state.roles[rnum].UsePoi / 15 + 1, 15), 49, -1, 0);
                if (targetX != -1)
                {
                    game.state.battleAimX = moveX;
                    game.state.battleAimY = moveY;
                    moveBattleActor(game, bnum);
                    game.state.battleAimX = targetX;
                    game.state.battleAimY = targetY;
                    usePoison(game, bnum);
                }
            }
        }
    }

    // 暗器：HidWeapon > Attack 或没有攻击武功时使用暗器
    // 适用于策略型(AutoMode==2)、全攻型(AutoMode==1)及敌方
    if ((((game.state.battleRoles[bnum].Team == 0) && ((game.state.battleRoles[bnum].AutoMode == 1) || (game.state.battleRoles[bnum].AutoMode == 2))) || (game.state.battleRoles[bnum].Team != 0))
        && game.state.battleRoles[bnum].Acted != 1 && game.state.roles[rnum].HidWeapon > 0 && game.state.roles[rnum].PhyPower >= 30)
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
            int moveX = game.state.battleAimX, moveY = game.state.battleAimY, targetX = -1, targetY = -1;
            nearestMoveByPro(game, moveX, moveY, targetX, targetY, bnum, 0, 1, 17, -1, 0);
            if (targetX != -1)
            {
                game.state.battleAimX = moveX;
                game.state.battleAimY = moveY;
                moveBattleActor(game, bnum);
                game.state.battleAimX = targetX;
                game.state.battleAimY = targetY;
                useHiddenWeapon(game, bnum, -1);
            }
        }
    }

    if ((((game.state.battleRoles[bnum].Team == 0) && ((game.state.battleRoles[bnum].AutoMode == 1) || (game.state.battleRoles[bnum].AutoMode == 2))) || (game.state.battleRoles[bnum].Team != 0))
        && game.state.battleRoles[bnum].Acted != 1 && game.state.roles[rnum].PhyPower >= 10)
    {
        calCanSelect(game.state, bnum, 0, game.state.battleRoles[bnum].Step);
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
                int moveX = -1, moveY = -1, targetX = -1, targetY = -1, tempmaxhurt = -1;
                tryMoveAttack(game, moveX, moveY, targetX, targetY, tempmaxhurt, bnum, mnum, level);
                if (tempmaxhurt > curMaxHurt)
                {
                    curBx1 = moveX;
                    curBy1 = moveY;
                    curAx1 = targetX;
                    curAy1 = targetY;
                    curMnum = mnum;
                    curlevel = level;
                    curMaxHurt = tempmaxhurt;
                    chosenMagicIndex = magicIndex;
                }
            }
        }

        if (curMaxHurt > 0)
        {
            game.state.battleAimX = curBx1;
            game.state.battleAimY = curBy1;
            moveBattleActor(game, bnum);
            game.state.battleAimX = curAx1;
            game.state.battleAimY = curAy1;
            setAnimationPosition(game, game.state.magics[curMnum].AttAreaType, game.state.magics[curMnum].MoveDistance[curlevel - 1], game.state.magics[curMnum].AttDistance[curlevel - 1]);
            game.state.battleRoles[bnum].Acted = 1;
            beginBattleAttack(game.state, bnum, chosenMagicIndex, curMnum, curlevel);
        }
    }

    if (game.state.battleRoles[bnum].Acted != 1)
    {
        if (((game.state.battleRoles[bnum].Team == 0) && ((game.state.battleRoles[bnum].AutoMode == 1) || (game.state.battleRoles[bnum].AutoMode == 2))) || (game.state.battleRoles[bnum].Team != 0))
        {
            nearestMove(game, game.state.battleAimX, game.state.battleAimY, bnum);
            moveBattleActor(game, bnum);
        }
        rest(game, bnum);
    }
}

void autoUseItem(GameRuntime& game, int bnum, int16_t TItem::*field)
{
    int rnum = game.state.battleRoles[bnum].rnum;
    int p = -1;
    int temp = 10;

    if (game.state.battleRoles[bnum].Team != 0)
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
        int inum = (game.state.battleRoles[bnum].Team != 0) ? game.state.roles[rnum].TakingItem[p] : game.state.inventory[p].Number;
        const auto before = game.state.roles[rnum];
        eatOneItem(game, rnum, inum, 1);
        game.presentationEvents.emplace_back(RoleProgressEvent{RoleProgressKind::Consumed, rnum, game.state.roles[rnum], 1,
            cp950toutf8(game.state.items[inum].Name, sizeof(game.state.items[inum].Name)), before, false});
        if (game.state.battleRoles[bnum].Team != 0)
        {
            changePersonalItemQuantity(game, rnum, game.state.roles[rnum].TakingItem[p], -1);
        }
        else
        {
            changeInventoryQuantity(game, game.state.inventory[p].Number, -1);
        }
        game.state.battleRoles[bnum].Acted = 1;
    }
}

void tryMoveAttack(GameRuntime& game, int& mx1, int& my1, int& ax1, int& ay1, int& tempmaxhurt, int bnum, int mnum, int level)
{
    int step = game.state.battleRoles[bnum].Step;
    mx1 = -1;
    my1 = -1;
    ax1 = -1;
    ay1 = -1;
    tempmaxhurt = -1;

    int aimHurt[64][64];
    memset(aimHurt, 0xFF, sizeof(aimHurt));

    int areaType = game.state.magics[mnum].AttAreaType;
    int distance = game.state.magics[mnum].MoveDistance[level - 1];
    int range = game.state.magics[mnum].AttDistance[level - 1];
    int myteam = game.state.battleRoles[bnum].Team;

    for (int curX = 0; curX < 64; curX++)
    {
        for (int curY = 0; curY < 64; curY++)
        {
            if (game.state.battleField[3][curX][curY] >= 0 && game.state.battleField[3][curX][curY] <= step)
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
                                temphurt = aimHurt[i1][i2] + gameRandom(game.state) % 5 - gameRandom(game.state) % 5;
                            }
                        }
                        else
                        {
                            for (int i = 0; i < game.state.battleRoleCount; i++)
                            {
                                if (game.state.battleRoles[i].Team != myteam && game.state.battleRoles[i].Dead == 0
                                    && (((areaType != 3) && (game.state.battleField[4][game.state.battleRoles[i].X][game.state.battleRoles[i].Y] > 0))
                                        || ((areaType == 3) && (abs(i1 - game.state.battleRoles[i].X) <= range) && (abs(i2 - game.state.battleRoles[i].Y) <= range))))
                                {
                                    temphurt += calHurtValue2(game, bnum, i, mnum, level);
                                }
                            }
                            aimHurt[i1][i2] = temphurt;
                        }

                        if (temphurt > tempmaxhurt)
                        {
                            tempmaxhurt = temphurt;
                            mx1 = curX;
                            my1 = curY;
                            ax1 = i1;
                            ay1 = i2;
                        }
                    }
                }
            }
        }
    }
}

void calPoint(GameRuntime& game, int& mx1, int& my1, int& ax1, int& ay1, int& tempmaxhurt, int curX, int curY, int bnum, int mnum, int level)
{
    int step = game.state.magics[mnum].MoveDistance[level - 1];
    int targetTeam = (game.state.battleRoles[bnum].Team == 0) ? 1 : 0;
    for (int i = 0; i < game.state.battleRoleCount; i++)
    {
        if (game.state.battleRoles[i].Team == targetTeam && game.state.battleRoles[i].Dead == 0)
        {
            int dist = abs(game.state.battleRoles[i].X - curX) + abs(game.state.battleRoles[i].Y - curY);
            if (dist <= step)
            {
                int hurt = calHurtValue2(game, bnum, i, mnum, level);
                if (hurt > tempmaxhurt)
                {
                    tempmaxhurt = hurt;
                    mx1 = curX;
                    my1 = curY;
                    ax1 = game.state.battleRoles[i].X;
                    ay1 = game.state.battleRoles[i].Y;
                }
            }
        }
    }
}

void calline(GameRuntime& game, int& mx1, int& my1, int& ax1, int& ay1, int& tempmaxhurt, int curX, int curY, int bnum, int mnum, int level)
{
    calPoint(game, mx1, my1, ax1, ay1, tempmaxhurt, curX, curY, bnum, mnum, level);
}

void calcross(GameRuntime& game, int& mx1, int& my1, int& ax1, int& ay1, int& tempmaxhurt, int curX, int curY, int bnum, int mnum, int level)
{
    calPoint(game, mx1, my1, ax1, ay1, tempmaxhurt, curX, curY, bnum, mnum, level);
}

void calArea(GameRuntime& game, int& mx1, int& my1, int& ax1, int& ay1, int& tempmaxhurt, int curX, int curY, int bnum, int mnum, int level)
{
    int step = game.state.magics[mnum].MoveDistance[level - 1];
    int targetTeam = (game.state.battleRoles[bnum].Team == 0) ? 1 : 0;
    int totalHurt = 0;
    for (int i = 0; i < game.state.battleRoleCount; i++)
    {
        if (game.state.battleRoles[i].Team == targetTeam && game.state.battleRoles[i].Dead == 0)
        {
            int dist = abs(game.state.battleRoles[i].X - curX) + abs(game.state.battleRoles[i].Y - curY);
            if (dist <= step)
            {
                totalHurt += calHurtValue2(game, bnum, i, mnum, level);
            }
        }
    }
    if (totalHurt > tempmaxhurt)
    {
        tempmaxhurt = totalHurt;
        mx1 = curX;
        my1 = curY;
        ax1 = curX;
        ay1 = curY;
    }
}

void nearestMove(GameRuntime& game, int& mx1, int& my1, int bnum)
{
    int temp1 = -1;
    int temp2 = -1;
    nearestMoveByPro(game, mx1, my1, temp1, temp2, bnum, 0, 1, 0, 0, 0);
}

void nearestMoveByPro(GameRuntime& game, int& mx1, int& my1, int& ax1, int& ay1, int bnum, int teamMate, int keepDis, int prolist, int maxMinPro, int mode)
{
    calCanSelect(game.state, bnum, 0, game.state.battleRoles[bnum].Step);
    int myteam = game.state.battleRoles[bnum].Team;
    int mindis = 9999;
    int tempPro = (maxMinPro < 0) ? 10000 : 0;
    bool select = false;
    if (keepDis < 0)
    {
        keepDis = 0;
    }

    mx1 = game.state.battleCursorX;
    my1 = game.state.battleCursorY;
    int aimX = -1;
    int aimY = -1;

    if (maxMinPro != 0 && prolist >= 0 && prolist < (int)(sizeof(game.state.roles[0].Data) / sizeof(game.state.roles[0].Data[0])))
    {
        for (int i = 0; i < game.state.battleRoleCount; i++)
        {
            int rnum = game.state.battleRoles[i].rnum;
            bool teamMatch = ((teamMate == 0) && (myteam != game.state.battleRoles[i].Team)) || ((teamMate != 0) && (myteam == game.state.battleRoles[i].Team));
            if (teamMatch && game.state.battleRoles[i].Dead == 0 && game.state.roles[rnum].Data[prolist] * (maxMinPro > 0 ? 1 : -1) > tempPro * (maxMinPro > 0 ? 1 : -1))
            {
                if (abs(game.state.battleRoles[i].X - game.state.battleCursorX) + abs(game.state.battleRoles[i].Y - game.state.battleCursorY) <= keepDis + game.state.battleRoles[bnum].Step)
                {
                    bool check = false;
                    switch (mode)
                    {
                    case 0:
                        check = true;
                        break;
                    case 1:
                        check = (game.state.roles[rnum].CurrentHP < game.state.roles[rnum].MaxHP * 2 / 3);
                        break;
                    case 2:
                        check = (game.state.roles[rnum].Poison > 33);
                        break;
                    }
                    if (check)
                    {
                        aimX = game.state.battleRoles[i].X;
                        aimY = game.state.battleRoles[i].Y;
                        tempPro = game.state.roles[rnum].Data[prolist];
                        select = true;
                    }
                }
            }
        }
    }

    if (!select && mode == 0)
    {
        for (int i = 0; i < game.state.battleRoleCount; i++)
        {
            bool teamMatch = ((teamMate == 0) && (myteam != game.state.battleRoles[i].Team)) || ((teamMate != 0) && (myteam == game.state.battleRoles[i].Team));
            if (teamMatch && game.state.battleRoles[i].Dead == 0)
            {
                int tempdis = abs(game.state.battleRoles[i].X - game.state.battleCursorX) + abs(game.state.battleRoles[i].Y - game.state.battleCursorY);
                if (tempdis < mindis)
                {
                    mindis = tempdis;
                    aimX = game.state.battleRoles[i].X;
                    aimY = game.state.battleRoles[i].Y;
                }
            }
        }
    }

    if (aimX >= 0)
    {
        keepDis = std::min(keepDis, abs(game.state.battleCursorX - aimX) + abs(game.state.battleCursorY - aimY) + game.state.battleRoles[bnum].Step);
        mindis = 9999;
        for (int curX = 0; curX < 64; curX++)
        {
            for (int curY = 0; curY < 64; curY++)
            {
                if (game.state.battleField[3][curX][curY] >= 0)
                {
                    int tempdis = abs(curX - aimX) + abs(curY - aimY);
                    if (tempdis < mindis && tempdis >= keepDis)
                    {
                        mindis = tempdis;
                        mx1 = curX;
                        my1 = curY;
                    }
                }
            }
        }
    }
    ax1 = aimX;
    ay1 = aimY;
}

} // namespace kysppc
