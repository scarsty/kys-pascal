#include "kys_gui_context.h"
#include "kys_battle_gui.h"
#include "kys_frontend.h"
#include "kys_draw.h"
#include "kys_engine_draw.h"
#include "kys_engine_text.h"
#include "kys_gui_platform.h"
#include "kys_gui_utils.h"
#include "kys_gui_menu.h"
#include "kys_gui_status.h"
#include "mods/mod.h"
#include <algorithm>
#include <format>
#include <cstring>

namespace kysppc
{

int selectTeamMembers(GuiContext& game)
{
    const auto roster = game.owner.battleRoster();
    if (!roster) return 0;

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
    game.render.drawTextWithRect(str, game.gui->centerX - 63, 100, 126, game.render.colColor(0x21), game.render.colColor(0x23));
    game.render.updateAllScreen();
    game.render.recordFreshScreen(0, 0, game.gui->centerX * 2, game.gui->centerY * 2);

    auto showMultiMenu = [&]()
    {
        int x = game.gui->centerX - 105, y = 150;
        game.render.loadFreshScreen(x + 30, y, 151, max * 22 + 29);
        std::string str1 = "參戰";
        game.render.drawRectangle(game.gui->surfaces().screen, x + 30, y, 150, max * 22 + 28, 0, game.render.colColor(255), 50);
        for (int i = 0; i <= max; i++)
        {
            uint32_t c1 = (i == menu) ? game.render.colColor(0x64) : game.render.colColor(0x05);
            uint32_t c2 = (i == menu) ? game.render.colColor(0x66) : game.render.colColor(0x07);
            game.render.drawShadowText(menuStr[i], x + 33, y + 3 + 22 * i, c1, c2);
            if (i > 0 && i < max && (result & (1 << roster->entries[i - 1].slot)))
            {
                uint32_t cs1 = (i == menu) ? game.render.colColor(0x64) : game.render.colColor(0x21);
                uint32_t cs2 = (i == menu) ? game.render.colColor(0x66) : game.render.colColor(0x23);
                game.render.drawShadowText(str1, x + 133, y + 3 + 22 * i, cs1, cs2);
            }
        }
        game.render.updateScreen(game.gui->surfaces().screen, x + 30, y, 151, max * 22 + 29);
    };

    showMultiMenu();
    while (SDL_WaitEvent(&game.gui->event))
    {
        checkBasicEvent(game);
        if (game.gui->event.type == SDL_EVENT_KEY_UP)
        {
            if ((game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_SPACE) && menu != max)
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
                showMultiMenu();
            }
            if ((game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_SPACE) && menu == max)
            {
                if (result != 0)
                {
                    break;
                }
            }
            if (game.gui->event.key.key == SDLK_UP)
            {
                menu--;
                if (menu < 0)
                {
                    menu = max;
                }
                showMultiMenu();
            }
            if (game.gui->event.key.key == SDLK_DOWN)
            {
                menu++;
                if (menu > max)
                {
                    menu = 0;
                }
                showMultiMenu();
            }
        }
        if (game.gui->event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            float mx = game.gui->event.button.x / (game.gui->resolutionX / (float)game.render.screenWidth());
            float my = game.gui->event.button.y / (game.gui->resolutionY / (float)game.render.screenHeight());
            if (mx >= game.gui->centerX - 75 && mx < game.gui->centerX + 75 && my >= 150 && my < max * 22 + 178)
            {
                if (game.gui->event.button.button == SDL_BUTTON_LEFT && menu != max)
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
                    showMultiMenu();
                }
                if (game.gui->event.button.button == SDL_BUTTON_LEFT && menu == max && result != 0)
                {
                    break;
                }
            }
        }
        if (game.gui->event.type == SDL_EVENT_MOUSE_MOTION)
        {
            float mx = game.gui->event.motion.x / (game.gui->resolutionX / (float)game.render.screenWidth());
            float my = game.gui->event.motion.y / (game.gui->resolutionY / (float)game.render.screenHeight());
            if (mx >= game.gui->centerX - 75 && mx < game.gui->centerX + 75 && my >= 150 && my < max * 22 + 178)
            {
                int menup = menu;
                menu = (int)((my - 152) / 22);
                if (menup != menu)
                {
                    showMultiMenu();
                }
            }
        }
    }
    return result;
}

BattleCommand selectGuiBattleCommand(GuiContext& game, int actor)
{
    int menu = battleMenu(game, actor);
    BattleCommand command;
    if (menu < 0) return command;
    command.action = static_cast<BattleAction>(menu);
    int role = game.view.state.battleRoles[actor].rnum;
    if (command.action == BattleAction::Auto)
    {
        if (mods::active(game.view).battleSpecialEvent() >= 0)
            command.action = BattleAction::Special;
        else if (!teamModeMenu(game, command.autoModes))
            command.action = BattleAction::None;
        return command;
    }
    if (command.action == BattleAction::Status)
    {
        menuStatus(game);
        return {BattleAction::None};
    }
    if (command.action == BattleAction::Attack)
    {
        int magic = selectMagic(game, role);
        if (magic < 0) return { BattleAction::None };
        for (int slot = 0; slot < 10; ++slot)
            if (game.view.state.roles[role].Magic[slot] == magic) { command.magicSlot = slot; break; }
    }
    if (command.action == BattleAction::Item)
    {
        command.item = selectGuiItem(game);
        if (command.item < 0) return { BattleAction::None };
    }
    auto info = evaluateBattleAction(game.view, actor, command, false);
    if (!info.available) return { BattleAction::None };
    if (info.needsTarget)
    {
        const auto& b = game.view.state.battleRoles[actor];
        const GuiBattleAim request{actor, b.X, b.Y, info.range, info.area, info.radius,
            buildBattleSelection(game.view.state, actor, command.action == BattleAction::Move ? BattleSelectionMode::Movement : BattleSelectionMode::TargetInRange, info.range)};
        const auto selected = selectGuiBattleAim(game, request);
        if (!selected.accepted) return { BattleAction::None };
        command.x = selected.x;
        command.y = selected.y;
    }
    else if (command.action == BattleAction::Attack && info.area == 2)
    {
        const auto& b = game.view.state.battleRoles[actor];
        if (!selectGuiBattleAim(game, {actor, b.X, b.Y, info.range, info.area, info.radius}).accepted)
            return { BattleAction::None };
    }
    if (!evaluateBattleAction(game.view, actor, command).available) return { BattleAction::None };
    return command;
}

int battleMenu(GuiContext& game, int bnum)
{
    static const char* word[] = { "移動", "攻擊", "用毒", "解毒", "醫療", "物品", "等待", "狀態", "休息", "自動" };
    int menuStat = 0, max = -1;
    for (int action = 0; action < 10; ++action)
    {
        BattleCommand command;
        command.action = static_cast<BattleAction>(action);
        if (evaluateBattleAction(game.view, bnum, command, false).available)
        {
            menuStat |= 1 << action;
            ++max;
        }
    }

    int menu = 0;
    game.render.redraw();
    showSimpleStatus(game, game.view.state.battleRoles[bnum].rnum, game.gui->centerX + 100, 50);
    auto buf = std::format("回合{}", game.view.state.battleRound);
    std::string s(buf);
    game.render.drawTextWithRect(s, 160, 50, drawLength(s) * 10 + 6, game.render.colColor(0x21), game.render.colColor(0x23));
    game.render.recordFreshScreen(0, 0, game.render.screenWidth(), game.render.screenHeight());

    auto showBMenu = [&]()
    {
        game.render.loadFreshScreen(100, 50, 48, max * 22 + 29);
        game.render.drawRectangle(game.gui->surfaces().screen, 100, 50, 47, max * 22 + 28, 0, game.render.colColor(255), 50);
        int p2 = 0;
        for (int i2 = 0; i2 < 10; i2++)
        {
            if (menuStat & (1 << i2))
            {
                uint32_t c1 = (p2 == menu) ? game.render.colColor(0x66) : game.render.colColor(0x23);
                uint32_t c2 = (p2 == menu) ? game.render.colColor(0x64) : game.render.colColor(0x21);
                game.render.drawShadowText(word[i2], 103, 53 + 22 * p2, c1, c2);
                p2++;
            }
        }
        game.render.updateScreen(game.gui->surfaces().screen, 100, 50, 48, max * 22 + 29);
    };

    showBMenu();
    game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
    while (SDL_WaitEvent(&game.gui->event))
    {
        checkBasicEvent(game);
        if (game.gui->event.type == SDL_EVENT_KEY_UP)
        {
            if (game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_SPACE)
            {
                break;
            }
            if (game.gui->event.key.key == SDLK_ESCAPE)
            {
                menu = -1;
                break;
            }
            if (game.gui->event.key.key == SDLK_UP)
            {
                menu--;
                if (menu < 0)
                {
                    menu = max;
                }
                showBMenu();
            }
            if (game.gui->event.key.key == SDLK_DOWN)
            {
                menu++;
                if (menu > max)
                {
                    menu = 0;
                }
                showBMenu();
            }
        }
        if (game.gui->event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            float mx = game.gui->event.button.x / (game.gui->resolutionX / (float)game.render.screenWidth());
            float my = game.gui->event.button.y / (game.gui->resolutionY / (float)game.render.screenHeight());
            if (game.gui->event.button.button == SDL_BUTTON_LEFT && mx >= 100 && mx < 147 && my >= 50 && my < max * 22 + 78)
            {
                break;
            }
            if (game.gui->event.button.button == SDL_BUTTON_RIGHT)
            {
                menu = -1;
                break;
            }
        }
        if (game.gui->event.type == SDL_EVENT_MOUSE_MOTION)
        {
            float mx = game.gui->event.button.x / (game.gui->resolutionX / (float)game.render.screenWidth());
            float my = game.gui->event.button.y / (game.gui->resolutionY / (float)game.render.screenHeight());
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
                    showBMenu();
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
        if (menuStat & (1 << i))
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

GuiBattleAimResult selectGuiBattleAim(GuiContext& game, const GuiBattleAim& request)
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
        const auto face = game.view.state.battleRoles[request.actor].Face;
        const int dx[]{-1, 0, 0, 1}, dy[]{0, 1, -1, 0};
        const int tx = x + dx[face], ty = y + dy[face];
        if (valid(tx, ty)) { x = tx; y = ty; }
    }
    auto draw = [&] {
        game.render.drawBattleCursor(request, x, y);
        const int actor = game.view.state.battleField[2][x][y];
        if (actor >= 0 && actor < game.view.state.battleRoleCount)
            showSimpleStatus(game, game.view.state.battleRoles[actor].rnum, game.gui->centerX + 100, 50);
        if (request.area == 1)
            game.render.drawTextWithRect("選擇攻擊方向", 280, 200, 125, game.render.colColor(0x23), game.render.colColor(0x21));
        game.render.updateAllScreen();
    };
    game.gui->battleSelecting = true;
    draw();
    while (SDL_WaitEvent(&game.gui->event))
    {
        checkBasicEvent(game);
        if ((game.gui->event.type == SDL_EVENT_KEY_UP && game.gui->event.key.key == SDLK_ESCAPE) ||
            (game.gui->event.type == SDL_EVENT_MOUSE_BUTTON_UP && game.gui->event.button.button == SDL_BUTTON_RIGHT)) break;
        if ((game.gui->event.type == SDL_EVENT_KEY_UP && (game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_SPACE)) ||
            (game.gui->touchWalk && game.gui->event.type == SDL_EVENT_MOUSE_BUTTON_UP && game.gui->event.button.button == SDL_BUTTON_LEFT))
        {
            if (valid(x, y)) { game.gui->battleSelecting = false; return {true, x, y}; }
        }
        const bool direction = request.area == 1;
        if (game.gui->event.type == (direction ? SDL_EVENT_KEY_UP : SDL_EVENT_KEY_DOWN))
        {
            int tx = direction ? request.originX : x, ty = direction ? request.originY : y;
            if (game.gui->event.key.key == SDLK_LEFT) --ty;
            else if (game.gui->event.key.key == SDLK_RIGHT) ++ty;
            else if (game.gui->event.key.key == SDLK_DOWN) ++tx;
            else if (game.gui->event.key.key == SDLK_UP) --tx;
            if (valid(tx, ty)) { x = tx; y = ty; }
            game.gui->event.key.key = SDLK_UNKNOWN;
        }
        if (game.gui->touchWalk && game.gui->event.type == SDL_EVENT_MOUSE_MOTION)
        {
            const float mx = game.gui->event.motion.x / (game.gui->resolutionX / static_cast<float>(game.render.screenWidth()));
            const float my = game.gui->event.motion.y / (game.gui->resolutionY / static_cast<float>(game.render.screenHeight()));
            int tx, ty;
            if (direction)
            {
                tx = request.originX; ty = request.originY;
                if (mx < game.gui->centerX && my < game.gui->centerY) --ty;
                else if (mx < game.gui->centerX) ++tx;
                else if (my < game.gui->centerY) --tx;
                else ++ty;
            }
            else
            {
                tx = static_cast<int>(-mx + game.gui->centerX + 2 * my - 2 * game.gui->centerY + 18) / 36 + request.originX;
                ty = static_cast<int>(mx - game.gui->centerX + 2 * my - 2 * game.gui->centerY + 18) / 36 + request.originY;
            }
            if (valid(tx, ty)) { x = tx; y = ty; }
        }
        draw();
    }
    game.gui->battleSelecting = false;
    return {false, x, y};
}

int selectMagic(GuiContext& game, int rnum)
{
    // Pascal: custom menu at (100, 50), width 167, shows magic name + level number
    int menuStatus = 0;
    int maxMenu = 0;
    std::string menuString[10], menuEngString[10];

    for (int i : learnedMagicSlots(game.view.state, rnum))
    {
        menuStatus |= (1 << i);
        menuString[i] = cp950toutf8(game.view.state.magics[game.view.state.roles[rnum].Magic[i]].Name, sizeof(game.view.state.magics[game.view.state.roles[rnum].Magic[i]].Name));
        menuEngString[i] = std::format("{:3d}", game.view.state.roles[rnum].MagLevel[i] / 100 + 1);
        maxMenu++;
    }
    if (maxMenu == 0)
    {
        return -1;
    }
    maxMenu--;

    int menu = 0;

    // ShowMagicMenu lambda
    auto showMagicMenu = [&]()
    {
        game.render.redraw();
        game.render.drawRectangle(game.gui->surfaces().screen, 100, 50, 167, maxMenu * 22 + 28, 0, game.render.colColor(255), 30);
        int p2 = 0;
        for (int i2 = 0; i2 < 10; i2++)
        {
            if (menuStatus & (1 << i2))
            {
                if (p2 == menu)
                {
                    game.render.drawShadowText(menuString[i2], 103, 53 + 22 * p2, game.render.colColor(0x66), game.render.colColor(0x64));
                    game.render.drawEngShadowText(menuEngString[i2], 223, 53 + 22 * p2, game.render.colColor(0x66), game.render.colColor(0x64));
                }
                else
                {
                    game.render.drawShadowText(menuString[i2], 103, 53 + 22 * p2, game.render.colColor(0x23), game.render.colColor(0x21));
                    game.render.drawEngShadowText(menuEngString[i2], 223, 53 + 22 * p2, game.render.colColor(0x23), game.render.colColor(0x21));
                }
                p2++;
            }
        }
        game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
    };

    game.render.redraw();
    game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
    showMagicMenu();

    int result = 0;
    while (SDL_WaitEvent(&game.gui->event))
    {
        checkBasicEvent(game);
        if (game.gui->event.type == SDL_EVENT_KEY_UP)
        {
            if (game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_SPACE)
            {
                break;
            }
            if (game.gui->event.key.key == SDLK_ESCAPE)
            {
                result = -1;
                break;
            }
            if (game.gui->event.key.key == SDLK_UP)
            {
                menu--;
                if (menu < 0)
                {
                    menu = maxMenu;
                }
                showMagicMenu();
            }
            if (game.gui->event.key.key == SDLK_DOWN)
            {
                menu++;
                if (menu > maxMenu)
                {
                    menu = 0;
                }
                showMagicMenu();
            }
        }
        else if (game.gui->event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            if (game.gui->event.button.button == SDL_BUTTON_LEFT)
            {
                break;
            }
            if (game.gui->event.button.button == SDL_BUTTON_RIGHT)
            {
                result = -1;
                break;
            }
        }
        else if (game.gui->event.type == SDL_EVENT_MOUSE_MOTION)
        {
            int xm, ym;
            if (mouseInRegion(*game.gui, 100, 50, 167, maxMenu * 22 + 28, xm, ym))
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
                    showMagicMenu();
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
        return game.view.state.roles[rnum].Magic[i];
    }
    game.render.redraw();
    return -1;
}

bool teamModeMenu(GuiContext& game, std::vector<BattleAutoMode>& choices)
{
    // Pascal: per-character auto mode selection
    int x = 160, y = 82, w = 160;
    std::string modestring[4] = { "手動", "全攻", "平衡", "混子" };
    std::string confirmStr = " 確認";

    // Collect alive team 0 members
    int amount = 0;
    std::vector<std::string> namestr;
    std::vector<int> a;    // brole indices
    for (const auto& choice : battleAutoModeChoices(game.view.state))
    {
        const auto& role = game.view.state.roles[game.view.state.battleRoles[choice.actor].rnum];
        namestr.push_back(std::string(" ") + cp950toutf8(role.Name, sizeof(role.Name)));
        a.push_back(choice.actor);
        amount++;
    }
    int h = amount * 22 + 28;

    // Save current modes in case of cancel
    std::vector<int> tempmode(game.view.state.battleRoleCount);
    for (int i = 0; i < game.view.state.battleRoleCount; i++)
    {
        tempmode[i] = game.view.state.battleRoles[i].AutoMode;
    }

    int menu = 0;

    auto showTeamModeMenu = [&]()
    {
        game.render.loadFreshScreen(x, y, w + 1, h + 1);
        game.render.drawRectangle(game.gui->surfaces().screen, x, y, w, h, 0, game.render.colColor(255), 50);
        for (int i = 0; i < amount; i++)
        {
            if (i == menu)
            {
                game.render.drawShadowText(namestr[i], x + 3, y + 3 + 22 * i, game.render.colColor(0x64), game.render.colColor(0x66));
                game.render.drawShadowText(modestring[tempmode[a[i]]], x + 120 - 17, y + 3 + 22 * i, game.render.colColor(0x64), game.render.colColor(0x66));
            }
            else
            {
                game.render.drawShadowText(namestr[i], x + 3, y + 3 + 22 * i, game.render.colColor(0x21), game.render.colColor(0x23));
                game.render.drawShadowText(modestring[tempmode[a[i]]], x + 120 - 17, y + 3 + 22 * i, game.render.colColor(0x21), game.render.colColor(0x23));
            }
        }
        if (menu == -2)
        {
            game.render.drawShadowText(confirmStr, x + 3, y + 3 + 22 * amount, game.render.colColor(0x64), game.render.colColor(0x66));
        }
        else
        {
            game.render.drawShadowText(confirmStr, x + 3, y + 3 + 22 * amount, game.render.colColor(0x21), game.render.colColor(0x23));
        }
        game.render.updateScreen(game.gui->surfaces().screen, x, y, w + 1, h + 1);
    };

    bool result = true;
    game.render.recordFreshScreen(0, 0, game.render.screenWidth(), game.render.screenHeight());
    showTeamModeMenu();

    while (SDL_WaitEvent(&game.gui->event))
    {
        checkBasicEvent(game);
        if (game.gui->event.type == SDL_EVENT_KEY_UP)
        {
            if (game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_SPACE)
            {
                break;
            }
            if (game.gui->event.key.key == SDLK_ESCAPE)
            {
                result = false;
                break;
            }
            if (game.gui->event.key.key == SDLK_UP)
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
                showTeamModeMenu();
            }
            if (game.gui->event.key.key == SDLK_DOWN)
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
                showTeamModeMenu();
            }
            if (game.gui->event.key.key == SDLK_LEFT && menu >= 0 && menu < amount)
            {
                tempmode[a[menu]]--;
                if (tempmode[a[menu]] < 0)
                {
                    tempmode[a[menu]] = 3;
                }
                showTeamModeMenu();
            }
            if (game.gui->event.key.key == SDLK_RIGHT && menu >= 0 && menu < amount)
            {
                tempmode[a[menu]]++;
                if (tempmode[a[menu]] > 3)
                {
                    tempmode[a[menu]] = 0;
                }
                showTeamModeMenu();
            }
        }
        else if (game.gui->event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            if (game.gui->event.button.button == SDL_BUTTON_LEFT)
            {
                int xm, ym;
                if (mouseInRegion(*game.gui, x, y, w, amount * 22 + 28, xm, ym))
                {
                    if (menu >= 0 && menu < amount)
                    {
                        tempmode[a[menu]]++;
                        if (tempmode[a[menu]] > 3)
                        {
                            tempmode[a[menu]] = 0;
                        }
                        showTeamModeMenu();
                    }
                    else if (menu == -2)
                    {
                        break;
                    }
                }
            }
            if (game.gui->event.button.button == SDL_BUTTON_RIGHT)
            {
                result = false;
                break;
            }
        }
        else if (game.gui->event.type == SDL_EVENT_MOUSE_MOTION)
        {
            int xm, ym;
            if (mouseInRegion(*game.gui, x, y, w, amount * 22 + 28, xm, ym))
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
                    showTeamModeMenu();
                }
            }
        }
    }

    game.render.redraw();
    if (result)
        for (int actor : a) choices.push_back({actor, tempmode[actor]});
    return result;
}

} // namespace kysppc
