#include "kys_runtime.h"
#include "kys_effects.h"
#include "kys_rules.h"
#include <algorithm>
#include <cmath>

int EffectMedcine(GameRuntime& game, int actor, int recipient)
{
    const int injury = game.state.Rrole[recipient].Hurt;
    const int amount = BattleRules(game).heal(game, game.state.Rrole[actor], game.state.Rrole[recipient]);
    if (game.state.Where != 2)
        game.presentationEvents.emplace_back(PartySkillEffectEvent{PartySkill::Medicine, recipient, game.state.Rrole[recipient],
            amount, injury - game.state.Rrole[recipient].Hurt});
    return amount;
}
int EffectMedPoison(GameRuntime& game, int actor, int recipient)
{
    const int amount = BattleRules(game).detox(game, game.state.Rrole[actor], game.state.Rrole[recipient]);
    if (game.state.Where != 2)
        game.presentationEvents.emplace_back(PartySkillEffectEvent{PartySkill::Detox, recipient, game.state.Rrole[recipient], amount, 0});
    return amount;
}

int EatOneItem(GameRuntime& game, int rnum, int inum, int times)
{
    if (inum < 0 || inum >= 725)
    {
        return 0;
    }

    // 24个属性的角色Data索引映射 (与Pascal一致)
    const auto& rolelist = ItemEffectRoleFields;
    int addvalue[24] = { };
    for (int i = 0; i <= 22; i++)
    {
        if (i != 4 && i != 21)
        {
            addvalue[i] = game.state.Ritem[inum].Data[45 + i] * times;
        }
        else
        {
            addvalue[i] = game.state.Ritem[inum].Data[45 + i];
        }
    }
    // 减少受伤
    addvalue[23] = -(addvalue[0] / game.content.LIFE_HURT);
    if (-addvalue[23] > game.state.Rrole[rnum].Data[19])
    {
        addvalue[23] = -game.state.Rrole[rnum].Data[19];
    }

    // 增加生命、内力最大值的上限处理
    if (addvalue[1] + game.state.Rrole[rnum].Data[18] > game.content.MAX_HP)
    {
        addvalue[1] = game.content.MAX_HP - game.state.Rrole[rnum].Data[18];
    }
    if (addvalue[6] + game.state.Rrole[rnum].Data[42] > game.content.MAX_MP)
    {
        addvalue[6] = game.content.MAX_MP - game.state.Rrole[rnum].Data[42];
    }
    if (addvalue[1] + game.state.Rrole[rnum].Data[18] < 0)
    {
        addvalue[1] = -game.state.Rrole[rnum].Data[18];
    }
    if (addvalue[6] + game.state.Rrole[rnum].Data[42] < 0)
    {
        addvalue[6] = -game.state.Rrole[rnum].Data[42];
    }

    // 属性上限检查 (索引7-22)
    for (int i = 7; i <= 22; i++)
    {
        if (addvalue[i] != 0)
        {
            int idx = rolelist[i] - 43;    // MaxProList以43为偏移
            if (idx >= 0 && idx < 16)
            {
                if (addvalue[i] + game.state.Rrole[rnum].Data[rolelist[i]] > game.content.MaxProList[idx])
                {
                    addvalue[i] = game.content.MaxProList[idx] - game.state.Rrole[rnum].Data[rolelist[i]];
                }
            }
            if (addvalue[i] + game.state.Rrole[rnum].Data[rolelist[i]] < 0)
            {
                addvalue[i] = -game.state.Rrole[rnum].Data[rolelist[i]];
            }
        }
    }
    // 生命不能超过最大值
    if (addvalue[0] + game.state.Rrole[rnum].Data[17] > addvalue[1] + game.state.Rrole[rnum].Data[18])
    {
        addvalue[0] = addvalue[1] + game.state.Rrole[rnum].Data[18] - game.state.Rrole[rnum].Data[17];
    }
    // 中毒不能小于0
    if (addvalue[2] + game.state.Rrole[rnum].Data[20] < 0)
    {
        addvalue[2] = -game.state.Rrole[rnum].Data[20];
    }
    // 体力不能超过上限
    if (addvalue[3] + game.state.Rrole[rnum].Data[21] > game.content.MAX_PHYSICAL_POWER)
    {
        addvalue[3] = game.content.MAX_PHYSICAL_POWER - game.state.Rrole[rnum].Data[21];
    }
    // 内力不能超过最大值
    if (addvalue[5] + game.state.Rrole[rnum].Data[41] > addvalue[6] + game.state.Rrole[rnum].Data[42])
    {
        addvalue[5] = addvalue[6] + game.state.Rrole[rnum].Data[42] - game.state.Rrole[rnum].Data[41];
    }

    // 统计有效属性个数
    int p = 0;
    for (int i = 0; i <= 23; i++)
    {
        if (i != 4 && i != 21 && addvalue[i] != 0)
        {
            p++;
        }
    }
    // 内力属性
    if (addvalue[4] == 2 && game.state.Rrole[rnum].Data[40] != 2)
    {
        p++;
    }
    // 左右互搏
    if (addvalue[21] == 1 && game.state.Rrole[rnum].Data[58] != 1)
    {
        p++;
    }

    // 计算实际使用次数 (修炼物品)
    int Result;
    if (game.state.Ritem[inum].ItemType == 2 && game.state.Ritem[inum].Magic <= 0)
    {
        Result = 0;
        for (int i = 0; i <= 22; i++)
        {
            if (game.state.Ritem[inum].Data[45 + i] != 0 && i != 4 && i != 21)
            {
                int v = (addvalue[i] == 0) ? 0 : (int)ceil(fabs((double)addvalue[i] / game.state.Ritem[inum].Data[45 + i]));
                if (v > Result)
                {
                    Result = v;
                }
            }
        }
        Result = std::min(times, Result);
        if (p == 0)
        {
            Result = 0;
        }
    }
    else
    {
        Result = times;
    }

    for (int i = 0; i <= 23; ++i)
    {
        auto& value = game.state.Rrole[rnum].Data[rolelist[i]];
        if (i == 4 || i == 21)
        {
            int target = i == 4 ? 2 : 1;
            if (addvalue[i] == target) value = target;
        }
        else
        {
            value += addvalue[i];
        }
    }

    return Result;
}
