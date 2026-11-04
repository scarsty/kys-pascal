#include "kys_queries.h"
#include "kys_runtime.h"
#include "kys_frontend.h"
// kys_battle.cpp - 战斗系统实现
// 对应 kys_battle.pas

#include "kys_battle.h"
#include "kys_draw.h"
#include "kys_engine.h"
#include "kys_event.h"
#include "kys_main.h"
#include "kys_rules.h"
#include "mods/mod.h"
#include "kys_type.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>
#include <vector>
#include <stdexcept>

// 辅助：将战场格子坐标转为屏幕像素坐标
static int GetPositionOnBField(GameRuntime& game, int gridX, int gridY, int coord)
{
    TPosition pos = GetPositionOnScreen(gridX, gridY, game.state.Bx, game.state.By);
    return (coord == 0) ? pos.x : pos.y;
}





// ---- 战斗主控制----

bool Battle(GameRuntime& game, int battlenum, int getexp)
{
    game.state.BattleResult = 0;
    game.state.CurrentBattle = battlenum;
    game.state.BattleRound = 1;
    bool autoTeam = InitialBField(game);
    if (autoTeam)
    {
        int SelectTeamList = SelectTeamMembers(game);
        for (int i = 0; i < 6; i++)
        {
            int x = game.state.WarSta.TeamX[i], y = game.state.WarSta.TeamY[i];
            if (SelectTeamList & (1 << i))
            {
                InitialBRole(game, game.state.BRoleAmount, game.state.TeamList[i], 0, x, y);
                game.state.BRoleAmount++;
            }
        }
        for (int i = 0; i < 6; i++)
        {
            int x = game.state.WarSta.TeamX[i], y = game.state.WarSta.TeamY[i] + 1;
            if (game.state.WarSta.TeamMate[i] > 0 && instruct_16(game, game.state.WarSta.TeamMate[i], 1, 0) == 0)
            {
                InitialBRole(game, game.state.BRoleAmount, game.state.WarSta.TeamMate[i], 0, x, y);
                game.state.BRoleAmount++;
            }
        }
    }
    instruct_14(game);
    game.state.Where = 2;
    InitialBFieldImage(game);

    int PreMusic = NowMusic;
    StopMP3(game);
    PlayMP3(game, game.state.WarSta.MusicNum, -1);

    for (int i = 0; i < game.state.BRoleAmount; i++)
    {
        game.state.Brole[i].AutoMode = 1;
    }

    // 载入战斗所需的额外贴图
    if (!HasLegacyFrontend(game) && game.state.SEMIREAL == 1)
    {
        BHead.resize(game.state.BRoleAmount);
        for (int i = 0; i < game.state.BRoleAmount; i++)
        {
            int hn = game.state.Rrole[game.state.Brole[i].rnum].HeadNum;
            if (!HeadSurface[hn])
            {
                auto path = std::format("{}head/{}.png", game.content.AppPath, hn);
                HeadSurface[hn] = LoadSurfaceFromFile(path);
            }
            BHead[i] = HeadSurface[hn];
            if (!BHead[i])
            {
                BHead[i] = SDL_CreateSurface(56, 71, SDL_GetPixelFormatForMasks(32, RMask, GMask, BMask, AMask));
                SDL_FillSurfaceRect(BHead[i], nullptr, 1);
                SDL_SetSurfaceColorKey(BHead[i], true, 1);
                DrawHeadPic(game, hn, 0, 0, BHead[i]);
            }
            game.state.Brole[i].BHead = i;
        }
    }

    for (int i = 0; !HasLegacyFrontend(game) && i < game.state.BRoleAmount; i++)
    {
        int hn = game.state.Rrole[game.state.Brole[i].rnum].HeadNum;
        auto sp = std::format("{}fight/fight{:03d}", game.content.AppPath, hn);
        FPicAmount = LoadIdxGrp(game, sp + ".idx", sp + ".grp", FIdx[hn], FPic[hn]);
    }

    if (game.state.BRoleAmount == 0) throw std::runtime_error("Battle has no participants");
    BattleMainControl(game);
    RestoreRoleStatus(game);
    event.key.key = 0;
    event.button.button = 0;

    if (game.state.BattleResult == 1 || (game.state.BattleResult == 2 && getexp != 0))
    {
        AddExp(game);
        CheckLevelUp(game);
        CheckBook(game);
    }
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());

    if (game.state.SEMIREAL == 1)
    {
        BHead.clear();
    }

    if (game.state.Rscene[game.state.CurScene].EntranceMusic >= 0)
    {
        StopMP3(game);
        PlayMP3(game, game.state.Rscene[game.state.CurScene].EntranceMusic, -1);
    }
    else
    {
        PlayMP3(game, PreMusic, -1);
    }

    game.state.Where = 1;
    return game.state.BattleResult == 1;
}

bool InitialBField(GameRuntime& game)
{
    FILE* sta = fopen((game.content.AppPath + "resource/war.sta").c_str(), "rb");
    if (!sta) throw std::runtime_error("Cannot open war.sta");
    std::fseek(sta, 0, SEEK_END);
    auto length = std::ftell(sta);
    if (game.state.CurrentBattle < 0 || (game.state.CurrentBattle + 1) * sizeof(TWarData) > length)
    {
        std::fclose(sta);
        throw std::runtime_error("Invalid battle record");
    }
    int offset = game.state.CurrentBattle * (int)sizeof(TWarData);
    fseek(sta, offset, SEEK_SET);
    fread(&game.state.WarSta, sizeof(TWarData), 1, sta);
    fclose(sta);

    int fieldnum = game.state.WarSta.BFieldNum;
    offset = 0;
    if (fieldnum != 0)
    {
        FILE* idx = fopen((game.content.AppPath + "resource/warfld.idx").c_str(), "rb");
        fseek(idx, (fieldnum - 1) * 4, SEEK_SET);
        fread(&offset, 4, 1, idx);
        fclose(idx);
    }
    FILE* grp = fopen((game.content.AppPath + "resource/warfld.grp").c_str(), "rb");
    fseek(grp, offset, SEEK_SET);
    fread(&game.state.BField[0][0][0], 2, 64 * 64 * 2, grp);
    fclose(grp);

    for (int i1 = 0; i1 < 64; i1++)
    {
        for (int i2 = 0; i2 < 64; i2++)
        {
            game.state.BField[2][i1][i2] = -1;
        }
    }
    game.state.BRoleAmount = 0;
    bool result = true;

    for (int i = 0; i < 6; i++)
    {
        int x = game.state.WarSta.TeamX[i], y = game.state.WarSta.TeamY[i];
        if (game.state.WarSta.AutoTeamMate[i] >= 0)
        {
            InitialBRole(game, game.state.BRoleAmount, game.state.WarSta.AutoTeamMate[i], 0, x, y);
            game.state.BRoleAmount++;
        }
    }
    if (game.state.BRoleAmount > 0)
    {
        result = false;
    }

    for (int i = 0; i < 20; i++)
    {
        int x = game.state.WarSta.EnemyX[i], y = game.state.WarSta.EnemyY[i];
        if (game.state.WarSta.Enemy[i] >= 0)
        {
            InitialBRole(game, game.state.BRoleAmount, game.state.WarSta.Enemy[i], 1, x, y);
            game.state.BRoleAmount++;
        }
    }
    return result;
}

void InitialBRole(GameRuntime& game, int i, int rnum, int team, int x, int y)
{
    if (i < 0 || i >= 200)
    {
        return;
    }
    game.state.Brole[i].rnum = rnum;
    game.state.Brole[i].Team = team;
    game.state.Brole[i].Y = y;
    game.state.Brole[i].X = x;
    game.state.Brole[i].Face = (team == 0) ? 2 : 1;
    game.state.Brole[i].Dead = 0;
    game.state.Brole[i].Step = 0;
    game.state.Brole[i].Acted = 0;
    game.state.Brole[i].ExpGot = 0;
    game.state.Brole[i].Auto = 0;
    game.state.Brole[i].RealSpeed = 0;
    game.state.Brole[i].RealProgress = GameRandom(game) % 7000;
}

int SelectTeamMembers(GameRuntime& game)
{
    if (game.frontend)
    {
        std::vector<int> roles(std::begin(game.state.TeamList), std::end(game.state.TeamList));
        std::vector<std::string> names;
        for (int role : roles) names.push_back(role >= 0 ? cp950toutf8(game.state.Rrole[role].Name) : "");
        return game.frontend->roster(roles, names);
    }
    int result = 0, max = 1, menu = 0;
    std::string menuStr[9];
    for (int i = 0; i < 6; i++)
    {
        if (game.state.TeamList[i] >= 0)
        {
            menuStr[i + 1] = cp950toutf8(game.state.Rrole[game.state.TeamList[i]].Name, sizeof(game.state.Rrole[game.state.TeamList[i]].Name));
            max++;
        }
    }
    menuStr[0] = "   全員參戰";
    menuStr[max] = "   開始戰鬥";
    std::string str = "選擇參戰人物";
    DrawTextWithRect(game, str, CENTER_X - 63, 100, 126, ColColor(game, 0x21), ColColor(game, 0x23));
    UpdateAllScreen(game);
    RecordFreshScreen(game, 0, 0, CENTER_X * 2, CENTER_Y * 2);

    auto ShowMultiMenu = [&]()
    {
        int x = CENTER_X - 105, y = 150;
        LoadFreshScreen(game, x + 30, y, 151, max * 22 + 29);
        std::string str1 = "參戰";
        DrawRectangle(game, screen, x + 30, y, 150, max * 22 + 28, 0, ColColor(game, 255), 50);
        for (int i = 0; i <= max; i++)
        {
            uint32_t c1 = (i == menu) ? ColColor(game, 0x64) : ColColor(game, 0x05);
            uint32_t c2 = (i == menu) ? ColColor(game, 0x66) : ColColor(game, 0x07);
            DrawShadowText(game, menuStr[i], x + 33, y + 3 + 22 * i, c1, c2);
            if (i > 0 && i < max && (result & (1 << (i - 1))))
            {
                uint32_t cs1 = (i == menu) ? ColColor(game, 0x64) : ColColor(game, 0x21);
                uint32_t cs2 = (i == menu) ? ColColor(game, 0x66) : ColColor(game, 0x23);
                DrawShadowText(game, str1, x + 133, y + 3 + 22 * i, cs1, cs2);
            }
        }
        UpdateScreen(game, screen, x + 30, y, 151, max * 22 + 29);
    };

    ShowMultiMenu();
    while (SDL_WaitEvent(&event))
    {
        CheckBasicEvent(game);
        if (event.type == SDL_EVENT_KEY_UP)
        {
            if ((event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE) && menu != max)
            {
                if (menu > 0)
                {
                    result ^= (1 << (menu - 1));
                }
                else if (result < (int)(pow(2, max - 1) - 1))
                {
                    result = (int)(pow(2, max - 1) - 1);
                }
                else
                {
                    result = 0;
                }
                ShowMultiMenu();
            }
            if ((event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE) && menu == max)
            {
                if (result != 0)
                {
                    break;
                }
            }
            if (event.key.key == SDLK_UP)
            {
                menu--;
                if (menu < 0)
                {
                    menu = max;
                }
                ShowMultiMenu();
            }
            if (event.key.key == SDLK_DOWN)
            {
                menu++;
                if (menu > max)
                {
                    menu = 0;
                }
                ShowMultiMenu();
            }
        }
        if (event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            float mx = event.button.x / (RESOLUTIONX / (float)ScreenWidth());
            float my = event.button.y / (RESOLUTIONY / (float)ScreenHeight());
            if (mx >= CENTER_X - 75 && mx < CENTER_X + 75 && my >= 150 && my < max * 22 + 178)
            {
                if (event.button.button == SDL_BUTTON_LEFT && menu != max)
                {
                    if (menu > 0)
                    {
                        result ^= (1 << (menu - 1));
                    }
                    else if (result < (int)(pow(2, max - 1) - 1))
                    {
                        result = (int)(pow(2, max - 1) - 1);
                    }
                    else
                    {
                        result = 0;
                    }
                    ShowMultiMenu();
                }
                if (event.button.button == SDL_BUTTON_LEFT && menu == max && result != 0)
                {
                    break;
                }
            }
        }
        if (event.type == SDL_EVENT_MOUSE_MOTION)
        {
            float mx = event.motion.x / (RESOLUTIONX / (float)ScreenWidth());
            float my = event.motion.y / (RESOLUTIONY / (float)ScreenHeight());
            if (mx >= CENTER_X - 75 && mx < CENTER_X + 75 && my >= 150 && my < max * 22 + 178)
            {
                int menup = menu;
                menu = (int)((my - 152) / 22);
                if (menup != menu)
                {
                    ShowMultiMenu();
                }
            }
        }
    }
    return result;
}

void BattleMainControl(GameRuntime& game)
{
    uint32_t delaytime = 5;
    game.state.Bx = game.state.Brole[0].X;
    game.state.By = game.state.Brole[0].Y;
    int i = 0;
    while (game.state.BattleResult == 0)
    {
        CalMoveAbility(game);
        if (game.state.SEMIREAL == 0)
        {
            ReArrangeBRole(game);
        }
        ClearDeadRolePic(game);
        for (int j = 0; j < game.state.BRoleAmount; j++)
        {
            game.state.Brole[j].Acted = 0;
            game.state.Brole[j].ShowNumber = 0;
        }
        memset(&game.state.BField[4][0][0], 0, sizeof(game.state.BField[4]));

        if (game.state.SEMIREAL == 1)
        {
            DrawBField(game, 0);
            RecordFreshScreen(game, 0, 0, ScreenWidth(), ScreenHeight());
            DrawProgress(game);
            int act = 0;
            while (SDL_PollEvent(&event) || true)
            {
                for (i = 0; i < game.state.BRoleAmount; i++)
                {
                    game.state.Brole[i].RealProgress += game.state.Brole[i].RealSpeed;
                    if (game.state.Brole[i].RealProgress >= 10000)
                    {
                        game.state.Brole[i].RealProgress -= 10000;
                        act = 1;
                        break;
                    }
                }
                if (act)
                {
                    break;
                }
                LoadFreshScreen(game, 0, 0, ScreenWidth(), ScreenHeight());
                DrawProgress(game);
                UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                if (!HasLegacyFrontend(game)) SDL_Delay(delaytime);
                CheckBasicEvent(game);
            }
        }
        if (game.state.SEMIREAL == 0)
        {
            i = 0;
        }

        TBattleRole tempBrole = { };
        while (i < game.state.BRoleAmount && game.state.BattleResult == 0)
        {
            while (SDL_PollEvent(&event) || true)
            {
                CheckBasicEvent(game);
                if (BattleAutoEscapePressed || event.key.key == SDLK_ESCAPE || event.button.button == SDL_BUTTON_RIGHT)
                {
                    BattleAutoEscapePressed = false;
                    game.state.Brole[i].Auto = 0;
                    event.button.button = 0;
                    event.key.key = 0;
                }
                break;
            }
            game.state.x50[28005] = i;
            if (game.state.Brole[i].Dead == 0)
            {
                game.state.Bx = game.state.Brole[i].X;
                game.state.By = game.state.Brole[i].Y;
                Redraw(game);
                if (game.state.Brole[i].Team == 0 && game.state.Brole[i].Auto == 0)
                {
                    if (game.state.Brole[i].Acted == 0)
                    {
                        tempBrole = game.state.Brole[i];
                    }
                    auto command = game.frontend ? game.frontend->battleCommand(game, i) : SelectGuiBattleCommand(game, i);
                    ActionResult result;
                    if (command.action == BattleAction::Cancel)
                    {
                        if (tempBrole.rnum == game.state.Brole[i].rnum)
                        {
                            game.state.BField[2][game.state.Brole[i].X][game.state.Brole[i].Y] = -1;
                            game.state.Brole[i] = tempBrole;
                            game.state.BField[2][game.state.Brole[i].X][game.state.Brole[i].Y] = i;
                        }
                        result.status = ActionStatus::Canceled;
                    }
                    else
                    {
                        result = ExecuteBattleCommand(game, i, command);
                    }
                    if (game.frontend) game.frontend->commandResult(result);
                }
                else
                {
                    AutoBattle(game, i);
                    game.state.Brole[i].Acted = 1;
                }
            }
            else
            {
                game.state.Brole[i].Acted = 1;
            }

            ClearDeadRolePic(game);
            Redraw(game);
            game.state.BattleResult = BattleStatus(game);
            if (game.state.Brole[i].Acted == 1)
            {
                i++;
                if (game.state.SEMIREAL == 1)
                {
                    break;
                }
            }
        }
        game.state.BattleRound++;
        CalPoiHurtLife(game);
    }
}

BattleCommand SelectGuiBattleCommand(GameRuntime& game, int actor)
{
    int menu = BattleMenu(game, actor);
    BattleCommand command;
    if (menu < 0) return command;
    command.action = static_cast<BattleAction>(menu);
    int role = game.state.Brole[actor].rnum;
    if (command.action == BattleAction::Auto)
    {
        if (mods::Active(game).battleSpecialEvent() >= 0)
            command.action = BattleAction::Special;
        else if (!TeamModeMenu(game, actor))
            command.action = BattleAction::None;
        return command;
    }
    if (command.action == BattleAction::Attack)
    {
        int magic = SelectMagic(game, role);
        if (magic < 0) return { BattleAction::None };
        for (int slot = 0; slot < 10; ++slot)
            if (game.state.Rrole[role].Magic[slot] == magic) { command.magicSlot = slot; break; }
    }
    if (command.action == BattleAction::Item)
    {
        game.state.CurItem = -1;
        if (!MenuItem(game)) return { BattleAction::None };
        command.item = game.state.CurItem;
    }
    auto info = EvaluateBattleAction(game, actor, command, false);
    if (!info.available) return { BattleAction::None };
    if (info.needsTarget)
    {
        bool selected;
        if (command.action == BattleAction::Attack && info.area == 1)
            selected = SelectDirector(game, actor, info.range);
        else
        {
            CalCanSelect(game, actor, command.action == BattleAction::Move ? 0 : 1, info.range);
            selected = SelectAim(game, actor, info.range, info.area, info.radius);
        }
        if (!selected) return { BattleAction::None };
        command.x = game.state.Ax;
        command.y = game.state.Ay;
    }
    else if (command.action == BattleAction::Attack && info.area == 2)
    {
        SetAnimationPosition(game, info.area, info.range, info.radius);
        DrawBFieldWithCursor(game, -1);
        UpdateAllScreen(game);
        int key;
        do { key = WaitAnyKey(game); } while (key != SDLK_RETURN && key != SDLK_SPACE && key != SDLK_ESCAPE);
        if (key == SDLK_ESCAPE) return { BattleAction::None };
    }
    if (!EvaluateBattleAction(game, actor, command).available) return { BattleAction::None };
    return command;
}

void CalMoveAbility(GameRuntime& game)
{
    for (int i = 0; i < game.state.BRoleAmount; i++)
    {
        int rnum = game.state.Brole[i].rnum;
        int addspeed = 0;
        if (game.state.Rrole[rnum].Equip[0] >= 0)
        {
            addspeed += game.state.Ritem[game.state.Rrole[rnum].Equip[0]].AddSpeed;
        }
        if (game.state.Rrole[rnum].Equip[1] >= 0)
        {
            addspeed += game.state.Ritem[game.state.Rrole[rnum].Equip[1]].AddSpeed;
        }
        game.state.Brole[i].Step = (game.state.Rrole[rnum].Speed + addspeed) / 15;
        if (game.state.Brole[i].Step > 15)
        {
            game.state.Brole[i].Step = 15;
        }
        if (game.state.SEMIREAL == 1)
        {
            game.state.Brole[i].RealSpeed = (int)((game.state.Rrole[rnum].Speed + addspeed) / (log10((double)game.content.MaxProList[44 - 43]) - 1)) - game.state.Rrole[rnum].Hurt / 10 - game.state.Rrole[rnum].Poison / 30;
            if (game.state.Brole[i].RealSpeed > 200)
            {
                game.state.Brole[i].RealSpeed = 200 + (game.state.Brole[i].RealSpeed - 200) / 3;
            }
            if (game.state.Brole[i].Step > 7)
            {
                game.state.Brole[i].Step = 7;
            }
        }
    }
}

void ReArrangeBRole(GameRuntime& game)
{
    for (int i1 = 0; i1 < game.state.BRoleAmount - 1; i1++)
    {
        for (int i2 = i1 + 1; i2 < game.state.BRoleAmount; i2++)
        {
            if (game.state.Rrole[game.state.Brole[i1].rnum].Speed * 10 + GameRandom(game) % 10 < game.state.Rrole[game.state.Brole[i2].rnum].Speed * 10 + GameRandom(game) % 10)
            {
                std::swap(game.state.Brole[i1], game.state.Brole[i2]);
            }
        }
    }
    for (int i1 = 0; i1 < 64; i1++)
    {
        for (int i2 = 0; i2 < 64; i2++)
        {
            game.state.BField[2][i1][i2] = -1;
        }
    }
    for (int i = 0; i < game.state.BRoleAmount; i++)
    {
        game.state.BField[2][game.state.Brole[i].X][game.state.Brole[i].Y] = (game.state.Brole[i].Dead == 0) ? i : -1;
    }
}

int BattleStatus(GameRuntime& game)
{
    int sum0 = 0, sum1 = 0;
    for (int i = 0; i < game.state.BRoleAmount; i++)
    {
        if (game.state.Brole[i].Team == 0 && game.state.Brole[i].Dead == 0)
        {
            sum0++;
        }
        if (game.state.Brole[i].Team == 1 && game.state.Brole[i].Dead == 0)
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

int BattleMenu(GameRuntime& game, int bnum)
{
    static const char* word[] = { "移動", "攻擊", "用毒", "解毒", "醫療", "物品", "等待", "狀態", "休息", "自動" };
    int MenuStat = 0, max = -1;
    for (int action = 0; action < 10; ++action)
    {
        BattleCommand command;
        command.action = static_cast<BattleAction>(action);
        if (EvaluateBattleAction(game, bnum, command, false).available)
        {
            MenuStat |= 1 << action;
            ++max;
        }
    }

    int menu = 0;
    Redraw(game);
    ShowSimpleStatus(game, game.state.Brole[bnum].rnum, CENTER_X + 100, 50);
    auto buf = std::format("回合{}", game.state.BattleRound);
    std::string s(buf);
    DrawTextWithRect(game, s, 160, 50, DrawLength(s) * 10 + 6, ColColor(game, 0x21), ColColor(game, 0x23));
    RecordFreshScreen(game, 0, 0, ScreenWidth(), ScreenHeight());

    auto ShowBMenu = [&]()
    {
        LoadFreshScreen(game, 100, 50, 48, max * 22 + 29);
        DrawRectangle(game, screen, 100, 50, 47, max * 22 + 28, 0, ColColor(game, 255), 50);
        int p2 = 0;
        for (int i2 = 0; i2 < 10; i2++)
        {
            if (MenuStat & (1 << i2))
            {
                uint32_t c1 = (p2 == menu) ? ColColor(game, 0x66) : ColColor(game, 0x23);
                uint32_t c2 = (p2 == menu) ? ColColor(game, 0x64) : ColColor(game, 0x21);
                DrawShadowText(game, word[i2], 103, 53 + 22 * p2, c1, c2);
                p2++;
            }
        }
        UpdateScreen(game, screen, 100, 50, 48, max * 22 + 29);
    };

    ShowBMenu();
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    while (SDL_WaitEvent(&event))
    {
        CheckBasicEvent(game);
        if (event.type == SDL_EVENT_KEY_UP)
        {
            if (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)
            {
                break;
            }
            if (event.key.key == SDLK_ESCAPE)
            {
                menu = -1;
                break;
            }
            if (event.key.key == SDLK_UP)
            {
                menu--;
                if (menu < 0)
                {
                    menu = max;
                }
                ShowBMenu();
            }
            if (event.key.key == SDLK_DOWN)
            {
                menu++;
                if (menu > max)
                {
                    menu = 0;
                }
                ShowBMenu();
            }
        }
        if (event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            float mx = event.button.x / (RESOLUTIONX / (float)ScreenWidth());
            float my = event.button.y / (RESOLUTIONY / (float)ScreenHeight());
            if (event.button.button == SDL_BUTTON_LEFT && mx >= 100 && mx < 147 && my >= 50 && my < max * 22 + 78)
            {
                break;
            }
            if (event.button.button == SDL_BUTTON_RIGHT)
            {
                menu = -1;
                break;
            }
        }
        if (event.type == SDL_EVENT_MOUSE_MOTION)
        {
            float mx = event.button.x / (RESOLUTIONX / (float)ScreenWidth());
            float my = event.button.y / (RESOLUTIONY / (float)ScreenHeight());
            if (mx >= 100 && mx < 147 && my >= 50 && my < max * 22 + 78)
            {
                int menup = menu;
                menu = (int)((my - 52) / 22);
                if (menu > max)
                {
                    menu = max;
                }
                if (menu < 0)
                {
                    menu = 0;
                }
                if (menup != menu)
                {
                    ShowBMenu();
                }
            }
        }
    }
    if (menu == -1)
    {
        return -1;
    }
    int p = 0;
    int idx = 0;
    for (int i = 0; i < 10; i++)
    {
        if (MenuStat & (1 << i))
        {
            p++;
            if (p > menu)
            {
                idx = i;
                break;
            }
        }
    }
    return idx;
}

bool MoveAnimation(GameRuntime& game, int bnum)
{
    bool result = abs(game.state.Ax - game.state.Bx) + abs(game.state.Ay - game.state.By) > 0;
    if (game.state.BField[3][game.state.Ax][game.state.Ay] > 0)
    {
        int Xinc[] = { 0, 1, -1, 0, 0 }, Yinc[] = { 0, 0, 0, 1, -1 };
        int16_t linebx[4097], lineby[4097];
        linebx[0] = game.state.Bx;
        lineby[0] = game.state.By;
        linebx[game.state.BField[3][game.state.Ax][game.state.Ay]] = game.state.Ax;
        lineby[game.state.BField[3][game.state.Ax][game.state.Ay]] = game.state.Ay;
        int a = game.state.BField[3][game.state.Ax][game.state.Ay] - 1;
        while (a >= 0)
        {
            bool seekError = true;
            for (int i = 1; i <= 4; i++)
            {
                int tx = linebx[a + 1] + Xinc[i], ty = lineby[a + 1] + Yinc[i];
                if (tx >= 0 && tx < 64 && ty >= 0 && ty < 64 && game.state.BField[3][tx][ty] == game.state.BField[3][linebx[a + 1]][lineby[a + 1]] - 1)
                {
                    linebx[a] = tx;
                    lineby[a] = ty;
                    seekError = false;
                    // Equal-distance paths may enter an enemy's adjacency.
                    // Prefer a predecessor that can be traversed without
                    // stopping, as in Pascal MoveAmination.
                    if (game.state.BField[7][tx][ty] == 0 || (game.state.BField[7][tx][ty] == 1 && tx == game.state.Ax && ty == game.state.Ay))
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
        int j = 1;
        while (SDL_PollEvent(&event) || true)
        {
            CheckBasicEvent(game);
            if (game.state.Brole[bnum].Step == 0 || (game.state.Bx == game.state.Ax && game.state.By == game.state.Ay))
            {
                break;
            }
            if (linebx[j] > game.state.Bx && lineby[j] == game.state.By)
            {
                game.state.Brole[bnum].Face = 3;
            }
            else if (linebx[j] < game.state.Bx && lineby[j] == game.state.By)
            {
                game.state.Brole[bnum].Face = 0;
            }
            else if (linebx[j] == game.state.Bx && lineby[j] < game.state.By)
            {
                game.state.Brole[bnum].Face = 2;
            }
            else
            {
                game.state.Brole[bnum].Face = 1;
            }
            if (game.state.BField[2][game.state.Bx][game.state.By] == bnum)
            {
                game.state.BField[2][game.state.Bx][game.state.By] = -1;
            }
            game.state.Bx = linebx[j];
            game.state.By = lineby[j];
            if (game.state.BField[2][game.state.Bx][game.state.By] == -1)
            {
                game.state.BField[2][game.state.Bx][game.state.By] = bnum;
            }
            j++;
            game.state.Brole[bnum].Step--;
            Redraw(game);
            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            if (!HasLegacyFrontend(game))
            {
                SDL_Delay(BATTLE_SPEED);
            }
        }
        game.state.Brole[bnum].X = game.state.Bx;
        game.state.Brole[bnum].Y = game.state.By;
        game.state.BField[2][game.state.Bx][game.state.By] = bnum;
        game.state.Brole[bnum].Acted = 2;
    }
    return result;
}

bool SelectAim(GameRuntime& game, int bnum, int step, int AreaType, int AreaRange)
{
    if (HasLegacyFrontend(game))
    {
        if (!game.frontend->aim(bnum, step, AreaType, AreaRange, game.state.Ax, game.state.Ay)) return false;
        SetAnimationPosition(game, AreaType, step, AreaRange);
        return true;
    }
    game.state.Ax = game.state.Bx;
    game.state.Ay = game.state.By;
    BattleSelecting = true;
    Redraw(game);
    SetAnimationPosition(game, AreaType, step, AreaRange);
    DrawBFieldWithCursor(game, step);
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    while (SDL_WaitEvent(&event))
    {
        CheckBasicEvent(game);
        if (event.type == SDL_EVENT_KEY_UP)
        {
            if (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)
            {
                if (ValidAimTarget(game, game.state.Ax, game.state.Ay, step))
                {
                    game.state.x50[28927] = 1;
                    BattleSelecting = false;
                    return true;
                }
            }
            if (event.key.key == SDLK_ESCAPE)
            {
                game.state.x50[28927] = 0;
                BattleSelecting = false;
                return false;
            }
        }
        if (event.type == SDL_EVENT_KEY_DOWN)
        {
            int px = game.state.Ax, py = game.state.Ay;
            if (event.key.key == SDLK_LEFT)
            {
                game.state.Ay--;
            }
            else if (event.key.key == SDLK_RIGHT)
            {
                game.state.Ay++;
            }
            else if (event.key.key == SDLK_DOWN)
            {
                game.state.Ax++;
            }
            else if (event.key.key == SDLK_UP)
            {
                game.state.Ax--;
            }
            if (!ValidAimTarget(game, game.state.Ax, game.state.Ay, step))
            {
                game.state.Ax = px;
                game.state.Ay = py;
            }
            event.key.key = SDLK_UNKNOWN;
        }
        if (event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            if (event.button.button == SDL_BUTTON_RIGHT)
            {
                event.button.button = 0;
                BattleSelecting = false;
                return false;
            }
            if (TouchWalk && event.button.button == SDL_BUTTON_LEFT)
            {
                BattleSelecting = false;
                return true;
            }
        }
        if (event.type == SDL_EVENT_MOUSE_MOTION)
        {
            if (TouchWalk)
            {
                int axp = (int)(-(event.button.x / (RESOLUTIONX / (float)ScreenWidth())) + CENTER_X + 2 * (event.button.y / (RESOLUTIONY / (float)ScreenHeight())) - 2 * CENTER_Y + 18) / 36 + game.state.Bx;
                int ayp = (int)((event.button.x / (RESOLUTIONX / (float)ScreenWidth())) - CENTER_X + 2 * (event.button.y / (RESOLUTIONY / (float)ScreenHeight())) - 2 * CENTER_Y + 18) / 36 + game.state.By;
                if (ValidAimTarget(game, axp, ayp, step))
                {
                    game.state.Ax = axp;
                    game.state.Ay = ayp;
                }
            }
        }
        SetAnimationPosition(game, AreaType, step, AreaRange);
        DrawBFieldWithCursor(game, step);
        if (game.state.Ax >= 0 && game.state.Ax <= 63 && game.state.Ay >= 0 && game.state.Ay <= 63 && game.state.BField[2][game.state.Ax][game.state.Ay] >= 0 && game.state.BField[2][game.state.Ax][game.state.Ay] < game.state.BRoleAmount)
        {
            ShowSimpleStatus(game, game.state.Brole[game.state.BField[2][game.state.Ax][game.state.Ay]].rnum, CENTER_X + 100, 50);
        }
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    }
    BattleSelecting = false;
    return false;
}

bool SelectDirector(GameRuntime& game, int bnum, int step)
{
    if (game.frontend)
    {
        CalCanSelect(game, bnum, 1, 1);
        return SelectAim(game, bnum, step, 1, 0);
    }
    game.state.Ax = game.state.Bx;
    game.state.Ay = game.state.By;
    BattleSelecting = true;
    switch (game.state.Brole[bnum].Face)
    {
    case 0: game.state.Ax = game.state.Ax - 1; break;
    case 1: game.state.Ay = game.state.Ay + 1; break;
    case 2: game.state.Ay = game.state.Ay - 1; break;
    case 3: game.state.Ax = game.state.Ax + 1; break;
    }

    SetAnimationPosition(game, 1, step);
    DrawBFieldWithCursor(game, -1);

    std::string str = "選擇攻擊方向";
    DrawTextWithRect(game, str, 280, 200, 125, ColColor(game, 0x23), ColColor(game, 0x21));
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    bool result = false;
    while (SDL_WaitEvent(&event))
    {
        CheckBasicEvent(game);
        if (event.type == SDL_EVENT_KEY_UP)
        {
            if (event.key.key == SDLK_ESCAPE)
            {
                result = false;
                break;
            }
            if (event.key.key == SDLK_LEFT)
            {
                game.state.Ay = game.state.By - 1;
                game.state.Ax = game.state.Bx;
            }
            if (event.key.key == SDLK_RIGHT)
            {
                game.state.Ay = game.state.By + 1;
                game.state.Ax = game.state.Bx;
            }
            if (event.key.key == SDLK_DOWN)
            {
                game.state.Ax = game.state.Bx + 1;
                game.state.Ay = game.state.By;
            }
            if (event.key.key == SDLK_UP)
            {
                game.state.Ax = game.state.Bx - 1;
                game.state.Ay = game.state.By;
            }
            if (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)
            {
                if (game.state.Ax != game.state.Bx || game.state.Ay != game.state.By)
                {
                    result = true;
                    break;
                }
            }
        }
        if (event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            if (event.button.button == SDL_BUTTON_RIGHT)
            {
                result = false;
                break;
            }
            if (TouchWalk && event.button.button == SDL_BUTTON_LEFT)
            {
                if (game.state.Ax != game.state.Bx || game.state.Ay != game.state.By)
                {
                    result = true;
                    break;
                }
            }
        }
        if (event.type == SDL_EVENT_MOUSE_MOTION)
        {
            if (TouchWalk)
            {
                game.state.Ax = game.state.Bx;
                game.state.Ay = game.state.By;
                float mx = event.button.x / ((float)RESOLUTIONX / ScreenWidth());
                float my = event.button.y / ((float)RESOLUTIONY / ScreenHeight());
                if (mx < CENTER_X && my < CENTER_Y)
                {
                    game.state.Ay = game.state.By - 1;
                }
                if (mx < CENTER_X && my >= CENTER_Y)
                {
                    game.state.Ax = game.state.Bx + 1;
                }
                if (mx >= CENTER_X && my < CENTER_Y)
                {
                    game.state.Ax = game.state.Bx - 1;
                }
                if (mx >= CENTER_X && my >= CENTER_Y)
                {
                    game.state.Ay = game.state.By + 1;
                }
            }
        }
        SetAnimationPosition(game, 1, step);
        DrawBFieldWithCursor(game, -1);
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    }
    BattleSelecting = false;
    return result;
}

void CalCanSelect(GameRuntime& game, int bnum, int mode, int step)
{
    auto selection = BuildBattleSelection(game.state, bnum, mode, step);
    std::memcpy(game.state.BField[3], selection.distance, sizeof(selection.distance));
    if (mode == 0)
    {
        std::memcpy(game.state.BField[6], selection.initialRange, sizeof(selection.initialRange));
        std::memcpy(game.state.BField[7], selection.adjacent, sizeof(selection.adjacent));
    }
}

void AttackAction(GameRuntime& game, int bnum, int i, int mnum, int level)
{
    int rnum = game.state.Brole[bnum].rnum;
    if (i < 0 || i >= 10 || game.state.Brole[bnum].Acted != 1)
    {
        return;
    }
    const auto& rules = BattleRules(game);
    for (int strike = 0; strike < rules.strikeCount(game.state.Rrole[rnum]); ++strike)
    {
        int tier = rules.beginStrike(game, game.state.Rrole[rnum], i, level);
        if (game.state.Rmagic[mnum].Unknown[4] > 0)
        {
            CallEvent(game, game.state.Rmagic[mnum].Unknown[4]);
        }
        else
        {
            AttackAction(game, bnum, mnum, tier);
        }
        rules.finishStrike(game, game.state.Rrole[rnum], i);
    }
    rules.finishAttack(game.state.Rrole[rnum]);
}

void AttackAction(GameRuntime& game, int bnum, int mnum, int level)
{
    ShowMagicName(game, mnum);
    PlayActionAnimation(game, bnum, game.state.Rmagic[mnum].MagicType, mnum);
    PlayMagicAnimation(game, bnum, game.state.Rmagic[mnum].AmiNum);
    CalHurtRole(game, bnum, mnum, level);
    ShowHurtValue(game, game.state.Rmagic[mnum].HurtType);
}

void AttackActionAll(GameRuntime& game, int bnum, int mnum, int level)
{
    PlayMagicAnimation(game, bnum, game.state.Rmagic[mnum].AmiNum);
    for (int i = 0; i < game.state.BRoleAmount; i++)
    {
        if (game.state.Brole[i].Dead == 0 && game.state.BField[4][game.state.Brole[i].X][game.state.Brole[i].Y] > 0)
        {
            AttackAction(game, bnum, i, mnum, level);
        }
    }
}

void ShowMagicName(GameRuntime& game, int mnum, int mode)
{
    if (HasLegacyFrontend(game))
    {
        return;
    }
    Redraw(game);
    std::string str;
    if (mode == 1)
    {
        str = cp950toutf8(game.state.Ritem[mnum].Name, sizeof(game.state.Ritem[mnum].Name));
    }
    else
    {
        str = cp950toutf8(game.state.Rmagic[mnum].Name, sizeof(game.state.Rmagic[mnum].Name));
    }
    int l = DrawLength(str);
    DrawTextWithRectNoUpdate(game, str, CENTER_X - l * 5, CENTER_Y - 150, l * 10 + 7, ColColor(game, 0x14), ColColor(game, 0x16));
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    SDL_Delay(500);
}

int SelectMagic(GameRuntime& game, int rnum)
{
    // Pascal: custom menu at (100, 50), width 167, shows magic name + level number
    int menuStatus = 0;
    int maxMenu = 0;
    std::string menuString[10], menuEngString[10];

    for (int i : LearnedMagicSlots(game.state, rnum))
    {
        menuStatus |= (1 << i);
        menuString[i] = cp950toutf8(game.state.Rmagic[game.state.Rrole[rnum].Magic[i]].Name, sizeof(game.state.Rmagic[game.state.Rrole[rnum].Magic[i]].Name));
        menuEngString[i] = std::format("{:3d}", game.state.Rrole[rnum].MagLevel[i] / 100 + 1);
        maxMenu++;
    }
    if (maxMenu == 0)
    {
        return -1;
    }
    maxMenu--;

    int menu = 0;

    // ShowMagicMenu lambda
    auto ShowMagicMenu = [&]()
    {
        Redraw(game);
        DrawRectangle(game, screen, 100, 50, 167, maxMenu * 22 + 28, 0, ColColor(game, 255), 30);
        int p2 = 0;
        for (int i2 = 0; i2 < 10; i2++)
        {
            if (menuStatus & (1 << i2))
            {
                if (p2 == menu)
                {
                    DrawShadowText(game, menuString[i2], 103, 53 + 22 * p2, ColColor(game, 0x66), ColColor(game, 0x64));
                    DrawEngShadowText(game, menuEngString[i2], 223, 53 + 22 * p2, ColColor(game, 0x66), ColColor(game, 0x64));
                }
                else
                {
                    DrawShadowText(game, menuString[i2], 103, 53 + 22 * p2, ColColor(game, 0x23), ColColor(game, 0x21));
                    DrawEngShadowText(game, menuEngString[i2], 223, 53 + 22 * p2, ColColor(game, 0x23), ColColor(game, 0x21));
                }
                p2++;
            }
        }
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    };

    Redraw(game);
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    ShowMagicMenu();

    int result = 0;
    while (SDL_WaitEvent(&event))
    {
        CheckBasicEvent(game);
        if (event.type == SDL_EVENT_KEY_UP)
        {
            if (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)
            {
                break;
            }
            if (event.key.key == SDLK_ESCAPE)
            {
                result = -1;
                break;
            }
            if (event.key.key == SDLK_UP)
            {
                menu--;
                if (menu < 0)
                {
                    menu = maxMenu;
                }
                ShowMagicMenu();
            }
            if (event.key.key == SDLK_DOWN)
            {
                menu++;
                if (menu > maxMenu)
                {
                    menu = 0;
                }
                ShowMagicMenu();
            }
        }
        else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            if (event.button.button == SDL_BUTTON_LEFT)
            {
                break;
            }
            if (event.button.button == SDL_BUTTON_RIGHT)
            {
                result = -1;
                break;
            }
        }
        else if (event.type == SDL_EVENT_MOUSE_MOTION)
        {
            int xm, ym;
            if (MouseInRegion(100, 50, 167, maxMenu * 22 + 28, xm, ym))
            {
                int menup = menu;
                menu = (ym - 52) / 22;
                if (menu > maxMenu)
                {
                    menu = maxMenu;
                }
                if (menu < 0)
                {
                    menu = 0;
                }
                if (menup != menu)
                {
                    ShowMagicMenu();
                }
            }
        }
    }

    if (result >= 0)
    {
        // Convert menu position back to magic index -> magic number
        int p = 0;
        int i = 0;
        for (i = 0; i < 10; i++)
        {
            if (menuStatus & (1 << i))
            {
                if (p == menu)
                {
                    break;
                }
                p++;
            }
        }
        return game.state.Rrole[rnum].Magic[i];
    }
    Redraw(game);
    return -1;
}

void SetAnimationPosition(GameRuntime& game, int mode, int step, int range)
{
    SetAnimationPosition2(game, game.state.Bx, game.state.By, game.state.Ax, game.state.Ay, mode, step, range);
}

void SetAnimationPosition2(GameRuntime& game, int bx1, int by1, int ax1, int ay1, int mode, int step, int range)
{
    memset(&game.state.BField[4][0][0], 0, sizeof(game.state.BField[4]));
    switch (mode)
    {
    case 0:    // 单点
        game.state.BField[4][ax1][ay1] = 1;
        break;
    case 3:    // 范围 (以Ax,Ay为中心, range为半径)
        for (int i1 = std::max(ax1 - range, 0); i1 <= std::min(ax1 + range, 63); i1++)
        {
            for (int i2 = std::max(ay1 - range, 0); i2 <= std::min(ay1 + range, 63); i2++)
            {
                game.state.BField[4][i1][i2] = (abs(i1 - bx1) + abs(i2 - by1)) * 1 + VisualRandom() % 24 + 1;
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
            game.state.BField[4][bx1 + i1 * i][by1 + i2 * i] = i * 2;
            i++;
        }
    }
    break;
    case 2:    // 十字 (以Bx,By为中心)
        for (int i1 = std::max(bx1 - step, 0); i1 <= std::min(bx1 + step, 63); i1++)
        {
            game.state.BField[4][i1][by1] = abs(i1 - bx1) * 2;
        }
        for (int i2 = std::max(by1 - step, 0); i2 <= std::min(by1 + step, 63); i2++)
        {
            game.state.BField[4][bx1][i2] = abs(i2 - by1) * 2;
        }
        break;
    }
    switch (mode)
    {
    case 0: game.maxdelaypicnum = 1; break;
    case 3: game.maxdelaypicnum = 24; break;
    case 1: game.maxdelaypicnum = step * 4; break;
    case 2: game.maxdelaypicnum = step * 4; break;
    }
}

void PlayMagicAnimation(GameRuntime& game, int bnum, int enumv, int ForTeam, int mode)
{
    game.state.Brole[bnum].Pic = 0;
    if (HasLegacyFrontend(game))
    {
        return;
    }
    if (enumv < 0 || enumv > 199)
    {
        return;
    }

    uint32_t color1, color2;
    std::string str;
    SelectModeColor(game, mode, color1, color2, str, 1);

    int min_ = 1000, max_ = 0;
    for (int i1 = 0; i1 <= 63; i1++)
    {
        for (int i2 = 0; i2 <= 63; i2++)
        {
            if (game.state.BField[4][i1][i2] > 0)
            {
                if (game.state.BField[4][i1][i2] > max_)
                {
                    max_ = game.state.BField[4][i1][i2];
                }
                if (game.state.BField[4][i1][i2] < min_)
                {
                    min_ = game.state.BField[4][i1][i2];
                }
            }
        }
    }

    int beginPic = 0;
    // 播放音效
    TPosition posA = GetPositionOnScreen(game.state.Ax, game.state.Ay, CENTER_X, CENTER_Y);
    TPosition posB = GetPositionOnScreen(game.state.Bx, game.state.By, CENTER_X, CENTER_Y);
    int sx = posA.x - posB.x;
    int sy = posB.y - posA.y;
    int sz = -((game.state.Ax + game.state.Ay) - (game.state.Bx + game.state.By)) * 9;
    PlaySound(game, enumv, 0, sx, sy, sz);

    for (int i = 0; i < enumv; i++)
    {
        beginPic += game.content.EffectList[i];
    }
    int endPic = beginPic + game.content.EffectList[enumv] - 1;

    int p = beginPic;
    while (SDL_PollEvent(&event) || true)
    {
        CheckBasicEvent(game);
        DrawBFieldWithEft(game, p, beginPic, endPic, min_, bnum, ForTeam, 1, 0xFFFFFFFF);
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
        SDL_Delay(BATTLE_SPEED);
        p++;
        if (p > endPic + max_ - min_)
        {
            break;
        }
    }
    game.state.Brole[bnum].Pic = 0;
}

void CalHurtRole(GameRuntime& game, int bnum, int mnum, int level)
{
    BattleRules(game).resolveMagic(game, bnum, mnum, level);
}

int CalHurtValue(GameRuntime& game, int bnum1, int bnum2, int mnum, int level)
{
    return BattleRules(game).hpDamage(game, bnum1, bnum2, mnum, level);
}

int CalHurtValue2(GameRuntime& game, int bnum1, int bnum2, int mnum, int level)
{
    int result = CalHurtValue(game, bnum1, bnum2, mnum, level);
    if (result >= game.state.Rrole[game.state.Brole[bnum2].rnum].CurrentHP)
    {
        result = result * 3 / 2;
    }
    if (game.state.Rmagic[mnum].HurtType == 1)
    {
        result = game.state.Rmagic[mnum].HurtMP[level - 1] * 3 / 2;
    }
    return result;
}

void SelectModeColor(GameRuntime& game, int mode, uint32_t& color1, uint32_t& color2, std::string& str, int trans)
{
    switch (mode)
    {
    case 0:
        color1 = ColColor(game, 0x10);
        color2 = ColColor(game, 0x14);
        str = "-%d";
        break;
    case 1:
        color1 = ColColor(game, 0x50);
        color2 = ColColor(game, 0x53);
        str = "-%d";
        break;
    case 2:
        color1 = ColColor(game, 0x30);
        color2 = ColColor(game, 0x32);
        str = "+%d";
        break;
    case 3:
        color1 = ColColor(game, 0x07);
        color2 = ColColor(game, 0x05);
        str = "+%d";
        break;
    case 4:
        color1 = ColColor(game, 0x91);
        color2 = ColColor(game, 0x93);
        str = "-%d";
        break;
    default:
        color1 = ColColor(game, 0x10);
        color2 = ColColor(game, 0x14);
        str = "-%d";
        break;
    }
}

void ShowHurtValue(GameRuntime& game, int mode)
{
    uint32_t color1, color2;
    std::string str;
    if (!HasLegacyFrontend(game)) SelectModeColor(game, mode, color1, color2, str);
    std::vector<std::string> word(game.state.BRoleAmount);
    for (int i = 0; i < game.state.BRoleAmount; i++)
    {
        if (!HasLegacyFrontend(game) && game.state.Brole[i].ShowNumber > 0)
        {
            char buf[32];
            snprintf(buf, sizeof(buf), str.c_str(), game.state.Brole[i].ShowNumber);
            word[i] = buf;
        }
        game.state.Brole[i].ShowNumber = -1;
    }
    if (HasLegacyFrontend(game)) return;
    int i1 = 0;
    while (SDL_PollEvent(&event) || true)
    {
        CheckBasicEvent(game);
        Redraw(game);
        for (int i = 0; i < game.state.BRoleAmount; i++)
        {
            if (!word[i].empty())
            {
                int x = -(game.state.Brole[i].X - game.state.Bx) * 18 + (game.state.Brole[i].Y - game.state.By) * 18 + CENTER_X - 10;
                int y = (game.state.Brole[i].X - game.state.Bx) * 9 + (game.state.Brole[i].Y - game.state.By) * 9 + CENTER_Y - 40;
                DrawEngShadowText(game, word[i], x, y - i1 * 2, color1, color2);
            }
        }
        SDL_Delay(BATTLE_SPEED);
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
        i1++;
        if (i1 > 10)
        {
            break;
        }
    }
    Redraw(game);
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
}

void CalPoiHurtLife(GameRuntime& game)
{
    for (int i = 0; i < game.state.BRoleAmount; ++i)
    {
        game.state.Brole[i].ShowNumber = -1;
        BattleRules(game).roundEnd(game, i);
    }
}

void ClearDeadRolePic(GameRuntime& game)
{
    // Pascal: 先检查是否有HP<=0的存活角色需要播放撤退效果
    bool needeffect = false;
    for (int i = 0; i < game.state.BRoleAmount; i++)
    {
        if (game.state.Rrole[game.state.Brole[i].rnum].CurrentHP <= 0 && game.state.Brole[i].Dead == 0)
        {
            needeffect = true;
            break;
        }
    }
    // 撤退渐变效果
    if (needeffect && !HasLegacyFrontend(game))
    {
        int fade = 0;
        while ((SDL_PollEvent(&event) || true) && needeffect)
        {
            CheckBasicEvent(game);
            DrawBfieldWithoutRole(game);
            for (int i1 = 0; i1 <= 63; i1++)
            {
                for (int i2 = 0; i2 <= 63; i2++)
                {
                    if (game.state.BField[2][i1][i2] >= 0 && game.state.Brole[game.state.BField[2][i1][i2]].Dead == 0)
                    {
                        int rnum = game.state.Brole[game.state.BField[2][i1][i2]].rnum;
                        if (game.state.Rrole[rnum].CurrentHP <= 0)
                        {
                            DrawRoleOnBfield(game, i1, i2, 0, fade, fade * 256 + 75);
                        }
                        else
                        {
                            DrawRoleOnBfield(game, i1, i2);
                        }
                    }
                }
            }
            DrawProgress(game);
            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            SDL_Delay(BATTLE_SPEED / 2);
            fade += 5;
            if (fade > 100)
            {
                break;
            }
        }
    }
    // 设置Dead并清除位置
    for (int i = 0; i < game.state.BRoleAmount; i++)
    {
        if (game.state.Rrole[game.state.Brole[i].rnum].CurrentHP <= 0)
        {
            game.state.Brole[i].Dead = 1;
            game.state.BField[2][game.state.Brole[i].X][game.state.Brole[i].Y] = -1;
        }
    }
    // 刷新BField[2]
    for (int i = 0; i < game.state.BRoleAmount; i++)
    {
        if (game.state.Brole[i].Dead == 0)
        {
            game.state.BField[2][game.state.Brole[i].X][game.state.Brole[i].Y] = i;
        }
    }
}

void Wait(GameRuntime& game, int bnum)
{
    game.state.Brole[bnum].Acted = 0;
    game.state.Brole[game.state.BRoleAmount] = game.state.Brole[bnum];

    for (int i = bnum; i < game.state.BRoleAmount; i++)
    {
        game.state.Brole[i] = game.state.Brole[i + 1];
    }

    for (int i = 0; i < game.state.BRoleAmount; i++)
    {
        if (game.state.Brole[i].Dead == 0)
        {
            game.state.BField[2][game.state.Brole[i].X][game.state.Brole[i].Y] = i;
        }
        else
        {
            game.state.BField[2][game.state.Brole[i].X][game.state.Brole[i].Y] = -1;
        }
    }
}

void RestoreRoleStatus(GameRuntime& game)
{
    for (int i = 0; i < game.state.BRoleAmount; i++)
    {
        int rnum = game.state.Brole[i].rnum;
        // 我方恢复部分生命、内力；敌方恢复全部
        if (game.state.Brole[i].Team == 0)
        {
            game.state.Rrole[rnum].CurrentHP = game.state.Rrole[rnum].CurrentHP + game.state.Rrole[rnum].MaxHP / 2;
            if (game.state.Rrole[rnum].CurrentHP <= 0)
            {
                game.state.Rrole[rnum].CurrentHP = 1;
            }
            if (game.state.Rrole[rnum].CurrentHP > game.state.Rrole[rnum].MaxHP)
            {
                game.state.Rrole[rnum].CurrentHP = game.state.Rrole[rnum].MaxHP;
            }
            game.state.Rrole[rnum].CurrentMP = game.state.Rrole[rnum].CurrentMP + game.state.Rrole[rnum].MaxMP / 20;
            if (game.state.Rrole[rnum].CurrentMP > game.state.Rrole[rnum].MaxMP)
            {
                game.state.Rrole[rnum].CurrentMP = game.state.Rrole[rnum].MaxMP;
            }
            game.state.Rrole[rnum].PhyPower = game.state.Rrole[rnum].PhyPower + game.content.MAX_PHYSICAL_POWER / 10;
            if (game.state.Rrole[rnum].PhyPower > game.content.MAX_PHYSICAL_POWER)
            {
                game.state.Rrole[rnum].PhyPower = game.content.MAX_PHYSICAL_POWER;
            }
        }
        else
        {
            game.state.Rrole[rnum].Hurt = 0;
            game.state.Rrole[rnum].Poison = 0;
            game.state.Rrole[rnum].CurrentHP = game.state.Rrole[rnum].MaxHP;
            game.state.Rrole[rnum].CurrentMP = game.state.Rrole[rnum].MaxMP;
            game.state.Rrole[rnum].PhyPower = game.content.MAX_PHYSICAL_POWER * 9 / 10;
        }
    }
}

void AddExp(GameRuntime& game)
{
    int pmax = 65535;
    int amount = CalRNum(game, 0);
    for (int i = 0; i < game.state.BRoleAmount; i++)
    {
        int rnum = game.state.Brole[i].rnum;
        int basicvalue = game.state.Brole[i].ExpGot;
        int p = std::min(game.state.Rrole[rnum].Exp + basicvalue, pmax);
        game.state.Rrole[rnum].Exp = p;
        p = std::min(game.state.Rrole[rnum].ExpForBook + basicvalue / 5 * 4, pmax);
        game.state.Rrole[rnum].ExpForBook = p;
        p = std::min(game.state.Rrole[rnum].ExpForMakeItem + basicvalue / 5 * 3, pmax);
        game.state.Rrole[rnum].ExpForMakeItem = p;

        if (amount > 0)
        {
            basicvalue = game.state.WarSta.ExpGot / amount;
        }
        else
        {
            basicvalue = 0;
        }
        basicvalue = (int)(basicvalue * game.state.EXP_RATE);
        if (game.state.Brole[i].Team == 0 && game.state.Brole[i].Dead == 0)
        {
            Redraw(game);
            p = std::min(game.state.Rrole[rnum].Exp + basicvalue, pmax);
            game.state.Rrole[rnum].Exp = p;
            p = std::min(game.state.Rrole[rnum].ExpForBook + basicvalue / 5 * 4, pmax);
            game.state.Rrole[rnum].ExpForBook = p;
            p = std::min(game.state.Rrole[rnum].ExpForMakeItem + basicvalue / 5 * 3, pmax);
            game.state.Rrole[rnum].ExpForMakeItem = p;
            ShowSimpleStatus(game, rnum, 100, 50);
            DrawRectangle(game, screen, 100, 235, 145, 25, 0, ColColor(game, 255), 50);
            std::string str = "得經驗";
            DrawShadowText(game, str, 103, 237, ColColor(game, 0x23), ColColor(game, 0x21));
            auto buf2 = std::format("{:5d}", game.state.Brole[i].ExpGot + basicvalue);
            DrawEngShadowText(game, buf2, 188, 237, ColColor(game, 0x66), ColColor(game, 0x64));
            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            WaitAnyKey(game);
        }
    }
}

static void ShowLevelUp(GameRuntime& game, int bnum)
{
    if (game.state.Brole[bnum].Team == 0)
    {
        ShowStatus(game, game.state.Brole[bnum].rnum);
        DrawTextWithRect(game, "昇級", 58, CENTER_Y - 150, 46, ColColor(game, 0x23), ColColor(game, 0x21));
        WaitAnyKey(game);
    }
}

void CheckLevelUp(GameRuntime& game)
{
    Redraw(game);
    RecordFreshScreen(game, 0, 0, ScreenWidth(), ScreenHeight());
    for (int i = 0; i < game.state.BRoleAmount; ++i)
    {
        while (AdvanceRoleLevels(game, game.state.Rrole[game.state.Brole[i].rnum]) > 0)
        {
            ShowLevelUp(game, i);
        }
    }
}

void CheckBook(GameRuntime& game)
{
    for (int i = 0; i < game.state.BRoleAmount; i++)
    {
        int rnum = game.state.Brole[i].rnum;
        int inum = game.state.Rrole[rnum].PracticeBook;
        if (inum < 0)
        {
            continue;
        }
        int mnum = game.state.Ritem[inum].Magic;
        int mlevel = 0;
        if (mnum > 0)
        {
            for (int m = 0; m < 10; m++)
            {
                if (game.state.Rrole[rnum].Magic[m] == mnum)
                {
                    mlevel = game.state.Rrole[rnum].MagLevel[m] / 100 + 1;
                    break;
                }
            }
        }
        int ap = 7 - game.state.Rrole[rnum].Aptitude / 15;
        int times = 0;
        // 如果可以练出武功则计算次数
        if (mnum > 0)
        {
            int p = 0;
            while (mlevel < 10)
            {
                int needexp = mlevel * game.state.Ritem[inum].NeedExp * ap;
                if (mlevel == 0)
                {
                    needexp = game.state.Ritem[inum].NeedExp * ap;
                }
                if (game.state.Rrole[rnum].ExpForBook >= needexp && mlevel < 10)
                {
                    game.state.Rrole[rnum].ExpForBook -= needexp;
                    instruct_33(game, rnum, mnum, 1);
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
                Redraw(game);
                EatOneItem(game, rnum, inum, times);
                WaitAnyKey(game);
            }
        }
        else
        {
            // 无武功的书：直接消耗经验吃
            int needexp_val = std::max(1, game.state.Ritem[inum].NeedExp * ap);
            times = game.state.Rrole[rnum].ExpForBook / needexp_val;
            if (times > 0)
            {
                Redraw(game);
                int actual = EatOneItem(game, rnum, inum, times);
                game.state.Rrole[rnum].ExpForBook -= game.state.Ritem[inum].NeedExp * ap * actual;
                WaitAnyKey(game);
            }
        }
        // 是否能够炼出物品
        if (game.state.Rrole[rnum].ExpForMakeItem >= game.state.Ritem[inum].NeedExpForItem
            && game.state.Ritem[inum].NeedExpForItem > 0
            && game.state.Brole[i].Team == 0)
        {
            Redraw(game);
            int p2 = 0;
            for (int i2 = 0; i2 < 5; i2++)
            {
                if (game.state.Ritem[inum].GetItem[i2] >= 0)
                {
                    p2++;
                }
            }
            p2 = GameRandom(game) % std::max(1, p2);
            int needitem = game.state.Ritem[inum].NeedMaterial;
            if (game.state.Ritem[inum].GetItem[p2] >= 0)
            {
                int needitemamount = game.state.Ritem[inum].NeedMatAmount[p2];
                int itemamount = 0;
                for (int i2 = 0; i2 < game.content.MAX_ITEM_AMOUNT; i2++)
                {
                    if (game.state.RItemList[i2].Number == needitem)
                    {
                        itemamount = game.state.RItemList[i2].Amount;
                        break;
                    }
                }
                if (needitemamount <= itemamount)
                {
                    ShowSimpleStatus(game, rnum, 350, 50);
                    DrawRectangle(game, screen, 115, 63, 145, 25, 0, ColColor(game, 255), 50);
                    std::string str = "製藥成功";
                    DrawShadowText(game, str, 147, 65, ColColor(game, 0x23), ColColor(game, 0x21));
                    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                    instruct_2(game, game.state.Ritem[inum].GetItem[p2], 1 + GameRandom(game) % 5);
                    instruct_32(game, needitem, -needitemamount);
                    game.state.Rrole[rnum].ExpForMakeItem = 0;
                    WaitAnyKey(game);
                }
            }
        }
    }
}

int CalRNum(GameRuntime& game, int team)
{
    int cnt = 0;
    for (int i = 0; i < game.state.BRoleAmount; i++)
    {
        if (game.state.Brole[i].Team == team && game.state.Brole[i].Dead == 0)
        {
            cnt++;
        }
    }
    return cnt;
}

void PlayActionAnimation(GameRuntime& game, int bnum, int mode, int mnum)
{
    int rnum = game.state.Brole[bnum].rnum;

    // 方向至少朝向一个将被打中的敌人
    int Ax1 = game.state.Ax, Ay1 = game.state.Ay;
    for (int i = 0; i < game.state.BRoleAmount; i++)
    {
        if (game.state.Brole[i].Team != game.state.Brole[bnum].Team && game.state.Brole[i].Dead == 0 && game.state.BField[4][game.state.Brole[i].X][game.state.Brole[i].Y] > 0)
        {
            Ax1 = game.state.Brole[i].X;
            Ay1 = game.state.Brole[i].Y;
            break;
        }
    }
    int d1 = Ax1 - game.state.Bx, d2 = Ay1 - game.state.By;
    int dm = abs(d1) - abs(d2);
    if (d1 != 0 || d2 != 0)
    {
        if (dm >= 0)
        {
            if (d1 < 0)
            {
                game.state.Brole[bnum].Face = 0;
            }
            else
            {
                game.state.Brole[bnum].Face = 3;
            }
        }
        else
        {
            if (d2 < 0)
            {
                game.state.Brole[bnum].Face = 2;
            }
            else
            {
                game.state.Brole[bnum].Face = 1;
            }
        }
    }

    Redraw(game);
    if (game.state.Rrole[rnum].AmiFrameNum[mode] > 0)
    {
        int beginPic = 0;
        for (int i = 0; i < 5; i++)
        {
            if (i >= mode)
            {
                break;
            }
            beginPic += game.state.Rrole[rnum].AmiFrameNum[i] * 4;
        }
        beginPic += game.state.Brole[bnum].Face * game.state.Rrole[rnum].AmiFrameNum[mode];
        int endPic = beginPic + game.state.Rrole[rnum].AmiFrameNum[mode] - 1;
        if (beginPic < 0 || beginPic > endPic)
        {
            beginPic = 0;
            endPic = 0;
        }

        game.state.Brole[bnum].Pic = endPic;
        if (HasLegacyFrontend(game)) return;

        int spic = beginPic + game.state.Rrole[rnum].SoundDelay[mode] - 1;

        int p = beginPic;
        while (SDL_PollEvent(&event) || true)
        {
            CheckBasicEvent(game);
            DrawBFieldWithAction(game, bnum, p);
            if (p == spic && mnum >= 0)
            {
                PlaySoundA(game, game.state.Rmagic[mnum].SoundNum, 0);
            }
            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            if (!HasLegacyFrontend(game))
            {
                SDL_Delay(BATTLE_SPEED);
            }
            p++;
            if (p > endPic)
            {
                game.state.Brole[bnum].Pic = endPic;
                break;
            }
        }
    }
}

void UsePoison(GameRuntime& game, int bnum, bool targeted)
{
    int rnum = game.state.Brole[bnum].rnum;
    int poi = game.state.Rrole[rnum].UsePoi;
    int step = poi / 15 + 1;
    if (step > 15)
    {
        step = 15;
    }
    CalCanSelect(game, bnum, 1, step);
    bool select = targeted;
    if (!targeted && game.state.Brole[bnum].Team == 0 && game.state.Brole[bnum].Auto == 0)
    {
        select = SelectAim(game, bnum, step);
    }
    else if (!targeted)
    {
        // AI选择: 选防毒最低且未满毒的敌人
        int minDefPoi = 99;
        for (int i = 0; i < game.state.BRoleAmount; i++)
        {
            if (game.state.Brole[i].Dead == 0 && game.state.Brole[i].Team != game.state.Brole[bnum].Team)
            {
                if (game.state.Rrole[game.state.Brole[i].rnum].DefPoi <= minDefPoi && game.state.Rrole[game.state.Brole[i].rnum].Poison < 99 && game.state.BField[3][game.state.Brole[i].X][game.state.Brole[i].Y] >= 0)
                {
                    minDefPoi = game.state.Rrole[game.state.Brole[i].rnum].DefPoi;
                    select = true;
                    game.state.Ax = game.state.Brole[i].X;
                    game.state.Ay = game.state.Brole[i].Y;
                }
            }
        }
    }
    if (game.state.BField[2][game.state.Ax][game.state.Ay] >= 0 && select)
    {
        game.state.Brole[bnum].Acted = 1;
        BattleRules(game).paySkillCost(game, game.state.Rrole[rnum], BattleSkill::Poison);
        int bnum1 = game.state.BField[2][game.state.Ax][game.state.Ay];
        if (game.state.Brole[bnum1].Team != game.state.Brole[bnum].Team)
        {
            int rnum1 = game.state.Brole[bnum1].rnum;
            int addpoi = BattleRules(game).poison(game, game.state.Rrole[rnum], game.state.Rrole[rnum1]);
            BattleRules(game).awardSkillExperience(game, bnum, bnum1, addpoi);
            game.state.Brole[bnum1].ShowNumber = addpoi;
            SetAnimationPosition(game, 0, 0);
            PlayActionAnimation(game, bnum, 0);
            PlayMagicAnimation(game, bnum, 30, 0, 2);
            ShowHurtValue(game, 2);
        }
    }
}

void Medicine(GameRuntime& game, int bnum, bool targeted)
{
    int rnum = game.state.Brole[bnum].rnum;
    int med = game.state.Rrole[rnum].Medicine;
    int step = med / 15 + 1;
    if (step > 15)
    {
        step = 15;
    }
    CalCanSelect(game, bnum, 1, step);
    bool select = targeted;
    if (!targeted && game.state.Brole[bnum].Team == 0 && game.state.Brole[bnum].Auto == 0)
    {
        select = SelectAim(game, bnum, step);
    }
    else
    {
        if (game.state.BField[3][game.state.Ax][game.state.Ay] >= 0)
        {
            select = true;
        }
    }
    if (game.state.BField[2][game.state.Ax][game.state.Ay] >= 0 && select)
    {
        game.state.Brole[bnum].Acted = 1;
        BattleRules(game).paySkillCost(game, game.state.Rrole[rnum], BattleSkill::Medicine);
        int bnum1 = game.state.BField[2][game.state.Ax][game.state.Ay];
        if (game.state.Brole[bnum1].Team == game.state.Brole[bnum].Team)
        {
            int rnum1 = game.state.Brole[bnum1].rnum;
            int addlife = EffectMedcine(game, rnum, rnum1);
            game.state.Brole[bnum1].ShowNumber = addlife;
            BattleRules(game).awardSkillExperience(game, bnum, bnum1, addlife);
            SetAnimationPosition(game, 0, 0);
            PlayActionAnimation(game, bnum, 0);
            PlayMagicAnimation(game, bnum, 0, 1, 3);
            ShowHurtValue(game, 3);
        }
    }
}

void MedPoison(GameRuntime& game, int bnum, bool targeted)
{
    int rnum = game.state.Brole[bnum].rnum;
    int medpoi = game.state.Rrole[rnum].MedPoi;
    int step = medpoi / 15 + 1;
    if (step > 15)
    {
        step = 15;
    }
    CalCanSelect(game, bnum, 1, step);
    bool select = targeted;
    if (!targeted && game.state.Brole[bnum].Team == 0 && game.state.Brole[bnum].Auto == 0)
    {
        select = SelectAim(game, bnum, step);
    }
    else
    {
        if (game.state.BField[3][game.state.Ax][game.state.Ay] >= 0)
        {
            select = true;
        }
    }
    if (game.state.BField[2][game.state.Ax][game.state.Ay] >= 0 && select)
    {
        game.state.Brole[bnum].Acted = 1;
        BattleRules(game).paySkillCost(game, game.state.Rrole[rnum], BattleSkill::Detox);
        int bnum1 = game.state.BField[2][game.state.Ax][game.state.Ay];
        if (game.state.Brole[bnum1].Team == game.state.Brole[bnum].Team)
        {
            int rnum1 = game.state.Brole[bnum1].rnum;
            int minuspoi = EffectMedPoison(game, rnum, rnum1);
            game.state.Brole[bnum1].ShowNumber = minuspoi;
            BattleRules(game).awardSkillExperience(game, bnum, bnum1, minuspoi);
            SetAnimationPosition(game, 0, 0);
            PlayActionAnimation(game, bnum, 0);
            PlayMagicAnimation(game, bnum, 36, 1, 4);
            ShowHurtValue(game, 4);
        }
    }
}

void UseHiddenWeapon(GameRuntime& game, int bnum, int inum, bool targeted)
{
    int rnum = game.state.Brole[bnum].rnum;
    int hidden = game.state.Rrole[rnum].HidWeapon;
    int step = hidden / 15 + 1;
    CalCanSelect(game, bnum, 1, step);
    bool select = targeted;
    int eventnum = (inum < 0) ? -1 : game.state.Ritem[inum].Unknown7;
    if (eventnum > 0)
    {
        CallEvent(game, eventnum);
        return;
    }

    if (!targeted && game.state.Brole[bnum].Team == 0 && game.state.Brole[bnum].Auto == 0)
    {
        select = SelectAim(game, bnum, step);
    }
    else if (game.state.BField[3][game.state.Ax][game.state.Ay] >= 0)
    {
        select = true;
    }

    if (game.state.BField[2][game.state.Ax][game.state.Ay] >= 0 && select && game.state.Brole[game.state.BField[2][game.state.Ax][game.state.Ay]].Team != game.state.Brole[bnum].Team)
    {
        if (game.state.Brole[bnum].Team == 0 && game.state.Brole[bnum].Auto != 0)
        {
            inum = -1;
            int maxhurt = 0;
            for (int i = 0; i < game.content.MAX_ITEM_AMOUNT; i++)
            {
                if (game.state.RItemList[i].Amount > 0 && game.state.RItemList[i].Number >= 0)
                {
                    if (game.state.Ritem[game.state.RItemList[i].Number].ItemType == 4 && game.state.Ritem[game.state.RItemList[i].Number].AddCurrentHP < maxhurt)
                    {
                        maxhurt = game.state.Ritem[game.state.RItemList[i].Number].AddCurrentHP;
                        inum = game.state.RItemList[i].Number;
                    }
                }
            }
        }
        if (game.state.Brole[bnum].Team != 0)
        {
            inum = -1;
            int maxhurt = 0;
            for (int i = 0; i < 4; i++)
            {
                if (game.state.Rrole[rnum].TakingItemAmount[i] > 0 && game.state.Rrole[rnum].TakingItem[i] >= 0)
                {
                    int itemNum = game.state.Rrole[rnum].TakingItem[i];
                    if (game.state.Ritem[itemNum].ItemType == 4 && game.state.Ritem[itemNum].AddCurrentHP < maxhurt)
                    {
                        maxhurt = game.state.Ritem[itemNum].AddCurrentHP;
                        inum = itemNum;
                    }
                }
            }
        }

        if (inum >= 0)
        {
            game.state.Brole[bnum].Acted = 1;
            if (game.state.Brole[bnum].Team == 0)
            {
                instruct_32(game, inum, -1);
            }
            else
            {
                instruct_41(game, rnum, inum, -1);
            }

            int bnum1 = game.state.BField[2][game.state.Ax][game.state.Ay];
            if (game.state.Brole[bnum1].Team != game.state.Brole[bnum].Team)
            {
                int hurt = BattleRules(game).hiddenWeapon(game, bnum, bnum1, game.state.Ritem[inum]);
                game.state.Brole[bnum1].ShowNumber = hurt;
                SetAnimationPosition(game, 0, 0);
                ShowMagicName(game, inum, 1);
                PlayActionAnimation(game, bnum, 0);
                PlayMagicAnimation(game, bnum, game.state.Ritem[inum].AmiNum);
                ShowHurtValue(game, 0);
            }
        }
    }
}

void Rest(GameRuntime& game, int bnum)
{
    game.state.Brole[bnum].Acted = 1;
    BattleRules(game).rest(game, bnum);
}

bool TeamModeMenu(GameRuntime& game, int bnum)
{
    // Pascal: per-character auto mode selection
    int x = 160, y = 82, w = 160;
    std::string modestring[4] = { "手動", "全攻", "平衡", "混子" };
    std::string confirmStr = " 確認";

    // Collect alive team 0 members
    int amount = 0;
    std::vector<std::string> namestr;
    std::vector<int> a;    // brole indices
    for (int i = 0; i < game.state.BRoleAmount; i++)
    {
        if (game.state.Brole[i].Team == 0 && game.state.Brole[i].Dead == 0)
        {
            namestr.push_back(std::string(" ") + cp950toutf8(game.state.Rrole[game.state.Brole[i].rnum].Name, sizeof(game.state.Rrole[game.state.Brole[i].rnum].Name)));
            a.push_back(i);
            amount++;
        }
    }
    int h = amount * 22 + 28;

    // Save current modes in case of cancel
    std::vector<int> tempmode(game.state.BRoleAmount);
    for (int i = 0; i < game.state.BRoleAmount; i++)
    {
        tempmode[i] = game.state.Brole[i].AutoMode;
    }

    int menu = 0;

    auto ShowTeamModeMenu = [&]()
    {
        LoadFreshScreen(game, x, y, w + 1, h + 1);
        DrawRectangle(game, screen, x, y, w, h, 0, ColColor(game, 255), 50);
        for (int i = 0; i < amount; i++)
        {
            if (i == menu)
            {
                DrawShadowText(game, namestr[i], x + 3, y + 3 + 22 * i, ColColor(game, 0x64), ColColor(game, 0x66));
                DrawShadowText(game, modestring[game.state.Brole[a[i]].AutoMode], x + 120 - 17, y + 3 + 22 * i, ColColor(game, 0x64), ColColor(game, 0x66));
            }
            else
            {
                DrawShadowText(game, namestr[i], x + 3, y + 3 + 22 * i, ColColor(game, 0x21), ColColor(game, 0x23));
                DrawShadowText(game, modestring[game.state.Brole[a[i]].AutoMode], x + 120 - 17, y + 3 + 22 * i, ColColor(game, 0x21), ColColor(game, 0x23));
            }
        }
        if (menu == -2)
        {
            DrawShadowText(game, confirmStr, x + 3, y + 3 + 22 * amount, ColColor(game, 0x64), ColColor(game, 0x66));
        }
        else
        {
            DrawShadowText(game, confirmStr, x + 3, y + 3 + 22 * amount, ColColor(game, 0x21), ColColor(game, 0x23));
        }
        UpdateScreen(game, screen, x, y, w + 1, h + 1);
    };

    bool result = true;
    RecordFreshScreen(game, 0, 0, ScreenWidth(), ScreenHeight());
    ShowTeamModeMenu();

    while (SDL_WaitEvent(&event))
    {
        CheckBasicEvent(game);
        if (event.type == SDL_EVENT_KEY_UP)
        {
            if (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)
            {
                break;
            }
            if (event.key.key == SDLK_ESCAPE)
            {
                result = false;
                break;
            }
            if (event.key.key == SDLK_UP)
            {
                menu--;
                if (menu == -1)
                {
                    menu = -2;
                }
                if (menu == -3)
                {
                    menu = amount - 1;
                }
                ShowTeamModeMenu();
            }
            if (event.key.key == SDLK_DOWN)
            {
                menu++;
                if (menu == amount)
                {
                    menu = -2;
                }
                if (menu == -1)
                {
                    menu = 0;
                }
                ShowTeamModeMenu();
            }
            if (event.key.key == SDLK_LEFT && menu >= 0 && menu < amount)
            {
                game.state.Brole[a[menu]].AutoMode--;
                if (game.state.Brole[a[menu]].AutoMode < 0)
                {
                    game.state.Brole[a[menu]].AutoMode = 3;
                }
                ShowTeamModeMenu();
            }
            if (event.key.key == SDLK_RIGHT && menu >= 0 && menu < amount)
            {
                game.state.Brole[a[menu]].AutoMode++;
                if (game.state.Brole[a[menu]].AutoMode > 3)
                {
                    game.state.Brole[a[menu]].AutoMode = 0;
                }
                ShowTeamModeMenu();
            }
        }
        else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            if (event.button.button == SDL_BUTTON_LEFT)
            {
                int xm, ym;
                if (MouseInRegion(x, y, w, amount * 22 + 28, xm, ym))
                {
                    if (menu >= 0 && menu < amount)
                    {
                        game.state.Brole[a[menu]].AutoMode++;
                        if (game.state.Brole[a[menu]].AutoMode > 3)
                        {
                            game.state.Brole[a[menu]].AutoMode = 0;
                        }
                        ShowTeamModeMenu();
                    }
                    else if (menu == -2)
                    {
                        break;
                    }
                }
            }
            if (event.button.button == SDL_BUTTON_RIGHT)
            {
                result = false;
                break;
            }
        }
        else if (event.type == SDL_EVENT_MOUSE_MOTION)
        {
            int xm, ym;
            if (MouseInRegion(x, y, w, amount * 22 + 28, xm, ym))
            {
                int menup = menu;
                menu = (ym - y) / 22;
                if (menu < 0)
                {
                    menu = 0;
                }
                if (menu >= amount)
                {
                    menu = -2;
                }
                if (menup != menu)
                {
                    ShowTeamModeMenu();
                }
            }
        }
    }

    Redraw(game);
    if (!result)
    {
        for (int i = 0; i < game.state.BRoleAmount; i++)
        {
            game.state.Brole[i].AutoMode = tempmode[i];
        }
    }
    return result;
}

// ---- AI ----

void AutoBattle(GameRuntime& game, int bnum)
{
    int rnum = game.state.Brole[bnum].rnum;
    ShowSimpleStatus(game, rnum, CENTER_X + 100, 50);
    if (!HasLegacyFrontend(game))
    {
        SDL_Delay(450);
    }

    if (((game.state.Brole[bnum].Team == 0) && (game.state.Brole[bnum].AutoMode == 2)) || (game.state.Brole[bnum].Team != 0))
    {
        if (game.state.Brole[bnum].Acted != 1 && game.state.Rrole[rnum].CurrentHP < game.state.Rrole[rnum].MaxHP / 5)
        {
            if (GameRandom(game) % 100 < 70)
            {
                if (game.state.Rrole[rnum].Medicine >= 50 && game.state.Rrole[rnum].PhyPower >= 50 && GameRandom(game) % 100 < 50)
                {
                    Medicine(game, bnum);
                }
                else
                {
                    AutoUseItem(game, bnum, 45);
                }
            }
        }

        if (game.state.Brole[bnum].Acted != 1 && game.state.Rrole[rnum].CurrentMP < game.state.Rrole[rnum].MaxMP / 5)
        {
            if (GameRandom(game) % 100 < 60)
            {
                AutoUseItem(game, bnum, 50);
            }
        }

        if (game.state.Brole[bnum].Acted != 1 && game.state.Rrole[rnum].PhyPower < 20)
        {
            if (GameRandom(game) % 100 < 80)
            {
                AutoUseItem(game, bnum, 48);
            }
        }
    }

    if (((game.state.Brole[bnum].Team == 0) && (game.state.Brole[bnum].AutoMode == 2)) || (game.state.Brole[bnum].Team != 0))
    {
        int moveX = game.state.Ax;
        int moveY = game.state.Ay;
        int targetX = -1;
        int targetY = -1;

        if (game.state.Brole[bnum].Acted != 1 && game.state.Rrole[rnum].Medicine > 50 && game.state.Rrole[rnum].PhyPower >= 70)
        {
            if (GameRandom(game) % 100 < 50)
            {
                NearestMoveByPro(game, moveX, moveY, targetX, targetY, bnum, 1, 0, 17, -1, 1);
                if (targetX != -1)
                {
                    game.state.Ax = moveX;
                    game.state.Ay = moveY;
                    MoveAnimation(game, bnum);
                    game.state.Ax = targetX;
                    game.state.Ay = targetY;
                    Medicine(game, bnum);
                }
            }
        }

        if (game.state.Brole[bnum].Acted != 1 && game.state.Rrole[rnum].MedPoi > 50 && game.state.Rrole[rnum].PhyPower >= 70)
        {
            if (GameRandom(game) % 100 < 50)
            {
                NearestMoveByPro(game, moveX, moveY, targetX, targetY, bnum, 1, 0, 20, 1, 2);
                if (targetX != -1)
                {
                    game.state.Ax = moveX;
                    game.state.Ay = moveY;
                    MoveAnimation(game, bnum);
                    game.state.Ax = targetX;
                    game.state.Ay = targetY;
                    MedPoison(game, bnum);
                }
            }
        }

        if (game.state.Brole[bnum].Acted != 1 && game.state.Rrole[rnum].UsePoi > game.state.Rrole[rnum].Attack && game.state.Rrole[rnum].PhyPower >= 60)
        {
            if (GameRandom(game) % 100 < 50)
            {
                NearestMoveByPro(game, moveX, moveY, targetX, targetY, bnum, 0, std::min(game.state.Rrole[rnum].UsePoi / 15 + 1, 15), 49, -1, 0);
                if (targetX != -1)
                {
                    game.state.Ax = moveX;
                    game.state.Ay = moveY;
                    MoveAnimation(game, bnum);
                    game.state.Ax = targetX;
                    game.state.Ay = targetY;
                    UsePoison(game, bnum);
                }
            }
        }
    }

    // 暗器：HidWeapon > Attack 或没有攻击武功时使用暗器
    // 适用于策略型(AutoMode==2)、全攻型(AutoMode==1)及敌方
    if ((((game.state.Brole[bnum].Team == 0) && ((game.state.Brole[bnum].AutoMode == 1) || (game.state.Brole[bnum].AutoMode == 2))) || (game.state.Brole[bnum].Team != 0))
        && game.state.Brole[bnum].Acted != 1 && game.state.Rrole[rnum].HidWeapon > 0 && game.state.Rrole[rnum].PhyPower >= 30)
    {
        bool hasNoMagic = true;
        for (int i = 0; i < 10; i++)
        {
            if (game.state.Rrole[rnum].Magic[i] > 0)
            {
                hasNoMagic = false;
                break;
            }
        }
        if (game.state.Rrole[rnum].HidWeapon > game.state.Rrole[rnum].Attack || hasNoMagic)
        {
            int moveX = game.state.Ax, moveY = game.state.Ay, targetX = -1, targetY = -1;
            NearestMoveByPro(game, moveX, moveY, targetX, targetY, bnum, 0, 1, 17, -1, 0);
            if (targetX != -1)
            {
                game.state.Ax = moveX;
                game.state.Ay = moveY;
                MoveAnimation(game, bnum);
                game.state.Ax = targetX;
                game.state.Ay = targetY;
                UseHiddenWeapon(game, bnum, -1);
            }
        }
    }

    if ((((game.state.Brole[bnum].Team == 0) && ((game.state.Brole[bnum].AutoMode == 1) || (game.state.Brole[bnum].AutoMode == 2))) || (game.state.Brole[bnum].Team != 0))
        && game.state.Brole[bnum].Acted != 1 && game.state.Rrole[rnum].PhyPower >= 10)
    {
        CalCanSelect(game, bnum, 0, game.state.Brole[bnum].Step);
        int curBx1 = -1, curBy1 = -1, curAx1 = -1, curAy1 = -1;
        int curMnum = -1, curMaxHurt = 0, curlevel = 0, chosenMagicIndex = -1;
        for (int magicIndex = 0; magicIndex < 10; magicIndex++)
        {
            int mnum = game.state.Rrole[rnum].Magic[magicIndex];
            if (mnum > 0)
            {
                int level = game.state.Rrole[rnum].MagLevel[magicIndex] / 100 + 1;
                if (game.state.Rrole[rnum].CurrentMP < game.state.Rmagic[mnum].NeedMP * ((level + 1) / 2))
                {
                    level = (game.state.Rrole[rnum].CurrentMP / game.state.Rmagic[mnum].NeedMP) * 2;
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
                TryMoveAttack(game, moveX, moveY, targetX, targetY, tempmaxhurt, bnum, mnum, level);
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
            game.state.Ax = curBx1;
            game.state.Ay = curBy1;
            MoveAnimation(game, bnum);
            game.state.Ax = curAx1;
            game.state.Ay = curAy1;
            SetAnimationPosition(game, game.state.Rmagic[curMnum].AttAreaType, game.state.Rmagic[curMnum].MoveDistance[curlevel - 1], game.state.Rmagic[curMnum].AttDistance[curlevel - 1]);
            game.state.Brole[bnum].Acted = 1;
            AttackAction(game, bnum, chosenMagicIndex, curMnum, curlevel);
        }
    }

    if (game.state.Brole[bnum].Acted != 1)
    {
        if (((game.state.Brole[bnum].Team == 0) && ((game.state.Brole[bnum].AutoMode == 1) || (game.state.Brole[bnum].AutoMode == 2))) || (game.state.Brole[bnum].Team != 0))
        {
            NearestMove(game, game.state.Ax, game.state.Ay, bnum);
            MoveAnimation(game, bnum);
        }
        Rest(game, bnum);
    }
}

void AutoUseItem(GameRuntime& game, int bnum, int list)
{
    int rnum = game.state.Brole[bnum].rnum;
    int p = -1;
    int temp = 10;

    if (game.state.Brole[bnum].Team != 0)
    {
        for (int i = 0; i < 4; i++)
        {
            if (game.state.Rrole[rnum].TakingItem[i] >= 0)
            {
                if (game.state.Ritem[game.state.Rrole[rnum].TakingItem[i]].Data[list] > temp)
                {
                    temp = game.state.Ritem[game.state.Rrole[rnum].TakingItem[i]].Data[list];
                    p = i;
                }
            }
        }
    }
    else
    {
        for (int i = 0; i < game.content.MAX_ITEM_AMOUNT; i++)
        {
            if (game.state.RItemList[i].Amount > 0 && game.state.Ritem[game.state.RItemList[i].Number].ItemType == 3)
            {
                if (game.state.Ritem[game.state.RItemList[i].Number].Data[list] > temp)
                {
                    temp = game.state.Ritem[game.state.RItemList[i].Number].Data[list];
                    p = i;
                }
            }
        }
    }

    if (p >= 0)
    {
        int inum = (game.state.Brole[bnum].Team != 0) ? game.state.Rrole[rnum].TakingItem[p] : game.state.RItemList[p].Number;
        Redraw(game);
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
        EatOneItem(game, rnum, inum);
        if (game.state.Brole[bnum].Team != 0)
        {
            instruct_41(game, rnum, game.state.Rrole[rnum].TakingItem[p], -1);
        }
        else
        {
            instruct_32(game, game.state.RItemList[p].Number, -1);
        }
        game.state.Brole[bnum].Acted = 1;
        SDL_Delay(500);
    }
}

void TryMoveAttack(GameRuntime& game, int& Mx1, int& My1, int& Ax1, int& Ay1, int& tempmaxhurt, int bnum, int mnum, int level)
{
    int step = game.state.Brole[bnum].Step;
    Mx1 = -1;
    My1 = -1;
    Ax1 = -1;
    Ay1 = -1;
    tempmaxhurt = -1;

    int aimHurt[64][64];
    memset(aimHurt, 0xFF, sizeof(aimHurt));

    int areaType = game.state.Rmagic[mnum].AttAreaType;
    int distance = game.state.Rmagic[mnum].MoveDistance[level - 1];
    int range = game.state.Rmagic[mnum].AttDistance[level - 1];
    int myteam = game.state.Brole[bnum].Team;

    for (int curX = 0; curX < 64; curX++)
    {
        for (int curY = 0; curY < 64; curY++)
        {
            if (game.state.BField[3][curX][curY] >= 0 && game.state.BField[3][curX][curY] <= step)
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
                            SetAnimationPosition2(game, curX, curY, i1, i2, areaType, distance, range);
                        }

                        int temphurt = 0;
                        if ((areaType == 0 || areaType == 3) && aimHurt[i1][i2] >= 0)
                        {
                            if (aimHurt[i1][i2] > 0)
                            {
                                temphurt = aimHurt[i1][i2] + GameRandom(game) % 5 - GameRandom(game) % 5;
                            }
                        }
                        else
                        {
                            for (int i = 0; i < game.state.BRoleAmount; i++)
                            {
                                if (game.state.Brole[i].Team != myteam && game.state.Brole[i].Dead == 0
                                    && (((areaType != 3) && (game.state.BField[4][game.state.Brole[i].X][game.state.Brole[i].Y] > 0))
                                        || ((areaType == 3) && (abs(i1 - game.state.Brole[i].X) <= range) && (abs(i2 - game.state.Brole[i].Y) <= range))))
                                {
                                    temphurt += CalHurtValue2(game, bnum, i, mnum, level);
                                }
                            }
                            aimHurt[i1][i2] = temphurt;
                        }

                        if (temphurt > tempmaxhurt)
                        {
                            tempmaxhurt = temphurt;
                            Mx1 = curX;
                            My1 = curY;
                            Ax1 = i1;
                            Ay1 = i2;
                        }
                    }
                }
            }
        }
    }
}

void CalPoint(GameRuntime& game, int& Mx1, int& My1, int& Ax1, int& Ay1, int& tempmaxhurt, int curX, int curY, int bnum, int mnum, int level)
{
    int step = game.state.Rmagic[mnum].MoveDistance[level - 1];
    int targetTeam = (game.state.Brole[bnum].Team == 0) ? 1 : 0;
    for (int i = 0; i < game.state.BRoleAmount; i++)
    {
        if (game.state.Brole[i].Team == targetTeam && game.state.Brole[i].Dead == 0)
        {
            int dist = abs(game.state.Brole[i].X - curX) + abs(game.state.Brole[i].Y - curY);
            if (dist <= step)
            {
                int hurt = CalHurtValue2(game, bnum, i, mnum, level);
                if (hurt > tempmaxhurt)
                {
                    tempmaxhurt = hurt;
                    Mx1 = curX;
                    My1 = curY;
                    Ax1 = game.state.Brole[i].X;
                    Ay1 = game.state.Brole[i].Y;
                }
            }
        }
    }
}

void calline(GameRuntime& game, int& Mx1, int& My1, int& Ax1, int& Ay1, int& tempmaxhurt, int curX, int curY, int bnum, int mnum, int level)
{
    CalPoint(game, Mx1, My1, Ax1, Ay1, tempmaxhurt, curX, curY, bnum, mnum, level);
}

void calcross(GameRuntime& game, int& Mx1, int& My1, int& Ax1, int& Ay1, int& tempmaxhurt, int curX, int curY, int bnum, int mnum, int level)
{
    CalPoint(game, Mx1, My1, Ax1, Ay1, tempmaxhurt, curX, curY, bnum, mnum, level);
}

void CalArea(GameRuntime& game, int& Mx1, int& My1, int& Ax1, int& Ay1, int& tempmaxhurt, int curX, int curY, int bnum, int mnum, int level)
{
    int step = game.state.Rmagic[mnum].MoveDistance[level - 1];
    int targetTeam = (game.state.Brole[bnum].Team == 0) ? 1 : 0;
    int totalHurt = 0;
    for (int i = 0; i < game.state.BRoleAmount; i++)
    {
        if (game.state.Brole[i].Team == targetTeam && game.state.Brole[i].Dead == 0)
        {
            int dist = abs(game.state.Brole[i].X - curX) + abs(game.state.Brole[i].Y - curY);
            if (dist <= step)
            {
                totalHurt += CalHurtValue2(game, bnum, i, mnum, level);
            }
        }
    }
    if (totalHurt > tempmaxhurt)
    {
        tempmaxhurt = totalHurt;
        Mx1 = curX;
        My1 = curY;
        Ax1 = curX;
        Ay1 = curY;
    }
}

void NearestMove(GameRuntime& game, int& Mx1, int& My1, int bnum)
{
    int temp1 = -1;
    int temp2 = -1;
    NearestMoveByPro(game, Mx1, My1, temp1, temp2, bnum, 0, 1, 0, 0, 0);
}

void NearestMoveByPro(GameRuntime& game, int& Mx1, int& My1, int& Ax1, int& Ay1, int bnum, int TeamMate, int KeepDis, int Prolist, int MaxMinPro, int mode)
{
    CalCanSelect(game, bnum, 0, game.state.Brole[bnum].Step);
    int myteam = game.state.Brole[bnum].Team;
    int mindis = 9999;
    int tempPro = (MaxMinPro < 0) ? 10000 : 0;
    bool select = false;
    if (KeepDis < 0)
    {
        KeepDis = 0;
    }

    Mx1 = game.state.Bx;
    My1 = game.state.By;
    int aimX = -1;
    int aimY = -1;

    if (MaxMinPro != 0 && Prolist >= 0 && Prolist < (int)(sizeof(game.state.Rrole[0].Data) / sizeof(game.state.Rrole[0].Data[0])))
    {
        for (int i = 0; i < game.state.BRoleAmount; i++)
        {
            int rnum = game.state.Brole[i].rnum;
            bool teamMatch = ((TeamMate == 0) && (myteam != game.state.Brole[i].Team)) || ((TeamMate != 0) && (myteam == game.state.Brole[i].Team));
            if (teamMatch && game.state.Brole[i].Dead == 0 && game.state.Rrole[rnum].Data[Prolist] * (MaxMinPro > 0 ? 1 : -1) > tempPro * (MaxMinPro > 0 ? 1 : -1))
            {
                if (abs(game.state.Brole[i].X - game.state.Bx) + abs(game.state.Brole[i].Y - game.state.By) <= KeepDis + game.state.Brole[bnum].Step)
                {
                    bool check = false;
                    switch (mode)
                    {
                    case 0:
                        check = true;
                        break;
                    case 1:
                        check = (game.state.Rrole[rnum].CurrentHP < game.state.Rrole[rnum].MaxHP * 2 / 3);
                        break;
                    case 2:
                        check = (game.state.Rrole[rnum].Poison > 33);
                        break;
                    }
                    if (check)
                    {
                        aimX = game.state.Brole[i].X;
                        aimY = game.state.Brole[i].Y;
                        tempPro = game.state.Rrole[rnum].Data[Prolist];
                        select = true;
                    }
                }
            }
        }
    }

    if (!select && mode == 0)
    {
        for (int i = 0; i < game.state.BRoleAmount; i++)
        {
            bool teamMatch = ((TeamMate == 0) && (myteam != game.state.Brole[i].Team)) || ((TeamMate != 0) && (myteam == game.state.Brole[i].Team));
            if (teamMatch && game.state.Brole[i].Dead == 0)
            {
                int tempdis = abs(game.state.Brole[i].X - game.state.Bx) + abs(game.state.Brole[i].Y - game.state.By);
                if (tempdis < mindis)
                {
                    mindis = tempdis;
                    aimX = game.state.Brole[i].X;
                    aimY = game.state.Brole[i].Y;
                }
            }
        }
    }

    if (aimX >= 0)
    {
        KeepDis = std::min(KeepDis, abs(game.state.Bx - aimX) + abs(game.state.By - aimY) + game.state.Brole[bnum].Step);
        mindis = 9999;
        for (int curX = 0; curX < 64; curX++)
        {
            for (int curY = 0; curY < 64; curY++)
            {
                if (game.state.BField[3][curX][curY] >= 0)
                {
                    int tempdis = abs(curX - aimX) + abs(curY - aimY);
                    if (tempdis < mindis && tempdis >= KeepDis)
                    {
                        mindis = tempdis;
                        Mx1 = curX;
                        My1 = curY;
                    }
                }
            }
        }
    }
    Ax1 = aimX;
    Ay1 = aimY;
}
