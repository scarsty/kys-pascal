#include "kys_runtime.h"
#include "kys_battle_gui.h"
#include "kys_battle.h"
#include "kys_battle_control.h"
#include "kys_frontend.h"
#include "kys_draw.h"
#include "kys_engine.h"
#include "kys_main.h"
#include "mods/mod.h"
#include <algorithm>
#include <format>
#include <cstring>

int SelectTeamMembers(GameRuntime& game)
{
    const auto roster = QueryBattleRoster(game);
    if (!roster) return 0;
    if (game.frontend)
    {
        std::vector<int> roles(6, -1);
        std::vector<std::string> names(6);
        for (const auto& entry : roster->entries) { roles[entry.slot] = entry.role; names[entry.slot] = entry.name; }
        return game.frontend->roster(roles, names);
    }
    int result = 0, max = static_cast<int>(roster->entries.size()) + 1, menu = 0;
    int allMask = 0;
    std::string menuStr[9];
    for (size_t index = 0; index < roster->entries.size(); ++index)
    {
        menuStr[index + 1] = roster->entries[index].name;
        allMask |= 1 << roster->entries[index].slot;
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
            if (i > 0 && i < max && (result & (1 << roster->entries[i - 1].slot)))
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
                    result ^= (1 << roster->entries[menu - 1].slot);
                }
                else if (result < allMask)
                {
                    result = allMask;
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
                        result ^= (1 << roster->entries[menu - 1].slot);
                    }
                    else if (result < allMask)
                    {
                        result = allMask;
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
        else if (!TeamModeMenu(game, command.autoModes))
            command.action = BattleAction::None;
        return command;
    }
    if (command.action == BattleAction::Status)
    {
        MenuStatus(game);
        return {BattleAction::None};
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
        const auto& b = game.state.Brole[actor];
        const GuiBattleAim request{actor, b.X, b.Y, info.range, info.area, info.radius,
            BuildBattleSelection(game.state, actor, command.action == BattleAction::Move ? 0 : 1, info.range)};
        const auto selected = SelectGuiBattleAim(game, request);
        if (!selected.accepted) return { BattleAction::None };
        command.x = selected.x;
        command.y = selected.y;
    }
    else if (command.action == BattleAction::Attack && info.area == 2)
    {
        const auto& b = game.state.Brole[actor];
        if (!SelectGuiBattleAim(game, {actor, b.X, b.Y, info.range, info.area, info.radius}).accepted)
            return { BattleAction::None };
    }
    if (!EvaluateBattleAction(game, actor, command).available) return { BattleAction::None };
    return command;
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


GuiBattleAimResult SelectGuiBattleAim(GameRuntime& game, const GuiBattleAim& request)
{
    int x = request.originX, y = request.originY;
    auto valid = [&](int tx, int ty) {
        if (tx < 0 || tx >= 64 || ty < 0 || ty >= 64) return false;
        const int distance = std::abs(tx - request.originX) + std::abs(ty - request.originY);
        return request.area == 1 ? distance == 1 : request.area == 2 ||
            (distance <= request.range && request.selection.distance[tx][ty] >= 0);
    };
    if (request.area == 1)
    {
        const auto face = game.state.Brole[request.actor].Face;
        const int dx[]{-1, 0, 0, 1}, dy[]{0, 1, -1, 0};
        const int tx = x + dx[face], ty = y + dy[face];
        if (valid(tx, ty)) { x = tx; y = ty; }
    }
    auto draw = [&] {
        DrawBattleCursor(game, request, x, y);
        const int actor = game.state.BField[2][x][y];
        if (actor >= 0 && actor < game.state.BRoleAmount)
            ShowSimpleStatus(game, game.state.Brole[actor].rnum, CENTER_X + 100, 50);
        if (request.area == 1)
            DrawTextWithRect(game, "選擇攻擊方向", 280, 200, 125, ColColor(game, 0x23), ColColor(game, 0x21));
        UpdateAllScreen(game);
    };
    BattleSelecting = true;
    draw();
    while (SDL_WaitEvent(&event))
    {
        CheckBasicEvent(game);
        if ((event.type == SDL_EVENT_KEY_UP && event.key.key == SDLK_ESCAPE) ||
            (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_RIGHT)) break;
        if ((event.type == SDL_EVENT_KEY_UP && (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)) ||
            (TouchWalk && event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT))
        {
            if (valid(x, y)) { BattleSelecting = false; return {true, x, y}; }
        }
        const bool direction = request.area == 1;
        if (event.type == (direction ? SDL_EVENT_KEY_UP : SDL_EVENT_KEY_DOWN))
        {
            int tx = direction ? request.originX : x, ty = direction ? request.originY : y;
            if (event.key.key == SDLK_LEFT) --ty;
            else if (event.key.key == SDLK_RIGHT) ++ty;
            else if (event.key.key == SDLK_DOWN) ++tx;
            else if (event.key.key == SDLK_UP) --tx;
            if (valid(tx, ty)) { x = tx; y = ty; }
            event.key.key = SDLK_UNKNOWN;
        }
        if (TouchWalk && event.type == SDL_EVENT_MOUSE_MOTION)
        {
            const float mx = event.motion.x / (RESOLUTIONX / static_cast<float>(ScreenWidth()));
            const float my = event.motion.y / (RESOLUTIONY / static_cast<float>(ScreenHeight()));
            int tx, ty;
            if (direction)
            {
                tx = request.originX; ty = request.originY;
                if (mx < CENTER_X && my < CENTER_Y) --ty;
                else if (mx < CENTER_X) ++tx;
                else if (my < CENTER_Y) --tx;
                else ++ty;
            }
            else
            {
                tx = static_cast<int>(-mx + CENTER_X + 2 * my - 2 * CENTER_Y + 18) / 36 + request.originX;
                ty = static_cast<int>(mx - CENTER_X + 2 * my - 2 * CENTER_Y + 18) / 36 + request.originY;
            }
            if (valid(tx, ty)) { x = tx; y = ty; }
        }
        draw();
    }
    BattleSelecting = false;
    return {false, x, y};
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


bool TeamModeMenu(GameRuntime& game, std::vector<BattleAutoMode>& choices)
{
    // Pascal: per-character auto mode selection
    int x = 160, y = 82, w = 160;
    std::string modestring[4] = { "手動", "全攻", "平衡", "混子" };
    std::string confirmStr = " 確認";

    // Collect alive team 0 members
    int amount = 0;
    std::vector<std::string> namestr;
    std::vector<int> a;    // brole indices
    for (const auto& choice : BattleAutoModeChoices(game.state))
    {
        const auto& role = game.state.Rrole[game.state.Brole[choice.actor].rnum];
        namestr.push_back(std::string(" ") + cp950toutf8(role.Name, sizeof(role.Name)));
        a.push_back(choice.actor);
        amount++;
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
                DrawShadowText(game, modestring[tempmode[a[i]]], x + 120 - 17, y + 3 + 22 * i, ColColor(game, 0x64), ColColor(game, 0x66));
            }
            else
            {
                DrawShadowText(game, namestr[i], x + 3, y + 3 + 22 * i, ColColor(game, 0x21), ColColor(game, 0x23));
                DrawShadowText(game, modestring[tempmode[a[i]]], x + 120 - 17, y + 3 + 22 * i, ColColor(game, 0x21), ColColor(game, 0x23));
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
                tempmode[a[menu]]--;
                if (tempmode[a[menu]] < 0)
                {
                    tempmode[a[menu]] = 3;
                }
                ShowTeamModeMenu();
            }
            if (event.key.key == SDLK_RIGHT && menu >= 0 && menu < amount)
            {
                tempmode[a[menu]]++;
                if (tempmode[a[menu]] > 3)
                {
                    tempmode[a[menu]] = 0;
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
                        tempmode[a[menu]]++;
                        if (tempmode[a[menu]] > 3)
                        {
                            tempmode[a[menu]] = 0;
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
    if (result)
        for (int actor : a) choices.push_back({actor, tempmode[actor]});
    return result;
}

