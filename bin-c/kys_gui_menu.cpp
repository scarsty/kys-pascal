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
#include "kys_engine_text.h"
#include "kys_gui_platform.h"
#include "kys_gui_utils.h"
#include "kys_gui_startup.h"
#include "kys_gui_menu.h"
#include "kys_gui_status.h"
#include "kys_gui_save_dialog.h"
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
#define NOMINMAX
#include <windows.h>
#endif

namespace kysppc
{

// ---- 菜单系统 ----

// 严格按Pascal版: SDL_WaitEvent + 鼠标motion hover + 左右键

int commonMenu(GuiContext& game, int x, int y, int w, std::span<const std::string> menuString, int default_, GuiMenuCallback fn)
{
    if (menuString.empty()) return -1;
    const int max = static_cast<int>(menuString.size()) - 1;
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
        game.render.loadFreshScreen(x, y, w + 1, menuH);
        game.render.drawRectangle(game.gui->surfaces().screen, x, y, w, max * rowHeight + 28, 0, game.render.colColor(0xFF), 50);
        for (int i = 0; i <= max; i++)
        {
            uint32_t col1 = (i == menu) ? game.render.colColor(0x64) : game.render.colColor(0x05);
            uint32_t col2 = (i == menu) ? game.render.colColor(0x66) : game.render.colColor(0x07);
            game.render.drawShadowText(menuString[i], x + 3, y + 2 + rowHeight * i, col1, col2);
        }
    };

    game.render.recordFreshScreen(x, y, w + 1, menuH);
    showCommonMenu();
    game.render.updateScreen(game.gui->surfaces().screen, x, y, w + 1, menuH);
    if (fn)
    {
        fn(game, menu);
    }

    auto finishCommonMenu = [&](int result)
    {
        game.gui->event.key.key = 0;
        game.gui->event.button.button = 0;
        return result;
    };

    while (SDL_WaitEvent(&game.gui->event))
    {
        checkBasicEvent(game);
        switch (game.gui->event.type)
        {
        case SDL_EVENT_KEY_DOWN:
            if (game.gui->event.key.key == SDLK_DOWN)
            {
                menu++;
                if (menu > max)
                {
                    menu = 0;
                }
                showCommonMenu();
                game.render.updateScreen(game.gui->surfaces().screen, x, y, w + 1, menuH);
                if (fn)
                {
                    fn(game, menu);
                }
            }
            if (game.gui->event.key.key == SDLK_UP)
            {
                menu--;
                if (menu < 0)
                {
                    menu = max;
                }
                showCommonMenu();
                game.render.updateScreen(game.gui->surfaces().screen, x, y, w + 1, menuH);
                if (fn)
                {
                    fn(game, menu);
                }
            }
            break;
        case SDL_EVENT_KEY_UP:
            if (game.gui->event.key.key == SDLK_ESCAPE)
            {
                return finishCommonMenu(-1);
            }
            if (game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_SPACE)
            {
                return finishCommonMenu(menu);
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (game.gui->event.button.button == SDL_BUTTON_LEFT)
            {
                return finishCommonMenu(menu);
            }
            if (game.gui->event.button.button == SDL_BUTTON_RIGHT)
            {
                return finishCommonMenu(-1);
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
        {
            float sx = static_cast<float>(game.gui->resolutionX) / game.render.screenWidth();
            float sy = static_cast<float>(game.gui->resolutionY) / game.render.screenHeight();
            int emx = static_cast<int>(game.gui->event.motion.x / sx);
            int emy = static_cast<int>(game.gui->event.motion.y / sy);
            if (emx >= x && emx < x + w && emy > y && emy < y + menuH)
            {
                int menup = menu;
                menu = (emy - y - 2) / rowHeight;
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
                    showCommonMenu();
                    game.render.updateScreen(game.gui->surfaces().screen, x, y, w + 1, menuH);
                    if (fn)
                    {
                        fn(game, menu);
                    }
                }
            }
            break;
        }
        }
    }
    return finishCommonMenu(-1);
}

// 仅有两个选项的横排选单 - 严格按Pascal版
int commonMenu2(GuiContext& game, int x, int y, int w, std::span<const std::string, 2> menuString)
{

    int menu = 0;

    auto showCommonMenu2 = [&]()
    {
        game.render.loadFreshScreen(x, y, w + 1, 29);
        game.render.drawRectangle(game.gui->surfaces().screen, x, y, w, 28, 0, game.render.colColor(0xFF), 50);
        for (int i = 0; i <= 1; i++)
        {
            uint32_t col1 = (i == menu) ? game.render.colColor(0x64) : game.render.colColor(0x05);
            uint32_t col2 = (i == menu) ? game.render.colColor(0x66) : game.render.colColor(0x07);
            game.render.drawShadowText(menuString[i], x + 3 + i * 50, y + 2, col1, col2);
        }
    };

    game.render.recordFreshScreen(x, y, w + 1, 29);
    showCommonMenu2();
    game.render.updateScreen(game.gui->surfaces().screen, x, y, w + 1, 29);

    auto finishCommonMenu2 = [&](int result)
    {
        game.gui->event.key.key = 0;
        game.gui->event.button.button = 0;
        return result;
    };

    while (SDL_WaitEvent(&game.gui->event))
    {
        checkBasicEvent(game);
        switch (game.gui->event.type)
        {
        case SDL_EVENT_KEY_DOWN:
            if (game.gui->event.key.key == SDLK_LEFT || game.gui->event.key.key == SDLK_RIGHT)
            {
                menu = 1 - menu;
                showCommonMenu2();
                game.render.updateScreen(game.gui->surfaces().screen, x, y, w + 1, 29);
            }
            break;
        case SDL_EVENT_KEY_UP:
            if (game.gui->event.key.key == SDLK_ESCAPE)
            {
                return finishCommonMenu2(-1);
            }
            if (game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_SPACE)
            {
                return finishCommonMenu2(menu);
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (game.gui->event.button.button == SDL_BUTTON_RIGHT)
            {
                return finishCommonMenu2(-1);
            }
            if (game.gui->event.button.button == SDL_BUTTON_LEFT)
            {
                float sx = (float)game.gui->resolutionX / game.render.screenWidth();
                float sy = (float)game.gui->resolutionY / game.render.screenHeight();
                int emx = (int)(game.gui->event.button.x / sx);
                int emy = (int)(game.gui->event.button.y / sy);
                if (emx >= x && emx < x + w && emy > y && emy < y + 29)
                {
                    return finishCommonMenu2(menu);
                }
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
        {
            float sx = (float)game.gui->resolutionX / game.render.screenWidth();
            float sy = (float)game.gui->resolutionY / game.render.screenHeight();
            int emx = (int)(game.gui->event.motion.x / sx);
            int emy = (int)(game.gui->event.motion.y / sy);
            if (emx >= x && emx < x + w && emy > y && emy < y + 29)
            {
                int menup = menu;
                menu = (emx - x - 2) / 50;
                if (menu > 1)
                {
                    menu = 1;
                }
                if (menu < 0)
                {
                    menu = 0;
                }
                if (menup != menu)
                {
                    showCommonMenu2();
                    game.render.updateScreen(game.gui->surfaces().screen, x, y, w + 1, 29);
                }
            }
            break;
        }
        }
    }
    return finishCommonMenu2(-1);
}

// 卷动选单 - 严格按Pascal版
int commonScrollMenu(GuiContext& game, int x, int y, int w, int maxshow, std::span<const std::string> menuString)
{
    if (menuString.empty()) return -1;
    const int max = static_cast<int>(menuString.size()) - 1;

    int menu = 0, menutop = 0;
    if (max + 1 < maxshow)
    {
        maxshow = max + 1;
    }

    auto showCommonScrollMenu = [&]()
    {
        game.render.loadFreshScreen(x, y, w + 1, maxshow * 22 + 29);
        game.render.drawRectangle(game.gui->surfaces().screen, x, y, w, maxshow * 22 + 6, 0, game.render.colColor(0xFF), 50);
        for (int i = menutop; i <= menutop + maxshow - 1 && i <= max; i++)
        {
            uint32_t col1 = (i == menu) ? game.render.colColor(0x64) : game.render.colColor(0x05);
            uint32_t col2 = (i == menu) ? game.render.colColor(0x66) : game.render.colColor(0x07);
            game.render.drawShadowText(menuString[i], x + 3, y + 3 + 22 * (i - menutop), col1, col2);
        }
    };

    game.render.recordFreshScreen(x, y, w + 1, max * 22 + 29);
    showCommonScrollMenu();
    game.render.updateScreen(game.gui->surfaces().screen, x, y, w + 1, maxshow * 22 + 29);

    auto finishCommonScrollMenu = [&](int result)
    {
        game.gui->event.key.key = 0;
        game.gui->event.button.button = 0;
        return result;
    };

    while (SDL_WaitEvent(&game.gui->event))
    {
        checkBasicEvent(game);
        switch (game.gui->event.type)
        {
        case SDL_EVENT_KEY_DOWN:
            if (game.gui->event.key.key == SDLK_DOWN)
            {
                menu++;
                if (menu - menutop >= maxshow)
                {
                    menutop++;
                }
                if (menu > max)
                {
                    menu = 0;
                    menutop = 0;
                }
                showCommonScrollMenu();
                game.render.updateScreen(game.gui->surfaces().screen, x, y, w + 1, maxshow * 22 + 29);
            }
            if (game.gui->event.key.key == SDLK_UP)
            {
                menu--;
                if (menu <= menutop)
                {
                    menutop = menu;
                }
                if (menu < 0)
                {
                    menu = max;
                    menutop = menu - maxshow + 1;
                    if (menutop < 0)
                    {
                        menutop = 0;
                    }
                }
                showCommonScrollMenu();
                game.render.updateScreen(game.gui->surfaces().screen, x, y, w + 1, maxshow * 22 + 29);
            }
            if (game.gui->event.key.key == SDLK_PAGEDOWN)
            {
                menu += maxshow;
                menutop += maxshow;
                if (menu > max)
                {
                    menu = max;
                }
                if (menutop > max - maxshow + 1)
                {
                    menutop = max - maxshow + 1;
                }
                if (menutop < 0)
                {
                    menutop = 0;
                }
                showCommonScrollMenu();
                game.render.updateScreen(game.gui->surfaces().screen, x, y, w + 1, maxshow * 22 + 29);
            }
            if (game.gui->event.key.key == SDLK_PAGEUP)
            {
                menu -= maxshow;
                menutop -= maxshow;
                if (menu < 0)
                {
                    menu = 0;
                }
                if (menutop < 0)
                {
                    menutop = 0;
                }
                showCommonScrollMenu();
                game.render.updateScreen(game.gui->surfaces().screen, x, y, w + 1, maxshow * 22 + 29);
            }
            break;
        case SDL_EVENT_KEY_UP:
            if (game.gui->event.key.key == SDLK_ESCAPE)
            {
                return finishCommonScrollMenu(-1);
            }
            if (game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_SPACE)
            {
                return finishCommonScrollMenu(menu);
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (game.gui->event.button.button == SDL_BUTTON_RIGHT)
            {
                return finishCommonScrollMenu(-1);
            }
            if (game.gui->event.button.button == SDL_BUTTON_LEFT)
            {
                float sx = (float)game.gui->resolutionX / game.render.screenWidth();
                float sy = (float)game.gui->resolutionY / game.render.screenHeight();
                int emx = (int)(game.gui->event.button.x / sx);
                int emy = (int)(game.gui->event.button.y / sy);
                if (emx >= x && emx < x + w && emy > y && emy < y + max * 22 + 29)
                {
                    return finishCommonScrollMenu(menu);
                }
            }
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            if (game.gui->event.wheel.y < 0)
            {
                menu++;
                if (menu - menutop >= maxshow)
                {
                    menutop++;
                }
                if (menu > max)
                {
                    menu = 0;
                    menutop = 0;
                }
                showCommonScrollMenu();
                game.render.updateScreen(game.gui->surfaces().screen, x, y, w + 1, maxshow * 22 + 29);
            }
            if (game.gui->event.wheel.y > 0)
            {
                menu--;
                if (menu <= menutop)
                {
                    menutop = menu;
                }
                if (menu < 0)
                {
                    menu = max;
                    menutop = menu - maxshow + 1;
                    if (menutop < 0)
                    {
                        menutop = 0;
                    }
                }
                showCommonScrollMenu();
                game.render.updateScreen(game.gui->surfaces().screen, x, y, w + 1, maxshow * 22 + 29);
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
        {
            float sx = (float)game.gui->resolutionX / game.render.screenWidth();
            float sy = (float)game.gui->resolutionY / game.render.screenHeight();
            int emx = (int)(game.gui->event.motion.x / sx);
            int emy = (int)(game.gui->event.motion.y / sy);
            if (emx >= x && emx < x + w && emy > y && emy < y + max * 22 + 29)
            {
                int menup = menu;
                menu = (emy - y - 2) / 22 + menutop;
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
                    showCommonScrollMenu();
                    game.render.updateScreen(game.gui->surfaces().screen, x, y, w + 1, maxshow * 22 + 29);
                }
            }
            break;
        }
        }
    }
    return finishCommonScrollMenu(-1);
}

int commonGridMenu(GuiContext& game, int x, int y, int cols, int cellW, int maxShowRows, std::span<const std::string> menuString, std::span<const bool> disabled)
{
    const int maxItem = static_cast<int>(menuString.size()) - 1;

    if (maxItem < 0)
    {
        return -1;
    }
    int menu = 0, topRow = 0;
    int totalRows = (maxItem + cols) / cols;
    int areaW = cols * cellW + 1;
    int areaH = maxShowRows * 22 + 7;

    auto showGrid = [&]()
    {
        uint32_t col_gray1 = SDL_MapRGB(SDL_GetPixelFormatDetails(game.gui->surfaces().screen->format), SDL_GetSurfacePalette(game.gui->surfaces().screen), 120, 120, 120);
        uint32_t col_gray2 = SDL_MapRGB(SDL_GetPixelFormatDetails(game.gui->surfaces().screen->format), SDL_GetSurfacePalette(game.gui->surfaces().screen), 60, 60, 60);
        game.render.loadFreshScreen(x, y, areaW, areaH);
        game.render.drawRectangle(game.gui->surfaces().screen, x, y, cols * cellW, maxShowRows * 22 + 6, 0, game.render.colColor(255), 50);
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
                    game.render.drawShadowText(menuString[idx], x + 3 + c * cellW, y + 3 + 22 * r, col_gray1, col_gray2);
                }
                else if (idx == menu)
                {
                    game.render.drawShadowText(menuString[idx], x + 3 + c * cellW, y + 3 + 22 * r, game.render.colColor(0x64), game.render.colColor(0x66));
                }
                else
                {
                    game.render.drawShadowText(menuString[idx], x + 3 + c * cellW, y + 3 + 22 * r, game.render.colColor(0x5), game.render.colColor(0x7));
                }
            }
        }
    };

    game.render.recordFreshScreen(x, y, areaW, areaH);
    showGrid();
    game.render.updateScreen(game.gui->surfaces().screen, x, y, areaW, areaH);

    while (SDL_WaitEvent(&game.gui->event))
    {
        checkBasicEvent(game);
        switch (game.gui->event.type)
        {
        case SDL_EVENT_KEY_DOWN:
        {
            int prev = menu;
            if (game.gui->event.key.key == SDLK_RIGHT && menu < maxItem)
            {
                menu++;
            }
            if (game.gui->event.key.key == SDLK_LEFT && menu > 0)
            {
                menu--;
            }
            if (game.gui->event.key.key == SDLK_DOWN)
            {
                menu = std::min(maxItem, menu + cols);
            }
            if (game.gui->event.key.key == SDLK_UP)
            {
                menu = std::max(0, menu - cols);
            }
            if (game.gui->event.key.key == SDLK_PAGEDOWN)
            {
                menu = std::min(maxItem, menu + cols * maxShowRows);
                topRow += maxShowRows;
                if (topRow > std::max(0, totalRows - maxShowRows))
                {
                    topRow = std::max(0, totalRows - maxShowRows);
                }
            }
            if (game.gui->event.key.key == SDLK_PAGEUP)
            {
                menu = std::max(0, menu - cols * maxShowRows);
                topRow = std::max(0, topRow - maxShowRows);
            }
            if (menu / cols < topRow)
            {
                topRow = menu / cols;
            }
            if (menu / cols >= topRow + maxShowRows)
            {
                topRow = menu / cols - maxShowRows + 1;
            }
            if (prev != menu)
            {
                showGrid();
                game.render.updateScreen(game.gui->surfaces().screen, x, y, areaW, areaH);
            }
            break;
        }
        case SDL_EVENT_KEY_UP:
            if (game.gui->event.key.key == SDLK_ESCAPE)
            {
                game.gui->event.key.key = 0;
                game.gui->event.button.button = 0;
                return -1;
            }
            if (game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_SPACE)
            {
                if (static_cast<size_t>(menu) < disabled.size() && disabled[menu])
                {
                    break;
                }
                game.gui->event.key.key = 0;
                game.gui->event.button.button = 0;
                return menu;
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (game.gui->event.button.button == SDL_BUTTON_RIGHT)
            {
                game.gui->event.key.key = 0;
                game.gui->event.button.button = 0;
                return -1;
            }
            if (game.gui->cellPhone != 1 && game.gui->event.button.button == SDL_BUTTON_LEFT)
            {
                int mx2, my2;
                getMouseState(*game.gui, mx2, my2);
                if (mx2 >= x && mx2 < x + cols * cellW && my2 >= y && my2 < y + areaH)
                {
                    if (static_cast<size_t>(menu) < disabled.size() && disabled[menu])
                    {
                        break;
                    }
                    game.gui->event.key.key = 0;
                    game.gui->event.button.button = 0;
                    return menu;
                }
            }
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            if (game.gui->event.wheel.y < 0 && topRow + maxShowRows < totalRows)
            {
                topRow++;
                if (menu / cols < topRow)
                {
                    menu = topRow * cols + (menu % cols);
                    if (menu > maxItem)
                    {
                        menu = maxItem;
                    }
                }
                showGrid();
                game.render.updateScreen(game.gui->surfaces().screen, x, y, areaW, areaH);
            }
            if (game.gui->event.wheel.y > 0 && topRow > 0)
            {
                topRow--;
                if (menu / cols >= topRow + maxShowRows)
                {
                    menu = (topRow + maxShowRows - 1) * cols + (menu % cols);
                    if (menu > maxItem)
                    {
                        menu = maxItem;
                    }
                }
                showGrid();
                game.render.updateScreen(game.gui->surfaces().screen, x, y, areaW, areaH);
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
        {
            if (game.gui->cellPhone == 1) { break; }
            int mx2, my2;
            getMouseState(*game.gui, mx2, my2);
            if (mx2 >= x && mx2 < x + cols * cellW && my2 >= y + 3 && my2 < y + areaH)
            {
                int hc = (mx2 - x) / cellW;
                int hr = (my2 - y - 3) / 22;
                int hit = (topRow + hr) * cols + hc;
                if (hit >= 0 && hit <= maxItem && hit != menu)
                {
                    menu = hit;
                    showGrid();
                    game.render.updateScreen(game.gui->surfaces().screen, x, y, areaW, areaH);
                }
            }
            break;
        }
        }
    }
    game.gui->event.key.key = 0;
    game.gui->event.button.button = 0;
    return -1;
}

// 严格按Pascal版: 返回team INDEX (0-5), 不是role编号
int selectOneTeamMember(GuiContext& game, int x, int y, const std::string& str, int list1, int list2, int list3)
{
    std::string menuString[6];
    int amount = 0;
    for (int i = 0; i < 6; i++)
    {
        if (game.view.state.teamList[i] >= 0)
        {
            menuString[i] = cp950toutf8(game.view.state.roles[game.view.state.teamList[i]].Name, sizeof(game.view.state.roles[game.view.state.teamList[i]].Name));
            if (!str.empty())
            {
                char buf[32];
                snprintf(buf, sizeof(buf), str.c_str(), game.view.state.roles[game.view.state.teamList[i]].Data[list1], game.view.state.roles[game.view.state.teamList[i]].Data[list2], list3 >= 0 ? (int)game.view.state.roles[game.view.state.teamList[i]].Data[list3] : 0);
                // Pascal 在 CP950 编码下做 format('%-8s%4s', [Name, engstr])，
                // 中文字符在 CP950 中每个占 2 字节，此处需一致
                char nameBuf[11];
                memcpy(nameBuf, game.view.state.roles[game.view.state.teamList[i]].Name, 10);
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
        return -1;
    }
    int w2 = 105;
    if (!str.empty())
    {
        // 计算额外宽度
        char buf[32];
        snprintf(buf, sizeof(buf), str.c_str(), 0, 0, 0);
        w2 = 105 + (int)strlen(buf) * 10 - 10;
    }
    return commonMenu(game, x, y, w2, std::span{menuString}.first(static_cast<size_t>(amount)));
}

// 严格按Pascal版: 7项菜单(含传送), 循环选择
void menuEsc(GuiContext& game)
{
    std::string menuStr[7];
    menuStr[0] = "醫療";
    menuStr[1] = "解毒";
    menuStr[2] = "物品";
    menuStr[3] = "狀態";
    menuStr[4] = mods::active(game.view).partyMenuLabel();
    menuStr[5] = "傳送";
    menuStr[6] = "系統";

    int i = 0;
    while (i >= 0)
    {
        i = commonMenu(game, 27, 30, 46, menuStr, i);
        switch (i)
        {
        case 0: useGuiPartySkill(game, PartySkill::Medicine); break;
        case 1: useGuiPartySkill(game, PartySkill::Detox); break;
        case 2:
        {
            for (int item = selectGuiItem(game); item >= 0; item = selectGuiItem(game)) useGuiItem(game, item);
            break;
        }
        case 5:
        {
            if (game.view.state.location == 0)
            {
                std::string transportMenu[] = { "地圖", "列表" };
                int i2 = commonMenu(game, 80, 30, 45, transportMenu);
                int i1 = 0;
                if (i2 == 0)
                {
                    i1 = teleport(game);
                }
                else if (i2 == 1)
                {
                    i1 = teleportByList(game);
                }
                game.render.redraw();
                game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
                if (i1 != 0)
                {
                    i = -1;
                    continue;
                }
            }
            else
            {
                game.render.drawTextWithRect("子場景不可傳送!", 80, 30, 172, game.render.colColor(0x21), game.render.colColor(0x23));
                waitAnyKey(game);
            }
            break;
        }
        case 6:
        {
            int i1 = menuSystem(game);
            if (i1 >= 2)
            {
                i = -1;
                continue;
            }
            break;
        }
        case 4: menuLeave(game); break;
        case 3:
        {
            if (int statusEvent = mods::active(game.view).statusMenuEvent(); statusEvent >= 0)
            {
                game.owner.beginAction(InvokeScriptAction{statusEvent});
                while (hasAutomaticWork(game.view.state) || needsGameInput(game.view.state)) driveGuiGameStep(game);
                game.render.redraw();
                game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
            }
            else
            {
                menuStatus(game);
            }
            break;
        }
        }
        game.render.redraw();
        game.render.updateScreen(game.gui->surfaces().screen, 80, 0, game.render.screenWidth() - 80, game.render.screenHeight());
        if (game.view.state.location == 3)
        {
            break;
        }
    }
    game.render.redraw();
    game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
}

void showMenu(GuiContext& game, int menu)
{
    std::string word[7];
    word[0] = "醫療";
    word[1] = "解毒";
    word[2] = "物品";
    word[3] = "狀態";
    word[4] = mods::active(game.view).partyMenuLabel();
    word[5] = "傳送";
    word[6] = "系統";
    int max = 6;
    game.render.redraw();
    game.render.drawRectangle(game.gui->surfaces().screen, 27, 30, 46, max * 22 + 28, 0, game.render.colColor(255), 50);
    for (int i = 0; i <= max; i++)
    {
        if (i == menu)
        {
            game.render.drawShadowText(word[i], 30, 32 + 22 * i, game.render.colColor(0x64), game.render.colColor(0x66));
        }
        else
        {
            game.render.drawShadowText(word[i], 30, 32 + 22 * i, game.render.colColor(0x5), game.render.colColor(0x7));
        }
    }
    game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
}

int selectGuiItem(GuiContext& game)
{
    auto& sortById = game.gui->sortInventoryById;
    int col = 14, row = 5;
    int x = 0, y = 0, atlu = 0;
    int w = col * 42 + 8;

    std::string menuString[7];
    int itemCount, xm, ym;

    switch (game.view.state.location)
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
        return -1;
    }

    int menu = 0;
    while (menu >= 0)
    {
        menu = commonMenu(game, xm, ym, 87, std::span{menuString}.first(static_cast<size_t>(itemCount)), menu);

        int itemType = -1;
        switch (game.view.state.location)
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
            return -1;
        }

        if (menu == 6)
        {
            sortById = true;
            game.render.redraw();
            continue;
        }

        if (menu >= 0 && menu < 6)
        {
            game.render.redraw();
            game.render.recordFreshScreen(0, 0, game.render.screenWidth(), game.render.screenHeight());
            auto itemSlots = inventorySlots(game.view.state, itemType);
            if (sortById)
                std::stable_sort(itemSlots.begin(), itemSlots.end(), [&](int first, int second) {
                    return game.view.state.inventory[first].Number < game.view.state.inventory[second].Number;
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
                game.render.loadFreshScreen(0, 0, game.render.screenWidth(), game.render.screenHeight());
                game.render.drawRectangle(game.gui->surfaces().screen, 110, 30, w2, 25, 0, game.render.colColor(255), 50);
                game.render.drawRectangle(game.gui->surfaces().screen, 110, 60, w2, 25, 0, game.render.colColor(255), 50);
                game.render.drawRectangle(game.gui->surfaces().screen, 110, 90, w2, 218, 0, game.render.colColor(255), 50);
                game.render.drawRectangle(game.gui->surfaces().screen, 110, 313, w2, 25, 0, game.render.colColor(255), 50);

                for (int i12 = 0; i12 < row; i12++)
                {
                    for (int i22 = 0; i22 < col; i22++)
                    {
                        int idx = i12 * col + i22 + atlu;
                        if (idx >= 0 && inventorySlotAt(idx) >= 0 && inventorySlotAt(idx) < game.view.content.maxItemAmount)
                        {
                            int num = game.view.state.inventory[inventorySlotAt(idx)].Number;
                            if (num >= 0)
                            {
                                if (i12 == y && i22 == x)
                                {
                                    game.render.drawIPic(num, i22 * 42 + 115, i12 * 42 + 95, 0, 0, 0, 0);
                                }
                                else
                                {
                                    game.render.drawIPic(num, i22 * 42 + 115, i12 * 42 + 95, 0, 25, 0, 15);
                                }
                            }
                        }
                    }
                }

                int listnum2 = inventorySlotAt(y * col + x + atlu);
                int item2 = -1;
                if (listnum2 >= 0 && listnum2 < game.view.content.maxItemAmount)
                {
                    item2 = game.view.state.inventory[listnum2].Number;
                }

                if (listnum2 >= 0 && listnum2 < game.view.content.maxItemAmount && game.view.state.inventory[listnum2].Amount > 0)
                {
                    auto buf = std::format("{:5d}", game.view.state.inventory[listnum2].Amount);
                    game.render.drawEngShadowText(buf, 110 + w2 - 80, 32, game.render.colColor(0x64), game.render.colColor(0x66));

                    std::string itemName = cp950toutf8(game.view.state.items[item2].Name, sizeof(game.view.state.items[item2].Name));
                    game.render.drawShadowText(itemName, 110 + w2 / 2 - (int)drawLength(itemName) * 5, 32, game.render.colColor(0x21), game.render.colColor(0x23));

                    std::string intro = cp950toutf8(game.view.state.items[item2].Introduction, sizeof(game.view.state.items[item2].Introduction));
                    game.render.drawShadowText(intro, 110 + w2 / 2 - (int)drawLength(intro) * 5, 62, game.render.colColor(0x5), game.render.colColor(0x7));

                    std::string typeNames[] = { "劇情物品", "神兵寶甲", "武功秘笈", "靈丹妙藥", "傷人暗器" };
                    if (game.view.state.items[item2].ItemType >= 0 && game.view.state.items[item2].ItemType <= 4)
                    {
                        game.render.drawShadowText(typeNames[game.view.state.items[item2].ItemType], 117, 315, game.render.colColor(0x21), game.render.colColor(0x23));
                    }

                    if (game.view.state.items[item2].User >= 0)
                    {
                        game.render.drawShadowText("使用人：", 207, 315, game.render.colColor(0x21), game.render.colColor(0x23));
                        std::string userName = cp950toutf8(game.view.state.roles[game.view.state.items[item2].User].Name, sizeof(game.view.state.roles[game.view.state.items[item2].User].Name));
                        game.render.drawShadowText(userName, 297, 315, game.render.colColor(0x64), game.render.colColor(0x66));
                    }
                    if (item2 == game.view.content.compassId)
                    {
                        game.render.drawShadowText("你的位置：", 207, 315, game.render.colColor(0x21), game.render.colColor(0x23));
                        buf = std::format("{:3d}, {:3d}", game.view.state.worldY, game.view.state.worldX);
                        game.render.drawEngShadowText(buf, 317, 315, game.render.colColor(0x64), game.render.colColor(0x66));
                    }
                }

                // 显示物品属性
                if (item2 >= 0 && game.view.state.items[item2].ItemType > 0)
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
                        if ((game.view.state.items[item2].*ItemEffects[i3].item) != 0 && i3 != 4)
                        {
                            p22[i3] = 1;
                            len22++;
                        }
                    }
                    if (game.view.state.items[item2].ChangeMPType == 2)
                    {
                        p22[4] = 1;
                        len22++;
                    }

                    for (int i3 = 0; i3 <= 12; i3++)
                    {
                        if (game.view.state.items[item2].Data[69 + i3] != 0 && i3 != 0)
                        {
                            p32[i3] = 1;
                            len32++;
                        }
                    }
                    if ((game.view.state.items[item2].NeedMPType == 0 || game.view.state.items[item2].NeedMPType == 1) && game.view.state.items[item2].ItemType != 3)
                    {
                        p32[0] = 1;
                        len32++;
                    }

                    int rows22 = (len22 + 5) / 6;
                    int rows32 = (len32 + 5) / 6;
                    bool hasOnlyPracRole = (game.view.state.items[item2].OnlyPracRole >= 0 && game.view.state.items[item2].OnlyPracRole < 2032);
                    int extraRows = hasOnlyPracRole ? 1 : 0;

                    if (len22 + len32 + extraRows > 0)
                    {
                        game.render.drawRectangle(game.gui->surfaces().screen, 110, 344, w2, 20 * (rows22 + rows32 + extraRows) + 5, 0, game.render.colColor(255), 50);
                    }

                    int i12 = 0;
                    for (int i3 = 0; i3 <= 22; i3++)
                    {
                        if (p22[i3] == 1)
                        {
                            std::string buf2;
                            if (i3 == 4)
                            {
                                switch (game.view.state.items[item2].ChangeMPType)
                                {
                                case 0: buf2 = "    陰"; break;
                                case 1: buf2 = "    陽"; break;
                                case 2: buf2 = "  調和"; break;
                                }
                            }
                            else
                            {
                                buf2 = std::format("{:6d}", (game.view.state.items[item2].*ItemEffects[i3].item));
                            }
                            uint32_t c1, c2;
                            if (i3 == 0 || i3 == 5)
                            {
                                c1 = game.render.colColor(0x10);
                                c2 = game.render.colColor(0x13);
                            }
                            else
                            {
                                c1 = game.render.colColor(0x64);
                                c2 = game.render.colColor(0x66);
                            }
                            game.render.drawShadowText(words22[i3], 117 + (i12 % 6) * 95, i12 / 6 * 20 + 346, game.render.colColor(0x5), game.render.colColor(0x7));
                            game.render.drawShadowText(buf2, 137 + (i12 % 6) * 95, i12 / 6 * 20 + 346, c1, c2);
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
                                switch (game.view.state.items[item2].NeedMPType)
                                {
                                case 0: buf2 = "    陰"; break;
                                case 1: buf2 = "    陽"; break;
                                case 2: buf2 = "  調和"; break;
                                }
                            }
                            else
                            {
                                buf2 = std::format("{:6d}", game.view.state.items[item2].Data[69 + i3]);
                            }
                            uint32_t c1, c2;
                            if (i3 == 1)
                            {
                                c1 = game.render.colColor(0x10);
                                c2 = game.render.colColor(0x13);
                            }
                            else
                            {
                                c1 = game.render.colColor(0x64);
                                c2 = game.render.colColor(0x66);
                            }
                            game.render.drawShadowText(words32[i3], 117 + (i12 % 6) * 95, (rows22 + i12 / 6) * 20 + 346, game.render.colColor(0x50), game.render.colColor(0x4E));
                            game.render.drawShadowText(buf2, 137 + (i12 % 6) * 95, (rows22 + i12 / 6) * 20 + 346, c1, c2);
                            i12++;
                        }
                    }

                    if (hasOnlyPracRole)
                    {
                        std::string roleName = cp950toutf8(game.view.state.roles[game.view.state.items[item2].OnlyPracRole].Name, sizeof(game.view.state.roles[game.view.state.items[item2].OnlyPracRole].Name));
                        int onlyRoleY = (rows22 + rows32) * 20 + 346;
                        game.render.drawShadowText("僅限修煉", 117, onlyRoleY, game.render.colColor(0x50), game.render.colColor(0x4E));
                        game.render.drawShadowText(roleName, 207, onlyRoleY, game.render.colColor(0x64), game.render.colColor(0x66));
                    }

                    // 如果可修炼出武功，显示武功名、10级威力、攻击范围
                    if (game.view.state.items[item2].Magic > 0 && game.view.state.items[item2].Magic < 999)
                    {
                        int mnum = game.view.state.items[item2].Magic;
                        std::string magicName = cp950toutf8(game.view.state.magics[mnum].Name, sizeof(game.view.state.magics[mnum].Name));
                        int atk10 = game.view.state.magics[mnum].Attack[9];
                        int areaType = game.view.state.magics[mnum].AttAreaType;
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
                        game.render.drawRectangle(game.gui->surfaces().screen, 110, magicY, w2, 25, 0, game.render.colColor(255), 50);
                        game.render.drawShadowText("修炼", 117, magicY + 3, game.render.colColor(0x50), game.render.colColor(0x4E));
                        game.render.drawShadowText(magicName, 157, magicY + 3, game.render.colColor(0x21), game.render.colColor(0x23));
                        game.render.drawShadowText("威力", 317, magicY + 3, game.render.colColor(0x5), game.render.colColor(0x7));
                        game.render.drawShadowText(std::format("{}", atk10), 357, magicY + 3, game.render.colColor(0x64), game.render.colColor(0x66));
                        game.render.drawShadowText("經驗", 397, magicY + 3, game.render.colColor(0x5), game.render.colColor(0x7));
                        game.render.drawShadowText(std::format("{}", game.view.state.items[item2].NeedExp), 437, magicY + 3, game.render.colColor(0x64), game.render.colColor(0x66));
                        game.render.drawShadowText("範圍", 477, magicY + 3, game.render.colColor(0x5), game.render.colColor(0x7));
                        game.render.drawShadowText(areaStr, 517, magicY + 3, game.render.colColor(0x64), game.render.colColor(0x66));
                    }
                }

                drawItemFrame(game, x, y);
            };

            showMenuItem();
            game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());

            auto runItemMenu = [&]() -> int
            {
                while (SDL_WaitEvent(&game.gui->event))
                {
                    checkBasicEvent(game);
                    switch (game.gui->event.type)
                    {
                    case SDL_EVENT_KEY_DOWN:
                        if (game.gui->event.key.key == SDLK_DOWN)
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
                            showMenuItem();
                            game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
                        }
                        if (game.gui->event.key.key == SDLK_UP)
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
                            showMenuItem();
                            game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
                        }
                        if (game.gui->event.key.key == SDLK_PAGEDOWN)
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
                            showMenuItem();
                            game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
                        }
                        if (game.gui->event.key.key == SDLK_PAGEUP)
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
                            showMenuItem();
                            game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
                        }
                        if (game.gui->event.key.key == SDLK_RIGHT)
                        {
                            x++;
                            if (x >= col)
                            {
                                x = 0;
                            }
                            showMenuItem();
                            game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
                        }
                        if (game.gui->event.key.key == SDLK_LEFT)
                        {
                            x--;
                            if (x < 0)
                            {
                                x = col - 1;
                            }
                            showMenuItem();
                            game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
                        }
                        break;
                    case SDL_EVENT_KEY_UP:
                        if (game.gui->event.key.key == SDLK_ESCAPE)
                        {
                            return -1;
                        }
                        if (game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_SPACE)
                        {
                            int sel_idx = y * col + x + atlu;
                            if (inventorySlotAt(sel_idx) >= 0)
                            {
                                return game.view.state.inventory[inventorySlotAt(sel_idx)].Number;
                            }
                            return -1;
                        }
                        break;
                    case SDL_EVENT_MOUSE_BUTTON_UP:
                        if (game.gui->event.button.button == SDL_BUTTON_RIGHT)
                        {
                            return -1;
                        }
                        if (game.gui->event.button.button == SDL_BUTTON_LEFT)
                        {
                            // 手机触屏防误触: TouchWalk关闭时(防误触模式)鼠标点击无效，仅虚拟按键可操作
                            if (game.gui->cellPhone != 0 && !game.gui->touchWalk) { break; }
                            int mx = (int)(game.gui->event.button.x / ((float)game.gui->resolutionX / game.render.screenWidth()));
                            int my = (int)(game.gui->event.button.y / ((float)game.gui->resolutionY / game.render.screenHeight()));
                            if (mx >= 110 && mx < 110 + w && my > 90 && my < 308)
                            {
                                int sel_idx = y * col + x + atlu;
                                if (inventorySlotAt(sel_idx) >= 0)
                                {
                                    return game.view.state.inventory[inventorySlotAt(sel_idx)].Number;
                                }
                                return -1;
                            }
                        }
                        break;
                    case SDL_EVENT_MOUSE_WHEEL:
                        // 手机触屏防误触: TouchWalk关闭时(防误触模式)滚轮（手指滑动）无效
                        if (game.gui->cellPhone != 0 && !game.gui->touchWalk) { break; }
                        if (game.gui->event.wheel.y < 0)
                        {
                            y++;
                            if (y >= row)
                            {
                                if (inventorySlotAt(atlu + col * row) >= 0)
                                {
                                    atlu += col;
                                }
                                y = row - 1;
                            }
                            showMenuItem();
                            game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
                        }
                        if (game.gui->event.wheel.y > 0)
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
                            showMenuItem();
                            game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
                        }
                        break;
                    case SDL_EVENT_MOUSE_MOTION:
                    {
                        // 手机触屏防误触: TouchWalk关闭时(防误触模式)鼠标移动无效
                        if (game.gui->cellPhone != 0 && !game.gui->touchWalk) { break; }
                        int mx = (int)(game.gui->event.motion.x / ((float)game.gui->resolutionX / game.render.screenWidth()));
                        int my = (int)(game.gui->event.motion.y / ((float)game.gui->resolutionY / game.render.screenHeight()));
                        if (mx >= 110 && mx < 110 + w && my > 90 && my < 308)
                        {
                            int xp = x, yp = y;
                            x = (mx - 115) / 42;
                            y = (my - 95) / 42;
                            if (x >= col)
                            {
                                x = col - 1;
                            }
                            if (y >= row)
                            {
                                y = row - 1;
                            }
                            if (x < 0)
                            {
                                x = 0;
                            }
                            if (y < 0)
                            {
                                y = 0;
                            }
                            if (x != xp || y != yp)
                            {
                                showMenuItem();
                                game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
                            }
                        }
                        break;
                    }
                    }
                }
                return -1;
            };

            const int selected = runItemMenu();
            if (selected >= 0) return selected;
        }
        game.render.redraw();
        if (game.view.state.location == 2)
        {
            break;
        }
        showMenu(game, 2);
    }
    return -1;
}

void drawItemFrame(GuiContext& game, int x, int y)
{
    int xp = 110, yp = 60, d = 42;
    for (int i = 0; i < 40; i++)
    {
        uint8_t t = 250 - i * 3;
        uint32_t c = SDL_MapSurfaceRGB(game.gui->surfaces().screen, t, t, t);
        game.render.putPixel(game.gui->surfaces().screen, x * d + 6 + i + xp, y * d + 36 + yp, c);
        game.render.putPixel(game.gui->surfaces().screen, x * d + 6 + 39 - i + xp, y * d + 36 + 39 + yp, c);
        game.render.putPixel(game.gui->surfaces().screen, x * d + 6 + xp, y * d + 36 + i + yp, c);
        game.render.putPixel(game.gui->surfaces().screen, x * d + 6 + 39 + xp, y * d + 36 + 39 - i + yp, c);
    }
}

void menuLeave(GuiContext& game)
{
    std::string str = mods::active(game.view).partySelectionPrompt();
    game.render.drawTextWithRect(str, 80, 30, 132, game.render.colColor(0x21), game.render.colColor(0x23));
    int menu = selectOneTeamMember(game, 80, 65, "%3d", 15, 0);
    if (menu >= 0)
    {
        const auto result = game.owner.dismiss(game.view.state.teamList[menu]);
        if (result.outcome.accepted) driveGuiGameOperation(game);
        playGuiGameEvents(game);
    }
    game.render.redraw();
    game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
}


} // namespace kysppc
