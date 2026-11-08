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

UiTask<int> GuiMenus::selectTeamMembers()
{
    const auto roster = owner.battleRoster();
    if (!roster) co_return 0;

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
    auto showMultiMenu = [&]()
    {
        render.drawTextWithRectNoUpdate(str, preferences.centerX - 63, 100, 126, render.colColor(0x21), render.colColor(0x23));
        int x = preferences.centerX - 105, y = 150;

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
    };
    auto showMultiMenuLayer = render.layer(showMultiMenu);

    render.requestFrame();
    const UiBindings controls{.navigation = UiNavigation::Release};
    while (auto action = co_await input.nextAction(controls))
    {
        const bool inside = action->x >= preferences.centerX - 75 && action->x < preferences.centerX + 75 && action->y >= 150 && action->y < max * 22 + 178;
        if (action->kind == UiActionKind::Navigate)
            menu = (menu + action->dy + max + 1) % (max + 1);
        else if (action->kind == UiActionKind::PointerMove && inside)
            menu = std::clamp(int((action->y - 152) / 22), 0, max);
        else if (action->kind == UiActionKind::Confirm && (!action->fromPointer() || inside))
        {
            if (menu == max) { if (result) break; }
            else if (menu > 0) result ^= 1 << roster->entries[menu - 1].slot;
            else result = result < allMask ? allMask : 0;
        }
        else continue;
        render.requestFrame();
    }
    co_return result;
}

UiTask<BattleCommand> GuiMenus::selectGuiBattleCommand(int actor)
{
    int menu = co_await battleMenu(actor);
    BattleCommand command;
    if (menu < 0) co_return command;
    command.action = static_cast<BattleAction>(menu);
    int role = view.state.battle.battleRoles[actor].rnum;
    if (command.action == BattleAction::Auto)
    {
        if (mods::active(view).battleSpecialEvent() >= 0)
            command.action = BattleAction::Special;
        else if (!co_await teamModeMenu(command.autoModes))
            command.action = BattleAction::None;
        co_return command;
    }
    if (command.action == BattleAction::Status)
    {
        co_await menuStatus();
        co_return BattleCommand{BattleAction::None};
    }
    if (command.action == BattleAction::Attack)
    {
        int magic = co_await selectMagic(role);
        if (magic < 0) co_return BattleCommand{ BattleAction::None };
        for (int slot = 0; slot < 10; ++slot)
            if (view.state.campaign.roles[role].Magic[slot] == magic) { command.magicSlot = slot; break; }
    }
    if (command.action == BattleAction::Item)
    {
        command.item = co_await selectGuiItem();
        if (command.item < 0) co_return BattleCommand{ BattleAction::None };
    }
    auto info = evaluateBattleAction(view, actor, command, false);
    if (!info.available) co_return BattleCommand{ BattleAction::None };
    if (info.needsTarget)
    {
        const auto& b = view.state.battle.battleRoles[actor];
        const GuiBattleAim request{actor, b.X, b.Y, info.range, info.area, info.radius,
            buildBattleSelection(view.state, actor, command.action == BattleAction::Move ? BattleSelectionMode::Movement : BattleSelectionMode::TargetInRange, info.range)};
        const auto selected = co_await selectGuiBattleAim(request);
        if (!selected.accepted) co_return BattleCommand{ BattleAction::None };
        command.x = selected.x;
        command.y = selected.y;
    }
    else if (command.action == BattleAction::Attack && info.area == 2)
    {
        const auto& b = view.state.battle.battleRoles[actor];
        if (!(co_await selectGuiBattleAim({actor, b.X, b.Y, info.range, info.area, info.radius})).accepted)
            co_return BattleCommand{ BattleAction::None };
    }
    if (!evaluateBattleAction(view, actor, command).available) co_return BattleCommand{ BattleAction::None };
    co_return command;
}

UiTask<int> GuiMenus::battleMenu(int bnum)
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
    auto buf = std::format("回合{}", view.state.battle.battleRound);
    std::string s(buf);
    auto showBMenu = [&]()
    {
        showSimpleStatus(view.state.battle.battleRoles[bnum].rnum, preferences.centerX + 100, 50);
        render.drawTextWithRectNoUpdate(s, 160, 50, drawLength(s) * 10 + 6, render.colColor(0x21), render.colColor(0x23));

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
    };
    auto showBMenuLayer = render.layer(showBMenu);

    render.requestFrame();
    const UiBindings controls{.navigation = UiNavigation::Release};
    while (auto action = co_await input.nextAction(controls))
    {
        const bool inside = action->x >= 100 && action->x < 147 && action->y >= 50 && action->y < max * 22 + 78;
        if (action->kind == UiActionKind::Cancel) { menu = -1; break; }
        if (action->kind == UiActionKind::Confirm && (!action->fromPointer() || inside)) break;
        if (action->kind == UiActionKind::Navigate)
            menu = (menu + action->dy + max + 1) % (max + 1);
        else if (action->kind == UiActionKind::PointerMove && inside)
            menu = std::clamp(int((action->y - 52) / 22), 0, max);
        else continue;
        render.requestFrame();
    }
    if (menu == -1)
    {
        co_return -1;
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
    co_return idx;
}

UiTask<GuiBattleAimResult> GuiMenus::selectGuiBattleAim(const GuiBattleAim& request)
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
        const auto face = view.state.battle.battleRoles[request.actor].Face;
        const int dx[]{-1, 0, 0, 1}, dy[]{0, 1, -1, 0};
        const int tx = x + dx[face], ty = y + dy[face];
        if (valid(tx, ty)) { x = tx; y = ty; }
    }
    auto draw = [&] {
        render.drawBattleCursor(request, x, y);
        const int actor = view.state.battle.battleField[2][x][y];
        if (actor >= 0 && actor < view.state.battle.battleRoleCount)
            showSimpleStatus(view.state.battle.battleRoles[actor].rnum, preferences.centerX + 100, 50);
        if (request.area == 1)
            render.drawTextWithRectNoUpdate("選擇攻擊方向", 280, 200, 125, render.colColor(0x23), render.colColor(0x21));

    };
    auto aimBackground = render.background(draw);
    input.setBattleSelecting(true);
    render.requestFrame();
    const UiBindings controls{.navigation = request.area == 1 ? UiNavigation::Release : UiNavigation::Press};
    while (auto action = co_await input.nextAction(controls))
    {
        if (action->kind == UiActionKind::Cancel) break;
        if (action->kind == UiActionKind::Confirm && (!action->fromPointer() || preferences.touchWalk))
        {
            if (valid(x, y)) { input.setBattleSelecting(false); co_return GuiBattleAimResult{true, x, y}; }
        }
        const bool direction = request.area == 1;
        if (action->kind == UiActionKind::Navigate)
        {
            const int tx = (direction ? request.originX : x) + action->dy;
            const int ty = (direction ? request.originY : y) + action->dx;
            if (valid(tx, ty)) { x = tx; y = ty; }
        }
        if (preferences.touchWalk && action->kind == UiActionKind::PointerMove)
        {
            int tx, ty;
            if (direction)
            {
                tx = request.originX; ty = request.originY;
                if (action->x < preferences.centerX && action->y < preferences.centerY) --ty;
                else if (action->x < preferences.centerX) ++tx;
                else if (action->y < preferences.centerY) --tx;
                else ++ty;
            }
            else
            {
                tx = static_cast<int>(-action->x + preferences.centerX + 2 * action->y - 2 * preferences.centerY + 18) / 36 + request.originX;
                ty = static_cast<int>(action->x - preferences.centerX + 2 * action->y - 2 * preferences.centerY + 18) / 36 + request.originY;
            }
            if (valid(tx, ty)) { x = tx; y = ty; }
        }
        render.requestFrame();
    }
    input.setBattleSelecting(false);
    co_return GuiBattleAimResult{false, x, y};
}

UiTask<int> GuiMenus::selectMagic(int rnum)
{
    // Pascal: custom menu at (100, 50), width 167, shows magic name + level number
    int menuStatus = 0;
    int maxMenu = 0;
    std::string menuString[10], menuEngString[10];

    for (int i : learnedMagicSlots(view.state, rnum))
    {
        menuStatus |= (1 << i);
        menuString[i] = cp950toutf8(view.state.campaign.magics[view.state.campaign.roles[rnum].Magic[i]].Name, sizeof(view.state.campaign.magics[view.state.campaign.roles[rnum].Magic[i]].Name));
        menuEngString[i] = std::format("{:3d}", view.state.campaign.roles[rnum].MagLevel[i] / 100 + 1);
        maxMenu++;
    }
    if (maxMenu == 0)
    {
        co_return -1;
    }
    maxMenu--;

    int menu = 0;

    // ShowMagicMenu lambda
    auto showMagicMenu = [&]()
    {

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

    };
    auto showMagicMenuLayer = render.layer(showMagicMenu);

    render.requestFrame();

    int result = 0;
    const UiBindings controls{.navigation = UiNavigation::Release};
    while (auto action = co_await input.nextAction(controls))
    {
        if (action->kind == UiActionKind::Confirm) break;
        if (action->kind == UiActionKind::Cancel) { result = -1; break; }
        if (action->kind == UiActionKind::Navigate)
            menu = (menu + action->dy + maxMenu + 1) % (maxMenu + 1);
        else if (action->kind == UiActionKind::PointerMove && action->x >= 100 && action->x < 267 && action->y >= 50 && action->y < 50 + maxMenu * 22 + 28)
            menu = std::clamp((int(action->y) - 52) / 22, 0, maxMenu);
        else continue;
        render.requestFrame();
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
        co_return view.state.campaign.roles[rnum].Magic[i];
    }
    render.requestFrame();
    co_return -1;
}

UiTask<bool> GuiMenus::teamModeMenu(std::vector<BattleAutoMode>& choices)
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
        const auto& role = view.state.campaign.roles[view.state.battle.battleRoles[choice.actor].rnum];
        namestr.push_back(std::string(" ") + cp950toutf8(role.Name, sizeof(role.Name)));
        a.push_back(choice.actor);
        amount++;
    }
    int h = amount * 22 + 28;

    // Save current modes in case of cancel
    std::vector<int> tempmode(view.state.battle.battleRoleCount);
    for (int i = 0; i < view.state.battle.battleRoleCount; i++)
    {
        tempmode[i] = view.state.battle.battleRoles[i].AutoMode;
    }

    int menu = 0;

    auto showTeamModeMenu = [&]()
    {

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

    };
    auto showTeamModeMenuLayer = render.layer(showTeamModeMenu);

    bool result = true;

    render.requestFrame();

    const UiBindings controls{.navigation = UiNavigation::Release, .primary = UiActionKind::ToggleSelection};
    while (auto action = co_await input.nextAction(controls))
    {
        if (action->kind == UiActionKind::Confirm) break;
        if (action->kind == UiActionKind::Cancel) { result = false; break; }
        const bool inside = action->x >= x && action->x < x + w && action->y >= y && action->y < y + h;
        if (action->kind == UiActionKind::ToggleSelection && inside)
        {
            if (menu == -2) break;
            if (menu >= 0 && menu < amount) tempmode[a[menu]] = (tempmode[a[menu]] + 1) % 4;
        }
        else if (action->kind == UiActionKind::Navigate)
        {
            if (action->dy)
            {
                int row = menu == -2 ? amount : menu;
                row = (row + action->dy + amount + 1) % (amount + 1);
                menu = row == amount ? -2 : row;
            }
            else if (menu >= 0 && menu < amount)
                tempmode[a[menu]] = (tempmode[a[menu]] + action->dx + 4) % 4;
        }
        else if (action->kind == UiActionKind::PointerMove && inside)
        {
            int row = std::max(0, (int(action->y) - y) / 22);
            menu = row >= amount ? -2 : row;
        }
        else continue;
        render.requestFrame();
    }

    render.requestFrame();
    if (result)
        for (int actor : a) choices.push_back({actor, tempmode[actor]});
    co_return result;
}

} // namespace kysppc
