#include "kys_gui_menus.h"
#include "kys_content_io.h"
#include "kys_draw.h"
#include "kys_frontend.h"
#include "kys_gui_context.h"
#include "kys_gui_resources.h"
#include "kys_gui_utils.h"
#include "kys_main.h"
#include "kys_queries.h"
#include "kys_rules.h"
#include "mods/mod.h"
#include "rules/growth_state.h"
#include "INIReader.h"
#include "filefunc.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <format>
#include <stdexcept>

#ifdef __EMSCRIPTEN__
#include "kys_web.h"
#include <emscripten.h>
#endif

namespace kysppc
{

void GuiMenus::setModVersion()
{
    audio.configure(200, 300, 200);
    preferences.startMusic = 16;
    preferences.title = "All Heros in Kam Yung's Stories - Replicated Edition";
    preferences.openPicPosition = { -1, -1 };
    preferences.titlePosition.x = preferences.centerX - 320 + 275;
    preferences.titlePosition.y = preferences.centerY - 220 + 125;

    const auto defaults = mods::active(view).presentationDefaults();
    if (defaults.title) preferences.title = *defaults.title;
    if (defaults.titleX) preferences.titlePosition.x = *defaults.titleX;
    if (defaults.titleY) preferences.titlePosition.y = *defaults.titleY;
    if (defaults.startMusic) preferences.startMusic = *defaults.startMusic;
    audio.configure(defaults.musicCount, 300, 200);
}

void GuiMenus::readFiles()
{
    INIReaderNormal ini;
    ini.loadFile(view.content.appPath + "kysmod.ini");
    preferences.battleSpeed = ini.getInt("system", "BATTLE_SPEED", 10);
    preferences.walkSpeed = ini.getInt("system", "WALK_SPEED", 10);
    preferences.walkSpeed2 = ini.getInt("system", "WALK_SPEED2", preferences.walkSpeed);
    preferences.smooth = ini.getInt("system", "SMOOTH", 1);
    preferences.simple = ini.getInt("system", "SIMPLE", 1);
    preferences.volume = ini.getInt("music", "VOLUME", 30);
    preferences.soundVolume = ini.getInt("music", "VOLUMEWAV", 30);
    preferences.sound3D = ini.getInt("music", "SOUND3D", 1);
    preferences.worldAnimationEnabled = ini.getInt("system", "MMAPAMI", 1);
    preferences.showSubsceneName = ini.getInt("system", "SHOW_SUBSCENE_NAME", 0);
    preferences.showBattleHp = ini.getInt("system", "SHOW_BATTLE_HP", 1);
    preferences.fullscreen = ini.getInt("system", "FULLSCREEN", 0);
    preferences.chineseFontSize = ini.getInt("system", "CHINESE_FONT_SIZE", 20);
    preferences.englishFontSize = ini.getInt("system", "ENGLISH_FONT_SIZE", 19);
    preferences.nightEffect = ini.getInt("system", "NIGHT_EFFECT", 0);
    preferences.expandGround = ini.getInt("system", "EXPAND_GROUND", 0);
    preferences.wmp4Pic = ini.getInt("system", "WMP_4_PIC", 0);
    preferences.touchWalk = ini.getInt("system", "TOUCH_WALK", 1);
    preferences.rendererDriverIndex = ini.getInt("system", "RENDERER", 0);

    if (preferences.cellPhone != 0)
    {
        preferences.showVirtualKey = ini.getInt("system", "VirtualKey", 1);
        preferences.virtualCrossX = ini.getInt("system", "VirtualCrossX", 100);
        preferences.virtualCrossY = ini.getInt("system", "VirtualCrossY", 250);
        int w = preferences.centerX * 2, h = preferences.centerY * 2;
        preferences.virtualAx = ini.getInt("system", "VirtualAX", w - 200);
        preferences.virtualAy = ini.getInt("system", "VirtualAY", h - 100);
        preferences.virtualBx = ini.getInt("system", "VirtualBX", w - 100);
        preferences.virtualBy = ini.getInt("system", "VirtualBY", h - 200);

        render.loadVirtualKeys();
    }
    else
    {
        preferences.showVirtualKey = 0;
        preferences.touchWalk = 1;
    }

    render.loadInterfaceAssets();
}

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
    auto hit = [&](float px, float py)
    {
        if (px < x || px >= x + w || py <= y || py >= y + menuH) return -1;
        return std::clamp((int(py) - y - 2) / rowHeight, 0, max);
    };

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
        case UiActionKind::Confirm:
            if (action->fromPointer())
            {
                const int selected = hit(action->x, action->y);
                if (selected < 0) break;
                menu = selected;
            }
            co_return finishCommonMenu(menu);
        case UiActionKind::Cancel: co_return finishCommonMenu(-1);
        case UiActionKind::PointerMove:
            if (const int selected = hit(action->x, action->y); selected >= 0 && selected != menu)
            { menu = selected; render.requestFrame(); }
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
    auto hit = [&](float px, float py)
    {
        if (px < x || px >= x + w || py <= y || py >= y + 29) return -1;
        return std::clamp((int(px) - x - 2) / 50, 0, 1);
    };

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
            if (action->fromPointer())
            {
                const int selected = hit(action->x, action->y);
                if (selected < 0) break;
                menu = selected;
            }
            co_return finishCommonMenu2(menu);
        case UiActionKind::Cancel: co_return finishCommonMenu2(-1);
        case UiActionKind::PointerMove:
            if (const int selected = hit(action->x, action->y); selected >= 0 && selected != menu)
            { menu = selected; render.requestFrame(); }
            break;
        default: break;
        }
    }
    co_return finishCommonMenu2(-1);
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
    auto hit = [&](float px, float py)
    {
        if (preferences.cellPhone == 1 || px < x || px >= x + cols * cellW ||
            py < y + 3 || py >= y + 3 + maxShowRows * 22) return -1;
        const int item = (topRow + (int(py) - y - 3) / 22) * cols + (int(px) - x) / cellW;
        return item <= maxItem ? item : -1;
    };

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
            if (action->fromPointer())
            {
                const int selected = hit(action->x, action->y);
                if (selected < 0) break;
                if (selected != menu) { menu = selected; render.requestFrame(); }
            }
            if (static_cast<size_t>(menu) < disabled.size() && disabled[menu]) break;
            input.cleanKeyValue();
            co_return menu;
        case UiActionKind::PointerMove:
            if (const int selected = hit(action->x, action->y); selected >= 0 && selected != menu)
            { menu = selected; render.requestFrame(); }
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

UiTask<int> GuiMenus::waitAnyKey()
{
    co_return co_await key();
}

UiTask<int> GuiMenus::key()
{
    input.cleanKeyValue();
    while (co_await input.nextEvent())
    {
        if (auto key = input.releasedKey())
        {
            input.cleanKeyValue();
            co_return *key;
        }
    }
    co_return 0;
}

// ---- 行走（严格按Pascal版: 连续按键+速度加速+动画+鼠标寻路） ----

UiTask<void> GuiMenus::quitConfirm()
{
    // A second close request while the prompt is open exits immediately.
    if (preferences.exitGame == 0 || askingQuit)
    {
        requestQuit();
        co_return;
    }
    askingQuit = true;
    auto dimmer = render.layer([&]
        {
            render.drawRectangleWithoutFrame(render.surfaces().screen, 0, 0, render.screenWidth(), render.screenHeight(), 0, 50);
        });
    std::string menuStr[2] = { "取消", "確認" };
    if (co_await commonMenu(preferences.centerX * 2 - 50, 2, 45, menuStr) == 1)
    {
        requestQuit();
    }
    dimmer.hide();
    render.requestFrame();

    askingQuit = false;
    co_return;
}

std::string GuiMenus::settingsIniPath()
{
#ifdef __EMSCRIPTEN__
    // INIReader saves by replacing the destination, so write to the IDBFS
    // target rather than replacing the symlink at the packaged game path.
    return "/persist/kysmod.ini";
#else
    return view.content.appPath + "kysmod.ini";
#endif
}

void GuiMenus::saveToggleOptionToIni(const char* section, const char* key, int value)
{
    std::string filename = settingsIniPath();
    INIReaderNormal ini;
    if (ini.loadFile(filename) != 0)
    {
        return;
    }
    ini.setKey(section, key, std::to_string(value));
    ini.saveFile(filename);
}

void GuiMenus::saveOptionToIni(const char* section, const char* key, const std::string& value)
{
    std::string filename = settingsIniPath();
    INIReaderNormal ini;
    if (ini.loadFile(filename) != 0)
    {
        return;
    }
    ini.setKey(section, key, value);
    ini.saveFile(filename);
}

void GuiMenus::saveSystemToggleSettings()
{
    saveToggleOptionToIni("system", "SIMPLE", preferences.simple);
    saveToggleOptionToIni("system", "FULLSCREEN", preferences.fullscreen);
    saveToggleOptionToIni("system", "SEMIREAL", view.state.campaign.semiRealTime);
    saveToggleOptionToIni("system", "TOUCH_WALK", preferences.touchWalk);
    saveToggleOptionToIni("constant", "MAX_ADD_PRO", view.state.campaign.maxAddPro);
    saveToggleOptionToIni("system", "SHOW_SUBSCENE_NAME", preferences.showSubsceneName);
    saveToggleOptionToIni("system", "SHOW_BATTLE_HP", preferences.showBattleHp);
    saveToggleOptionToIni("system", "WMP_4_PIC", preferences.wmp4Pic);
    saveToggleOptionToIni("system", "EXPAND_GROUND", preferences.expandGround);
}

std::string GuiMenus::growthSettingLabel()
{
    switch (getGrowthMode(view))
    {
    case GrowthMode::Original: return "原版";
    case GrowthMode::FixedRandom: return "固定隨機";
    case GrowthMode::Average: return "平均";
    case GrowthMode::Maximum: return getGrowthMaxPriority(view) == GrowthMaxPriority::Stats ? "最大三維" : "最大內力";
    }
    return "";
}

UiTask<void> GuiMenus::menuGrowthSettings(const SDL_Rect& parent)
{
    const int x = parent.x + parent.w + 7, y = parent.y;
    const int width = std::min(390, render.screenWidth() - x - 10);
    constexpr int rowHeight = 48;
    const int priorityY = 52 + 4 * rowHeight + 8;
    const int height = std::max(parent.h, priorityY + 122);
    const SDL_Rect panel = { x, y, width, height };
    const std::string names[] = { "原版隨機", "固定隨機", "平均成長", "最大成長" };
    const std::string descriptions[] = {
        "連升共用抽籤，可讀檔重抽。",
        "逐級隨機，讀檔不會重抽。",
        "各項取平均，符合條件的能力 +1。",
        "生命與能力最高，三維、內力擇一。"
    };
    const uint32_t disabledColor = SDL_MapSurfaceRGB(render.surfaces().screen, 110, 110, 110);
    const uint32_t descriptionColor = SDL_MapSurfaceRGB(render.surfaces().screen, 195, 195, 185);
    const uint32_t shadowColor = SDL_MapSurfaceRGB(render.surfaces().screen, 0, 0, 0);
    SDL_Rect targets[7];
    for (int i = 0; i < 4; ++i) targets[i] = { x + 8, y + 52 + i * rowHeight, width - 16, rowHeight - 2 };
    targets[4] = { x + 8, y + priorityY + 24, width - 16, 28 };
    targets[5] = { x + 8, y + priorityY + 56, width - 16, 28 };
    targets[6] = { x + 8, y + height - 31, 88, 25 };
    int selected = static_cast<int>(getGrowthMode(view));
    auto enabled = [&](int index)
    {
        return index < 4 || index == 6 || getGrowthMode(view) == GrowthMode::Maximum;
    };
    auto draw = [&]()
    {
        render.drawRectangle(render.surfaces().screen, x, y, width - 1, height - 1, 0, render.colColor(0xFF), 75);
        render.drawShadowText("升級成長", x + 12, y + 4, render.colColor(0x64), render.colColor(0x66));
        render.drawShadowText("戰鬥隨機不變", x + 12, y + 27, descriptionColor, shadowColor);
        for (int i = 0; i < 7; ++i)
        {
            const auto& rect = targets[i];
            bool active = i < 4 ? i == static_cast<int>(getGrowthMode(view)) :
                i < 6 ? i - 4 == static_cast<int>(getGrowthMaxPriority(view)) : false;
            uint32_t frame = !enabled(i) ? disabledColor : render.colColor(i == selected ? 0x64 : 0x07);
            if (i == selected || i >= 4)
                render.drawRectangle(render.surfaces().screen, rect.x, rect.y, rect.w - 1, rect.h - 1, 0, frame, 55);
            uint32_t text = !enabled(i) ? disabledColor : render.colColor(active || i == selected ? 0x64 : 0x05);
            if (i < 4)
            {
                render.drawShadowText(active ? "[x]" : "[ ]", rect.x + 4, rect.y, text, render.colColor(0x07));
                render.drawShadowText(names[i], rect.x + 42, rect.y, text, render.colColor(0x07));
                if (active) render.drawShadowText("使用中", rect.x + rect.w - 64, rect.y, text, render.colColor(0x07));
                render.drawShadowText(descriptions[i], rect.x + 4, rect.y + 21, descriptionColor, shadowColor);
            }
            else if (i < 6)
            {
                render.drawShadowText(active ? "[x]" : "[ ]", rect.x + 4, rect.y + 3, text, shadowColor);
                render.drawShadowText(i == 4 ? "三維高、內力低" : "內力高、三維低", rect.x + 42, rect.y + 3, text, shadowColor);
            }
            else render.drawShadowText("< 返回", rect.x + 8, rect.y + 2, text, render.colColor(0x07));
        }
        render.drawShadowText("最大檔取捨", x + 12, y + priorityY, render.colColor(0x05), render.colColor(0x07));
        render.drawShadowText("僅最大檔生效", x + width - 132, y + priorityY, descriptionColor, shadowColor);
        render.drawShadowText("選擇即保存", x + width - 112, y + height - 29, descriptionColor, shadowColor);

    };
    auto growthLayer = render.layer(draw);
    auto hit = [&](float px, float py)
    {
        int mx = int(px), my = int(py);
        for (int i = 0; i < 7; ++i)
        {
            const auto& rect = targets[i];
            if (enabled(i) && mx >= rect.x && mx < rect.x + rect.w && my >= rect.y && my < rect.y + rect.h) return i;
        }
        return -1;
    };
    render.requestFrame();
    const UiBindings controls{.leftCancels = true};
    while (auto action = co_await input.nextAction(controls))
    {
        bool activate = false, close = false;
        switch (action->kind)
        {
        case UiActionKind::Navigate:
            if (!action->dy) continue;
            do { selected = (selected + action->dy + 7) % 7; } while (!enabled(selected));
            break;
        case UiActionKind::Cancel: close = true; break;
        case UiActionKind::Confirm:
            if (!action->fromPointer()) { activate = true; break; }
            if (action->x >= parent.x && action->x < parent.x + parent.w && action->y >= parent.y && action->y < parent.y + parent.h)
            {
                // Replay the original pointer event to the parent after closing.
                input.push();
                close = true;
            }
            else
            {
                int index = hit(action->x, action->y);
                if (index < 0) continue;
                selected = index;
                activate = true;
            }
            break;
        case UiActionKind::PointerMove:
        {
            int index = hit(action->x, action->y);
            if (index < 0 || index == selected) continue;
            selected = index;
            break;
        }
        default: continue;
        }
        if (close || (activate && selected == 6)) break;
        if (activate)
        {
            if (selected < 4) owner.beginAction(ChangeGameSettingAction{GameSetting::GrowthMode, selected});
            else owner.beginAction(ChangeGameSettingAction{GameSetting::GrowthPriority, selected - 4});
            saveOptionToIni("rules", "growth_mode", growthModeName(getGrowthMode(view)));
            saveOptionToIni("rules", "growth_max_priority", growthMaxPriorityName(getGrowthMaxPriority(view)));
        }
        render.requestFrame();
    }
    input.setKey(0);
    input.setButton(0);
    growthLayer.hide();
    render.requestFrame();
    co_return;
}

UiTask<void> GuiMenus::menuSettings()
{
    constexpr int settingsMenuX = 133;
    constexpr int settingsMenuY = 30;
    constexpr int settingsMenuW = 260;
    constexpr int settingsMenuMax = 16;
    constexpr int settingsMenuH = settingsMenuMax * 22 + 29;

    auto clampSetting = [](int value, int minValue, int maxValue)
    {
        if (value < minValue)
        {
            return minValue;
        }
        if (value > maxValue)
        {
            return maxValue;
        }
        return value;
    };

    auto saveIntegerSetting = [&](const char* section, const char* key, int value)
    {
        saveOptionToIni(section, key, std::to_string(value));
    };

    auto isNumericSetting = [](int menu)
    {
        return menu >= 0 && menu <= 5;
    };

    auto formatNumericState = [](int value)
    {
        return std::format("<{:3}>", value);
    };

    auto adjustNumericSetting = [&](int menu, int delta)
    {
        switch (menu)
        {
        case 0:
            preferences.walkSpeed = clampSetting(preferences.walkSpeed + delta, 0, 100);
            saveIntegerSetting("system", "WALK_SPEED", preferences.walkSpeed);
            return true;
        case 1:
            preferences.walkSpeed2 = clampSetting(preferences.walkSpeed2 + delta, 0, 100);
            saveIntegerSetting("system", "WALK_SPEED2", preferences.walkSpeed2);
            return true;
        case 2:
            preferences.battleSpeed = clampSetting(preferences.battleSpeed + delta, 0, 100);
            saveIntegerSetting("system", "BATTLE_SPEED", preferences.battleSpeed);
            return true;
        case 3:
            preferences.volume = clampSetting(preferences.volume + delta, 0, 100);
            saveIntegerSetting("music", "VOLUME", preferences.volume);
            audio.setVolume(preferences.volume, preferences.soundVolume);
            return true;
        case 4:
            preferences.soundVolume = clampSetting(preferences.soundVolume + delta, 0, 100);
            saveIntegerSetting("music", "VOLUMEWAV", preferences.soundVolume);
            audio.setVolume(preferences.volume, preferences.soundVolume);
            return true;
        case 5:
            owner.beginAction(ChangeGameSettingAction{GameSetting::ExperienceRate, clampSetting((int)std::lround(view.state.campaign.expRate) + delta, 1, 100)});
            saveOptionToIni("system", "EXP_RATE", std::to_string((int)std::lround(view.state.campaign.expRate)));
            return true;
        default:
            return false;
        }
    };


    auto showSettingsMenu = [&](int menu)
    {
        render.drawRectangle(render.surfaces().screen, settingsMenuX, settingsMenuY, settingsMenuW, settingsMenuMax * 22 + 28, 0, render.colColor(0xFF), 50);

        const std::string labels[17] = {
            "地圖延時", "場景延時", "戰鬥延時", "音樂音量", "音效音量", "經驗倍率",
            "簡繁體", "全屏", "半即時", "觸摸行走", "戰鬥顯示血條", hasConfigurableGrowth(view) ? "升級成長" : "升級屬性固定", "顯示場景名", "WMP四向圖", "擴展地面", "畫面風格", "返回"
        };
        const std::string states[16] = {
            formatNumericState(preferences.walkSpeed),
            formatNumericState(preferences.walkSpeed2),
            formatNumericState(preferences.battleSpeed),
            formatNumericState(preferences.volume),
            formatNumericState(preferences.soundVolume),
            formatNumericState((int)std::lround(view.state.campaign.expRate)),
            preferences.simple ? "简體" : "繁體",
            preferences.fullscreen ? "打開" : "關閉",
            view.state.campaign.semiRealTime ? "打開" : "關閉",
            preferences.touchWalk ? "打開" : "關閉",
            preferences.showBattleHp ? "打開" : "關閉",
            hasConfigurableGrowth(view) ? growthSettingLabel() : view.state.campaign.maxAddPro ? "打開" : "關閉",
            preferences.showSubsceneName ? "打開" : "關閉",
            preferences.wmp4Pic ? "打開" : "關閉",
            preferences.expandGround ? "打開" : "關閉",
            preferences.smooth == 0 ? "銳利" : "平滑"
        };
        const int stateRight = settingsMenuX + settingsMenuW - 10;

        for (int row = 0; row <= settingsMenuMax; row++)
        {
            uint32_t col1 = (row == menu) ? render.colColor(0x64) : render.colColor(0x05);
            uint32_t col2 = (row == menu) ? render.colColor(0x66) : render.colColor(0x07);
            int y = settingsMenuY + 2 + 22 * row;
            render.drawShadowText(labels[row], settingsMenuX + 3, y, col1, col2);
            if (row < settingsMenuMax)
            {
                const bool submenu = row == 11 && hasConfigurableGrowth(view);
                int stateX = stateRight - drawLength(states[row]) * 10 - (submenu ? 16 : 0);
                render.drawShadowText(states[row], stateX, y, col1, col2);
                if (submenu) render.drawShadowText(">", stateRight - 10, y, col1, col2);
            }
        }

    };

    int i = 0;
    auto settingsLayer = render.layer([&]
        {
            showSettingsMenu(i);
        });
    render.requestFrame();
    while (auto action = co_await input.nextAction())
    {
        bool activate = false;
        switch (action->kind)
        {
        case UiActionKind::Navigate:
            if (action->dy) i = (i + action->dy + settingsMenuMax + 1) % (settingsMenuMax + 1);
            else if (!adjustNumericSetting(i, action->dx) && action->dx > 0 && i == 11 && hasConfigurableGrowth(view) && !action->repeat)
                activate = true;
            render.requestFrame();
            break;
        case UiActionKind::Cancel: i = -1; break;
        case UiActionKind::Confirm:
            if (!action->fromPointer()) { activate = true; break; }
            if (action->x <= settingsMenuX || action->x >= settingsMenuX + settingsMenuW || action->y <= settingsMenuY || action->y >= settingsMenuY + settingsMenuH) continue;
            i = std::clamp((int(action->y) - settingsMenuY - 2) / 22, 0, settingsMenuMax);
            render.requestFrame();
            if (isNumericSetting(i))
            {
                const int stateX = settingsMenuX + settingsMenuW - 60;
                if (action->x >= stateX && action->x < stateX + 10) adjustNumericSetting(i, -1);
                else if (action->x >= stateX + 40 && action->x < stateX + 50) adjustNumericSetting(i, 1);
            }
            else activate = true;
            break;
        case UiActionKind::PointerMove:
            if (action->x >= settingsMenuX && action->x < settingsMenuX + settingsMenuW && action->y > settingsMenuY && action->y < settingsMenuY + settingsMenuH)
            {
                int next = std::clamp((int(action->y) - settingsMenuY - 2) / 22, 0, settingsMenuMax);
                if (next != i) { i = next; render.requestFrame(); }
            }
            continue;
        default: continue;
        }

        if (i < 0)
        {
            break;
        }

        if (!activate)
        {
            input.setKey(0);
            input.setButton(0);
            continue;
        }

        switch (i)
        {
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
            break;
        case 6:
            preferences.simple = 1 - preferences.simple;
            saveSystemToggleSettings();
            break;
        case 7:
            render.switchFullscreen();
            saveSystemToggleSettings();
            break;
        case 8:
            owner.beginAction(ChangeGameSettingAction{GameSetting::ProgressBattle, 1 - view.state.campaign.semiRealTime});
            saveSystemToggleSettings();
            break;
        case 9:
            preferences.touchWalk = 1 - preferences.touchWalk;
            saveSystemToggleSettings();
            break;
        case 10:
            preferences.showBattleHp = 1 - preferences.showBattleHp;
            saveSystemToggleSettings();
            break;
        case 11:
            if (hasConfigurableGrowth(view))
            {
                const SDL_Rect parent = { settingsMenuX, settingsMenuY, settingsMenuW, settingsMenuH };
                co_await menuGrowthSettings(parent);
            }
            else
            {
                owner.beginAction(ChangeGameSettingAction{GameSetting::MaximumGrowth, 1 - view.state.campaign.maxAddPro});
                saveSystemToggleSettings();
            }
            break;
        case 12:
            preferences.showSubsceneName = 1 - preferences.showSubsceneName;
            saveSystemToggleSettings();
            break;
        case 13:
            preferences.wmp4Pic = 1 - preferences.wmp4Pic;
            saveSystemToggleSettings();
            break;
        case 14:
            preferences.expandGround = 1 - preferences.expandGround;
            saveSystemToggleSettings();
            if (view.state.control.location == 1)
            {
                render.initialScene();
            }
            else if (view.state.control.location == 2)
            {
                render.initialBFieldImage();
            }

            break;
        case 15:
            preferences.smooth = preferences.smooth == 0 ? 2 : 0;
            saveIntegerSetting("system", "SMOOTH", preferences.smooth);
            render.applyRenderScale();
            break;
        case 16:
            i = -1;
            break;
        }

        if (i < 0)
        {
            break;
        }
        render.requestFrame();

        input.setKey(0);
        input.setButton(0);
    }

    settingsLayer.hide();
    render.requestFrame();
    co_return;
}

UiTask<void> GuiMenus::menuStatus()
{
    render.requestFrame();

    if (view.state.control.location == 2)
    {
        const GuiBattleAim request{0, view.state.battle.battleCursorX, view.state.battle.battleCursorY, 32, 0, 0,
            buildBattleSelection(view.state, 0, BattleSelectionMode::Occupied, 32)};
        const auto aim = co_await selectGuiBattleAim(request);
        if (aim.accepted)
        {
            const int actor = view.state.battle.battleField[2][aim.x][aim.y];
            if (actor >= 0 && actor < view.state.battle.battleRoleCount)
            {
                auto statusLayer = render.layer([&]
                    {
                        showStatus(view.state.battle.battleRoles[actor].rnum);
                    });
                render.requestFrame();
                co_await waitAnyKey();
            }
        }
    }
    else
    {
        std::string str = "查看隊員狀態";
        std::string menuStr[6];
        int amount = 0;
        for (int i = 0; i < 6; i++)
        {
            if (view.state.campaign.teamList[i] >= 0)
            {
                menuStr[i] = cp950toutf8(view.state.campaign.roles[view.state.campaign.teamList[i]].Name, sizeof(view.state.campaign.roles[view.state.campaign.teamList[i]].Name));
                amount++;
            }
        }
        auto promptLayer = render.layer([&]
            {
                render.drawTextWithRectNoUpdate(str, 10, 30, 132, render.colColor(0x21), render.colColor(0x23));
            });
        co_await commonMenu(10, 65, 85, std::span{menuStr}.first(static_cast<size_t>(amount)), 0, [this](int selected) { showStatusByTeam(selected); });
    }

    render.requestFrame();
    co_return;
}

void GuiMenus::showStatusByTeam(int tnum)
{
    if (tnum < 0 || tnum >= 6)
    {
        return;
    }
    if (view.state.campaign.teamList[tnum] >= 0)
    {
        showStatus(view.state.campaign.teamList[tnum]);
    }
}

void GuiMenus::showStatus(int rnum)
{
    showStatus(rnum, 97, 65);
}

void GuiMenus::showStatus(int rnum, int x, int y)
{
    showStatus(rnum, view.state.campaign.roles[rnum], x, y);
}

void GuiMenus::showStatus(int rnum, const TRole& role, int x, int y)
{

    std::string strs[22];
    strs[0] = "等級";
    strs[1] = "生命";
    strs[2] = "內力";
    strs[3] = "體力";
    strs[4] = "經驗";
    strs[5] = "升級";
    strs[6] = "攻擊";
    strs[7] = "防禦";
    strs[8] = "輕功";
    strs[9] = "醫療能力";
    strs[10] = "用毒能力";
    strs[11] = "解毒能力";
    strs[12] = "拳掌功夫";
    strs[13] = "御劍能力";
    strs[14] = "耍刀技巧";
    strs[15] = "特殊兵器";
    strs[16] = "暗器技巧";
    strs[17] = "裝備物品";
    strs[18] = "修煉物品";
    strs[19] = "所會武功";
    strs[20] = "受傷";
    strs[21] = "中毒";

    mods::active(view).customizeStatusLabels(strs);


    render.drawRectangle(render.surfaces().screen, x, y, 545, 315, 0, render.colColor(255), 50);

    render.drawHeadPic(role.HeadNum, x + 60, y + 80);
    std::string recordName = cp950toutf8(role.Name, sizeof(role.Name));
    render.drawShadowText(recordName, x + 88 - drawLength(recordName) * 5, y + 85, render.colColor(0x66), render.colColor(0x63));

    for (int i = 0; i <= 5; i++)
    {
        render.drawShadowText(strs[i], x + 10, y + 110 + 21 * i, render.colColor(0x21), render.colColor(0x23));
    }
    for (int i = 6; i <= 16; i++)
    {
        render.drawShadowText(strs[i], x + 170, y + 5 + 21 * (i - 6), render.colColor(0x64), render.colColor(0x66));
    }
    render.drawShadowText(strs[19], x + 335, y + 5, render.colColor(0x21), render.colColor(0x23));

    int addatk = 0, adddef = 0, addspeed = 0;
    if (role.Equip[0] >= 0)
    {
        addatk += view.state.campaign.items[role.Equip[0]].AddAttack;
        adddef += view.state.campaign.items[role.Equip[0]].AddDefence;
        addspeed += view.state.campaign.items[role.Equip[0]].AddSpeed;
    }
    if (role.Equip[1] >= 0)
    {
        addatk += view.state.campaign.items[role.Equip[1]].AddAttack;
        adddef += view.state.campaign.items[role.Equip[1]].AddDefence;
        addspeed += view.state.campaign.items[role.Equip[1]].AddSpeed;
    }

    std::string buf;
    // 右列属性值
    buf = std::format("{:4d}", role.Attack + addatk);
    render.drawEngShadowText(buf, x + 260, y + 5 + 21 * 0, render.colColor(0x5), render.colColor(0x7));
    buf = std::format("{:4d}", role.Defence + adddef);
    render.drawEngShadowText(buf, x + 260, y + 5 + 21 * 1, render.colColor(0x5), render.colColor(0x7));
    buf = std::format("{:4d}", role.Speed + addspeed);
    render.drawEngShadowText(buf, x + 260, y + 5 + 21 * 2, render.colColor(0x5), render.colColor(0x7));
    // 医疗~暗器
    int16_t TRole::*pdata[] = { &TRole::Attack, &TRole::Defence, &TRole::Speed, &TRole::Medicine, &TRole::UsePoi, &TRole::MedPoi, &TRole::Fist, &TRole::Sword, &TRole::Knife, &TRole::Unusual, &TRole::HidWeapon };
    for (int i = 0; i < 11; i++)
    {
        if (i < 3)
        {
            continue;    // 攻防轻功已画
        }
        buf = std::format("{:4d}", role.*pdata[i]);
        render.drawEngShadowText(buf, x + 260, y + 5 + 21 * i, render.colColor(0x5), render.colColor(0x7));
    }

    // 左列属性值
    buf = std::format("{:4d}", role.Level);
    render.drawEngShadowText(buf, x + 90, y + 110, render.colColor(0x5), render.colColor(0x7));

    // 生命 - 受伤程度影响CurrentHP颜色
    uint32_t color1, color2;
    if (role.Hurt >= 67)
    {
        color1 = render.colColor(0x14);
        color2 = render.colColor(0x16);
    }
    else if (role.Hurt >= 34)
    {
        color1 = render.colColor(0xE);
        color2 = render.colColor(0x10);
    }
    else
    {
        color1 = render.colColor(0x7);
        color2 = render.colColor(0x5);
    }
    buf = std::format("{:4d}", role.CurrentHP);
    render.drawEngShadowText(buf, x + 60, y + 131, color1, color2);
    render.drawEngShadowText("/", x + 100, y + 131, render.colColor(0x64), render.colColor(0x66));
    // MaxHP - 中毒程度影响颜色
    if (role.Poison >= 67)
    {
        color1 = render.colColor(0x35);
        color2 = render.colColor(0x37);
    }
    else if (role.Poison >= 34)
    {
        color1 = render.colColor(0x30);
        color2 = render.colColor(0x32);
    }
    else
    {
        color1 = render.colColor(0x21);
        color2 = render.colColor(0x23);
    }
    buf = std::format("{:4d}", role.MaxHP);
    render.drawEngShadowText(buf, x + 110, y + 131, color1, color2);

    // 内力 - 依据内力性质使用颜色
    if (role.MPType == 0)
    {
        color1 = render.colColor(0x50);
        color2 = render.colColor(0x4E);
    }
    else if (role.MPType == 1)
    {
        color1 = render.colColor(0x5);
        color2 = render.colColor(0x7);
    }
    else
    {
        color1 = render.colColor(0x64);
        color2 = render.colColor(0x66);
    }
    buf = std::format("{:4d}/{:4d}", role.CurrentMP, role.MaxMP);
    render.drawEngShadowText(buf, x + 60, y + 152, color1, color2);

    // 体力/上限
    buf = std::format("{:4d}/{:4d}", role.PhyPower, view.content.maxPhysicalPower);
    render.drawEngShadowText(buf, x + 60, y + 173, render.colColor(0x5), render.colColor(0x7));

    // 经验
    buf = std::format("{:5d}", (uint16_t)role.Exp);
    render.drawEngShadowText(buf, x + 100, y + 194, render.colColor(0x5), render.colColor(0x7));
    // 升级所需经验
    if (nextLevelExperience(view, role) >= 0)
    {
        buf = std::format("{:5d}", nextLevelExperience(view, role));
    }
    else
    {
        buf = "    -";
    }
    render.drawEngShadowText(buf, x + 100, y + 215, render.colColor(0x5), render.colColor(0x7));

    // 武功列表
    for (int i = 0; i < 10; i++)
    {
        if (role.Magic[i] > 0 && role.Magic[i] < 999)
        {
            int mnum = role.Magic[i];
            int levelIdx = role.MagLevel[i] / 100;    // 0-based index
            std::string mname = cp950toutf8(view.state.campaign.magics[mnum].Name, sizeof(view.state.campaign.magics[mnum].Name));
            render.drawShadowText(mname, x + 335, y + 26 + 21 * i, render.colColor(0x5), render.colColor(0x7));
            buf = std::format("{:2d}", levelIdx + 1);
            render.drawEngShadowText(buf, x + 462, y + 26 + 21 * i, render.colColor(0x64), render.colColor(0x66));
            int curPower = view.state.campaign.magics[mnum].Attack[levelIdx];
            buf = std::format("{:4d}", curPower);
            render.drawEngShadowText(buf, x + 482, y + 26 + 21 * i, render.colColor(0x5), render.colColor(0x7));
            int areaType = view.state.campaign.magics[mnum].AttAreaType;
            const char* areaStr = (areaType == 0) ? "點" : (areaType == 1) ? "線" :
                (areaType == 2)                                            ? "十" :
                (areaType == 3)                                            ? "面" :
                                                                             "?";
            render.drawShadowText(areaStr, x + 522, y + 26 + 21 * i, render.colColor(0x50), render.colColor(0x4E));
        }
    }

    // 装备物品 / 修炼物品
    render.drawShadowText(strs[17], x + 170, y + 240, render.colColor(0x21), render.colColor(0x23));
    render.drawShadowText(strs[18], x + 335, y + 240, render.colColor(0x21), render.colColor(0x23));
    if (role.Equip[0] >= 0)
    {
        render.drawBig5ShadowText(view.state.campaign.items[role.Equip[0]].Name, x + 180, y + 261, render.colColor(0x5), render.colColor(0x7));
    }
    if (role.Equip[1] >= 0)
    {
        render.drawBig5ShadowText(view.state.campaign.items[role.Equip[1]].Name, x + 180, y + 282, render.colColor(0x5), render.colColor(0x7));
    }

    // 修炼秘笈
    if (role.PracticeBook >= 0)
    {
        int mlevel = 1;
        int magicnum = view.state.campaign.items[role.PracticeBook].Magic;
        if (magicnum > 0)
        {
            for (int i = 0; i < 10; i++)
            {
                if (role.Magic[i] == magicnum)
                {
                    mlevel = role.MagLevel[i] / 100 + 1;
                    break;
                }
            }
        }
        int needexp = mlevel * view.state.campaign.items[role.PracticeBook].NeedExp * (7 - role.Aptitude / 15);
        render.drawBig5ShadowText(view.state.campaign.items[role.PracticeBook].Name, x + 345, y + 261, render.colColor(0x5), render.colColor(0x7));
        if (mlevel == 10)
        {
            buf = std::format("{:5d}/=", (uint16_t)role.ExpForBook);
        }
        else
        {
            buf = std::format("{:5d}/{:5d}", (uint16_t)role.ExpForBook, needexp);
        }
        render.drawEngShadowText(buf, x + 352, y + 282, render.colColor(0x64), render.colColor(0x66));
    }

    // 隐藏属性右侧小框
    {
        int hx = x + 550;
        int hy = y;
        render.drawRectangle(render.surfaces().screen, hx, hy, 140, 292, 0, render.colColor(255), 50);
        render.drawShadowText("隱藏屬性", hx + 5, hy + 5, render.colColor(0x21), render.colColor(0x23));

        struct
        {
            const char* label;
            int val;
            uint32_t c1;
            uint32_t c2;
        } hiddenAttrs[] = {
            { "序號", rnum, render.colColor(0x64), render.colColor(0x66) },
            { "受傷", role.Hurt, render.colColor(0x10), render.colColor(0x13) },
            { "中毒", role.Poison, render.colColor(0x35), render.colColor(0x37) },
            { "抗毒", role.DefPoi, render.colColor(0x5), render.colColor(0x7) },
            { "攻擊帶毒", role.AttPoi, render.colColor(0x35), render.colColor(0x37) },
            { "資質", role.Aptitude, render.colColor(0x64), render.colColor(0x66) },
            { "學識", role.Knowledge, render.colColor(0x64), render.colColor(0x66) },
            { "體質", role.IncLife, render.colColor(0x64), render.colColor(0x66) },
            { "左右互博", role.AttTwice, render.colColor(0x64), render.colColor(0x66) },
            { "道德", role.Ethics, render.colColor(0x21), render.colColor(0x23) },
            { "聲望", role.Repute, render.colColor(0x21), render.colColor(0x23) },
        };

        constexpr int hiddenAttrCount = sizeof(hiddenAttrs) / sizeof(hiddenAttrs[0]);
        for (int i = 0; i < hiddenAttrCount; i++)
        {
            render.drawShadowText(hiddenAttrs[i].label, hx + 5, hy + 30 + 21 * i, render.colColor(0x64), render.colColor(0x66));
            buf = std::format("{:4d}", hiddenAttrs[i].val);
            render.drawEngShadowText(buf, hx + 80, hy + 30 + 21 * i, hiddenAttrs[i].c1, hiddenAttrs[i].c2);
        }

        const char* sexText = "男";
        if (role.Sexual == 1)
        {
            sexText = "女";
        }
        else if (role.Sexual == 2)
        {
            sexText = "太監";
        }
        int sexRow = hiddenAttrCount;
        render.drawShadowText("性別", hx + 5, hy + 30 + 21 * sexRow, render.colColor(0x64), render.colColor(0x66));
        buf = sexText;
        render.drawShadowText(buf, hx + 120 - drawLength(buf) * 10, hy + 30 + 21 * sexRow, render.colColor(0x64), render.colColor(0x66));
    }

}

void GuiMenus::showSimpleStatus(int rnum, int x, int y)
{
    showSimpleStatus(view.state.campaign.roles[rnum], x, y);
}

void GuiMenus::showSimpleStatus(const TRole& role, int x, int y)
{

    // 匹配Pascal版简易状态显示
    std::string strs[4] = { "等級", "生命", "內力", "體力" };

    render.drawRectangle(render.surfaces().screen, x, y, 145, 173, 0, render.colColor(255), 50);
    render.drawHeadPic(role.HeadNum, x + 50, y + 63);
    std::string recordName = cp950toutf8(role.Name, sizeof(role.Name));
    render.drawShadowText(recordName, x + 80 - drawLength(recordName) * 5, y + 65, render.colColor(0x64), render.colColor(0x66));
    for (int i = 0; i <= 3; i++)
    {
        render.drawShadowText(strs[i], x + 3, y + 86 + 21 * i, render.colColor(0x21), render.colColor(0x23));
    }

    std::string buf;
    buf = std::format("{:9d}", role.Level);
    render.drawEngShadowText(buf, x + 50, y + 86, render.colColor(0x5), render.colColor(0x7));

    // HP颜色: 轻伤黄, 重伤红, 正常白
    uint32_t c1, c2;
    if (role.Hurt >= 67)
    {
        c1 = render.colColor(0x14);
        c2 = render.colColor(0x16);
    }
    else if (role.Hurt >= 34)
    {
        c1 = render.colColor(0xE);
        c2 = render.colColor(0x10);
    }
    else
    {
        c1 = render.colColor(0x5);
        c2 = render.colColor(0x7);
    }
    buf = std::format("{:4d}", role.CurrentHP);
    render.drawEngShadowText(buf, x + 50, y + 107, c1, c2);
    render.drawEngShadowText("/", x + 90, y + 107, render.colColor(0x64), render.colColor(0x66));
    // MaxHP颜色: 中毒绿, 重毒暗绿, 正常暗
    if (role.Poison >= 67)
    {
        c1 = render.colColor(0x35);
        c2 = render.colColor(0x37);
    }
    else if (role.Poison >= 34)
    {
        c1 = render.colColor(0x30);
        c2 = render.colColor(0x32);
    }
    else
    {
        c1 = render.colColor(0x21);
        c2 = render.colColor(0x23);
    }
    buf = std::format("{:4d}", role.MaxHP);
    render.drawEngShadowText(buf, x + 100, y + 107, c1, c2);

    // MP颜色: 内力属性
    if (role.MPType == 0)
    {
        c1 = render.colColor(0x50);
        c2 = render.colColor(0x4E);
    }
    else if (role.MPType == 1)
    {
        c1 = render.colColor(0x5);
        c2 = render.colColor(0x7);
    }
    else
    {
        c1 = render.colColor(0x64);
        c2 = render.colColor(0x66);
    }
    buf = std::format("{:4d}/{:4d}", role.CurrentMP, role.MaxMP);
    render.drawEngShadowText(buf, x + 50, y + 128, c1, c2);

    buf = std::format("{:9d}", role.PhyPower);
    render.drawEngShadowText(buf, x + 50, y + 149, render.colColor(0x5), render.colColor(0x7));
}

UiTask<int> GuiMenus::menuSystem()
{
    std::string word[4];
    word[0] = "讀取";
    word[1] = "存檔";
    word[2] = "設置";
    word[3] = "離開";
    int i = 0;
    bool childOpen = false;
    auto parentLayer = render.layer([&]
        {
            if (!childOpen)
            {
                return;
            }
            render.drawRectangle(render.surfaces().screen, 80, 30, 46, 94, 0, render.colColor(255), 50);
            for (int row = 0; row < 4; ++row)
            {
                render.drawShadowText(word[row], 83, 32 + 22 * row, render.colColor(row == i ? 0x64 : 5), render.colColor(row == i ? 0x66 : 7));
            }
        });
    while (i >= 0)
    {
        childOpen = false;
        i = co_await commonMenu(80, 30, 46, word, i);
        childOpen = true;
        switch (i)
        {
        case 0: co_await menuLoad(); break;
        case 1: co_await menuSave(); break;
        case 2: co_await menuSettings(); break;
        case 3: co_await menuQuit(); break;
        }
        if (view.state.control.location == 3)
        {
            break;
        }

        render.requestFrame();
    }
    co_return i;
}

static std::string getFileDateStr(const std::string& filename)
{
    auto t = filefunc::getFileTime(filename);
    return t.empty() ? "-------------------" : t;
}

UiTask<void> GuiMenus::showSaveFailure(const ActionResult& outcome)
{
    if (outcome.accepted) co_return;
    auto errorLayer = render.layer([&]
        {
            render.drawTextWithRectNoUpdate(outcome.reason, 80, 230, 560, render.colColor(0x64), render.colColor(0x66));
        });
    render.requestFrame();
    co_await waitAnyKey();
    co_return;
}

UiTask<void> GuiMenus::menuLoad()
{
    const char* names[] = { "進度一", "進度二", "進度三", "進度四", "進度五",
        "進度六", "進度七", "進度八", "進度九", "進度十", "自動檔" };
    std::string menuStr[11];
    for (int i = 0; i < 11; i++)
    {
        const auto filename = gameSlotPath(view, i + 1).string();
        menuStr[i] = std::string(names[i]) + " " + getFileDateStr(filename);
    }
    int sel = co_await commonMenu(133, 30, 267, menuStr);
    if (sel >= 0)
    {
        const auto outcome = loadGameSlot(owner, sel + 1);
        if (!outcome.accepted) { co_await showSaveFailure(outcome); co_return; }
        session.resetPresentation();
        co_await session.playGuiGameEvents();

        if (view.state.control.location == 1)
        {
            co_await session.showSceneName(view.state.exploration.currentScene);
        }
        render.requestFrame();
    }
    co_return;
}

UiTask<int> GuiMenus::menuLoadAtBeginning()
{
    const char* names[] = { "載入進度一", "載入進度二", "載入進度三", "載入進度四", "載入進度五",
        "載入進度六", "載入進度七", "載入進度八", "載入進度九", "載入進度十", "載入自動檔" };

    render.requestFrame();
    std::string menuStr[11];
    for (int i = 0; i < 11; i++)
    {
        const auto filename = gameSlotPath(view, i + 1).string();
        menuStr[i] = std::string(names[i]) + " " + getFileDateStr(filename);
    }
    int sel = co_await commonMenu(preferences.centerX - 150, preferences.centerY - 100, 307, menuStr);
    if (sel >= 0)
    {
        const auto outcome = loadGameSlot(owner, sel + 1);
        if (!outcome.accepted) { co_await showSaveFailure(outcome); co_return -1; }
        session.resetPresentation();
        co_await session.playGuiGameEvents();
        co_await session.playScreenFade(true);
    }
    co_return sel;
}

UiTask<void> GuiMenus::menuSave()
{
    const auto availability = evaluateGameSave(view.state);
    if (!availability.accepted)
    {
        auto noticeLayer = render.layer([&]
            {
                render.drawTextWithRectNoUpdate("請先完成事件後再存檔", 133, 30, 240, render.colColor(0x21), render.colColor(0x23));
            });
        render.requestFrame();
        co_await waitAnyKey();
        co_return;
    }
    const char* names[] = { "進度一", "進度二", "進度三", "進度四", "進度五",
        "進度六", "進度七", "進度八", "進度九", "進度十" };
    std::string menuStr[10];
    for (int i = 0; i < 10; i++)
    {
        const auto filename = gameSlotPath(view, i + 1).string();
        menuStr[i] = std::string(names[i]) + " " + getFileDateStr(filename);
    }
    int sel = co_await commonMenu(133, 30, 267, menuStr);
    if (sel >= 0)
    {
        co_await showSaveFailure(saveGameSlot(owner, sel + 1));
    }
    co_return;
}

UiTask<void> GuiMenus::menuQuit()
{
    std::string menuStr[2];
    menuStr[0] = "取消";
    menuStr[1] = "確認";
    int menu = co_await commonMenu(133, 30, 45, menuStr);
    if (menu == 1)
    {
        owner.beginAction(ReturnToTitleAction{});
        co_return;
    }
    co_return;
}

UiTask<int> GuiMenus::teleport()
{
    WorldMapOverview overview(render.screenWidth(), render.screenHeight());
    auto sceneAt = [&](int x, int y)
    {
        int scene = -1;
        int nearest = 19;
        for (int i = 0; i < view.state.campaign.sceneAmount; i++)
        {
            int sx = view.state.campaign.scenes[i].MainEntranceX1;
            int sy = view.state.campaign.scenes[i].MainEntranceY1;
            if (sx <= 0 || sx >= 480 || sy <= 0 || sy >= 480)
            {
                continue;
            }
            auto point = overview.screenPosition(sx, sy);
            int dx = x - point.x, dy = y - point.y;
            int distance = dx * dx + dy * dy;
            if (std::abs(dx) <= 3 && std::abs(dy) <= 3 && distance < nearest)
            {
                scene = i;
                nearest = distance;
            }
        }
        return scene;
    };

    auto drawOverview = [&](int hoverScene)
    {
        render.drawRectangleWithoutFrame(render.surfaces().screen, 0, 0, render.screenWidth(), render.screenHeight(), 0, 50);
        overview.draw(render);
        for (int i = 0; i < view.state.campaign.sceneAmount; i++)
        {
            int sx = view.state.campaign.scenes[i].MainEntranceX1;
            int sy = view.state.campaign.scenes[i].MainEntranceY1;
            if (sx > 0 && sx < 480 && sy > 0 && sy < 480)
            {
                auto point = overview.screenPosition(sx, sy);
                render.drawRectangleWithoutFrame(render.surfaces().screen, point.x - 2, point.y - 2, 5, 5, 0xFFFFFFFF, 50);
            }
        }
        auto player = overview.screenPosition(view.state.exploration.worldX, view.state.exploration.worldY);
        render.drawRectangleWithoutFrame(render.surfaces().screen, player.x - 2, player.y - 2, 5, 5, 0xFFFF0000, 50);
        if (hoverScene >= 0)
        {
            auto point = overview.screenPosition(view.state.campaign.scenes[hoverScene].MainEntranceX1, view.state.campaign.scenes[hoverScene].MainEntranceY1);
            render.drawRectangleWithoutFrame(render.surfaces().screen, point.x - 2, point.y - 2, 5, 5, 0xFFFFFFFF, 50);
            std::string name = cp950toutf8(view.state.campaign.scenes[hoverScene].Name, sizeof(view.state.campaign.scenes[hoverScene].Name));
            int width = drawLength(name) * 10 + 7;
            int x = std::clamp(point.x + 7, 0, std::max(0, render.screenWidth() - width - 1));
            int y = std::clamp(point.y - 5, 0, std::max(0, render.screenHeight() - 29));
            render.drawTextWithRectNoUpdate(name, x, y, width, render.colColor(5), render.colColor(7));
        }
    };

    int mx, my;
    input.getMouseState(mx, my);
    int hoverScene = sceneAt(mx, my);
    auto overviewLayer = render.layer([&]
        {
            drawOverview(hoverScene);
        });
    render.requestFrame();
    while (auto action = co_await input.nextAction())
    {
        // Preserve event coordinates while draining queued pointer motion.
        do
        {
            if (action->kind == UiActionKind::Cancel) co_return 0;
            if (action->kind == UiActionKind::PointerMove || (action->kind == UiActionKind::Confirm && action->fromPointer()))
            {
                mx = int(std::lround(action->x)); my = int(std::lround(action->y));
            }
            if (action->kind == UiActionKind::Confirm)
            {
                if (!action->fromPointer()) co_return 0;
                int scene = sceneAt(mx, my);
                auto tile = overview.mapPosition(float(mx), float(my));
                if (scene >= 0) tile = {view.state.campaign.scenes[scene].MainEntranceX1, view.state.campaign.scenes[scene].MainEntranceY1};
                if (inRegion(tile.x, tile.y, 0, 0, 480, 480))
                {
                    const auto result = owner.beginAction(TeleportAction{tile.x, tile.y, scene});
                    if (!result.accepted) { co_await showSaveFailure(result); continue; }
                    co_await session.driveGuiGameOperation();
                    if (view.state.control.location == 1)
                    {
                        saveGameSlot(owner, 11);
                        co_await session.walkInScene();
                    }
                    input.cleanKeyValue();
                    co_return 1;
                }
            }
        } while ((action = co_await input.nextAction({}, std::chrono::milliseconds(0))));
        int nextHover = sceneAt(mx, my);
        if (nextHover != hoverScene) { hoverScene = nextHover; render.requestFrame(); }
    }
    co_return 0;
}

UiTask<int> GuiMenus::teleportByList()
{
    if (view.state.campaign.sceneAmount <= 0)
    {
        co_return 0;
    }

    std::vector<std::string> sceneMenu;
    std::vector<int> sceneIdx;
    std::vector<std::string> sortKey;
    sceneMenu.reserve(view.state.campaign.sceneAmount);
    sceneIdx.reserve(view.state.campaign.sceneAmount);
    sortKey.reserve(view.state.campaign.sceneAmount);

    // 仅显示当前可进入的场景，并提取排序键（末字符）
    for (int i = 0; i < view.state.campaign.sceneAmount; i++)
    {
        if (!owner.validateAction(TeleportAction{-1, -1, i}).accepted)
        {
            continue;
        }
        sceneIdx.push_back(i);
        std::string nameStr = cp950toutf8(view.state.campaign.scenes[i].Name, sizeof(view.state.campaign.scenes[i].Name));
        if (drawLength(nameStr) <= 0)
        {
            nameStr = std::format("場景{}", i);
        }
        // 取最后一个UTF-8字符
        int k = (int)nameStr.size();
        if (k > 0)
        {
            k--;
            while (k > 0 && ((unsigned char)nameStr[k] & 0xC0) == 0x80)
            {
                k--;
            }
            sortKey.push_back(nameStr.substr(k));
        }
        else
        {
            sortKey.push_back("");
        }
        sceneMenu.push_back(nameStr);
    }

    if (sceneIdx.empty())
    {
        auto promptLayer = render.layer([&]
            {
                render.drawTextWithRectNoUpdate("無可傳送場景", 80, 30, 172, render.colColor(0x21), render.colColor(0x23));
            });
        render.requestFrame();
        co_await waitAnyKey();
        co_return 0;
    }

    // 插入排序（按末字符+编号）
    for (int i = 1; i < (int)sceneIdx.size(); i++)
    {
        int tmpI = sceneIdx[i];
        std::string tmpS = sortKey[i];
        int j = i - 1;
        while (j >= 0 && (sortKey[j] > tmpS || (sortKey[j] == tmpS && sceneIdx[j] > tmpI)))
        {
            sceneIdx[j + 1] = sceneIdx[j];
            sortKey[j + 1] = sortKey[j];
            j--;
        }
        sceneIdx[j + 1] = tmpI;
        sortKey[j + 1] = tmpS;
    }

    // 重建菜单字符串（排序后）
    for (int i = 0; i < (int)sceneIdx.size(); i++)
    {
        int sc = sceneIdx[i];
        std::string nameStr = cp950toutf8(view.state.campaign.scenes[sc].Name, sizeof(view.state.campaign.scenes[sc].Name));
        if (drawLength(nameStr) <= 0)
        {
            nameStr = std::format("場景{}", sc);
        }
        sceneMenu[i] = nameStr;
    }

    auto promptLayer = render.layer([&]
        {
            render.drawTextWithRectNoUpdate("傳送列表", 80, 30, 640, render.colColor(0x21), render.colColor(0x23));
        });
    render.requestFrame();
    int maxShowRows = 16;
    if (preferences.cellPhone == 1)
    {
        maxShowRows = 8;
    }
    int menu = co_await commonGridMenu(80, 60, 5, 128, maxShowRows, sceneMenu);
    if (menu < 0)
    {
        co_return 0;
    }

    int scene = sceneIdx[menu];
    const auto result = owner.beginAction(TeleportAction{-1, -1, scene});
    if (!result.accepted) { co_await showSaveFailure(result); co_return 0; }
    co_await session.driveGuiGameOperation();
    saveGameSlot(owner, 11);
    co_await session.walkInScene();
    co_return 1;
}

// EnterString (from event system, moved here for accessibility)
UiTask<bool> GuiMenus::enterString(std::string& str, int x, int y, int w, int h)
{
#ifdef __EMSCRIPTEN__
    webBeginString(str);
    for (;;)
    {
        const int result = webPollString(str);
        if (result) co_return result == 1;
        co_await input.delay(std::chrono::milliseconds(16));
    }
#endif
    int drawX = x;
    int drawY = y;
    if (preferences.cellPhone != 0)
    {
        // On phone, keep input box away from IME by pinning it near top-left.
        drawX = 8;
        drawY = 8;
    }
    SDL_Rect r = { drawX, drawY, w, h };
    render.startTextInput(r);
    struct StopTextInput { GuiRenderer& render; ~StopTextInput() { render.stopTextInput(); } } stop{render};
    int tick = 0;
    auto inputLayer = render.layer([&]
        {
            render.drawTextWithRectNoUpdate(str + ((tick / 16) % 2 == 0 ? "_" : ""), drawX, drawY, w, render.colColor(0x66), render.colColor(0x63));
        });
    const UiBindings controls{.space = UiActionKind::Key, .primary = UiActionKind::None};
    while (true)
    {
        tick++;
        render.requestFrame();
        auto action = co_await input.nextAction(controls, std::chrono::milliseconds(16));
        if (!action) continue;

        switch (action->kind)
        {
        case UiActionKind::Text:
            str += input.text();
            break;
        case UiActionKind::Confirm: co_return true;
        case UiActionKind::Cancel: co_return false;
        case UiActionKind::Backspace:
            {
                int l = (int)str.size();
                if (l >= 3 && (uint8_t)str[l - 1] >= 128)
                {
                    str.resize(l - 3);
                }
                else if (l >= 1)
                {
                    str.resize(l - 1);
                }
            }
            break;
        default: break;
        }
    }
}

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
