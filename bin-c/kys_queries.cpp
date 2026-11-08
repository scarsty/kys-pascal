#include "kys_campaign.h"
#include "kys_rule_execution.h"
#include "mods/mod.h"
#include "kys_queries.h"
#include <algorithm>
#include <cstring>

namespace kysppc
{

namespace
{
int signof(int value) { return (value > 0) - (value < 0); }
void seekSelection(BattleStateView state, BattleSelection& result, int x, int y, int step, int myteam, int mode)
{

    // Pascal movement rules: water and living actors block movement; entering
    // enemy adjacency ends a route. Subsequent moves retain the first range.
    struct QNode
    {
        int x, y, s;
    };

    std::vector<QNode> queue;
    queue.push_back({ x, y, 0 });
    result.distance[x][y] = 0;
    int dx[] = { 1, -1, 0, 0 }, dy[] = { 0, 0, 1, -1 };
    int head = 0;
    while (head < (int)queue.size())
    {
        auto cur = queue[head++];
        if (cur.s >= step)
        {
            continue;
        }
        int kind[4]{ };
        for (int d = 0; d < 4; d++)
        {
            int nx = cur.x + dx[d], ny = cur.y + dy[d];
            if (nx < 0 || nx >= 64 || ny < 0 || ny >= 64)
            {
                kind[d] = 4;
                continue;
            }
            if (result.distance[nx][ny] >= 0)
            {
                kind[d] = 5;
            }
            else if (state.battle.battleField[1][nx][ny] > 0)
            {
                kind[d] = 1;
            }
            else if (state.battle.battleField[2][nx][ny] >= 0 && state.battle.battleRoles[state.battle.battleField[2][nx][ny]].Dead == 0)
            {
                kind[d] = state.battle.battleRoles[state.battle.battleField[2][nx][ny]].Team == myteam ? 2 : 3;
            }
            else
            {
                int ground = state.battle.battleField[0][nx][ny] / 2;
                if ((ground >= 179 && ground <= 190) || ground == 261 || ground == 511 || (ground >= 224 && ground <= 232) || (ground >= 662 && ground <= 674))
                {
                    kind[d] = 6;
                }
                else if (result.initialRange[nx][ny] < 0)
                {
                    kind[d] = 8;
                }
            }
            for (int j = 0; j < 4; ++j)
            {
                int ex = nx + dx[j], ey = ny + dy[j];
                // Retain Pascal's adjacency-marker bounds while avoiding its
                // possible write outside the field for an invalid neighbor.
                if (ex >= 0 && ex < 63 && ey >= 0 && ey < 63 && state.battle.battleField[2][ex][ey] >= 0 && state.battle.battleRoles[state.battle.battleField[2][ex][ey]].Dead == 0 && state.battle.battleRoles[state.battle.battleField[2][ex][ey]].Team != myteam)
                {
                    result.adjacent[nx][ny] = 1;
                }
            }
        }
        bool canContinue = mode != 0 || cur.s == 0 || std::none_of(std::begin(kind), std::end(kind), [](int value)
                               {
                                   return value == 3;
                               });
        if (!canContinue)
        {
            continue;
        }
        for (int d = 0; d < 4; ++d)
        {
            if (kind[d] == 0 || (mode != 0 && (kind[d] == 2 || kind[d] == 3)))
            {
                int nx = cur.x + dx[d], ny = cur.y + dy[d];
                result.distance[nx][ny] = cur.s + 1;
                queue.push_back({ nx, ny, cur.s + 1 });
            }
        }
    }

}
}

BattleSelection buildBattleSelection(BattleStateView state, int actor, BattleSelectionMode mode, int step)
{
    BattleSelection result;
    std::fill(&result.distance[0][0], &result.distance[0][0] + 4096, -1);
    if (actor < 0 || actor >= state.battle.battleRoleCount) return result;
    const auto& role = state.battle.battleRoles[actor];
    if (role.X < 0 || role.X >= 64 || role.Y < 0 || role.Y >= 64) return result;
    if (mode == BattleSelectionMode::Movement)
    {
        if (role.Acted != 0) std::memcpy(result.initialRange, state.battle.battleField[6], sizeof(result.initialRange));
        seekSelection(state, result, role.X, role.Y, step, role.Team, static_cast<int>(mode));
        if (role.Acted == 0) std::memcpy(result.initialRange, result.distance, sizeof(result.initialRange));
    }
    else
    {
        for (int x = 0; x < 64; ++x)
            for (int y = 0; y < 64; ++y)
                if (mode == BattleSelectionMode::TargetInRange ? std::abs(x - role.X) + std::abs(y - role.Y) <= step : state.battle.battleField[static_cast<int>(BattleLayer::Actors)][x][y] >= 0)
                    result.distance[x][y] = 0;
    }
    return result;
}

std::vector<int> inventorySlots(const GameStateView& state, int itemType)
{
    std::vector<int> result;
    for (int slot = 0; slot < static_cast<int>(state.campaign.inventory.size()); ++slot)
    {
        const auto& entry = state.campaign.inventory[slot];
        if (entry.Number >= 0 && entry.Number < state.campaign.itemCount && entry.Amount > 0 &&
            (itemType == 100 || state.campaign.items[entry.Number].ItemType == itemType)) result.push_back(slot);
    }
    return result;
}

std::vector<BattleAutoMode> battleAutoModeChoices(BattleStateView state)
{
    std::vector<BattleAutoMode> result;
    for (int actor = 0; actor < state.battle.battleRoleCount; ++actor)
        if (state.battle.battleRoles[actor].Team == 0 && !state.battle.battleRoles[actor].Dead)
            result.push_back({actor, state.battle.battleRoles[actor].AutoMode});
    return result;
}

std::vector<int> learnedMagicSlots(const GameStateView& state, int role)
{
    std::vector<int> result;
    if (role < 0 || role >= state.campaign.roleCount) return result;
    for (int slot = 0; slot < 10; ++slot)
        if (state.campaign.roles[role].Magic[slot] > 0 && state.campaign.roles[role].Magic[slot] < state.campaign.magicCount) result.push_back(slot);
    return result;
}
WorldStepEvaluation evaluateWorldStep(const ExplorationView& game, int x, int y)
{
    if (x <= 0 || x >= 479 || y <= 0 || y >= 479)
    {
        return {false, game.state.exploration.inShip};
    }
    int16_t inShip = game.state.exploration.inShip;
    bool result = (game.content.buildX[x][y] == 0);
    if (game.content.earth[x][y] == 838 || (game.content.earth[x][y] >= 612 && game.content.earth[x][y] <= 670))
    {
        result = false;
    }
    if ((game.content.earth[x][y] >= 358 && game.content.earth[x][y] <= 362) || (game.content.earth[x][y] >= 506 && game.content.earth[x][y] <= 670) || (game.content.earth[x][y] >= 1016 && game.content.earth[x][y] <= 1022))
    {
        inShip = 1;
    }
    else
    {
        inShip = 0;
    }
    return {mods::active(game).worldStepPassable(result, inShip), inShip};
}

bool worldPathTilePassable(const ExplorationView& game, int x, int y)
{
    if (x < 0 || x >= 480 || y < 0 || y >= 480) return false;
    const auto& c = game.content;
    if (game.derived.entrance[x][y] >= 0) return false;
    int terrain = 0;
    if (c.buildX[x][y] > 0 || (c.surface[x][y] >= 1692 && c.surface[x][y] <= 1700) ||
        c.earth[x][y] == 838 || (c.earth[x][y] >= 612 && c.earth[x][y] <= 670)) terrain = 1;
    else if ((c.earth[x][y] >= 358 && c.earth[x][y] <= 362) || (c.earth[x][y] >= 506 && c.earth[x][y] <= 670) ||
        (c.earth[x][y] >= 1016 && c.earth[x][y] <= 1022))
    {
        // Preserve native path planning's ship-coordinate convention.
        if (x == game.state.exploration.shipY && y == game.state.exploration.shipX) terrain = 4;
        else
        {
            const int surface = c.surface[x][y] / 2;
            terrain = (surface >= 863 && surface <= 872) || (surface >= 852 && surface <= 854) ||
                (surface >= 858 && surface <= 860) ? 0 : 5;
        }
    }
    return mods::active(game).worldPathTilePassable(terrain, game.state.exploration.inShip == 1);
}

bool checkCanEnter(const ExplorationView& game, int snum)
{
    if (snum < 0 || snum >= 201)
    {
        return false;
    }
    if (game.state.campaign.scenes[snum].EnCondition == 0)
    {
        return true;
    }
    if (game.state.campaign.scenes[snum].EnCondition == 2)
    {
        for (int role : game.state.campaign.teamList)
        {
            if (role >= 0 && game.state.campaign.roles[role].Speed > 70)
            {
                return true;
            }
        }
    }
    return false;
}

bool sceneTilePassable(const ExplorationView& game, int scene, int x, int y)
{
    if (scene < 0 || scene >= game.state.campaign.sceneAmount || x < 0 || y < 0 || x >= 64 || y >= 64)
    {
        return false;
    }
    bool result = (game.state.campaign.sceneTiles[scene][1][x][y] == 0);
    // NPC阻挡
    if (game.state.campaign.sceneTiles[scene][3][x][y] >= 0 && result && game.state.campaign.sceneEvents[scene][game.state.campaign.sceneTiles[scene][3][x][y]][0] == 1)
    {
        result = false;
    }
    // 地面类型检查
    int ground = game.state.campaign.sceneTiles[scene][0][x][y];
    if ((ground >= 358 && ground <= 362) || ground == 522 || ground == 1022 || (ground >= 1324 && ground <= 1330) || ground == 1348)
    {
        result = false;
    }
    return mods::active(game).sceneTilePassable(game.state.campaign.sceneTiles[scene][1][x][y], result);
}

bool canWalkInScene(const ExplorationView& game, int x, int y)
{
    return sceneTilePassable(game, game.state.exploration.currentScene, x, y);
}

bool canWalkInScene(const ExplorationView& game, int x1, int y1, int x, int y)
{
    return canWalkInScene(game, x, y) && (abs(game.state.campaign.sceneTiles[game.state.exploration.currentScene][4][x][y] - game.state.campaign.sceneTiles[game.state.exploration.currentScene][4][x1][y1]) <= 10);
}

BattleEffectMask buildBattleEffectMask(BattleStateView state, int bx1, int by1, int ax1, int ay1, int mode, int step, int range)
{
    BattleEffectMask result;
    if (bx1 < 0 || bx1 >= 64 || by1 < 0 || by1 >= 64 || ax1 < 0 || ax1 >= 64 || ay1 < 0 || ay1 >= 64) return result;
    switch (mode)
    {
    case 0:    // 单点
        result.cells[ax1][ay1] = 1;
        break;
    case 3:    // 范围 (以Ax,Ay为中心, range为半径)
        // The delay words are script-visible. Derive their visual variation
        // without depending on frontend playback or advancing gameplay RNG.
        for (int i1 = std::max(ax1 - range, 0); i1 <= std::min(ax1 + range, 63); i1++)
        {
            for (int i2 = std::max(ay1 - range, 0); i2 <= std::min(ay1 + range, 63); i2++)
            {
                result.cells[i1][i2] = (abs(i1 - bx1) + abs(i2 - by1)) +
                    static_cast<int>((static_cast<uint32_t>(i1 * 73856093u) ^ static_cast<uint32_t>(i2 * 19349663u) ^
                        static_cast<uint32_t>(bx1 * 83492791u) ^ static_cast<uint32_t>(by1 * 2654435761u) ^ state.random) % 24) + 1;
            }
        }
        break;
    case 1:
    {    // 线
        int i = 1;
        int i1 = (ax1 > bx1) ? 1 : (ax1 < bx1) ? -1 :
                                                 0;
        int i2 = (ay1 > by1) ? 1 : (ay1 < by1) ? -1 :
                                                 0;
        if (i1 > 0)
        {
            step = std::min(63 - bx1, step);
        }
        if (i2 > 0)
        {
            step = std::min(63 - by1, step);
        }
        if (i1 < 0)
        {
            step = std::min(bx1, step);
        }
        if (i2 < 0)
        {
            step = std::min(by1, step);
        }
        if (i1 == 0 && i2 == 0)
        {
            step = 0;
        }
        while (i <= step)
        {
            result.cells[bx1 + i1 * i][by1 + i2 * i] = i * 2;
            i++;
        }
    }
    break;
    case 2:    // 十字 (以Bx,By为中心)
        for (int i1 = std::max(bx1 - step, 0); i1 <= std::min(bx1 + step, 63); i1++)
        {
            result.cells[i1][by1] = abs(i1 - bx1) * 2;
        }
        for (int i2 = std::max(by1 - step, 0); i2 <= std::min(by1 + step, 63); i2++)
        {
            result.cells[bx1][i2] = abs(i2 - by1) * 2;
        }
        break;
    }
    return result;
}

} // namespace kysppc
