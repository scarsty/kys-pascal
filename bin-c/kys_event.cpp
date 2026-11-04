#include "kys_runtime.h"
// kys_event.cpp - 事件系统实现
// 对应 kys_event.pas

#include "kys_event.h"
#include "kys_presentation.h"
#include "kys_script.h"
#include "kys_text.h"
#include "kys_content_io.h"
#include <chrono>

#include "PotConv.h"
#include "filefunc.h"
#include "kys_battle.h"
#include "mods/mod.h"
#include "rules/growth_state.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <stdexcept>
#include <string>
#include <vector>


// ---- 基本事件指令 ----

void instruct_0(GameRuntime& game)
{
    game.presentationEvents.emplace_back(SceneRefreshEvent{});
    game.state.NeedRefreshScene = 0;
}

std::string ReadTalk(GameRuntime& game, int talknum)
{
#ifdef __EMSCRIPTEN__
    if (game.content.TIdx.empty())
    {
        LoadIdxGrp(game, game.content.AppPath + "resource/talk.idx", game.content.AppPath + "resource/talk.grp", game.content.TIdx, game.content.TDef);
    }
#endif
    if (talknum < 0 || talknum >= static_cast<int>(game.content.TIdx.size()))
        throw std::runtime_error("Invalid dialogue record");
    int offset = 0, len = 0;
    if (talknum == 0)
    {
        offset = 0;
        len = game.content.TIdx[0];
    }
    else
    {
        offset = game.content.TIdx[talknum - 1];
        len = game.content.TIdx[talknum] - offset;
    }
    if (offset < 0 || len < 0 || static_cast<size_t>(offset) + len > game.content.TDef.size())
        throw std::runtime_error("Invalid dialogue byte range");
    std::vector<uint8_t> buf(len + 1, 0);
    if (len) memcpy(buf.data(), game.content.TDef.data() + offset, len);
    for (int i = 0; i < len; i++)
    {
        if (buf[i])
        {
            buf[i] ^= 0xFF;
        }
    }
    auto str = PotConv::cp950tocp936((const char*)buf.data());
    return cp950toutf8((const char*)buf.data());
}

// Dialogue taps advance on release; holding confirm repeats after a deliberate pause.
// This state is local to dialogue waits so menus never auto-confirm.


void instruct_1(GameRuntime& game, int talknum, int headnum, int dismode)
{
    game.presentationEvents.emplace_back(DialogueEvent{ReadTalk(game, talknum), headnum, dismode});
}

void instruct_2(GameRuntime& game, int inum, int amount)
{
    instruct_32(game, inum, amount);
    game.presentationEvents.emplace_back(ItemChangeEvent{inum, amount,
        cp950toutf8(game.state.Ritem[inum].Name, sizeof(game.state.Ritem[inum].Name)), game.state.Where == 2});
}

void ReArrangeItem(GameRuntime& game, int sort)
{
    std::vector<int> item(game.content.MAX_ITEM_AMOUNT, -1);
    std::vector<int> amount(726, 0);
    int p = 0;
    for (int i = 0; i < game.content.MAX_ITEM_AMOUNT; i++)
    {
        if (game.state.RItemList[i].Number >= 0 && game.state.RItemList[i].Amount > 0)
        {
            if (amount[game.state.RItemList[i].Number] == 0) { item[p++] = game.state.RItemList[i].Number; }
            amount[game.state.RItemList[i].Number] += game.state.RItemList[i].Amount;
        }
    }
    if (sort == 0)
    {
        for (int i = 0; i < game.content.MAX_ITEM_AMOUNT; i++)
        {
            if (i < p)
            {
                game.state.RItemList[i].Number = item[i];
                game.state.RItemList[i].Amount = amount[item[i]];
            }
            else
            {
                game.state.RItemList[i].Number = -1;
                game.state.RItemList[i].Amount = 0;
            }
        }
    }
    else
    {
        for (int i = 0; i < game.content.MAX_ITEM_AMOUNT; i++)
        {
            game.state.RItemList[i].Number = -1;
            game.state.RItemList[i].Amount = 0;
        }
        int j = 0;
        for (int i = 0; i < (int)amount.size(); i++)
        {
            if (amount[i] > 0)
            {
                game.state.RItemList[j].Number = i;
                game.state.RItemList[j].Amount = amount[i];
                j++;
            }
        }
    }
}

void instruct_3(GameRuntime& game, std::vector<int> list)
{
    if (list[0] == -2)
    {
        list[0] = game.state.CurScene;
    }
    if (list[1] == -2)
    {
        list[1] = game.state.CurEvent;
    }
    if (list[11] == -2)
    {
        list[11] = game.state.DData[list[0]][list[1]][9];
    }
    if (list[12] == -2)
    {
        list[12] = game.state.DData[list[0]][list[1]][10];
    }
    int prePic = game.state.DData[list[0]][list[1]][5];
    if (mods::Active(game).clearPreviousEventTile(list[0], game.state.CurScene))
    {
        game.state.SData[list[0]][3][game.state.DData[list[0]][list[1]][10]][game.state.DData[list[0]][list[1]][9]] = -1;
    }
    for (int i = 0; i <= 10; i++)
    {
        if (list[2 + i] != -2)
        {
            game.state.DData[list[0]][list[1]][i] = list[2 + i];
        }
    }
    game.state.SData[list[0]][3][game.state.DData[list[0]][list[1]][10]][game.state.DData[list[0]][list[1]][9]] = list[1];
    if (list[0] == game.state.CurScene && prePic != game.state.DData[list[0]][list[1]][5])
    {
        game.state.NeedRefreshScene = 1;
    }
}

int instruct_4(GameRuntime& game, int inum, int jump1, int jump2) { return (inum == game.state.CurItem) ? jump1 : jump2; }



void instruct_8(GameRuntime& game, int musicnum) { game.state.ExitSceneMusicNum = musicnum; }



void instruct_10(GameRuntime& game, int rnum)
{
    for (int i = 0; i < 6; i++)
    {
        if (game.state.TeamList[i] < 0)
        {
            game.state.TeamList[i] = rnum;
            for (int i1 = 0; i1 < 4; i1++)
            {
                if (game.state.Rrole[rnum].TakingItem[i1] >= 0 && game.state.Rrole[rnum].TakingItemAmount[i1] <= 0)
                {
                    game.state.Rrole[rnum].TakingItemAmount[i1] = 1;
                }
                if (game.state.Rrole[rnum].TakingItem[i1] >= 0 && game.state.Rrole[rnum].TakingItemAmount[i1] > 0)
                {
                    instruct_2(game, game.state.Rrole[rnum].TakingItem[i1], game.state.Rrole[rnum].TakingItemAmount[i1]);
                    game.state.Rrole[rnum].TakingItem[i1] = -1;
                    game.state.Rrole[rnum].TakingItemAmount[i1] = 0;
                }
            }
            break;
        }
    }
}



void instruct_12(GameRuntime& game)
{
    for (int i = 0; i < 6; i++)
    {
        int rnum = game.state.TeamList[i];
        if (rnum >= 0 && !(game.state.Rrole[rnum].Hurt > 33 || game.state.Rrole[rnum].Poison > 0))
        {
            game.state.Rrole[rnum].CurrentHP = game.state.Rrole[rnum].MaxHP;
            game.state.Rrole[rnum].CurrentMP = game.state.Rrole[rnum].MaxMP;
            game.state.Rrole[rnum].PhyPower = game.content.MAX_PHYSICAL_POWER;
            game.state.Rrole[rnum].Hurt = std::max(0, (int)(game.state.Rrole[rnum].Hurt - 33));
            game.state.Rrole[rnum].Poison = std::max(0, (int)(game.state.Rrole[rnum].Poison - 33));
        }
    }
}

void instruct_13(GameRuntime& game)
{
    game.state.NeedRefreshScene = 0;
    game.presentationEvents.emplace_back(ScreenFadeEvent{false});
}

void instruct_14(GameRuntime& game)
{
    game.presentationEvents.emplace_back(ScreenFadeEvent{true});
}

void instruct_15(GameRuntime& game)
{
    game.state.Where = 4;
    game.presentationEvents.emplace_back(GameOverEvent{});
}

int instruct_16(GameRuntime& game, int rnum, int jump1, int jump2)
{
    for (int i = 0; i < 6; i++)
    {
        if (game.state.TeamList[i] == rnum)
        {
            return jump1;
        }
    }
    return jump2;
}

void instruct_17(GameRuntime& game, std::vector<int> list)
{
    if (list[0] == -2)
    {
        list[0] = game.state.CurScene;
    }
    game.state.SData[list[0]][list[1]][list[3]][list[2]] = list[4];
    if (list[0] == game.state.CurScene)
    {
        game.state.NeedRefreshScene = 1;
    }
}

int instruct_18(GameRuntime& game, int inum, int jump1, int jump2)
{
    for (int i = 0; i < game.content.MAX_ITEM_AMOUNT; i++)
    {
        if (game.state.RItemList[i].Number == inum)
        {
            return jump1;
        }
    }
    return jump2;
}

void instruct_19(GameRuntime& game, int x, int y)
{
    game.state.Sx = y; game.state.Sy = x;
    game.state.Cx = y; game.state.Cy = x;
    game.state.NeedRefreshScene = 0;
    game.presentationEvents.emplace_back(SceneRefreshEvent{});
}

int instruct_20(GameRuntime& game, int jump1, int jump2)
{
    for (int i = 0; i < 6; i++)
    {
        if (game.state.TeamList[i] < 0)
        {
            return jump2;
        }
    }
    return jump1;
}

void instruct_21(GameRuntime& game, int rnum)
{
    int16_t newlist[6];
    int p = 0;
    for (int i = 0; i < 6; i++)
    {
        newlist[i] = -1;
        if (game.state.TeamList[i] != rnum)
        {
            newlist[p++] = game.state.TeamList[i];
        }
    }
    memcpy(game.state.TeamList, newlist, sizeof(game.state.TeamList));
}

void instruct_22(GameRuntime& game)
{
    for (int i = 0; i < 6; i++)
    {
        if (game.state.TeamList[i] >= 0)
        {
            game.state.Rrole[game.state.TeamList[i]].CurrentMP = 0;
        }
    }
}

void instruct_23(GameRuntime& game, int rnum, int Poison) { game.state.Rrole[rnum].UsePoi = Poison; }

void instruct_24() { }

void instruct_25(GameRuntime& game, int x1, int y1, int x2, int y2)
{
    game.presentationEvents.emplace_back(SceneAnimationEvent{CaptureSceneImage(game.state), SceneAnimationKind::Camera, y1, x1, y2, x2});
    game.state.Cx = y2; game.state.Cy = x2;
    game.state.NeedRefreshScene = 0;
}

void instruct_26(GameRuntime& game, int snum, int en, int add1, int add2, int add3)
{
    if (snum == -2)
    {
        snum = game.state.CurScene;
    }
    game.state.DData[snum][en][2] += add1;
    game.state.DData[snum][en][3] += add2;
    game.state.DData[snum][en][4] += add3;
    if (snum == game.state.CurScene)
    {
        game.presentationEvents.emplace_back(SceneRefreshEvent{});
        game.state.NeedRefreshScene = 0;
    }
}

void instruct_27(GameRuntime& game, int en, int beginpic, int endpic)
{
    game.presentationEvents.emplace_back(SceneAnimationEvent{CaptureSceneImage(game.state), SceneAnimationKind::Pictures, 0, 0, 0, 0, {{en, beginpic, endpic, true}}});
    const int finalPicture = std::max(beginpic, endpic + 1);
    if (en == -1) game.state.SceneRolePic = finalPicture / 2;
    else for (int i = 5; i <= 7; ++i) game.state.DData[game.state.CurScene][en][i] = finalPicture;
}

int instruct_28(GameRuntime& game, int rnum, int e1, int e2, int jump1, int jump2)
{
    return (game.state.Rrole[rnum].Ethics >= e1 && game.state.Rrole[rnum].Ethics <= e2) ? jump1 : jump2;
}

int instruct_29(GameRuntime& game, int rnum, int r1, int r2, int jump1, int jump2)
{
    return mods::Active(game).attackRequirementMet(game.state.Rrole[rnum].Attack, r1, r2) ? jump1 : jump2;
}

void instruct_30(GameRuntime& game, int x1, int y1, int x2, int y2)
{
    game.presentationEvents.emplace_back(SceneAnimationEvent{CaptureSceneImage(game.state), SceneAnimationKind::Walk, y1, x1, y2, x2});
    if (x2 != x1) game.state.SFace = x2 > x1 ? 1 : 2;
    if (y2 != y1) game.state.SFace = y2 > y1 ? 3 : 0;
    game.state.Sx = y2; game.state.Sy = x2; game.state.SStep = 0;
    game.state.Cx = y2; game.state.Cy = x2;
    game.state.SceneRolePic = 2501 + game.state.SFace * 7;
    game.state.NeedRefreshScene = 0;
}

int instruct_31(GameRuntime& game, int moneynum, int jump1, int jump2)
{
    for (int i = 0; i < game.content.MAX_ITEM_AMOUNT; i++)
    {
        if (game.state.RItemList[i].Number == game.content.MONEY_ID && game.state.RItemList[i].Amount >= moneynum)
        {
            return jump1;
        }
    }
    return jump2;
}

void instruct_32(GameRuntime& game, int inum, int amount)
{
    if (amount == 0)
    {
        return;
    }
    int i = 0;
    while (i < game.content.MAX_ITEM_AMOUNT && game.state.RItemList[i].Number >= 0)
    {
        if (game.state.RItemList[i].Number == inum)
        {
            int previousAmount = game.state.RItemList[i].Amount;
            game.state.RItemList[i].Amount += amount;
            if (game.state.RItemList[i].Amount < 0 && amount >= 0)
            {
                game.state.RItemList[i].Amount = 32767;
            }
            if (game.state.RItemList[i].Amount < 0 && amount < 0)
            {
                game.state.RItemList[i].Amount = 0;
            }
            // Quest handovers must not leave an unowned weapon/armor granting
            // bonuses. Only an actual last-unit removal changes these links;
            // existing save inconsistencies and practice books stay untouched.
            if (amount < 0 && previousAmount > 0 && game.state.RItemList[i].Amount == 0 && inum >= 0 && inum < static_cast<int>(std::size(game.state.Ritem)) && game.state.Ritem[inum].ItemType == 1)
            {
                for (auto& role : game.state.Rrole)
                {
                    for (auto& equipped : role.Equip)
                    {
                        if (equipped == inum)
                        {
                            equipped = -1;
                        }
                    }
                }
                game.state.Ritem[inum].User = -1;
            }
            break;
        }
        i++;
    }
    if (i < game.content.MAX_ITEM_AMOUNT && game.state.RItemList[i].Number < 0)
    {
        game.state.RItemList[i].Number = inum;
        game.state.RItemList[i].Amount = amount;
    }
    ReArrangeItem(game);
}

void instruct_33(GameRuntime& game, int rnum, int magicnum, int dismode)
{
    for (int i = 0; i < 10; i++)
    {
        if (game.state.Rrole[rnum].Magic[i] <= 0 || game.state.Rrole[rnum].Magic[i] == magicnum)
        {
            if (game.state.Rrole[rnum].Magic[i] > 0)
            {
                game.state.Rrole[rnum].MagLevel[i] += 100;
            }
            game.state.Rrole[rnum].Magic[i] = magicnum;
            if (game.state.Rrole[rnum].MagLevel[i] > 999)
            {
                game.state.Rrole[rnum].MagLevel[i] = 999;
            }
            break;
        }
    }
    if (dismode == 0)
        game.presentationEvents.emplace_back(ScriptNoticeEvent{
            cp950toutf8(game.state.Rrole[rnum].Name, sizeof(game.state.Rrole[rnum].Name)), "學會",
            cp950toutf8(game.state.Rmagic[magicnum].Name, sizeof(game.state.Rmagic[magicnum].Name)), {}});
}

void instruct_34(GameRuntime& game, int rnum, int iq)
{
    iq = std::min(iq, 100 - game.state.Rrole[rnum].Aptitude);
    game.state.Rrole[rnum].Aptitude += iq;
    if (iq > 0) game.presentationEvents.emplace_back(ScriptNoticeEvent{
        cp950toutf8(game.state.Rrole[rnum].Name, sizeof(game.state.Rrole[rnum].Name)), "資質增加", {}, iq});
}

void instruct_35(GameRuntime& game, int rnum, int magiclistnum, int magicnum, int exp)
{
    if (magiclistnum < 0 || magiclistnum > 9)
    {
        for (int i = 0; i < 10; i++)
        {
            if (game.state.Rrole[rnum].Magic[i] <= 0)
            {
                game.state.Rrole[rnum].Magic[i] = magicnum;
                game.state.Rrole[rnum].MagLevel[i] = exp;
                break;
            }
        }
    }
    else
    {
        game.state.Rrole[rnum].Magic[magiclistnum] = magicnum;
        game.state.Rrole[rnum].MagLevel[magiclistnum] = exp;
    }
}

int instruct_36(GameRuntime& game, int sexual, int jump1, int jump2)
{
    if (sexual > 255)
    {
        return (game.state.x50[0x7000] == 0) ? jump1 : jump2;
    }
    return (game.state.Rrole[0].Sexual == sexual) ? jump1 : jump2;
}

void instruct_37(GameRuntime& game, int Ethics)
{
    game.state.Rrole[0].Ethics += Ethics;
    if (game.state.Rrole[0].Ethics > 100)
    {
        game.state.Rrole[0].Ethics = 100;
    }
    if (game.state.Rrole[0].Ethics < 0)
    {
        game.state.Rrole[0].Ethics = 0;
    }
}

void instruct_38(GameRuntime& game, int snum, int layernum, int oldpic, int newpic)
{
    if (snum == -2)
    {
        snum = game.state.CurScene;
    }
    for (int i1 = 0; i1 < 64; i1++)
    {
        for (int i2 = 0; i2 < 64; i2++)
        {
            if (game.state.SData[snum][layernum][i1][i2] == oldpic)
            {
                game.state.SData[snum][layernum][i1][i2] = newpic;
            }
        }
    }
    if (snum == game.state.CurScene)
    {
        game.presentationEvents.emplace_back(SceneRefreshEvent{});
        game.state.NeedRefreshScene = 0;
    }
}

void instruct_39(GameRuntime& game, int snum) { game.state.Rscene[snum].EnCondition = 0; }

void instruct_40(GameRuntime& game, int director)
{
    game.state.SFace = director;
    game.state.SceneRolePic = 2500 + game.state.SFace * 7 + 1;
    game.presentationEvents.emplace_back(SceneRefreshEvent{});
}

void instruct_41(GameRuntime& game, int rnum, int inum, int amount)
{
    rules::growth::CheckPersonalItemWrite(game, rnum);
    int found = 0;
    for (int i = 0; i < 4; i++)
    {
        if (game.state.Rrole[rnum].TakingItem[i] == inum)
        {
            game.state.Rrole[rnum].TakingItemAmount[i] += amount;
            found = 1;
            break;
        }
    }
    if (!found)
    {
        for (int i = 0; i < 4; i++)
        {
            if (game.state.Rrole[rnum].TakingItem[i] == -1)
            {
                game.state.Rrole[rnum].TakingItem[i] = inum;
                game.state.Rrole[rnum].TakingItemAmount[i] = amount;
                break;
            }
        }
    }
    for (int i = 0; i < 4; i++)
    {
        if (game.state.Rrole[rnum].TakingItemAmount[i] <= 0)
        {
            game.state.Rrole[rnum].TakingItem[i] = -1;
            game.state.Rrole[rnum].TakingItemAmount[i] = 0;
        }
    }
}

int instruct_42(GameRuntime& game, int jump1, int jump2)
{
    for (int i = 0; i < 6; i++)
    {
        if (game.state.TeamList[i] >= 0 && game.state.Rrole[game.state.TeamList[i]].Sexual == 1)
        {
            return jump1;
        }
    }
    return jump2;
}

int instruct_43(GameRuntime& game, int inum, int jump1, int jump2) { return instruct_18(game, inum, jump1, jump2); }

void instruct_44(GameRuntime& game, int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int endpic2)
{
    if (enum1 == -1)
    {
        enum1 = game.state.CurEvent;
    }
    if (enum2 == -1)
    {
        enum2 = game.state.CurEvent;
    }
    game.state.SData[game.state.CurScene][3][game.state.DData[game.state.CurScene][enum1][10]][game.state.DData[game.state.CurScene][enum1][9]] = enum1;
    game.state.SData[game.state.CurScene][3][game.state.DData[game.state.CurScene][enum2][10]][game.state.DData[game.state.CurScene][enum2][9]] = enum2;
    game.presentationEvents.emplace_back(SceneAnimationEvent{CaptureSceneImage(game.state), SceneAnimationKind::Pictures, 0, 0, 0, 0, {{enum1, beginpic1, endpic1 - beginpic1 + beginpic1}, {enum2, beginpic2, endpic1 - beginpic1 + beginpic2}}});
    int count = std::max(0, endpic1 - beginpic1 + 1);
    game.state.DData[game.state.CurScene][enum1][5] = beginpic1 + count;
    game.state.DData[game.state.CurScene][enum2][5] = beginpic2 + count;
}

void instruct_44e(GameRuntime& game, int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int enum3, int beginpic3)
{
    game.state.SData[game.state.CurScene][3][game.state.DData[game.state.CurScene][enum1][10]][game.state.DData[game.state.CurScene][enum1][9]] = enum1;
    game.state.SData[game.state.CurScene][3][game.state.DData[game.state.CurScene][enum2][10]][game.state.DData[game.state.CurScene][enum2][9]] = enum2;
    game.state.SData[game.state.CurScene][3][game.state.DData[game.state.CurScene][enum3][10]][game.state.DData[game.state.CurScene][enum3][9]] = enum3;
    game.presentationEvents.emplace_back(SceneAnimationEvent{CaptureSceneImage(game.state), SceneAnimationKind::Pictures, 0, 0, 0, 0, {{enum1, beginpic1, endpic1 - beginpic1 + beginpic1}, {enum2, beginpic2, endpic1 - beginpic1 + beginpic2}, {enum3, beginpic3, endpic1 - beginpic1 + beginpic3}}});
    int count = std::max(0, endpic1 - beginpic1 + 1);
    game.state.DData[game.state.CurScene][enum1][5] = beginpic1 + count;
    game.state.DData[game.state.CurScene][enum2][5] = beginpic2 + count;
    game.state.DData[game.state.CurScene][enum3][5] = beginpic3 + count;
}

void instruct_45(GameRuntime& game, int rnum, int speed)
{
    game.state.Rrole[rnum].Speed += speed;
    game.presentationEvents.emplace_back(ScriptNoticeEvent{
        cp950toutf8(game.state.Rrole[rnum].Name, sizeof(game.state.Rrole[rnum].Name)), "輕功增加", {}, speed});
}

void instruct_46(GameRuntime& game, int rnum, int mp)
{
    game.state.Rrole[rnum].MaxMP += mp;
    game.state.Rrole[rnum].CurrentMP = game.state.Rrole[rnum].MaxMP;
    game.presentationEvents.emplace_back(ScriptNoticeEvent{
        cp950toutf8(game.state.Rrole[rnum].Name, sizeof(game.state.Rrole[rnum].Name)), "內力增加", {}, mp});
}

void instruct_47(GameRuntime& game, int rnum, int Attack)
{
    game.state.Rrole[rnum].Attack += Attack;
    game.presentationEvents.emplace_back(ScriptNoticeEvent{
        cp950toutf8(game.state.Rrole[rnum].Name, sizeof(game.state.Rrole[rnum].Name)), "武力增加", {}, Attack});
}

void instruct_48(GameRuntime& game, int rnum, int hp)
{
    game.state.Rrole[rnum].MaxHP += hp;
    game.state.Rrole[rnum].CurrentHP = game.state.Rrole[rnum].MaxHP;
    game.presentationEvents.emplace_back(ScriptNoticeEvent{
        cp950toutf8(game.state.Rrole[rnum].Name, sizeof(game.state.Rrole[rnum].Name)), "生命增加", {}, hp});
}

void instruct_49(GameRuntime& game, int rnum, int MPpro) { game.state.Rrole[rnum].MPType = MPpro; }

int instruct_50(GameRuntime& game, std::vector<int> list)
{
    if (mods::Active(game).instruction50UsesItemCheck(list[0]))
    {
        int p = 0;
        for (int i = 0; i < 5; i++)
        {
            p += instruct_18(game, list[i], 1, 0);
        }
        return (p == 5) ? list[5] : list[6];
    }
    return instruct_50e(game, list[0], list[1], list[2], list[3], list[4], list[5], list[6]);
}

void instruct_51(GameRuntime& game) { instruct_1(game, game.content.SOFTSTAR_BEGIN_TALK + GameRandom(game) % game.content.SOFTSTAR_NUM_TALK, 0x72, 0); }

void instruct_52(GameRuntime& game)
{
    game.presentationEvents.emplace_back(ScriptNoticeEvent{{}, "你的品德指數為：", {}, game.state.Rrole[0].Ethics});
}

void instruct_53(GameRuntime& game)
{
    game.presentationEvents.emplace_back(ScriptNoticeEvent{{}, "你的聲望指數為：", {}, game.state.Rrole[0].Repute});
}

void instruct_54(GameRuntime& game)
{
    for (int i = 0; i <= 100; i++)
    {
        game.state.Rscene[i].EnCondition = 0;
    }
    game.state.Rscene[2].EnCondition = 2;
    game.state.Rscene[38].EnCondition = 2;
    game.state.Rscene[75].EnCondition = 1;
    game.state.Rscene[80].EnCondition = 1;
}

int instruct_55(GameRuntime& game, int en, int Value, int jump1, int jump2)
{
    return (game.state.DData[game.state.CurScene][en][2] == Value) ? jump1 : jump2;
}

void instruct_56(GameRuntime& game, int Repute)
{
    game.state.Rrole[0].Repute += Repute;
    if (game.state.Rrole[0].Repute > 200 && game.state.Rrole[0].Repute - Repute <= 200)
    {
        std::vector<int> list = { 70, 11, 0, 11, 0x3A4, -1, -1, 0x1F20, 0x1F20, 0x1F20, 0, 18, 21 };
        instruct_3(game, list);
    }
}

void instruct_57(GameRuntime& game)
{
    instruct_27(game, -1, 3832 * 2, 3844 * 2);
    instruct_44e(game, 2, 3845 * 2, 3873 * 2, 3, 3874 * 2, 4, 3903 * 2);
}

void instruct_59(GameRuntime& game)
{
    for (int i = 1; i < 6; i++)
    {
        game.state.TeamList[i] = -1;
    }
}

int instruct_60(GameRuntime& game, int snum, int en, int pic, int jump1, int jump2)
{
    if (snum == -2)
    {
        snum = game.state.CurScene;
    }
    if (game.state.DData[snum][en][5] == pic || game.state.DData[snum][en][6] == pic || game.state.DData[snum][en][7] == pic)
    {
        return jump1;
    }
    return jump2;
}

int instruct_61(GameRuntime& game, int jump1, int jump2)
{
    for (int i = 11; i <= 24; i++)
    {
        if (game.state.DData[game.state.CurScene][i][5] != 4664)
        {
            return jump2;
        }
    }
    return jump1;
}

void instruct_62(GameRuntime& game, int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int endpic2)
{
    game.state.SceneRolePic = -1;
    instruct_44(game, enum1, beginpic1, endpic1, enum2, beginpic2, endpic2);
    game.state.Where = 3;
    EndAmi(game);
}

void EndAmi(GameRuntime& game)
{
    instruct_14(game);
    game.presentationEvents.emplace_back(EndingEvent{filefunc::readFileToString(game.content.AppPath + "list/end.txt")});
}

void instruct_63(GameRuntime& game, int rnum, int sexual) { game.state.Rrole[rnum].Sexual = sexual; }

void instruct_66(GameRuntime& game, int musicnum)
{
    game.presentationEvents.emplace_back(MusicEvent{musicnum});
}

void instruct_67(GameRuntime& game, int Soundnum)
{
    game.presentationEvents.emplace_back(SoundEvent{Soundnum});
}

int e_GetValue(GameRuntime& game, int bit, int t, int x)
{
    return (t & (1 << bit)) ? game.state.x50[x] : x;
}

int CutRegion(int x)
{
    if (x >= 0x8000 || x < -0x8000)
    {
        return (x + 0x8000) % 0x10000 - 0x8000;
    }
    return x;
}

int instruct_50e(GameRuntime& game, int code, int e1, int e2, int e3, int e4, int e5, int e6)
{
    int t1, i, len, i1, i2, x, y, w, h, w1, h1;
    char *p, *p1, *p2;
    std::string str, word, word1;
    switch (code)
    {
    case 0: game.state.x50[e1] = e2; break;
    case 1:
        t1 = CutRegion(e3 + e_GetValue(game, 0, e1, e4));
        game.state.x50[t1] = e_GetValue(game, 1, e1, e5);
        if (e2 == 1)
        {
            game.state.x50[t1] &= 0xFF;
        }
        break;
    case 2:
        t1 = CutRegion(e3 + e_GetValue(game, 0, e1, e4));
        game.state.x50[e5] = game.state.x50[t1];
        if (e2 == 1)
        {
            game.state.x50[t1] &= 0xFF;
        }
        break;
    case 3:
    {
        t1 = e_GetValue(game, 0, e1, e5);
        switch (e2)
        {
        case 0: game.state.x50[e3] = game.state.x50[e4] + t1; break;
        case 1: game.state.x50[e3] = game.state.x50[e4] - t1; break;
        case 2: game.state.x50[e3] = game.state.x50[e4] * t1; break;
        case 3:
            if (t1)
            {
                game.state.x50[e3] = game.state.x50[e4] / t1;
            }
            break;
        case 4:
            if (t1)
            {
                game.state.x50[e3] = game.state.x50[e4] % t1;
            }
            break;
        case 5:
            if (t1)
            {
                game.state.x50[e3] = (uint16_t)game.state.x50[e4] / t1;
            }
            break;
        }
    }
    break;
    case 4:
    {
        game.state.x50[0x7000] = 0;
        t1 = e_GetValue(game, 0, e1, e4);
        bool ok = false;
        switch (e2)
        {
        case 0: ok = (game.state.x50[e3] < t1); break;
        case 1: ok = (game.state.x50[e3] <= t1); break;
        case 2: ok = (game.state.x50[e3] == t1); break;
        case 3: ok = (game.state.x50[e3] != t1); break;
        case 4: ok = (game.state.x50[e3] >= t1); break;
        case 5: ok = (game.state.x50[e3] > t1); break;
        case 6: ok = true; break;
        case 7: ok = false; break;
        }
        if (!ok)
        {
            game.state.x50[0x7000] = 1;
        }
    }
    break;
    case 5: memset(game.state.x50, 0, sizeof(game.state.x50)); break;
    case 8:
    {    // Read talk to string
        t1 = e_GetValue(game, 0, e1, e2);
        len = 0;
        int offset = 0;
        if (t1 == 0)
        {
            offset = 0;
            len = game.content.TIdx[0];
        }
        else
        {
            offset = game.content.TIdx[t1 - 1];
            len = game.content.TIdx[t1] - offset;
        }
        p = (char*)&game.state.x50[e3];
        for (i = 0; i < len - 1; i++)
        {
            p[i] = game.content.TDef[offset + i] ^ 0xFF;
        }
        p[len - 1] = 0;
    }
    break;
    case 9:
    {    // Format the string
        e4 = e_GetValue(game, 0, e1, e4);
        p = (char*)&game.state.x50[e2];
        p1 = (char*)&game.state.x50[e3];
        str = std::string(p1);
        char buf[256];
        snprintf(buf, sizeof(buf), str.c_str(), e4);
        str = buf;
        memcpy(p, str.c_str(), str.size() + 1);
    }
    break;
    case 10:
    {    // Get the length of a string
        p = (char*)&game.state.x50[e1];
        game.state.x50[e2] = (int16_t)strlen(p);
    }
    break;
    case 11:
    {    // Combine 2 strings
        p = (char*)&game.state.x50[e1];
        p1 = (char*)&game.state.x50[e2];
        int len1 = (int)strlen(p1);
        memcpy(p, p1, len1);
        p += len1;
        if (len1 % 2 == 1)
        {
            *p = 0x20;
            p++;
        }
        p1 = (char*)&game.state.x50[e3];
        int len2 = (int)strlen(p1);
        memcpy(p, p1, len2 + 1);
    }
    break;
    case 12:
    {    // Build a string with spaces
        e3 = e_GetValue(game, 0, e1, e3);
        p = (char*)&game.state.x50[e2];
        for (i = 0; i <= e3 / 2; i++)
        {
            *p = ' ';
            p++;
        }
        *p = 0;
    }
    break;
    case 16:
    {
        e3 = e_GetValue(game, 0, e1, e3);
        e4 = e_GetValue(game, 1, e1, e4);
        e5 = e_GetValue(game, 2, e1, e5);
        if (e3 >= 0)
        {
            switch (e2)
            {
            case 0: game.state.Rrole[e3].Data[e4 / 2] = e5; break;
            case 1: game.state.Ritem[e3].Data[e4 / 2] = e5; break;
            case 2: game.state.Rscene[e3].Data[e4 / 2] = e5; break;
            case 3: game.state.Rmagic[e3].Data[e4 / 2] = e5; break;
            case 4: game.state.RShop[e3].Data[e4 / 2] = e5; break;
            }
        }
    }
    break;
    case 17:
    {
        e3 = e_GetValue(game, 0, e1, e3);
        e4 = e_GetValue(game, 1, e1, e4);
        if (e3 >= 0)
        {
            switch (e2)
            {
            case 0: game.state.x50[e5] = game.state.Rrole[e3].Data[e4 / 2]; break;
            case 1: game.state.x50[e5] = game.state.Ritem[e3].Data[e4 / 2]; break;
            case 2: game.state.x50[e5] = game.state.Rscene[e3].Data[e4 / 2]; break;
            case 3: game.state.x50[e5] = game.state.Rmagic[e3].Data[e4 / 2]; break;
            case 4: game.state.x50[e5] = game.state.RShop[e3].Data[e4 / 2]; break;
            }
        }
    }
    break;
    case 18:
    {
        e2 = e_GetValue(game, 0, e1, e2);
        e3 = e_GetValue(game, 1, e1, e3);
        game.state.TeamList[e2] = e3;
    }
    break;
    case 19:
    {
        e2 = e_GetValue(game, 0, e1, e2);
        game.state.x50[e3] = game.state.TeamList[e2];
    }
    break;
    case 20:
    {
        e2 = e_GetValue(game, 0, e1, e2);
        game.state.x50[e3] = 0;
        for (i = 0; i < game.content.MAX_ITEM_AMOUNT; i++)
        {
            if (game.state.RItemList[i].Number == e2)
            {
                game.state.x50[e3] = game.state.RItemList[i].Amount;
                break;
            }
        }
    }
    break;
    case 21:
    {
        e2 = e_GetValue(game, 0, e1, e2);
        e3 = e_GetValue(game, 1, e1, e3);
        e4 = e_GetValue(game, 2, e1, e4);
        e5 = e_GetValue(game, 3, e1, e5);
        game.state.DData[e2][e3][e4] = e5;
    }
    break;
    case 22:
    {
        e2 = e_GetValue(game, 0, e1, e2);
        e3 = e_GetValue(game, 1, e1, e3);
        e4 = e_GetValue(game, 2, e1, e4);
        game.state.x50[e5] = game.state.DData[e2][e3][e4];
    }
    break;
    case 23:
    {
        e2 = e_GetValue(game, 0, e1, e2);
        e3 = e_GetValue(game, 1, e1, e3);
        e4 = e_GetValue(game, 2, e1, e4);
        e5 = e_GetValue(game, 3, e1, e5);
        e6 = e_GetValue(game, 4, e1, e6);
        game.state.SData[e2][e3][e5][e4] = e6;
    }
    break;
    case 24:
    {
        e2 = e_GetValue(game, 0, e1, e2);
        e3 = e_GetValue(game, 1, e1, e3);
        e4 = e_GetValue(game, 2, e1, e4);
        e5 = e_GetValue(game, 3, e1, e5);
        game.state.x50[e6] = game.state.SData[e2][e3][e5][e4];
    }
    break;
    case 25:
    {    // Write memory by address
        e5 = e_GetValue(game, 0, e1, e5);
        e6 = e_GetValue(game, 1, e1, e6);
        t1 = (uint16_t)e3 + (uint16_t)e4 * 0x10000 + (uint16_t)e6;
        i = (uint16_t)e3 + (uint16_t)e4 * 0x10000;
        switch (t1)
        {
        case 0x1D295A: game.state.Sx = e5; break;
        case 0x1D295C: game.state.Sy = e5; break;
        }
        switch (i)
        {
        case 0x18FE2C:
            if (e6 % 4 <= 1)
            {
                game.state.RItemList[e6 / 4].Number = e5;
            }
            else
            {
                game.state.RItemList[e6 / 4].Amount = e5;
            }
            break;
        case 0x051C83:
            game.presentationEvents.emplace_back(PaletteWriteEvent{e6, e5});
            break;
        case 0x1D295E:
            game.state.CurScene = e5;
            break;
        }
    }
    break;
    case 26:
    {    // Read memory by address
        e6 = e_GetValue(game, 0, e1, e6);
        t1 = (uint16_t)e3 + (uint16_t)e4 * 0x10000 + (uint16_t)e6;
        i = (uint16_t)e3 + (uint16_t)e4 * 0x10000;
        switch (t1)
        {
        case 0x1D295E: game.state.x50[e5] = game.state.CurScene; break;
        case 0x1D295A: game.state.x50[e5] = game.state.Sx; break;
        case 0x1D295C: game.state.x50[e5] = game.state.Sy; break;
        case 0x1C0B88: game.state.x50[e5] = game.state.Mx; break;
        case 0x1C0B8C: game.state.x50[e5] = game.state.My; break;
        case 0x05B53A: game.state.x50[e5] = 1; break;
        case 0x0544F2: game.state.x50[e5] = game.state.SFace; break;
        case 0x1E6ED6: game.state.x50[e5] = game.state.x50[28100]; break;
        case 0x556DA: game.state.x50[e5] = game.state.Ax; break;
        case 0x556DC: game.state.x50[e5] = game.state.Ay; break;
        case 0x1C0B90: game.state.x50[e5] = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - game.clockOrigin).count() / 55 % 65536; break;
        }
        if (t1 - 0x18FE2C >= 0 && t1 - 0x18FE2C < 800)
        {
            i = t1 - 0x18FE2C;
            if (i % 4 <= 1)
            {
                game.state.x50[e5] = game.state.RItemList[i / 4].Number;
            }
            else
            {
                game.state.x50[e5] = game.state.RItemList[i / 4].Amount;
            }
        }
        if (t1 >= 0x1E4A04 && t1 < 0x1E6A04)
        {
            i = (t1 - 0x1E4A04) / 2;
            game.state.x50[e5] = game.state.BField[2][i % 64][i / 64];
        }
    }
    break;
    case 27:
    {    // Read name to string
        e3 = e_GetValue(game, 0, e1, e3);
        p = (char*)&game.state.x50[e4];
        if (e3 >= 0)
        {
            switch (e2)
            {
            case 0: p1 = (char*)game.state.Rrole[e3].Name; break;
            case 1: p1 = (char*)game.state.Ritem[e3].Name; break;
            case 2: p1 = (char*)game.state.Rscene[e3].Name; break;
            case 3: p1 = (char*)game.state.Rmagic[e3].Name; break;
            default: p1 = (char*)""; break;
            }
            len = std::min(10, (int)strlen(p1));
            memcpy(p, p1, len);
            p += len;
            if (len % 2 == 1)
            {
                *p = 0x20;
                p++;
            }
            *p = 0;
        }
    }
    break;
    case 28: game.state.x50[e1] = game.state.x50[28005]; break;
    case 29:
    {    // Select aim
        e2 = e_GetValue(game, 0, e1, e2);
        e3 = e_GetValue(game, 1, e1, e3);
        game.state.x50[e4] = game.state.BField[2][game.state.Ax][game.state.Ay];
    }
    break;
    case 30:
    {    // Read battle properties
        e2 = e_GetValue(game, 0, e1, e2);
        e3 = e_GetValue(game, 1, e1, e3);
        game.state.x50[e4] = game.state.Brole[e2].Data[e3 / 2];
    }
    break;
    case 31:
    {    // Write battle properties
        e2 = e_GetValue(game, 0, e1, e2);
        e3 = e_GetValue(game, 1, e1, e3);
        e4 = e_GetValue(game, 2, e1, e4);
        game.state.Brole[e2].Data[e3 / 2] = e4;
    }
    break;
    case 32:
    {
        e3 = e_GetValue(game, 0, e1, e3);
        return 655360 * (e3 + 1) + game.state.x50[e2];
    }
    case 33:
    {    // Draw a string
        e3 = e_GetValue(game, 0, e1, e3);
        e4 = e_GetValue(game, 1, e1, e4);
        e5 = e_GetValue(game, 2, e1, e5);
        p = (char*)&game.state.x50[e2];
        p1 = p;
        i = 0;
        x = e3;
        y = e4;
        w = 0;
        while ((uint8_t)*p > 0)
        {
            if ((uint8_t)*p == 0x2A)
            {
                *p = 0;
                game.presentationEvents.emplace_back(ScriptTextEvent{cp950toutf8(p1), e3 - 2, e4 + 22 * i - 3, e5 & 0xFF, (e5 & 0xFF00) << 8});
                i++;
                p1 = p + 1;
                w1 = (int)strlen(p1) * 11;
                if (w1 > w)
                {
                    w = w1;
                }
            }
            p++;
        }
        game.presentationEvents.emplace_back(ScriptTextEvent{cp950toutf8(p1), e3 - 2, e4 + 22 * i - 3, e5 & 0xFF, (e5 & 0xFF00) << 8});
        w1 = (int)strlen(p1) * 11;
        if (w1 > w)
        {
            w = w1;
        }
    }
    break;
    case 34:
    {
        e2 = e_GetValue(game, 0, e1, e2);
        e3 = e_GetValue(game, 1, e1, e3);
        e4 = e_GetValue(game, 2, e1, e4);
        e5 = e_GetValue(game, 3, e1, e5);
        game.presentationEvents.emplace_back(ScriptRectangleEvent{e2, e3, e4, e5});
        //UpdateScreen(screen, e2, e3, e4 + 1, e5 + 1);
    }
    break;
    case 37:
    {
        e2 = e_GetValue(game, 0, e1, e2);
        game.presentationEvents.emplace_back(DelayEvent{e2});
    }
    break;
    case 38:
    {
        e2 = e_GetValue(game, 0, e1, e2);
        game.state.x50[e3] = GameRandom(game) % e2;
    }
    break;
    case 41:
    {    // Draw a picture
        e3 = e_GetValue(game, 0, e1, e3);
        e4 = e_GetValue(game, 1, e1, e4);
        e5 = e_GetValue(game, 2, e1, e5);
        game.presentationEvents.emplace_back(ScriptPictureEvent{e2, e5, e3, e4,
            mods::Active(game).eventUsesWorldPictures(game.state.Where, game.state.CurEvent)});
    }
    break;
    case 42:
    {    // Change position on world map
        e2 = e_GetValue(game, 0, e1, e2);
        e3 = e_GetValue(game, 0, e1, e3);
        game.state.Mx = e3;
        game.state.My = e2;
    }
    break;
    case 43:
    {    // Call another event
        e2 = e_GetValue(game, 0, e1, e2);
        e3 = e_GetValue(game, 1, e1, e3);
        e4 = e_GetValue(game, 2, e1, e4);
        e5 = e_GetValue(game, 3, e1, e5);
        e6 = e_GetValue(game, 4, e1, e6);
        game.state.x50[0x7100] = e3;
        game.state.x50[0x7101] = e4;
        game.state.x50[0x7102] = e5;
        game.state.x50[0x7103] = e6;
        if (e2 == 202)
        {
            if (e5 == 0)
            {
                instruct_2(game, e3, e4);
            }
            else
            {
                instruct_32(game, e3, e4);
            }
        }
        else if (e2 == 201)
        {
            NewTalk(game, e3, e4, e5, e6 % 100, (e6 % 100) / 10, e6 / 100, 0);
        }
        else
        {
            PushScriptFrame(game, e2);
        }
    }
    break;
    case 44:
    {    // Play animation
        e2 = e_GetValue(game, 0, e1, e2);
        e3 = e_GetValue(game, 1, e1, e3);
        e4 = e_GetValue(game, 2, e1, e4);
        PrepareBattleActionAnimation(game, e2, e3);
        EmitBattleEffect(game, e2, e4);
    }
    break;
    case 45:
    {    // Show values
        e2 = e_GetValue(game, 0, e1, e2);
        EmitBattleNumbers(game, e2);
    }
    break;
    case 46:
    {    // Set effect layer
        e2 = e_GetValue(game, 0, e1, e2);
        e3 = e_GetValue(game, 1, e1, e3);
        e4 = e_GetValue(game, 2, e1, e4);
        e5 = e_GetValue(game, 3, e1, e5);
        e6 = e_GetValue(game, 4, e1, e6);
        for (i1 = e2; i1 < e2 + e4; i1++)
        {
            for (i2 = e3; i2 < e3 + e5; i2++)
            {
                game.state.BField[4][i1][i2] = e6;
            }
        }
    }
    break;
    case 47: break;    // No need to re-set the pic
    case 48:
    {    // Show some parameters (debug)
        str = "";
        for (i = e1; i < e1 + e2; i++)
        {
            str += "x" + std::to_string(i) + "=" + std::to_string(game.state.x50[i]) + "\n";
        }
        game.presentationEvents.emplace_back(DialogueEvent{std::move(str)});
    }
    break;
    case 49: break;    // In PE files, you can't call any procedure as your wish
    case 52:
    {    // Judge someone grasp some magic
        e2 = e_GetValue(game, 0, e1, e2);
        e3 = e_GetValue(game, 1, e1, e3);
        e4 = e_GetValue(game, 2, e1, e4);
        game.state.x50[0x7000] = 1;
        if (HaveMagic(game, e2, e3, e4))
        {
            game.state.x50[0x7000] = 0;
        }
    }
    break;
    case 60: break;
    default: break;
    }
    return 0;
}

bool HaveMagic(GameRuntime& game, int person, int mnum, int lv)
{
    for (int i = 0; i < 10; i++)
    {
        if (game.state.Rrole[person].Magic[i] == mnum && game.state.Rrole[person].MagLevel[i] >= lv)
        {
            return true;
        }
    }
    return false;
}

void StudyMagic(GameRuntime& game, int rnum, int magicnum, int newmagicnum, int level, int dismode)
{
    instruct_33(game, rnum, newmagicnum, dismode);
}

void DivideName(const std::string& fullname, std::string& surname, std::string& givenname)
{
    if (fullname.size() >= 3 && (uint8_t)fullname[0] >= 0x80)
    {
        int fl = utf8follow(fullname[0]);
        surname = fullname.substr(0, fl);
        givenname = fullname.substr(fl);
    }
    else
    {
        surname = fullname;
        givenname = "";
    }
}

std::string ReplaceStr(const std::string& S, const std::string& Srch, const std::string& Replace)
{
    std::string result = S;
    size_t pos = 0;
    while ((pos = result.find(Srch, pos)) != std::string::npos)
    {
        result.replace(pos, Srch.size(), Replace);
        pos += Replace.size();
    }
    return result;
}

void NewTalk(GameRuntime& game, int headnum, int talknum, int namenum, int place, int showhead, int color, int frame, const std::string& content, const std::string& disname)
{
    std::string text = content;
    if (text.empty())
    {
        if (talknum >= 0) text = ReadTalk(game, talknum);
        else if (talknum >= -32767) text = reinterpret_cast<const char*>(&game.state.x50[-talknum]);
    }
    std::string name = disname;
    if (name.empty())
    {
        if (namenum > 0) name = ReadTalk(game, namenum);
        if (namenum == -2)
        {
            const int portrait = headnum >= 412 && headnum <= 429 ? 0 : headnum;
            for (int role = 0; role < game.state.RoleCount; ++role)
                if (game.state.Rrole[role].HeadNum == portrait || (role == 0 && portrait == 0))
                {
                    name = cp950toutf8(game.state.Rrole[role].Name, sizeof(game.state.Rrole[role].Name));
                    break;
                }
        }
    }
    text = ReplaceStr(text, "&&", cp950toutf8(game.state.Rrole[0].Name, sizeof(game.state.Rrole[0].Name)));
    text = ReplaceStr(ReplaceStr(text, "$$", ""), "%%", "");
    game.presentationEvents.emplace_back(ExtendedDialogueEvent{std::move(text), std::move(name), headnum, place, showhead, color, frame});
}



void SetAttribute(int rnum, int selecttype, int modlevel, int minlevel, int maxlevel)
{
    // 留空 - 原始Pascal中也注释了实现
}
