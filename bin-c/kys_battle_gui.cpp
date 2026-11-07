#include "kys_gui_resources.h"
#include "kys_gui_context.h"
#include "kys_battle_gui.h"
#include "kys_frontend.h"
#include "kys_draw.h"
#include "kys_engine_draw.h"
#include "kys_gui_utils.h"
#include "mods/mod.h"
#include <algorithm>
#include <format>
#include <cstring>

namespace kysppc
{

int GuiMenus::selectTeamMembers()
{
    const auto roster = owner.battleRoster();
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
    render.drawTextWithRect(str, preferences.centerX - 63, 100, 126, render.colColor(0x21), render.colColor(0x23));
    render.updateAllScreen();
    render.recordFreshScreen(0, 0, preferences.centerX * 2, preferences.centerY * 2);

    auto showMultiMenu = [&]()
    {
        int x = preferences.centerX - 105, y = 150;
        render.loadFreshScreen(x + 30, y, 151, max * 22 + 29);
        std::string str1 = "參戰";
        render.drawRectangle(render.surfaces().screen, x + 30, y, 150, max * 22 + 28, 0, render.colColor(255), 50);
        for (int i = 0; i <= max; i++)
        {
            uint32_t c1 = (i == menu) ? render.colColor(0x64) : render.colColor(0x05);
            uint32_t c2 = (i == menu) ? render.colColor(0x66) : render.colColor(0x07);
            render.drawShadowText(menuStr[i], x + 33, y + 3 + 22 * i, c1, c2);
            if (i > 0 && i < max && (result & (1 << roster->entries[i - 1].slot)))
            {
                uint32_t cs1 = (i == menu) ? render.colColor(0x64) : render.colColor(0x21);
                uint32_t cs2 = (i == menu) ? render.colColor(0x66) : render.colColor(0x23);
                render.drawShadowText(str1, x + 133, y + 3 + 22 * i, cs1, cs2);
            }
        }
        render.updateScreen(render.surfaces().screen, x + 30, y, 151, max * 22 + 29);
    };

    showMultiMenu();
    while (input.wait())
    {
        input.checkBasicEvent();
        if (input.event().type == SDL_EVENT_KEY_UP)
        {
            if ((input.event().key.key == SDLK_RETURN || input.event().key.key == SDLK_SPACE) && menu != max)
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
            if ((input.event().key.key == SDLK_RETURN || input.event().key.key == SDLK_SPACE) && menu == max)
            {
                if (result != 0)
                {
                    break;
                }
            }
            if (input.event().key.key == SDLK_UP)
            {
                menu--;
                if (menu < 0)
                {
                    menu = max;
                }
                showMultiMenu();
            }
            if (input.event().key.key == SDLK_DOWN)
            {
                menu++;
                if (menu > max)
                {
                    menu = 0;
                }
                showMultiMenu();
            }
        }
        if (input.event().type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            float mx = input.event().button.x / (preferences.resolutionX / (float)render.screenWidth());
            float my = input.event().button.y / (preferences.resolutionY / (float)render.screenHeight());
            if (mx >= preferences.centerX - 75 && mx < preferences.centerX + 75 && my >= 150 && my < max * 22 + 178)
            {
                if (input.event().button.button == SDL_BUTTON_LEFT && menu != max)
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
                if (input.event().button.button == SDL_BUTTON_LEFT && menu == max && result != 0)
                {
                    break;
                }
            }
        }
        if (input.event().type == SDL_EVENT_MOUSE_MOTION)
        {
            float mx = input.event().motion.x / (preferences.resolutionX / (float)render.screenWidth());
            float my = input.event().motion.y / (preferences.resolutionY / (float)render.screenHeight());
            if (mx >= preferences.centerX - 75 && mx < preferences.centerX + 75 && my >= 150 && my < max * 22 + 178)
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

BattleCommand GuiMenus::selectGuiBattleCommand(int actor)
{
    int menu = battleMenu(actor);
    BattleCommand command;
    if (menu < 0) return command;
    command.action = static_cast<BattleAction>(menu);
    int role = view.state.battleRoles[actor].rnum;
    if (command.action == BattleAction::Auto)
    {
        if (mods::active(view).battleSpecialEvent() >= 0)
            command.action = BattleAction::Special;
        else if (!teamModeMenu(command.autoModes))
            command.action = BattleAction::None;
        return command;
    }
    if (command.action == BattleAction::Status)
    {
        menuStatus();
        return {BattleAction::None};
    }
    if (command.action == BattleAction::Attack)
    {
        int magic = selectMagic(role);
        if (magic < 0) return { BattleAction::None };
        for (int slot = 0; slot < 10; ++slot)
            if (view.state.roles[role].Magic[slot] == magic) { command.magicSlot = slot; break; }
    }
    if (command.action == BattleAction::Item)
    {
        command.item = selectGuiItem();
        if (command.item < 0) return { BattleAction::None };
    }
    auto info = evaluateBattleAction(view, actor, command, false);
    if (!info.available) return { BattleAction::None };
    if (info.needsTarget)
    {
        const auto& b = view.state.battleRoles[actor];
        const GuiBattleAim request{actor, b.X, b.Y, info.range, info.area, info.radius,
            buildBattleSelection(view.state, actor, command.action == BattleAction::Move ? BattleSelectionMode::Movement : BattleSelectionMode::TargetInRange, info.range)};
        const auto selected = selectGuiBattleAim(request);
        if (!selected.accepted) return { BattleAction::None };
        command.x = selected.x;
        command.y = selected.y;
    }
    else if (command.action == BattleAction::Attack && info.area == 2)
    {
        const auto& b = view.state.battleRoles[actor];
        if (!selectGuiBattleAim({actor, b.X, b.Y, info.range, info.area, info.radius}).accepted)
            return { BattleAction::None };
    }
    if (!evaluateBattleAction(view, actor, command).available) return { BattleAction::None };
    return command;
}

int GuiMenus::battleMenu(int bnum)
{
    static const char* word[] = { "移動", "攻擊", "用毒", "解毒", "醫療", "物品", "等待", "狀態", "休息", "自動" };
    int menuStat = 0, max = -1;
    for (int action = 0; action < 10; ++action)
    {
        BattleCommand command;
        command.action = static_cast<BattleAction>(action);
        if (evaluateBattleAction(view, bnum, command, false).available)
        {
            menuStat |= 1 << action;
            ++max;
        }
    }

    int menu = 0;
    render.redraw();
    showSimpleStatus(view.state.battleRoles[bnum].rnum, preferences.centerX + 100, 50);
    auto buf = std::format("回合{}", view.state.battleRound);
    std::string s(buf);
    render.drawTextWithRect(s, 160, 50, drawLength(s) * 10 + 6, render.colColor(0x21), render.colColor(0x23));
    render.recordFreshScreen(0, 0, render.screenWidth(), render.screenHeight());

    auto showBMenu = [&]()
    {
        render.loadFreshScreen(100, 50, 48, max * 22 + 29);
        render.drawRectangle(render.surfaces().screen, 100, 50, 47, max * 22 + 28, 0, render.colColor(255), 50);
        int p2 = 0;
        for (int i2 = 0; i2 < 10; i2++)
        {
            if (menuStat & (1 << i2))
            {
                uint32_t c1 = (p2 == menu) ? render.colColor(0x66) : render.colColor(0x23);
                uint32_t c2 = (p2 == menu) ? render.colColor(0x64) : render.colColor(0x21);
                render.drawShadowText(word[i2], 103, 53 + 22 * p2, c1, c2);
                p2++;
            }
        }
        render.updateScreen(render.surfaces().screen, 100, 50, 48, max * 22 + 29);
    };

    showBMenu();
    render.updateScreen(render.surfaces().screen, 0, 0, render.screenWidth(), render.screenHeight());
    while (input.wait())
    {
        input.checkBasicEvent();
        if (input.event().type == SDL_EVENT_KEY_UP)
        {
            if (input.event().key.key == SDLK_RETURN || input.event().key.key == SDLK_SPACE)
            {
                break;
            }
            if (input.event().key.key == SDLK_ESCAPE)
            {
                menu = -1;
                break;
            }
            if (input.event().key.key == SDLK_UP)
            {
                menu--;
                if (menu < 0)
                {
                    menu = max;
                }
                showBMenu();
            }
            if (input.event().key.key == SDLK_DOWN)
            {
                menu++;
                if (menu > max)
                {
                    menu = 0;
                }
                showBMenu();
            }
        }
        if (input.event().type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            float mx = input.event().button.x / (preferences.resolutionX / (float)render.screenWidth());
            float my = input.event().button.y / (preferences.resolutionY / (float)render.screenHeight());
            if (input.event().button.button == SDL_BUTTON_LEFT && mx >= 100 && mx < 147 && my >= 50 && my < max * 22 + 78)
            {
                break;
            }
            if (input.event().button.button == SDL_BUTTON_RIGHT)
            {
                menu = -1;
                break;
            }
        }
        if (input.event().type == SDL_EVENT_MOUSE_MOTION)
        {
            float mx = input.event().button.x / (preferences.resolutionX / (float)render.screenWidth());
            float my = input.event().button.y / (preferences.resolutionY / (float)render.screenHeight());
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

GuiBattleAimResult GuiMenus::selectGuiBattleAim(const GuiBattleAim& request)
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
        const auto face = view.state.battleRoles[request.actor].Face;
        const int dx[]{-1, 0, 0, 1}, dy[]{0, 1, -1, 0};
        const int tx = x + dx[face], ty = y + dy[face];
        if (valid(tx, ty)) { x = tx; y = ty; }
    }
    auto draw = [&] {
        render.drawBattleCursor(request, x, y);
        const int actor = view.state.battleField[2][x][y];
        if (actor >= 0 && actor < view.state.battleRoleCount)
            showSimpleStatus(view.state.battleRoles[actor].rnum, preferences.centerX + 100, 50);
        if (request.area == 1)
            render.drawTextWithRect("選擇攻擊方向", 280, 200, 125, render.colColor(0x23), render.colColor(0x21));
        render.updateAllScreen();
    };
    input.setBattleSelecting(true);
    draw();
    while (input.wait())
    {
        input.checkBasicEvent();
        if ((input.event().type == SDL_EVENT_KEY_UP && input.event().key.key == SDLK_ESCAPE) ||
            (input.event().type == SDL_EVENT_MOUSE_BUTTON_UP && input.event().button.button == SDL_BUTTON_RIGHT)) break;
        if ((input.event().type == SDL_EVENT_KEY_UP && (input.event().key.key == SDLK_RETURN || input.event().key.key == SDLK_SPACE)) ||
            (preferences.touchWalk && input.event().type == SDL_EVENT_MOUSE_BUTTON_UP && input.event().button.button == SDL_BUTTON_LEFT))
        {
            if (valid(x, y)) { input.setBattleSelecting(false); return {true, x, y}; }
        }
        const bool direction = request.area == 1;
        if (input.event().type == (direction ? SDL_EVENT_KEY_UP : SDL_EVENT_KEY_DOWN))
        {
            int tx = direction ? request.originX : x, ty = direction ? request.originY : y;
            if (input.event().key.key == SDLK_LEFT) --ty;
            else if (input.event().key.key == SDLK_RIGHT) ++ty;
            else if (input.event().key.key == SDLK_DOWN) ++tx;
            else if (input.event().key.key == SDLK_UP) --tx;
            if (valid(tx, ty)) { x = tx; y = ty; }
            input.setKey(SDLK_UNKNOWN);
        }
        if (preferences.touchWalk && input.event().type == SDL_EVENT_MOUSE_MOTION)
        {
            const float mx = input.event().motion.x / (preferences.resolutionX / static_cast<float>(render.screenWidth()));
            const float my = input.event().motion.y / (preferences.resolutionY / static_cast<float>(render.screenHeight()));
            int tx, ty;
            if (direction)
            {
                tx = request.originX; ty = request.originY;
                if (mx < preferences.centerX && my < preferences.centerY) --ty;
                else if (mx < preferences.centerX) ++tx;
                else if (my < preferences.centerY) --tx;
                else ++ty;
            }
            else
            {
                tx = static_cast<int>(-mx + preferences.centerX + 2 * my - 2 * preferences.centerY + 18) / 36 + request.originX;
                ty = static_cast<int>(mx - preferences.centerX + 2 * my - 2 * preferences.centerY + 18) / 36 + request.originY;
            }
            if (valid(tx, ty)) { x = tx; y = ty; }
        }
        draw();
    }
    input.setBattleSelecting(false);
    return {false, x, y};
}

int GuiMenus::selectMagic(int rnum)
{
    // Pascal: custom menu at (100, 50), width 167, shows magic name + level number
    int menuStatus = 0;
    int maxMenu = 0;
    std::string menuString[10], menuEngString[10];

    for (int i : learnedMagicSlots(view.state, rnum))
    {
        menuStatus |= (1 << i);
        menuString[i] = cp950toutf8(view.state.magics[view.state.roles[rnum].Magic[i]].Name, sizeof(view.state.magics[view.state.roles[rnum].Magic[i]].Name));
        menuEngString[i] = std::format("{:3d}", view.state.roles[rnum].MagLevel[i] / 100 + 1);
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
        render.redraw();
        render.drawRectangle(render.surfaces().screen, 100, 50, 167, maxMenu * 22 + 28, 0, render.colColor(255), 30);
        int p2 = 0;
        for (int i2 = 0; i2 < 10; i2++)
        {
            if (menuStatus & (1 << i2))
            {
                if (p2 == menu)
                {
                    render.drawShadowText(menuString[i2], 103, 53 + 22 * p2, render.colColor(0x66), render.colColor(0x64));
                    render.drawEngShadowText(menuEngString[i2], 223, 53 + 22 * p2, render.colColor(0x66), render.colColor(0x64));
                }
                else
                {
                    render.drawShadowText(menuString[i2], 103, 53 + 22 * p2, render.colColor(0x23), render.colColor(0x21));
                    render.drawEngShadowText(menuEngString[i2], 223, 53 + 22 * p2, render.colColor(0x23), render.colColor(0x21));
                }
                p2++;
            }
        }
        render.updateScreen(render.surfaces().screen, 0, 0, render.screenWidth(), render.screenHeight());
    };

    render.redraw();
    render.updateScreen(render.surfaces().screen, 0, 0, render.screenWidth(), render.screenHeight());
    showMagicMenu();

    int result = 0;
    while (input.wait())
    {
        input.checkBasicEvent();
        if (input.event().type == SDL_EVENT_KEY_UP)
        {
            if (input.event().key.key == SDLK_RETURN || input.event().key.key == SDLK_SPACE)
            {
                break;
            }
            if (input.event().key.key == SDLK_ESCAPE)
            {
                result = -1;
                break;
            }
            if (input.event().key.key == SDLK_UP)
            {
                menu--;
                if (menu < 0)
                {
                    menu = maxMenu;
                }
                showMagicMenu();
            }
            if (input.event().key.key == SDLK_DOWN)
            {
                menu++;
                if (menu > maxMenu)
                {
                    menu = 0;
                }
                showMagicMenu();
            }
        }
        else if (input.event().type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            if (input.event().button.button == SDL_BUTTON_LEFT)
            {
                break;
            }
            if (input.event().button.button == SDL_BUTTON_RIGHT)
            {
                result = -1;
                break;
            }
        }
        else if (input.event().type == SDL_EVENT_MOUSE_MOTION)
        {
            int xm, ym;
            if (input.mouseInRegion(100, 50, 167, maxMenu * 22 + 28, xm, ym))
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
        return view.state.roles[rnum].Magic[i];
    }
    render.redraw();
    return -1;
}

bool GuiMenus::teamModeMenu(std::vector<BattleAutoMode>& choices)
{
    // Pascal: per-character auto mode selection
    int x = 160, y = 82, w = 160;
    std::string modestring[4] = { "手動", "全攻", "平衡", "混子" };
    std::string confirmStr = " 確認";

    // Collect alive team 0 members
    int amount = 0;
    std::vector<std::string> namestr;
    std::vector<int> a;    // brole indices
    for (const auto& choice : battleAutoModeChoices(view.state))
    {
        const auto& role = view.state.roles[view.state.battleRoles[choice.actor].rnum];
        namestr.push_back(std::string(" ") + cp950toutf8(role.Name, sizeof(role.Name)));
        a.push_back(choice.actor);
        amount++;
    }
    int h = amount * 22 + 28;

    // Save current modes in case of cancel
    std::vector<int> tempmode(view.state.battleRoleCount);
    for (int i = 0; i < view.state.battleRoleCount; i++)
    {
        tempmode[i] = view.state.battleRoles[i].AutoMode;
    }

    int menu = 0;

    auto showTeamModeMenu = [&]()
    {
        render.loadFreshScreen(x, y, w + 1, h + 1);
        render.drawRectangle(render.surfaces().screen, x, y, w, h, 0, render.colColor(255), 50);
        for (int i = 0; i < amount; i++)
        {
            if (i == menu)
            {
                render.drawShadowText(namestr[i], x + 3, y + 3 + 22 * i, render.colColor(0x64), render.colColor(0x66));
                render.drawShadowText(modestring[tempmode[a[i]]], x + 120 - 17, y + 3 + 22 * i, render.colColor(0x64), render.colColor(0x66));
            }
            else
            {
                render.drawShadowText(namestr[i], x + 3, y + 3 + 22 * i, render.colColor(0x21), render.colColor(0x23));
                render.drawShadowText(modestring[tempmode[a[i]]], x + 120 - 17, y + 3 + 22 * i, render.colColor(0x21), render.colColor(0x23));
            }
        }
        if (menu == -2)
        {
            render.drawShadowText(confirmStr, x + 3, y + 3 + 22 * amount, render.colColor(0x64), render.colColor(0x66));
        }
        else
        {
            render.drawShadowText(confirmStr, x + 3, y + 3 + 22 * amount, render.colColor(0x21), render.colColor(0x23));
        }
        render.updateScreen(render.surfaces().screen, x, y, w + 1, h + 1);
    };

    bool result = true;
    render.recordFreshScreen(0, 0, render.screenWidth(), render.screenHeight());
    showTeamModeMenu();

    while (input.wait())
    {
        input.checkBasicEvent();
        if (input.event().type == SDL_EVENT_KEY_UP)
        {
            if (input.event().key.key == SDLK_RETURN || input.event().key.key == SDLK_SPACE)
            {
                break;
            }
            if (input.event().key.key == SDLK_ESCAPE)
            {
                result = false;
                break;
            }
            if (input.event().key.key == SDLK_UP)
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
            if (input.event().key.key == SDLK_DOWN)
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
            if (input.event().key.key == SDLK_LEFT && menu >= 0 && menu < amount)
            {
                tempmode[a[menu]]--;
                if (tempmode[a[menu]] < 0)
                {
                    tempmode[a[menu]] = 3;
                }
                showTeamModeMenu();
            }
            if (input.event().key.key == SDLK_RIGHT && menu >= 0 && menu < amount)
            {
                tempmode[a[menu]]++;
                if (tempmode[a[menu]] > 3)
                {
                    tempmode[a[menu]] = 0;
                }
                showTeamModeMenu();
            }
        }
        else if (input.event().type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            if (input.event().button.button == SDL_BUTTON_LEFT)
            {
                int xm, ym;
                if (input.mouseInRegion(x, y, w, amount * 22 + 28, xm, ym))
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
            if (input.event().button.button == SDL_BUTTON_RIGHT)
            {
                result = false;
                break;
            }
        }
        else if (input.event().type == SDL_EVENT_MOUSE_MOTION)
        {
            int xm, ym;
            if (input.mouseInRegion(x, y, w, amount * 22 + 28, xm, ym))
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

    render.redraw();
    if (result)
        for (int actor : a) choices.push_back({actor, tempmode[actor]});
    return result;
}

} // namespace kysppc
