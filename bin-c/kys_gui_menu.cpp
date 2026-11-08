#include "kys_gui_resources.h"
#include "kys_battle_gui.h"
#include "kys_queries.h"
#include "kys_gui_context.h"
#include "kys_content_io.h"
#include "kys_frontend.h"
#include "kys_presenter.h"

#include "INIReader.h"
#include "filefunc.h"
#include "kys_draw.h"
#include "kys_engine_draw.h"
#include "kys_gui_utils.h"
#include "kys_gui_travel.h"
#include "kys_rules.h"
#include "mods/mod.h"
#include "rules/growth_state.h"

#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>
#include <SDL3_ttf/SDL_ttf.h>
#ifdef __EMSCRIPTEN__
#include "kys_web.h"
#include <emscripten.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <format>
#include <array>
#include <fstream>
#include <filesystem>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace kysppc
{

// ---- 菜单系统 ----

// 保留Pascal版的按键、鼠标悬停和左右键行为，等待通过Asio挂起。

UiTask<int> GuiMenus::commonMenu(int x, int y, int w, std::span<const std::string> options, int selected, std::function<void(int)> fn)
{
    co_return co_await menu(x, y, w, std::vector<std::string>(options.begin(), options.end()), selected, std::move(fn));
}

UiTask<int> GuiMenus::menu(int x, int y, int w, std::vector<std::string> options, int default_, std::function<void(int)> fn)
{
    if (options.empty()) co_return -1;
    const int max = static_cast<int>(options.size()) - 1;
    constexpr int rowHeight = 22;

    int menu = default_;
    if (menu < 0)
    {
        menu = 0;
    }
    if (menu > max)
    {
        menu = max;
    }

    int menuH = max * rowHeight + 29;

    auto showCommonMenu = [&]()
    {

        render.drawRectangle(render.surfaces().screen, x, y, w, max * rowHeight + 28, 0, render.colColor(0xFF), 50);
        for (int i = 0; i <= max; i++)
        {
            uint32_t col1 = (i == menu) ? render.colColor(0x64) : render.colColor(0x05);
            uint32_t col2 = (i == menu) ? render.colColor(0x66) : render.colColor(0x07);
            render.drawShadowText(options[i], x + 3, y + 2 + rowHeight * i, col1, col2);
        }
    };
    auto showCommonMenuLayer = render.layer([&]
        {
            showCommonMenu();
            if (fn)
            {
                fn(menu);
            }
        });
    render.requestFrame();

    auto finishCommonMenu = [&](int result)
    {
        input.setKey(0);
        input.setButton(0);
        return result;
    };

    while (auto action = co_await input.nextAction())
    {
        switch (action->kind)
        {
        case UiActionKind::Navigate:
            menu = (menu + action->dy + max + 1) % (max + 1);
            render.requestFrame();
            break;
        case UiActionKind::Confirm: co_return finishCommonMenu(menu);
        case UiActionKind::Cancel: co_return finishCommonMenu(-1);
        case UiActionKind::PointerMove:
            if (action->x >= x && action->x < x + w && action->y > y && action->y < y + menuH)
            {
                int selected = std::clamp((int(action->y) - y - 2) / rowHeight, 0, max);
                if (selected != menu) { menu = selected; render.requestFrame(); }
            }
            break;
        default: break;
        }
    }
    co_return finishCommonMenu(-1);
}

// 仅有两个选项的横排选单 - 严格按Pascal版
UiTask<int> GuiMenus::commonMenu2(int x, int y, int w, std::span<const std::string, 2> menuString)
{

    int menu = 0;

    auto showCommonMenu2 = [&]()
    {

        render.drawRectangle(render.surfaces().screen, x, y, w, 28, 0, render.colColor(0xFF), 50);
        for (int i = 0; i <= 1; i++)
        {
            uint32_t col1 = (i == menu) ? render.colColor(0x64) : render.colColor(0x05);
            uint32_t col2 = (i == menu) ? render.colColor(0x66) : render.colColor(0x07);
            render.drawShadowText(menuString[i], x + 3 + i * 50, y + 2, col1, col2);
        }
    };
    auto showCommonMenu2Layer = render.layer(showCommonMenu2);
    render.requestFrame();

    auto finishCommonMenu2 = [&](int result)
    {
        input.setKey(0);
        input.setButton(0);
        return result;
    };

    while (auto action = co_await input.nextAction())
    {
        switch (action->kind)
        {
        case UiActionKind::Navigate:
            if (action->dx) { menu = 1 - menu; render.requestFrame(); }
            break;
        case UiActionKind::Confirm:
            if (!action->fromPointer() ||
                (action->x >= x && action->x < x + w && action->y > y && action->y < y + 29))
                co_return finishCommonMenu2(menu);
            break;
        case UiActionKind::Cancel: co_return finishCommonMenu2(-1);
        case UiActionKind::PointerMove:
            if (action->x >= x && action->x < x + w && action->y > y && action->y < y + 29)
            {
                int selected = std::clamp((int(action->x) - x - 2) / 50, 0, 1);
                if (selected != menu) { menu = selected; render.requestFrame(); }
            }
            break;
        default: break;
        }
    }
    co_return finishCommonMenu2(-1);
}

// 卷动选单 - 严格按Pascal版
UiTask<int> GuiMenus::commonScrollMenu(int x, int y, int w, int maxshow, std::span<const std::string> menuString)
{
    if (menuString.empty()) co_return -1;
    const int max = static_cast<int>(menuString.size()) - 1;

    int menu = 0, menutop = 0;
    if (max + 1 < maxshow)
    {
        maxshow = max + 1;
    }

    auto showCommonScrollMenu = [&]()
    {

        render.drawRectangle(render.surfaces().screen, x, y, w, maxshow * 22 + 6, 0, render.colColor(0xFF), 50);
        for (int i = menutop; i <= menutop + maxshow - 1 && i <= max; i++)
        {
            uint32_t col1 = (i == menu) ? render.colColor(0x64) : render.colColor(0x05);
            uint32_t col2 = (i == menu) ? render.colColor(0x66) : render.colColor(0x07);
            render.drawShadowText(menuString[i], x + 3, y + 3 + 22 * (i - menutop), col1, col2);
        }
    };
    auto showCommonScrollMenuLayer = render.layer(showCommonScrollMenu);
    render.requestFrame();

    auto finishCommonScrollMenu = [&](int result)
    {
        input.setKey(0);
        input.setButton(0);
        return result;
    };

    while (auto action = co_await input.nextAction())
    {
        switch (action->kind)
        {
        case UiActionKind::Navigate:
            if (!action->dy) break;
            menu = (menu + action->dy + max + 1) % (max + 1);
            menutop = std::clamp(menutop, std::max(0, menu - maxshow + 1), menu);
            render.requestFrame();
            break;
        case UiActionKind::PageSelection:
            menu = std::clamp(menu + action->dy * maxshow, 0, max);
            menutop = std::clamp(menutop + action->dy * maxshow, 0, std::max(0, max - maxshow + 1));
            render.requestFrame();
            break;
        case UiActionKind::Confirm:
            if (!action->fromPointer() ||
                (action->x >= x && action->x < x + w && action->y > y && action->y < y + max * 22 + 29))
                co_return finishCommonScrollMenu(menu);
            break;
        case UiActionKind::Cancel: co_return finishCommonScrollMenu(-1);
        case UiActionKind::PointerMove:
            if (action->x >= x && action->x < x + w && action->y > y && action->y < y + max * 22 + 29)
            {
                int selected = std::clamp((int(action->y) - y - 2) / 22 + menutop, 0, max);
                if (selected != menu) { menu = selected; render.requestFrame(); }
            }
            break;
        default: break;
        }
    }
    co_return finishCommonScrollMenu(-1);
}

UiTask<int> GuiMenus::commonGridMenu(int x, int y, int cols, int cellW, int maxShowRows, std::span<const std::string> menuString, std::span<const bool> disabled)
{
    const int maxItem = static_cast<int>(menuString.size()) - 1;

    if (maxItem < 0)
    {
        co_return -1;
    }
    int menu = 0, topRow = 0;
    int totalRows = (maxItem + cols) / cols;
    int areaW = cols * cellW + 1;
    int areaH = maxShowRows * 22 + 7;

    auto showGrid = [&]()
    {
        uint32_t col_gray1 = SDL_MapRGB(SDL_GetPixelFormatDetails(render.surfaces().screen->format), SDL_GetSurfacePalette(render.surfaces().screen), 120, 120, 120);
        uint32_t col_gray2 = SDL_MapRGB(SDL_GetPixelFormatDetails(render.surfaces().screen->format), SDL_GetSurfacePalette(render.surfaces().screen), 60, 60, 60);

        render.drawRectangle(render.surfaces().screen, x, y, cols * cellW, maxShowRows * 22 + 6, 0, render.colColor(255), 50);
        for (int r = 0; r < maxShowRows; r++)
        {
            for (int c = 0; c < cols; c++)
            {
                int idx = (topRow + r) * cols + c;
                if (idx > maxItem)
                {
                    continue;
                }
                if (static_cast<size_t>(idx) < disabled.size() && disabled[idx])
                {
                    render.drawShadowText(menuString[idx], x + 3 + c * cellW, y + 3 + 22 * r, col_gray1, col_gray2);
                }
                else if (idx == menu)
                {
                    render.drawShadowText(menuString[idx], x + 3 + c * cellW, y + 3 + 22 * r, render.colColor(0x64), render.colColor(0x66));
                }
                else
                {
                    render.drawShadowText(menuString[idx], x + 3 + c * cellW, y + 3 + 22 * r, render.colColor(0x5), render.colColor(0x7));
                }
            }
        }
    };
    auto showGridLayer = render.layer(showGrid);
    render.requestFrame();

    while (auto action = co_await input.nextAction())
    {
        switch (action->kind)
        {
        case UiActionKind::Navigate:
        case UiActionKind::PageSelection:
        {
            int previous = menu;
            const bool page = action->kind == UiActionKind::PageSelection;
            menu = std::clamp(menu + action->dx + action->dy * cols * (page ? maxShowRows : 1), 0, maxItem);
            if (page) topRow = std::clamp(topRow + action->dy * maxShowRows, 0, std::max(0, totalRows - maxShowRows));
            topRow = std::clamp(topRow, std::max(0, menu / cols - maxShowRows + 1), menu / cols);
            if (menu != previous) render.requestFrame();
            break;
        }
        case UiActionKind::Cancel:
            input.cleanKeyValue();
            co_return -1;
        case UiActionKind::Confirm:
            if (action->fromPointer() && (preferences.cellPhone == 1 || action->x < x || action->x >= x + cols * cellW || action->y < y || action->y >= y + areaH)) break;
            if (static_cast<size_t>(menu) < disabled.size() && disabled[menu]) break;
            input.cleanKeyValue();
            co_return menu;
        case UiActionKind::PointerMove:
            if (preferences.cellPhone != 1 && action->x >= x && action->x < x + cols * cellW && action->y >= y + 3 && action->y < y + areaH)
            {
                int hit = (topRow + (int(action->y) - y - 3) / 22) * cols + (int(action->x) - x) / cellW;
                if (hit >= 0 && hit <= maxItem && hit != menu) { menu = hit; render.requestFrame(); }
            }
            break;
        default: break;
        }
    }
    input.setKey(0);
    input.setButton(0);
    co_return -1;
}

// 严格按Pascal版: 返回team INDEX (0-5), 不是role编号
UiTask<int> GuiMenus::selectOneTeamMember(int x, int y, const std::string& str, int list1, int list2, int list3)
{
    std::string menuString[6];
    int amount = 0;
    for (int i = 0; i < 6; i++)
    {
        if (view.state.campaign.teamList[i] >= 0)
        {
            menuString[i] = cp950toutf8(view.state.campaign.roles[view.state.campaign.teamList[i]].Name, sizeof(view.state.campaign.roles[view.state.campaign.teamList[i]].Name));
            if (!str.empty())
            {
                char buf[32];
                snprintf(buf, sizeof(buf), str.c_str(), view.state.campaign.roles[view.state.campaign.teamList[i]].Data[list1], view.state.campaign.roles[view.state.campaign.teamList[i]].Data[list2], list3 >= 0 ? (int)view.state.campaign.roles[view.state.campaign.teamList[i]].Data[list3] : 0);
                // Pascal 在 CP950 编码下做 format('%-8s%4s', [Name, engstr])，
                // 中文字符在 CP950 中每个占 2 字节，此处需一致
                char nameBuf[11];
                memcpy(nameBuf, view.state.campaign.roles[view.state.campaign.teamList[i]].Name, 10);
                nameBuf[10] = '\0';
                char buf2[64];
                snprintf(buf2, sizeof(buf2), "%-8s%4s", nameBuf, buf);
                menuString[i] = cp950toutf8(buf2);
            }
            amount++;
        }
    }
    if (amount == 0)
    {
        co_return -1;
    }
    int w2 = 105;
    if (!str.empty())
    {
        // 计算额外宽度
        char buf[32];
        snprintf(buf, sizeof(buf), str.c_str(), 0, 0, 0);
        w2 = 105 + (int)strlen(buf) * 10 - 10;
    }
    co_return co_await commonMenu(x, y, w2, std::span{menuString}.first(static_cast<size_t>(amount)));
}

// 严格按Pascal版: 7项菜单(含传送), 循环选择
UiTask<void> GuiMenus::menuEsc()
{
    std::string menuStr[7];
    menuStr[0] = "醫療";
    menuStr[1] = "解毒";
    menuStr[2] = "物品";
    menuStr[3] = "狀態";
    menuStr[4] = mods::active(view).partyMenuLabel();
    menuStr[5] = "傳送";
    menuStr[6] = "系統";

    int i = 0;
    bool childOpen = false;
    auto parentLayer = render.layer([&]
        {
            if (childOpen)
            {
                showMenu(i);
            }
        });
    while (i >= 0)
    {
        childOpen = false;
        i = co_await commonMenu(27, 30, 46, menuStr, i);
        childOpen = true;
        switch (i)
        {
        case 0: co_await session.useGuiPartySkill(PartySkill::Medicine); break;
        case 1: co_await session.useGuiPartySkill(PartySkill::Detox); break;
        case 2:
        {
            for (int item = co_await selectGuiItem(); item >= 0; item = co_await selectGuiItem()) co_await session.useGuiItem(item);
            break;
        }
        case 5:
        {
            if (view.state.control.location == 0)
            {
                std::string transportMenu[] = { "地圖", "列表" };
                int i2 = co_await commonMenu(80, 30, 45, transportMenu);
                int i1 = 0;
                if (i2 == 0)
                {
                    i1 = co_await teleport();
                }
                else if (i2 == 1)
                {
                    i1 = co_await teleportByList();
                }

                render.requestFrame();
                if (i1 != 0)
                {
                    i = -1;
                    continue;
                }
            }
            else
            {
                auto noticeLayer = render.layer([&]
                    {
                        render.drawTextWithRectNoUpdate("子場景不可傳送!", 80, 30, 172, render.colColor(0x21), render.colColor(0x23));
                    });
                render.requestFrame();
                co_await waitAnyKey();
            }
            break;
        }
        case 6:
        {
            int i1 = co_await menuSystem();
            if (i1 >= 2)
            {
                i = -1;
                continue;
            }
            break;
        }
        case 4: co_await menuLeave(); break;
        case 3:
        {
            if (int statusEvent = mods::active(view).statusMenuEvent(); statusEvent >= 0)
            {
                owner.beginAction(InvokeScriptAction{statusEvent});
                while (hasAutomaticWork(view.state) || needsGameInput(view.state)) co_await session.driveGuiGameStep();

                render.requestFrame();
            }
            else
            {
                co_await menuStatus();
            }
            break;
        }
        }

        render.requestFrame();
        if (view.state.control.location == 3)
        {
            break;
        }
    }

    render.requestFrame();
    co_return;
}

void GuiMenus::showMenu(int menu)
{
    std::string word[7];
    word[0] = "醫療";
    word[1] = "解毒";
    word[2] = "物品";
    word[3] = "狀態";
    word[4] = mods::active(view).partyMenuLabel();
    word[5] = "傳送";
    word[6] = "系統";
    int max = 6;

    render.drawRectangle(render.surfaces().screen, 27, 30, 46, max * 22 + 28, 0, render.colColor(255), 50);
    for (int i = 0; i <= max; i++)
    {
        if (i == menu)
        {
            render.drawShadowText(word[i], 30, 32 + 22 * i, render.colColor(0x64), render.colColor(0x66));
        }
        else
        {
            render.drawShadowText(word[i], 30, 32 + 22 * i, render.colColor(0x5), render.colColor(0x7));
        }
    }
}

UiTask<int> GuiMenus::selectGuiItem()
{
    auto& sortById = sortInventoryById;
    int col = 14, row = 5;
    int x = 0, y = 0, atlu = 0;
    int w = col * 42 + 8;

    std::string menuString[7];
    int itemCount, xm, ym;

    switch (view.state.control.location)
    {
    case 0:
    case 1:
        itemCount = 7;
        menuString[0] = "全部物品";
        menuString[1] = "劇情物品";
        menuString[2] = "神兵寶甲";
        menuString[3] = "武功秘笈";
        menuString[4] = "靈丹妙藥";
        menuString[5] = "傷人暗器";
        menuString[6] = "整理物品";
        xm = 80;
        ym = 30;
        break;
    case 2:
        itemCount = 2;
        menuString[0] = "靈丹妙藥";
        menuString[1] = "傷人暗器";
        xm = 150;
        ym = 150;
        break;
    default:
        co_return -1;
    }

    int menu = 0;
    while (menu >= 0)
    {
        menu = co_await commonMenu(xm, ym, 87, std::span{menuString}.first(static_cast<size_t>(itemCount)), menu);

        int itemType = -1;
        switch (view.state.control.location)
        {
        case 0:
        case 1:
            if (menu == 0)
            {
                itemType = 100;
            }
            else if (menu > 0)
            {
                itemType = menu - 1;
            }
            break;
        case 2:
            if (menu >= 0)
            {
                itemType = menu + 3;
            }
            break;
        }

        if (menu < 0)
        {
            co_return -1;
        }

        if (menu == 6)
        {
            sortById = true;

            continue;
        }

        if (menu >= 0 && menu < 6)
        {
            auto itemSlots = inventorySlots(view.state, itemType);
            if (sortById)
                std::stable_sort(itemSlots.begin(), itemSlots.end(), [&](int first, int second) {
                    return view.state.campaign.inventory[first].Number < view.state.campaign.inventory[second].Number;
                });
            const int iamount = static_cast<int>(itemSlots.size());
            auto inventorySlotAt = [&](int index) {
                return index >= 0 && index < iamount ? itemSlots[index] : -1;
            };
            atlu = 0;
            x = 0;
            y = 0;

            // Lambda for ShowMenuItem
            auto showMenuItem = [&]()
            {
                int w2 = col * 42 + 8;

                render.drawRectangle(render.surfaces().screen, 110, 30, w2, 25, 0, render.colColor(255), 50);
                render.drawRectangle(render.surfaces().screen, 110, 60, w2, 25, 0, render.colColor(255), 50);
                render.drawRectangle(render.surfaces().screen, 110, 90, w2, 218, 0, render.colColor(255), 50);
                render.drawRectangle(render.surfaces().screen, 110, 313, w2, 25, 0, render.colColor(255), 50);

                for (int i12 = 0; i12 < row; i12++)
                {
                    for (int i22 = 0; i22 < col; i22++)
                    {
                        int idx = i12 * col + i22 + atlu;
                        if (idx >= 0 && inventorySlotAt(idx) >= 0 && inventorySlotAt(idx) < view.content.maxItemAmount)
                        {
                            int num = view.state.campaign.inventory[inventorySlotAt(idx)].Number;
                            if (num >= 0)
                            {
                                if (i12 == y && i22 == x)
                                {
                                    render.drawIPic(num, i22 * 42 + 115, i12 * 42 + 95, 0, 0, 0, 0);
                                }
                                else
                                {
                                    render.drawIPic(num, i22 * 42 + 115, i12 * 42 + 95, 0, 25, 0, 15);
                                }
                            }
                        }
                    }
                }

                int listnum2 = inventorySlotAt(y * col + x + atlu);
                int item2 = -1;
                if (listnum2 >= 0 && listnum2 < view.content.maxItemAmount)
                {
                    item2 = view.state.campaign.inventory[listnum2].Number;
                }

                if (listnum2 >= 0 && listnum2 < view.content.maxItemAmount && view.state.campaign.inventory[listnum2].Amount > 0)
                {
                    auto buf = std::format("{:5d}", view.state.campaign.inventory[listnum2].Amount);
                    render.drawEngShadowText(buf, 110 + w2 - 80, 32, render.colColor(0x64), render.colColor(0x66));

                    std::string itemName = cp950toutf8(view.state.campaign.items[item2].Name, sizeof(view.state.campaign.items[item2].Name));
                    render.drawShadowText(itemName, 110 + w2 / 2 - (int)drawLength(itemName) * 5, 32, render.colColor(0x21), render.colColor(0x23));

                    std::string intro = cp950toutf8(view.state.campaign.items[item2].Introduction, sizeof(view.state.campaign.items[item2].Introduction));
                    render.drawShadowText(intro, 110 + w2 / 2 - (int)drawLength(intro) * 5, 62, render.colColor(0x5), render.colColor(0x7));

                    std::string typeNames[] = { "劇情物品", "神兵寶甲", "武功秘笈", "靈丹妙藥", "傷人暗器" };
                    if (view.state.campaign.items[item2].ItemType >= 0 && view.state.campaign.items[item2].ItemType <= 4)
                    {
                        render.drawShadowText(typeNames[view.state.campaign.items[item2].ItemType], 117, 315, render.colColor(0x21), render.colColor(0x23));
                    }

                    if (view.state.campaign.items[item2].User >= 0)
                    {
                        render.drawShadowText("使用人：", 207, 315, render.colColor(0x21), render.colColor(0x23));
                        std::string userName = cp950toutf8(view.state.campaign.roles[view.state.campaign.items[item2].User].Name, sizeof(view.state.campaign.roles[view.state.campaign.items[item2].User].Name));
                        render.drawShadowText(userName, 297, 315, render.colColor(0x64), render.colColor(0x66));
                    }
                    if (item2 == view.content.compassId)
                    {
                        render.drawShadowText("你的位置：", 207, 315, render.colColor(0x21), render.colColor(0x23));
                        buf = std::format("{:3d}, {:3d}", view.state.exploration.worldY, view.state.exploration.worldX);
                        render.drawEngShadowText(buf, 317, 315, render.colColor(0x64), render.colColor(0x66));
                    }
                }

                // 显示物品属性
                if (item2 >= 0 && view.state.campaign.items[item2].ItemType > 0)
                {
                    std::string words22[] = { "生命", "生命", "中毒", "體力", "內力", "內力",
                        "內力", "攻擊", "輕功", "防禦", "醫療", "用毒",
                        "解毒", "抗毒", "拳掌", "御劍", "耍刀", "特殊",
                        "暗器", "武學", "品德", "左右", "帶毒" };
                    std::string words32[] = { "內力", "內力", "攻擊", "輕功", "用毒", "醫療",
                        "解毒", "拳掌", "御劍", "耍刀", "特殊", "暗器", "資質" };

                    int p22[23] = { 0 }, p32[13] = { 0 };
                    int len22 = 0, len32 = 0;

                    for (int i3 = 0; i3 <= 22; i3++)
                    {
                        if ((view.state.campaign.items[item2].*ItemEffects[i3].item) != 0 && i3 != 4)
                        {
                            p22[i3] = 1;
                            len22++;
                        }
                    }
                    if (view.state.campaign.items[item2].ChangeMPType == 2)
                    {
                        p22[4] = 1;
                        len22++;
                    }

                    for (int i3 = 0; i3 <= 12; i3++)
                    {
                        if (view.state.campaign.items[item2].Data[69 + i3] != 0 && i3 != 0)
                        {
                            p32[i3] = 1;
                            len32++;
                        }
                    }
                    if ((view.state.campaign.items[item2].NeedMPType == 0 || view.state.campaign.items[item2].NeedMPType == 1) && view.state.campaign.items[item2].ItemType != 3)
                    {
                        p32[0] = 1;
                        len32++;
                    }

                    int rows22 = (len22 + 5) / 6;
                    int rows32 = (len32 + 5) / 6;
                    bool hasOnlyPracRole = (view.state.campaign.items[item2].OnlyPracRole >= 0 && view.state.campaign.items[item2].OnlyPracRole < 2032);
                    int extraRows = hasOnlyPracRole ? 1 : 0;

                    if (len22 + len32 + extraRows > 0)
                    {
                        render.drawRectangle(render.surfaces().screen, 110, 344, w2, 20 * (rows22 + rows32 + extraRows) + 5, 0, render.colColor(255), 50);
                    }

                    int i12 = 0;
                    for (int i3 = 0; i3 <= 22; i3++)
                    {
                        if (p22[i3] == 1)
                        {
                            std::string buf2;
                            if (i3 == 4)
                            {
                                switch (view.state.campaign.items[item2].ChangeMPType)
                                {
                                case 0: buf2 = "    陰"; break;
                                case 1: buf2 = "    陽"; break;
                                case 2: buf2 = "  調和"; break;
                                }
                            }
                            else
                            {
                                buf2 = std::format("{:6d}", (view.state.campaign.items[item2].*ItemEffects[i3].item));
                            }
                            uint32_t c1, c2;
                            if (i3 == 0 || i3 == 5)
                            {
                                c1 = render.colColor(0x10);
                                c2 = render.colColor(0x13);
                            }
                            else
                            {
                                c1 = render.colColor(0x64);
                                c2 = render.colColor(0x66);
                            }
                            render.drawShadowText(words22[i3], 117 + (i12 % 6) * 95, i12 / 6 * 20 + 346, render.colColor(0x5), render.colColor(0x7));
                            render.drawShadowText(buf2, 137 + (i12 % 6) * 95, i12 / 6 * 20 + 346, c1, c2);
                            i12++;
                        }
                    }

                    i12 = 0;
                    for (int i3 = 0; i3 <= 12; i3++)
                    {
                        if (p32[i3] == 1)
                        {
                            std::string buf2;
                            if (i3 == 0)
                            {
                                switch (view.state.campaign.items[item2].NeedMPType)
                                {
                                case 0: buf2 = "    陰"; break;
                                case 1: buf2 = "    陽"; break;
                                case 2: buf2 = "  調和"; break;
                                }
                            }
                            else
                            {
                                buf2 = std::format("{:6d}", view.state.campaign.items[item2].Data[69 + i3]);
                            }
                            uint32_t c1, c2;
                            if (i3 == 1)
                            {
                                c1 = render.colColor(0x10);
                                c2 = render.colColor(0x13);
                            }
                            else
                            {
                                c1 = render.colColor(0x64);
                                c2 = render.colColor(0x66);
                            }
                            render.drawShadowText(words32[i3], 117 + (i12 % 6) * 95, (rows22 + i12 / 6) * 20 + 346, render.colColor(0x50), render.colColor(0x4E));
                            render.drawShadowText(buf2, 137 + (i12 % 6) * 95, (rows22 + i12 / 6) * 20 + 346, c1, c2);
                            i12++;
                        }
                    }

                    if (hasOnlyPracRole)
                    {
                        std::string roleName = cp950toutf8(view.state.campaign.roles[view.state.campaign.items[item2].OnlyPracRole].Name, sizeof(view.state.campaign.roles[view.state.campaign.items[item2].OnlyPracRole].Name));
                        int onlyRoleY = (rows22 + rows32) * 20 + 346;
                        render.drawShadowText("僅限修煉", 117, onlyRoleY, render.colColor(0x50), render.colColor(0x4E));
                        render.drawShadowText(roleName, 207, onlyRoleY, render.colColor(0x64), render.colColor(0x66));
                    }

                    // 如果可修炼出武功，显示武功名、10级威力、攻击范围
                    if (view.state.campaign.items[item2].Magic > 0 && view.state.campaign.items[item2].Magic < 999)
                    {
                        int mnum = view.state.campaign.items[item2].Magic;
                        std::string magicName = cp950toutf8(view.state.campaign.magics[mnum].Name, sizeof(view.state.campaign.magics[mnum].Name));
                        int atk10 = view.state.campaign.magics[mnum].Attack[9];
                        int areaType = view.state.campaign.magics[mnum].AttAreaType;
                        std::string areaStr;
                        switch (areaType)
                        {
                        case 0: areaStr = "點"; break;
                        case 1: areaStr = "線"; break;
                        case 2: areaStr = "十"; break;
                        case 3: areaStr = "面"; break;
                        default: areaStr = std::format("{}", areaType); break;
                        }
                        int magicY = (rows22 + rows32 + extraRows) * 20 + 346 + 5;
                        render.drawRectangle(render.surfaces().screen, 110, magicY, w2, 25, 0, render.colColor(255), 50);
                        render.drawShadowText("修炼", 117, magicY + 3, render.colColor(0x50), render.colColor(0x4E));
                        render.drawShadowText(magicName, 157, magicY + 3, render.colColor(0x21), render.colColor(0x23));
                        render.drawShadowText("威力", 317, magicY + 3, render.colColor(0x5), render.colColor(0x7));
                        render.drawShadowText(std::format("{}", atk10), 357, magicY + 3, render.colColor(0x64), render.colColor(0x66));
                        render.drawShadowText("經驗", 397, magicY + 3, render.colColor(0x5), render.colColor(0x7));
                        render.drawShadowText(std::format("{}", view.state.campaign.items[item2].NeedExp), 437, magicY + 3, render.colColor(0x64), render.colColor(0x66));
                        render.drawShadowText("範圍", 477, magicY + 3, render.colColor(0x5), render.colColor(0x7));
                        render.drawShadowText(areaStr, 517, magicY + 3, render.colColor(0x64), render.colColor(0x66));
                    }
                }

                drawItemFrame(x, y);
            };
            auto showMenuItemLayer = render.layer(showMenuItem);
            render.requestFrame();

            auto runItemMenu = [&]() -> UiTask<int>
            {
                while (auto action = co_await input.nextAction())
                {
                    switch (action->kind)
                    {
                    case UiActionKind::Navigate:
                    case UiActionKind::PageSelection:

                        if (action->kind == UiActionKind::Navigate && action->dy > 0)
                        {
                            y++;
                            if (y < 0)
                            {
                                y = 0;
                            }
                            if (y >= row)
                            {
                                if (inventorySlotAt(atlu + col * row) >= 0)
                                {
                                    atlu += col;
                                }
                                y = row - 1;
                            }
                            render.requestFrame();
                        }
                        if (action->kind == UiActionKind::Navigate && action->dy < 0)
                        {
                            y--;
                            if (y < 0)
                            {
                                y = 0;
                                if (atlu > 0)
                                {
                                    atlu -= col;
                                }
                            }
                            render.requestFrame();
                        }
                        if (action->kind == UiActionKind::PageSelection && action->dy > 0)
                        {
                            atlu = std::min(atlu + col * row, std::max(0, ((iamount - 1) / col - row + 1) * col));
                            if (y < 0)
                            {
                                y = 0;
                            }
                            if (inventorySlotAt(atlu + col * row) < 0 && iamount > col * row)
                            {
                                y = y - (iamount - atlu) / col - 1 + row;
                                atlu = (iamount / col - row + 1) * col;
                                if (y >= row)
                                {
                                    y = row - 1;
                                }
                            }
                            render.requestFrame();
                        }
                        if (action->kind == UiActionKind::PageSelection && action->dy < 0)
                        {
                            atlu -= col * row;
                            if (atlu < 0)
                            {
                                y += atlu / col;
                                atlu = 0;
                                if (y < 0)
                                {
                                    y = 0;
                                }
                            }
                            render.requestFrame();
                        }
                        if (action->kind == UiActionKind::Navigate && action->dx > 0)
                        {
                            x++;
                            if (x >= col)
                            {
                                x = 0;
                            }
                            render.requestFrame();
                        }
                        if (action->kind == UiActionKind::Navigate && action->dx < 0)
                        {
                            x--;
                            if (x < 0)
                            {
                                x = col - 1;
                            }
                            render.requestFrame();
                        }
                        break;

                    case UiActionKind::Cancel: co_return -1;
                    case UiActionKind::Confirm:
                    {
                        if (action->fromPointer())
                        {
                            if (preferences.cellPhone != 0 && !preferences.touchWalk) break;
                            if (action->x < 110 || action->x >= 110 + w || action->y <= 90 || action->y >= 308) break;
                        }
                        const int slot = inventorySlotAt(y * col + x + atlu);
                        co_return slot >= 0 ? view.state.campaign.inventory[slot].Number : -1;
                    }
                    case UiActionKind::PointerMove:
                        if (preferences.cellPhone != 0 && !preferences.touchWalk) break;
                        if (action->x >= 110 && action->x < 110 + w && action->y > 90 && action->y < 308)
                        {
                            const int nextX = std::clamp((int(action->x) - 115) / 42, 0, col - 1);
                            const int nextY = std::clamp((int(action->y) - 95) / 42, 0, row - 1);
                            if (x != nextX || y != nextY) { x = nextX; y = nextY; render.requestFrame(); }
                        }
                        break;
                    default: break;
                    }
                }
                co_return -1;
            };

            const int selected = co_await runItemMenu();
            if (selected >= 0) co_return selected;
        }

        if (view.state.control.location == 2)
        {
            break;
        }
        showMenu(2);
    }
    co_return -1;
}

void GuiMenus::drawItemFrame(int x, int y)
{
    render.drawRectangle(render.surfaces().screen, 116 + x * 42, 96 + y * 42, 39, 39, 0, render.colColor(255), 0);
}

UiTask<void> GuiMenus::menuLeave()
{
    std::string str = mods::active(view).partySelectionPrompt();
    auto promptLayer = render.layer([&]
        {
            render.drawTextWithRectNoUpdate(str, 80, 30, 132, render.colColor(0x21), render.colColor(0x23));
        });
    int menu = co_await selectOneTeamMember(80, 65, "%3d", 15, 0);
    if (menu >= 0)
    {
        const auto result = owner.dismiss(view.state.campaign.teamList[menu]);
        if (result.outcome.accepted) co_await session.driveGuiGameOperation();
        co_await session.playGuiGameEvents();
    }

    render.requestFrame();
    co_return;
}

} // namespace kysppc
