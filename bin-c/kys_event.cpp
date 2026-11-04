#include "kys_runtime.h"
#include "kys_frontend.h"
// kys_event.cpp - 事件系统实现
// 对应 kys_event.pas

#include "kys_event.h"

#include "PotConv.h"
#include "filefunc.h"
#include "kys_battle.h"
#include "kys_draw.h"
#include "kys_engine.h"
#include "kys_main.h"
#include "mods/mod.h"
#include "kys_type.h"
#include "rules/growth_state.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

// ---- 基本事件指令 ----

void instruct_0(GameRuntime& game)
{
    if (game.state.NeedRefreshScene == 1)
    {
        InitialScene(game, 1);
        game.state.NeedRefreshScene = 0;
    }
    Redraw(game);
}

std::string ReadTalk(GameRuntime& game, int talknum)
{
#ifdef __EMSCRIPTEN__
    if (game.content.TIdx.empty())
    {
        LoadIdxGrp(game, game.content.AppPath + "resource/talk.idx", game.content.AppPath + "resource/talk.grp", game.content.TIdx, game.content.TDef);
    }
#endif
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
    std::vector<uint8_t> buf(len + 1, 0);
    memcpy(buf.data(), &game.content.TDef[offset], len);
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
static int WaitDialogueAdvance(GameRuntime& game)
{
    static uint64_t nextRepeat = 0;
    static bool repeated = false;
    constexpr uint64_t initialDelay = 650;
    constexpr uint64_t repeatInterval = 350;

    while (true)
    {
        while (SDL_PollEvent(&event))
        {
            CheckBasicEvent(game);
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST)
            {
                nextRepeat = 0;
                repeated = false;
            }
            if (event.type == SDL_EVENT_KEY_UP || event.type == SDL_EVENT_MOUSE_BUTTON_UP)
            {
                const bool confirm = (event.type == SDL_EVENT_KEY_UP &&
                    (event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER || event.key.key == SDLK_SPACE)) ||
                    (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT);
                int key = event.key.key;
                if (event.type == SDL_EVENT_MOUSE_BUTTON_UP)
                {
                    key = 0;
                    if (event.button.button == SDL_BUTTON_LEFT)
                    {
                        key = SDLK_SPACE;
                        if (CellPhone == 1)
                        {
                            int x, y;
                            SDL_GetMouseState2(x, y);
                            if (x > CENTER_X * 2 - 100 && y < 100)
                                key = SDLK_Y;
                        }
                    }
                    else if (event.button.button == SDL_BUTTON_RIGHT)
                        key = SDLK_ESCAPE;
                }
                if (confirm && repeated)
                {
                    nextRepeat = 0;
                    repeated = false;
                    continue;
                }
                nextRepeat = 0;
                repeated = false;
                return key;
            }
        }

        const bool* keys = SDL_GetKeyboardState(nullptr);
        const bool held = keys[SDL_SCANCODE_RETURN] || keys[SDL_SCANCODE_KP_ENTER] ||
            keys[SDL_SCANCODE_SPACE] || (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK);
        if (!held)
        {
            nextRepeat = 0;
            repeated = false;
        }
        else
        {
            const uint64_t now = SDL_GetTicks();
            if (nextRepeat == 0)
                nextRepeat = now + initialDelay;
            else if (now >= nextRepeat)
            {
                repeated = true;
                nextRepeat = now + repeatInterval;
                return SDLK_RETURN;
            }
        }
        SDL_Delay(20);
    }
}

void talk_1(GameRuntime& game, const std::string& talkstr, int headnum, int dismode)
{
    if (HasLegacyFrontend(game))
    {
        game.frontend->text(talkstr, headnum);
        return;
    }
    int headx, heady, diagx, diagy;
    switch (dismode)
    {
    case 0:
        headx = 40;
        heady = 85;
        diagx = 100;
        diagy = 30;
        break;
    case 1:
        headx = 546;
        heady = CENTER_Y * 2 - 75;
        diagx = 10;
        diagy = CENTER_Y * 2 - 130;
        break;
    case 2:
        headx = -1;
        heady = -1;
        diagx = 100;
        diagy = 30;
        break;
    case 5:
        headx = 40;
        heady = CENTER_Y * 2 - 75;
        diagx = 100;
        diagy = CENTER_Y * 2 - 130;
        break;
    case 4:
        headx = 546;
        heady = 85;
        diagx = 10;
        diagy = 30;
        break;
    default:
        headx = -1;
        heady = -1;
        diagx = 100;
        diagy = CENTER_Y * 2 - 130;
        break;
    }
    DrawRectangleWithoutFrame(game, screen, 0, diagy - 10, CENTER_X * 2, 120, 0, 60);
    if (headx > 0)
    {
        DrawHeadPic(game, headnum, headx, heady);
    }

    // 分行
    std::vector<std::string> lines;
    std::string cur;
    int l = 0;
    for (size_t i = 0; i < talkstr.size();)
    {
        if (talkstr[i] == '*')
        {
            if (!cur.empty())
            {
                lines.push_back(cur);
            }
            cur.clear();
            l = 0;
            i++;
            continue;
        }
        int fl = utf8follow(talkstr[i]);
        if ((uint8_t)talkstr[i] >= 0xE0)
        {
            l += 2;
        }
        else
        {
            l += 1;
        }
        cur += talkstr.substr(i, fl);
        i += fl;
        if (l >= 48)
        {
            lines.push_back(cur);
            cur.clear();
            l = 0;
        }
    }
    if (!cur.empty())
    {
        lines.push_back(cur);
    }

    int li = 0;
    for (size_t i = 0; i < lines.size(); i++)
    {
        DrawShadowText(game, lines[i], diagx + 20, diagy + li * 22, ColColor(game, 0xFF), ColColor(game, 0));
        li++;
        if (li >= 4 && i < lines.size() - 1)
        {
            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            int key;
            do
            {
                key = WaitDialogueAdvance(game);
            } while (key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_UP || key == SDLK_DOWN);
            Redraw(game);
            DrawRectangleWithoutFrame(game, screen, 0, diagy - 10, CENTER_X * 2, 120, 0, 60);
            if (headx > 0)
            {
                DrawHeadPic(game, headnum, headx, heady);
            }
            li = 0;
        }
    }
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    int key;
    do
    {
        key = WaitDialogueAdvance(game);
    } while (key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_UP || key == SDLK_DOWN);
    Redraw(game);
}

void instruct_1(GameRuntime& game, int talknum, int headnum, int dismode)
{
    std::string talkstr = ReadTalk(game, talknum);
    talk_1(game, talkstr, headnum, dismode);
}

void instruct_2(GameRuntime& game, int inum, int amount)
{
    instruct_32(game, inum, amount);
    if (HasLegacyFrontend(game))
    {
        game.frontend->text(std::format("item {} {} {:+d}", inum, cp950toutf8(game.state.Ritem[inum].Name, sizeof(game.state.Ritem[inum].Name)), amount));
        return;
    }
    int x = CENTER_X;
    if (game.state.Where == 2)
    {
        x = 190;
    }
    DrawRectangle(game, screen, x - 85, 98, 170, 76, 0, ColColor(game, 255), 50);
    std::string word = (amount >= 0) ? "得到物品" : "失去物品";
    DrawShadowText(game, word, x - 80, 100, ColColor(game, 0x21), ColColor(game, 0x23));
    DrawBig5ShadowText(game, game.state.Ritem[inum].Name, x - 80, 125, ColColor(game, 0x05), ColColor(game, 0x07));
    word = "數量";
    DrawShadowText(game, word, x - 80, 150, ColColor(game, 0x64), ColColor(game, 0x66));
    auto buf = std::format(" {:5d}", amount);
    DrawEngShadowText(game, buf, x, 150, ColColor(game, 0x64), ColColor(game, 0x66));
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    WaitAnyKey(game);
    Redraw(game);
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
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



int instruct_6(GameRuntime& game, int battlenum, int jump1, int jump2, int getexp)
{
    return Battle(game, battlenum, getexp) ? jump1 : jump2;
}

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
    InitialScene(game, 0);
    game.state.NeedRefreshScene = 0;
    if (HasLegacyFrontend(game)) return;
    for (int i = 0; i <= 5; i++)
    {
        Redraw(game);
        DrawRectangleWithoutFrame(game, screen, 0, 0, ScreenWidth(), ScreenHeight(), 0, 100 - i * 20);
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    }
}

void instruct_14(GameRuntime& game)
{
    if (HasLegacyFrontend(game))
    {
        return;
    }
    for (int i = 0; i <= 5; i++)
    {
        DrawRectangleWithoutFrame(game, screen, 0, 0, ScreenWidth(), ScreenHeight(), 0, i * 20);
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    }
}

void instruct_15(GameRuntime& game)
{
    game.state.Where = 4;
    Redraw(game);
    DrawShadowText(game, " 勝敗乃兵家常事，但是……", CENTER_X - 120, 340, ColColor(game, 255), ColColor(game, 255));
    DrawShadowText(game, " 地球上又多了一失蹤人口", CENTER_X - 110, 370, ColColor(game, 255), ColColor(game, 255));
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    WaitAnyKey(game);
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
    game.state.Sx = y;
    game.state.Sy = x;
    game.state.Cx = game.state.Sx;
    game.state.Cy = game.state.Sy;
    InitialScene(game, 0);
    Redraw(game);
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
    if (game.state.NeedRefreshScene == 1)
    {
        InitialScene(game, 0);
        game.state.NeedRefreshScene = 0;
    }
    int s = (x2 > x1) ? 1 : (x2 < x1) ? -1 :
                                        0;
    int i = x1 + s;
    if (!HasLegacyFrontend(game) && s != 0)
    {
        while (true)
        {
            CheckBasicEvent(game);
            SDL_Delay(50);
            DrawSceneWithoutRole(game, y1, i);
            DrawRoleOnScene(game, y1, i);
            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            i += s;
            if (s * (x2 - i) < 0)
            {
                break;
            }
        }
    }
    s = (y2 > y1) ? 1 : (y2 < y1) ? -1 :
                                    0;
    i = y1 + s;
    if (!HasLegacyFrontend(game) && s != 0)
    {
        while (true)
        {
            CheckBasicEvent(game);
            SDL_Delay(50);
            DrawSceneWithoutRole(game, i, x2);
            DrawRoleOnScene(game, i, x2);
            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            i += s;
            if (s * (y2 - i) < 0)
            {
                break;
            }
        }
    }
    game.state.Cx = y2;
    game.state.Cy = x2;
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
        InitialScene(game, 0);
        game.state.NeedRefreshScene = 0;
    }
}

void instruct_27(GameRuntime& game, int en, int beginpic, int endpic)
{
    if (!HasLegacyFrontend(game))
    {
        if (en == -1)
        {
            for (int i = beginpic;; i++)
            {
                CheckBasicEvent(game);
                game.state.SceneRolePic = i / 2;
                SDL_Delay(20);
                DrawScene(game);
                UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                if (i > endpic)
                {
                    break;
                }
            }
        }
        else
        {
            for (int i = beginpic;; i++)
            {
                CheckBasicEvent(game);
                game.state.DData[game.state.CurScene][en][5] = i;
                game.state.DData[game.state.CurScene][en][6] = i;
                game.state.DData[game.state.CurScene][en][7] = i;
                InitialScene(game, 1);
                SDL_Delay(20);
                DrawScene(game);
                UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                if (i > endpic)
                {
                    break;
                }
            }
        }
    }
    int finalPicture = std::max(beginpic, endpic + 1);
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
    if (game.state.NeedRefreshScene == 1)
    {
        InitialScene(game, 0);
        game.state.NeedRefreshScene = 0;
    }
    auto sign = [](int v) -> int
    {
        return (v > 0) ? 1 : (v < 0) ? -1 :
                                       0;
    };
    int s = sign(x2 - x1);
    game.state.Sy = x1 + s;
    if (s > 0)
    {
        game.state.SFace = 1;
    }
    if (s < 0)
    {
        game.state.SFace = 2;
    }
    if (!HasLegacyFrontend(game) && s != 0)
    {
        while (true)
        {
            CheckBasicEvent(game);
            SDL_Delay(50);
            DrawSceneWithoutRole(game, game.state.Sx, game.state.Sy);
            game.state.SStep++;
            if (game.state.SStep >= 7)
            {
                game.state.SStep = 1;
            }
            game.state.SceneRolePic = game.content.BEGIN_WALKPIC + game.state.SFace * 7 + game.state.SStep;
            DrawRoleOnScene(game, game.state.Sx, game.state.Sy);
            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            game.state.Sy += s;
            if (s * (x2 - game.state.Sy) < 0)
            {
                break;
            }
        }
    }
    s = sign(y2 - y1);
    game.state.Sx = y1 + s;
    if (s > 0)
    {
        game.state.SFace = 3;
    }
    if (s < 0)
    {
        game.state.SFace = 0;
    }
    if (!HasLegacyFrontend(game) && s != 0)
    {
        while (true)
        {
            CheckBasicEvent(game);
            SDL_Delay(50);
            DrawSceneWithoutRole(game, game.state.Sx, game.state.Sy);
            game.state.SStep++;
            if (game.state.SStep >= 7)
            {
                game.state.SStep = 1;
            }
            game.state.SceneRolePic = game.content.BEGIN_WALKPIC + game.state.SFace * 7 + game.state.SStep;
            DrawRoleOnScene(game, game.state.Sx, game.state.Sy);
            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            game.state.Sx += s;
            if (s * (y2 - game.state.Sx) < 0)
            {
                break;
            }
        }
    }
    game.state.Sx = y2;
    game.state.Sy = x2;
    game.state.SStep = 0;
    game.state.Cx = game.state.Sx;
    game.state.Cy = game.state.Sy;
    game.state.SceneRolePic = 2501 + game.state.SFace * 7;
    DrawSceneWithoutRole(game, game.state.Sx, game.state.Sy);
    DrawRoleOnScene(game, game.state.Sx, game.state.Sy);
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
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
    if (dismode == 0 && !HasLegacyFrontend(game))
    {
        DrawRectangle(game, screen, CENTER_X - 75, 98, 145, 76, 0, ColColor(game, 255), 50);
        DrawShadowText(game, "學會", CENTER_X - 70, 125, ColColor(game, 0x05), ColColor(game, 0x07));
        DrawBig5ShadowText(game, game.state.Rrole[rnum].Name, CENTER_X - 70, 100, ColColor(game, 0x21), ColColor(game, 0x23));
        DrawBig5ShadowText(game, game.state.Rmagic[magicnum].Name, CENTER_X - 70, 150, ColColor(game, 0x64), ColColor(game, 0x66));
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
        WaitAnyKey(game);
        Redraw(game);
    }
}

void instruct_34(GameRuntime& game, int rnum, int iq)
{
    if (game.state.Rrole[rnum].Aptitude + iq > 100)
    {
        iq = 100 - game.state.Rrole[rnum].Aptitude;
    }
    game.state.Rrole[rnum].Aptitude += iq;
    if (iq > 0)
    {
        DrawRectangle(game, screen, CENTER_X - 75, 98, 145, 51, 0, ColColor(game, 255), 50);
        DrawShadowText(game, "資質增加", CENTER_X - 70, 125, ColColor(game, 0x05), ColColor(game, 0x07));
        DrawBig5ShadowText(game, game.state.Rrole[rnum].Name, CENTER_X - 70, 100, ColColor(game, 0x21), ColColor(game, 0x23));
        auto buf = std::format("{:3d}", iq);
        DrawEngShadowText(game, buf, CENTER_X + 30, 125, ColColor(game, 0x64), ColColor(game, 0x66));
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
        WaitAnyKey(game);
        Redraw(game);
    }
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
        InitialScene(game, 0);
        game.state.NeedRefreshScene = 0;
    }
}

void instruct_39(GameRuntime& game, int snum) { game.state.Rscene[snum].EnCondition = 0; }

void instruct_40(GameRuntime& game, int director)
{
    game.state.SFace = director;
    game.state.SceneRolePic = 2500 + game.state.SFace * 7 + 1;
    DrawScene(game);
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
    for (int i = 0; !HasLegacyFrontend(game); i++)
    {
        CheckBasicEvent(game);
        game.state.DData[game.state.CurScene][enum1][5] = beginpic1 + i;
        game.state.DData[game.state.CurScene][enum2][5] = beginpic2 + i;
        InitialScene(game, 1);
        SDL_Delay(20);
        DrawScene(game);
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
        if (i > endpic1 - beginpic1)
        {
            break;
        }
    }
    int count = std::max(0, endpic1 - beginpic1 + 1);
    game.state.DData[game.state.CurScene][enum1][5] = beginpic1 + count;
    game.state.DData[game.state.CurScene][enum2][5] = beginpic2 + count;
}

void instruct_44e(GameRuntime& game, int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int enum3, int beginpic3)
{
    game.state.SData[game.state.CurScene][3][game.state.DData[game.state.CurScene][enum1][10]][game.state.DData[game.state.CurScene][enum1][9]] = enum1;
    game.state.SData[game.state.CurScene][3][game.state.DData[game.state.CurScene][enum2][10]][game.state.DData[game.state.CurScene][enum2][9]] = enum2;
    game.state.SData[game.state.CurScene][3][game.state.DData[game.state.CurScene][enum3][10]][game.state.DData[game.state.CurScene][enum3][9]] = enum3;
    for (int i = 0; !HasLegacyFrontend(game); i++)
    {
        CheckBasicEvent(game);
        game.state.DData[game.state.CurScene][enum1][5] = beginpic1 + i;
        game.state.DData[game.state.CurScene][enum2][5] = beginpic2 + i;
        game.state.DData[game.state.CurScene][enum3][5] = beginpic3 + i;
        InitialScene(game, 1);
        SDL_Delay(20);
        DrawScene(game);
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
        if (i > endpic1 - beginpic1)
        {
            break;
        }
    }
    int count = std::max(0, endpic1 - beginpic1 + 1);
    game.state.DData[game.state.CurScene][enum1][5] = beginpic1 + count;
    game.state.DData[game.state.CurScene][enum2][5] = beginpic2 + count;
    game.state.DData[game.state.CurScene][enum3][5] = beginpic3 + count;
}

void instruct_45(GameRuntime& game, int rnum, int speed)
{
    game.state.Rrole[rnum].Speed += speed;
    DrawRectangle(game, screen, CENTER_X - 75, 98, 145, 51, 0, ColColor(game, 255), 50);
    DrawShadowText(game, "輕功增加", CENTER_X - 70, 125, ColColor(game, 0x05), ColColor(game, 0x07));
    DrawBig5ShadowText(game, game.state.Rrole[rnum].Name, CENTER_X - 70, 100, ColColor(game, 0x21), ColColor(game, 0x23));
    auto buf = std::format("{:4d}", speed);
    DrawEngShadowText(game, buf, CENTER_X + 20, 125, ColColor(game, 0x64), ColColor(game, 0x66));
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    WaitAnyKey(game);
    Redraw(game);
}

void instruct_46(GameRuntime& game, int rnum, int mp)
{
    game.state.Rrole[rnum].MaxMP += mp;
    game.state.Rrole[rnum].CurrentMP = game.state.Rrole[rnum].MaxMP;
    DrawRectangle(game, screen, CENTER_X - 75, 98, 145, 51, 0, ColColor(game, 255), 50);
    DrawShadowText(game, "內力增加", CENTER_X - 70, 125, ColColor(game, 0x05), ColColor(game, 0x07));
    DrawBig5ShadowText(game, game.state.Rrole[rnum].Name, CENTER_X - 70, 100, ColColor(game, 0x21), ColColor(game, 0x23));
    auto buf = std::format("{:4d}", mp);
    DrawEngShadowText(game, buf, CENTER_X + 20, 125, ColColor(game, 0x64), ColColor(game, 0x66));
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    WaitAnyKey(game);
    Redraw(game);
}

void instruct_47(GameRuntime& game, int rnum, int Attack)
{
    game.state.Rrole[rnum].Attack += Attack;
    DrawRectangle(game, screen, CENTER_X - 75, 98, 145, 51, 0, ColColor(game, 255), 50);
    DrawShadowText(game, "武力增加", CENTER_X - 70, 125, ColColor(game, 0x05), ColColor(game, 0x07));
    DrawBig5ShadowText(game, game.state.Rrole[rnum].Name, CENTER_X - 70, 100, ColColor(game, 0x21), ColColor(game, 0x23));
    auto buf = std::format("{:4d}", Attack);
    DrawEngShadowText(game, buf, CENTER_X + 20, 125, ColColor(game, 0x64), ColColor(game, 0x66));
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    WaitAnyKey(game);
    Redraw(game);
}

void instruct_48(GameRuntime& game, int rnum, int hp)
{
    game.state.Rrole[rnum].MaxHP += hp;
    game.state.Rrole[rnum].CurrentHP = game.state.Rrole[rnum].MaxHP;
    DrawRectangle(game, screen, CENTER_X - 75, 98, 145, 51, 0, ColColor(game, 255), 50);
    DrawShadowText(game, "生命增加", CENTER_X - 70, 125, ColColor(game, 0x05), ColColor(game, 0x07));
    DrawBig5ShadowText(game, game.state.Rrole[rnum].Name, CENTER_X - 70, 100, ColColor(game, 0x21), ColColor(game, 0x23));
    auto buf = std::format("{:4d}", hp);
    DrawEngShadowText(game, buf, CENTER_X + 20, 125, ColColor(game, 0x64), ColColor(game, 0x66));
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    WaitAnyKey(game);
    Redraw(game);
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
    DrawRectangle(game, screen, CENTER_X - 110, 98, 220, 26, 0, ColColor(game, 255), 50);
    DrawShadowText(game, "你的品德指數為：", CENTER_X - 105, 100, ColColor(game, 0x05), ColColor(game, 0x07));
    auto buf = std::format("{:3d}", game.state.Rrole[0].Ethics);
    DrawEngShadowText(game, buf, CENTER_X + 65, 100, ColColor(game, 0x64), ColColor(game, 0x66));
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    WaitAnyKey(game);
    Redraw(game);
}

void instruct_53(GameRuntime& game)
{
    DrawRectangle(game, screen, CENTER_X - 110, 98, 220, 26, 0, ColColor(game, 255), 50);
    DrawShadowText(game, "你的聲望指數為：", CENTER_X - 105, 100, ColColor(game, 0x05), ColColor(game, 0x07));
    auto buf = std::format("{:3d}", game.state.Rrole[0].Repute);
    DrawEngShadowText(game, buf, CENTER_X + 65, 100, ColColor(game, 0x64), ColColor(game, 0x66));
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    WaitAnyKey(game);
    Redraw(game);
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

void instruct_58(GameRuntime& game)
{
    static const int headarray[30] = { 8, 21, 23, 31, 32, 43, 7, 11, 14, 20, 33, 34, 10, 12, 19, 22, 56, 68, 13, 55, 62, 67, 70, 71, 26, 57, 60, 64, 3, 69 };
    for (int i = 0; i < 15; i++)
    {
        int p = GameRandom(game) % 2;
        instruct_1(game, 2854 + i * 2 + p, headarray[i * 2 + p], GameRandom(game) % 2 * 4 + GameRandom(game) % 2);
        if (!Battle(game, 102 + i * 2 + p, 0))
        {
            instruct_15(game);
            break;
        }
        instruct_14(game);
        instruct_13(game);
        if (i % 3 == 2)
        {
            instruct_1(game, 2891, 70, 4);
            instruct_12(game);
            instruct_14(game);
            instruct_13(game);
        }
    }
    if (game.state.Where != 3)
    {
        instruct_1(game, 2884, 0, 3);
        instruct_1(game, 2885, 0, 3);
        instruct_1(game, 2886, 0, 3);
        instruct_1(game, 2887, 0, 3);
        instruct_1(game, 2888, 0, 3);
        instruct_1(game, 2889, 0, 1);
        instruct_2(game, 0x8F, 1);
    }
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
    Redraw(game);
    EndAmi(game);
}

void EndAmi(GameRuntime& game)
{
    if (HasLegacyFrontend(game))
    {
        return;
    }
    instruct_14(game);
    Redraw(game);
    // 读取 end.txt 并逐行显示
    std::string fn = game.content.AppPath + "list/end.txt";
    std::string str = filefunc::readFileToString(fn);
    if (str.empty())
    {
        return;
    }
    int len = (int)str.size();
    int x = 30, y = 80;
    DrawRectangleWithoutFrame(game, screen, 0, 0, CENTER_X * 2, CENTER_Y * 2, 0, 60);
    std::string line;
    for (int i = 0; i <= len; i++)
    {
        if (i == len || str[i] == '\r')
        {
            if (!line.empty())
            {
                DrawShadowText(game, line, x, y, ColColor(game, 0xFF), ColColor(game, 0xFF));
                UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                y += 25;
            }
            line.clear();
            if (i < len && str[i] == '\r' && i + 1 < len && str[i + 1] == '\n')
            {
                i++;
            }
        }
        else if (str[i] == '*')
        {
            y = 80;
            Redraw(game);
            WaitAnyKey(game);
            DrawRectangleWithoutFrame(game, screen, 0, 0, CENTER_X * 2, CENTER_Y * 2, 0, 60);
        }
        else if (str[i] != '\n')
        {
            line += str[i];
        }
    }
    WaitAnyKey(game);
}

void instruct_63(GameRuntime& game, int rnum, int sexual) { game.state.Rrole[rnum].Sexual = sexual; }

void instruct_64(GameRuntime& game)
{
    int shopnum = GameRandom(game) % 5, amount = 0;
    int list[5];
    std::string menuStr[5];
    for (int i = 0; i < 5; i++)
    {
        if (game.state.RShop[shopnum].Amount[i] > 0)
        {
            auto buf = std::format("{:<20s}{:5d}", cp950toutf8(game.state.Ritem[game.state.RShop[shopnum].Item[i]].Name, sizeof(game.state.Ritem[game.state.RShop[shopnum].Item[i]].Name)), game.state.RShop[shopnum].Price[i]);
            menuStr[amount] = buf;
            list[amount] = i;
            amount++;
        }
    }
    instruct_1(game, 0xB9E, 0x6F, 0);
    if (amount >= 1)
    {
        int menu = CommonMenu(game, CENTER_X - 120, 150, 205, amount - 1, menuStr);
        Redraw(game);
        if (menu >= 0)
        {
            menu = list[menu];
            int price = game.state.RShop[shopnum].Price[menu];
            if (instruct_31(game, price, 1, 0) == 1)
            {
                instruct_2(game, game.state.RShop[shopnum].Item[menu], 1);
                instruct_32(game, game.content.MONEY_ID, -price);
                game.state.RShop[shopnum].Amount[menu]--;
                instruct_1(game, 0xBA0, 0x6F, 0);
            }
            else
            {
                instruct_1(game, 0xB9F, 0x6F, 0);
            }
        }
    }
}

void instruct_66(GameRuntime& game, int musicnum)
{
    StopMP3(game);
    PlayMP3(game, musicnum, -1);
}

void instruct_67(GameRuntime& game, int Soundnum) { PlaySoundA(game, Soundnum, 0); }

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
            *((uint16_t*)&ACol[e6]) = e5;
            *((uint16_t*)&ACol1[e6]) = e5;
            *((uint16_t*)&ACol2[e6]) = e5;
            break;
        case 0x1D295E:
            game.state.CurScene = e5;
            break;
        }
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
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
        case 0x1C0B90: game.state.x50[e5] = SDL_GetTicks() / 55 % 65536; break;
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
        if (e5 == 0)
        {
            SelectAim(game, e2, e3);
        }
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
                DrawBig5ShadowText(game, p1, e3 - 2, e4 + 22 * i - 3, ColColor(game, e5 & 0xFF), ColColor(game, (e5 & 0xFF00) << 8));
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
        DrawBig5ShadowText(game, p1, e3 - 2, e4 + 22 * i - 3, ColColor(game, e5 & 0xFF), ColColor(game, (e5 & 0xFF00) << 8));
        w1 = (int)strlen(p1) * 11;
        if (w1 > w)
        {
            w = w1;
        }
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    }
    break;
    case 34:
    {
        e2 = e_GetValue(game, 0, e1, e2);
        e3 = e_GetValue(game, 1, e1, e3);
        e4 = e_GetValue(game, 2, e1, e4);
        e5 = e_GetValue(game, 3, e1, e5);
        DrawRectangle(game, screen, e2, e3, e4, e5, 0, ColColor(game, 0xFF), 50);
        //UpdateScreen(screen, e2, e3, e4 + 1, e5 + 1);
    }
    break;
    case 37:
    {
        e2 = e_GetValue(game, 0, e1, e2);
        if (!HasLegacyFrontend(game))
        {
            SDL_Delay(e2);
        }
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
        w = 0;
        h = 0;
        x = 0;
        y = 0;
        switch (e2)
        {
        case 0:
            if (mods::Active(game).eventUsesWorldPictures(game.state.Where, game.state.CurEvent))
            {
                DrawMPic(game, e5 / 2, e3, e4);
                GetPicSize(e5 / 2, MIdx.data(), MPic.data(), w, h, x, y);
            }
            else
            {
                DrawSPic(game, e5 / 2, e3, e4, 0, 0, ScreenWidth(), ScreenHeight());
                GetPicSize(e5 / 2, SIdx.data(), SPic.data(), w, h, x, y);
            }
            break;
        case 1:
            DrawHeadPic(game, e5, e3, e4);
            EnsurePortraits(game);
            GetPicSize(e5 / 2, HIdx.data(), HPic.data(), w, h, x, y);
            break;
        case 2:
        {
            str = game.content.AppPath + "pic/" + std::to_string(e5) + ".png";
            display_img(game, str.c_str(), e3, e4);
        }
        break;
        }
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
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
            CallEvent(game, e2);
        }
    }
    break;
    case 44:
    {    // Play animation
        e2 = e_GetValue(game, 0, e1, e2);
        e3 = e_GetValue(game, 1, e1, e3);
        e4 = e_GetValue(game, 2, e1, e4);
        PlayActionAnimation(game, e2, e3);
        PlayMagicAnimation(game, e2, e4);
    }
    break;
    case 45:
    {    // Show values
        e2 = e_GetValue(game, 0, e1, e2);
        ShowHurtValue(game, e2);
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
        if (HasLegacyFrontend(game))
        {
            game.frontend->text(str);
            break;
        }
        if (FULLSCREEN == 0)
        {
#ifdef _WIN32
            MessageBoxA(0, str.c_str(), "KYS Windows", MB_OK);
#endif
        }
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
    if (HasLegacyFrontend(game))
    {
        game.frontend->text(content.empty() ? ReadTalk(game, talknum) : content, headnum);
        return;
    }
    const int RowSpacing = 25;
    const int ColSpacing = 20;
    const int MaxRow = 5;
    const int ExpressionMin = 412;
    const int ExpressionMax = 429;
    const std::string FullNameCode = "&&";
    const std::string SurNameCode = "$$";
    const std::string GivenNameCode = "%%";
    const std::string WaitAnyKeyCode = "@@";
    const std::string DelayCode = "##";
    const std::string NextLineCode = "**";
    const std::string ChangeColorCode = "^";

    int MaxCol = 25;
    MaxCol = (int)((CENTER_X * 2 - (768 - MaxCol * ColSpacing)) / ColSpacing);

    int Frame_X = 50;
    int Frame_Y = CENTER_Y * 2 - 180;
    int Talk_X = Frame_X + 50;
    int Talk_Y = Frame_Y + 35;
    int Talk_W = MaxCol;
    int Talk_H = MaxRow;
    int Name_X = Talk_X;
    int Name_Y = Frame_Y + 7;
    int Head_X = 30, Head_Y = CENTER_Y * 2 - 120;

    if (place > 2)
    {
        place = 5 - place;
    }
    if (place == 0)
    {
        Head_X = 30;
        Head_Y = CENTER_Y * 2 - 120;
    }
    else if (place == 1)
    {
        Head_X = CENTER_X * 2 - 200;
        Head_Y = CENTER_Y * 2 - 120;
        Talk_X = 30;
        Name_X = Talk_X;
        Name_Y = Frame_Y + 7;
    }
    else if (place == 2)
    {
        Talk_X = Frame_X + 70;
    }

    // 特殊颜色值
    switch (color)
    {
    case 0: color = 28515; break;
    case 1: color = 28421; break;
    case 2: color = 28435; break;
    case 3: color = 28563; break;
    case 4: color = 28466; break;
    case 5: color = 28450; break;
    }
    uint8_t ForeGroundCol = color & 0xFF;
    uint8_t BackGroundCol = (color & 0xFF00) >> 8;

    // 读取对话内容
    std::string TalkStr;
    if (content.empty())
    {
        if (talknum >= 0)
        {
            TalkStr = ReadTalk(game, talknum);
        }
        else
        {
            if (-talknum >= 0 && -talknum <= 32767)
            {
                TalkStr = std::string((const char*)&game.state.x50[-talknum]);
            }
            else
            {
                TalkStr = "";
            }
        }
    }
    else
    {
        TalkStr = content;
    }
    TalkStr = " " + TalkStr;

    // 读取名字
    std::string NameStr;
    if (disname.empty())
    {
        if (namenum > 0)
        {
            NameStr = ReadTalk(game, namenum);
        }
        int HeadNumR = headnum;
        if (headnum >= ExpressionMin && headnum <= ExpressionMax)
        {
            HeadNumR = 0;
        }
        if (namenum == -2)
        {
            for (int i = 0; i < (int)(sizeof(game.state.Rrole) / sizeof(game.state.Rrole[0])); i++)
            {
                if (game.state.Rrole[i].HeadNum == HeadNumR || (i == 0 && HeadNumR == 0))
                {
                    NameStr = cp950toutf8(game.state.Rrole[i].Name, sizeof(game.state.Rrole[i].Name));
                    break;
                }
            }
        }
        if (namenum == -1 || namenum == 0)
        {
            NameStr = "";
        }
    }
    else
    {
        NameStr = disname;
    }

    // 分析主角名字并替换
    std::string FullNameStr = cp950toutf8(game.state.Rrole[0].Name, sizeof(game.state.Rrole[0].Name));
    if (TalkStr.find(FullNameCode) != std::string::npos)
    {
        std::string result;
        size_t pos = 0, found;
        while ((found = TalkStr.find(FullNameCode, pos)) != std::string::npos)
        {
            result += TalkStr.substr(pos, found - pos) + FullNameStr;
            pos = found + FullNameCode.size();
        }
        result += TalkStr.substr(pos);
        TalkStr = result;
    }
    // $$ 和 %% 替换 (SurName/GivenName 暂为空)
    {
        std::string result;
        size_t pos = 0, found;
        while ((found = TalkStr.find(SurNameCode, pos)) != std::string::npos)
        {
            result += TalkStr.substr(pos, found - pos);
            pos = found + SurNameCode.size();
        }
        result += TalkStr.substr(pos);
        TalkStr = result;
    }
    {
        std::string result;
        size_t pos = 0, found;
        while ((found = TalkStr.find(GivenNameCode, pos)) != std::string::npos)
        {
            result += TalkStr.substr(pos, found - pos);
            pos = found + GivenNameCode.size();
        }
        result += TalkStr.substr(pos);
        TalkStr = result;
    }

    // 显示对话
    Redraw(game);
    uint32_t DrawForeGroundCol = ColColor(game, ForeGroundCol);
    uint32_t DrawBackGroundCol = ColColor(game, BackGroundCol);
    int len = (int)TalkStr.size();
    int I = 0;    // 0-based index in C++
    CleanKeyValue();
    while (true)
    {
        Redraw(game);
        DrawRectangleWithoutFrame(game, screen, 0, Frame_Y, CENTER_X * 2, 170, 0, 40);
        if (showhead == 0 && headnum >= 0)
        {
            DrawHeadPic(game, headnum, Head_X, Head_Y);
        }
        if (!NameStr.empty() || showhead != 0)
        {
            DrawShadowText(game, NameStr, Name_X, Name_Y, ColColor(game, 5), ColColor(game, 7));
        }
        UpdateAllScreen(game);

        int ix = 0, iy = 0;
        bool skipSync = false;
        while (SDL_PollEvent(&event) || true)
        {
            CheckBasicEvent(game);
            // ESC / 右键 - 跳过
            if ((event.type == SDL_EVENT_KEY_UP && event.key.key == SDLK_ESCAPE) || (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_RIGHT))
            {
                skipSync = true;
                SkipTalk = 1;
                break;
            }
            // Enter/Space/左键 - 加速
            if ((event.type == SDL_EVENT_KEY_UP && (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)) || (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT))
            {
                skipSync = true;
                SkipTalk = 0;
            }
            if (!(ix < Talk_W && iy < Talk_H && I < len))
            {
                break;
            }

            // 检查@@等待按键
            if (I + 1 < len && TalkStr.substr(I, 2) == WaitAnyKeyCode)
            {
                I += 2;
                WaitDialogueAdvance(game);
                continue;
            }
            // 检查##延时
            if (I + 1 < len && TalkStr.substr(I, 2) == DelayCode)
            {
                I += 2;
                SDL_Delay(500);
                continue;
            }
            // 检查**换行
            if (I + 1 < len && TalkStr.substr(I, 2) == NextLineCode)
            {
                iy++;
                ix = 0;
                I += 2;
                if (iy >= Talk_H)
                {
                    if (I < len)
                    {
                        WaitDialogueAdvance(game);
                    }
                    break;
                }
                continue;
            }
            // 检查颜色更换 ^0-^5
            bool changed = false;
            for (int i2 = 0; i2 <= 5; i2++)
            {
                char code[3] = { '^', (char)('0' + i2), 0 };
                if (I + 1 < len && TalkStr.substr(I, 2) == code)
                {
                    DrawBackGroundCol = ColColor(game, 0x6F);
                    switch (i2)
                    {
                    case 0: DrawForeGroundCol = ColColor(game, 0x63); break;
                    case 1: DrawForeGroundCol = ColColor(game, 0x05); break;
                    case 2: DrawForeGroundCol = ColColor(game, 0x13); break;
                    case 3: DrawForeGroundCol = ColColor(game, 0x93); break;
                    case 4: DrawForeGroundCol = ColColor(game, 0x32); break;
                    case 5: DrawForeGroundCol = ColColor(game, 0x22); break;
                    }
                    I += 2;
                    changed = true;
                    break;
                }
            }
            if (changed)
            {
                continue;
            }
            // 检查^^ 恢复默认颜色
            if (I + 1 < len && TalkStr.substr(I, 2) == "^^")
            {
                DrawBackGroundCol = ColColor(game, BackGroundCol);
                DrawForeGroundCol = ColColor(game, ForeGroundCol);
                I += 2;
                continue;
            }
            // 写字符
            if (I < len)
            {
                int len_utf8 = utf8follow(TalkStr[I]);
                std::string tempstr = TalkStr.substr(I, len_utf8);
                int xtemp = Talk_X + ColSpacing * ix;
                // Pascal: uint16(tempstr[1]) < $1000 始终为真, 所有字符都 +5
                xtemp += 5;
                DrawShadowText(game, tempstr, xtemp, Talk_Y + RowSpacing * iy, DrawForeGroundCol, DrawBackGroundCol);
                I += len_utf8;
            }
            if (!skipSync && SkipTalk == 0)
            {
                SDL_Delay(5);
                UpdateAllScreen(game);
            }
            ix++;
            if (ix >= Talk_W || iy >= Talk_H)
            {
                ix = 0;
                iy++;
                if (iy >= Talk_H)
                {
                    if (I < len)
                    {
                        UpdateAllScreen(game);
                        if (SkipTalk == 0)
                        {
                            WaitDialogueAdvance(game);
                            if (skipSync)
                            {
                                WaitDialogueAdvance(game);
                            }
                            skipSync = false;
                        }
                    }
                    UpdateAllScreen(game);
                    break;
                }
            }
        }
        if (I >= len)
        {
            break;
        }
    }
    UpdateAllScreen(game);
    if (SkipTalk == 0)
    {
        WaitDialogueAdvance(game);
        if (false)
        {
            WaitDialogueAdvance(game);    // skipSync is local, already handled
        }
    }
}

int EnterNumber(GameRuntime& game, int MinValue, int MaxValue, int x, int y, int Default)
{
    if (HasLegacyFrontend(game))
    {
        return game.frontend->number(MinValue, MaxValue, Default);
    }
    CleanKeyValue();
    int Value = Default;
    if (MinValue < -32768)
    {
        MinValue = -32768;
    }
    if (MaxValue > 32767)
    {
        MaxValue = 32767;
    }

    // 13个按钮：0-9=数字, 10=±, 11=←, 12=AC, 13=OK
    std::string str[14];
    SDL_Rect Button[14];
    for (int i = 0; i <= 9; i++)
    {
        str[i] = std::to_string(i);
        Button[i].x = x + (i + 2) % 3 * 35 + 20;
        Button[i].y = y + (3 - (i + 2) / 3) * 30 + 50;
        Button[i].w = 25;
        Button[i].h = 23;
    }
    str[10] = "  ±";
    Button[10].x = x + 20;
    Button[10].y = y + 140;
    Button[10].w = 60;
    Button[10].h = 23;
    str[11] = "←";
    Button[11].x = x + 125;
    Button[11].y = y + 50;
    Button[11].w = 35;
    Button[11].h = 23;
    str[12] = "AC";
    Button[12].x = x + 125;
    Button[12].y = y + 80;
    Button[12].w = 35;
    Button[12].h = 23;
    str[13] = "OK";
    Button[13].x = x + 125;
    Button[13].y = y + 110;
    Button[13].w = 35;
    Button[13].h = 53;
    int highButton = 13;

    // 绘制底板和按钮框
    DrawRectangle(game, screen, x, y, 180, 180, 0, ColColor(game, 255), 50);
    DrawRectangle(game, screen, x + 20, y + 10, 140, 23, 0, ColColor(game, 255), 75);
    for (int i = 0; i <= highButton; i++)
    {
        DrawRectangle(game, screen, Button[i].x, Button[i].y, Button[i].w, Button[i].h, 0, ColColor(game, 255), 50);
    }
    UpdateAllScreen(game);
    RecordFreshScreen(game, x, y, 181, 181);

    // 显示范围提示
    auto strv = std::format("{}~{}", MinValue, MaxValue);
    DrawTextWithRect(game, strv, x, y - 35, DrawLength(strv) * 10 + 7, ColColor(game, 0x21), ColColor(game, 0x27));

    int menu = -1;
    int sure = 0;    // 1=键盘, 2=鼠标
    int pvalue = -1;
    int pmenu = -1;

    while (SDL_PollEvent(&event) || true)
    {
        CheckBasicEvent(game);
        switch (event.type)
        {
        case SDL_EVENT_KEY_UP:
            if (event.key.key >= SDLK_0 && event.key.key <= SDLK_9)
            {
                menu = event.key.key - SDLK_0;
            }
            else if (event.key.key >= SDLK_KP_1 && event.key.key <= SDLK_KP_9)
            {
                menu = event.key.key - SDLK_KP_1 + 1;
            }
            else if (event.key.key == SDLK_KP_0)
            {
                menu = 0;
            }
            else if (event.key.key == SDLK_MINUS || event.key.key == SDLK_KP_MINUS)
            {
                menu = 10;
            }
            else if (event.key.key == SDLK_DELETE || event.key.key == SDLK_BACKSPACE)
            {
                menu = 11;
            }
            else if (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE || event.key.key == SDLK_KP_ENTER)
            {
                menu = highButton;
            }
            sure = 1;
            break;
        case SDL_EVENT_MOUSE_MOTION:
            menu = -1;
            for (int i = 0; i <= highButton; i++)
            {
                if (MouseInRegion(Button[i].x, Button[i].y, Button[i].w, Button[i].h))
                {
                    menu = i;
                    break;
                }
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event.button.button == SDL_BUTTON_LEFT)
            {
                menu = -1;
                for (int i = 0; i <= highButton; i++)
                {
                    if (MouseInRegion(Button[i].x, Button[i].y, Button[i].w, Button[i].h))
                    {
                        menu = i;
                        break;
                    }
                }
                if (menu >= 0 && menu <= highButton)
                {
                    sure = 2;
                }
            }
            break;
        }
        // 刷新界面
        if (Value != pvalue || menu != pmenu)
        {
            LoadFreshScreen(game, x, y, 181, 181);
            auto vbuf = std::format("{:6d}", Value);
            DrawShadowText(game, vbuf, x + 80, y + 10, ColColor(game, 0x64), ColColor(game, 0x66));
            if (menu >= 0 && menu <= highButton)
            {
                DrawRectangle(game, screen, Button[menu].x, Button[menu].y, Button[menu].w, Button[menu].h,
                    ColColor(game, VisualRandom() % 20), ColColor(game, 255), 50);
            }
            for (int i = 0; i <= highButton; i++)
            {
                DrawShadowText(game, str[i], Button[i].x + 8, Button[i].y + Button[i].h / 2 - 11,
                    ColColor(game, 5), ColColor(game, 7));
            }
            UpdateAllScreen(game);
            pvalue = Value;
            pmenu = menu;
        }
        CleanKeyValue();
        // 计算数值变化
        if (sure > 0)
        {
            if (menu >= 0 && menu <= 9)
            {
                if ((double)Value * 10 < 1E5)
                {
                    Value = 10 * Value + menu;
                }
            }
            else if (menu == 10)
            {
                Value = -Value;
            }
            else if (menu == 11)
            {
                Value = Value / 10;
            }
            else if (menu == 12)
            {
                Value = 0;
            }
            else if (menu == highButton)
            {
                break;
            }
            if (sure == 1)
            {
                menu = -1;
            }
        }
        sure = 0;
        SDL_Delay(25);
    }
    int Result = RegionParameter(Value, MinValue, MaxValue);
    if (Result != Value)
    {
        Redraw(game);
        UpdateAllScreen(game);
        auto msg = std::format("依據範圍自動調整為{}！", Result);
        DrawTextWithRect(game, msg, x, y, DrawLength(msg) * 10 + 7, ColColor(game, 0x64), ColColor(game, 0x66));
        WaitAnyKey(game);
    }
    CleanKeyValue();
    return Result;
}

void SetAttribute(int rnum, int selecttype, int modlevel, int minlevel, int maxlevel)
{
    // 留空 - 原始Pascal中也注释了实现
}
