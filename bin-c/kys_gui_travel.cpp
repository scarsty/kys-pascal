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
#include "kys_gui_exploration.h"
#include "kys_gui_menu.h"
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

// ---- 使用物品效果 ----

// ---- 事件调用 ----

// ---- 云 ----

// 严格按Pascal版: CloudCreateOnSide先初始化所有字段, CloudCreate再覆盖Positionx
void cloudCreateOnSide(GuiResources& gui, int num)
{
    if (num < 0 || num >= gui.cloudAmount)
    {
        return;
    }
    if ((int)gui.cloud.size() <= num)
    {
        gui.cloud.resize(num + 1);
    }
    gui.cloud[num].Picnum = visualRandom() % std::max(1, gui.cPicAmount);
    gui.cloud[num].Shadow = 0;
    gui.cloud[num].Alpha = 10 + visualRandom() % 50;
    gui.cloud[num].mixColor = (uint32_t)(visualRandom() % 256) + ((uint32_t)(visualRandom() % 256) << 8)
        + ((uint32_t)(visualRandom() % 256) << 16) + ((uint32_t)(visualRandom() % 256) << 24);
    gui.cloud[num].mixAlpha = 10 + visualRandom() % 50;
    gui.cloud[num].Positionx = 0;
    gui.cloud[num].Positiony = visualRandom() % 8640;
    gui.cloud[num].Speedx = 1 + visualRandom() % 3;
    gui.cloud[num].Speedy = 0;
}

void cloudCreate(GuiResources& gui, int num)
{
    cloudCreateOnSide(gui, num);
    if (num >= 0 && num < (int)gui.cloud.size())
    {
        gui.cloud[num].Positionx = visualRandom() % 17280;
    }
}

bool isCave(int snum)
{
    return false;
}

int teleport(GuiContext& game)
{
    game.render.redraw();
    game.render.drawRectangleWithoutFrame(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight(), 0xFF000000, 50);
    WorldMapOverview overview(game.render.screenWidth(), game.render.screenHeight());
    overview.draw(game.render);
    game.render.recordFreshScreen(0, 0, game.render.screenWidth(), game.render.screenHeight());

    auto sceneAt = [&](int x, int y)
    {
        int scene = -1;
        int nearest = 19;
        for (int i = 0; i < game.view.state.sceneAmount; i++)
        {
            int sx = game.view.state.scenes[i].MainEntranceX1;
            int sy = game.view.state.scenes[i].MainEntranceY1;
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
        game.render.loadFreshScreen(0, 0, game.render.screenWidth(), game.render.screenHeight());
        for (int i = 0; i < game.view.state.sceneAmount; i++)
        {
            int sx = game.view.state.scenes[i].MainEntranceX1;
            int sy = game.view.state.scenes[i].MainEntranceY1;
            if (sx > 0 && sx < 480 && sy > 0 && sy < 480)
            {
                auto point = overview.screenPosition(sx, sy);
                game.render.drawRectangleWithoutFrame(game.gui->surfaces().screen, point.x - 2, point.y - 2, 5, 5, 0xFFFFFFFF, 50);
            }
        }
        auto player = overview.screenPosition(game.view.state.worldX, game.view.state.worldY);
        game.render.drawRectangleWithoutFrame(game.gui->surfaces().screen, player.x - 2, player.y - 2, 5, 5, 0xFFFF0000, 50);
        if (hoverScene >= 0)
        {
            auto point = overview.screenPosition(game.view.state.scenes[hoverScene].MainEntranceX1, game.view.state.scenes[hoverScene].MainEntranceY1);
            game.render.drawRectangleWithoutFrame(game.gui->surfaces().screen, point.x - 2, point.y - 2, 5, 5, 0xFFFFFFFF, 50);
            std::string name = cp950toutf8(game.view.state.scenes[hoverScene].Name, sizeof(game.view.state.scenes[hoverScene].Name));
            int width = drawLength(name) * 10 + 7;
            int x = std::clamp(point.x + 7, 0, std::max(0, game.render.screenWidth() - width - 1));
            int y = std::clamp(point.y - 5, 0, std::max(0, game.render.screenHeight() - 29));
            game.render.drawTextWithRectNoUpdate(name, x, y, width, game.render.colColor(5), game.render.colColor(7));
        }
        game.render.updateAllScreen();
    };

    int mx, my;
    getMouseState(*game.gui, mx, my);
    int hoverScene = sceneAt(mx, my);
    drawOverview(hoverScene);
    while (SDL_WaitEvent(&game.gui->event))
    {
        // Drain queued motion before redrawing. Clicks use their own coordinates,
        // so neither a previous hover nor a later pointer move changes the target.
        do
        {
            checkBasicEvent(game);
            switch (game.gui->event.type)
            {
            case SDL_EVENT_KEY_UP:
                if (game.gui->event.key.key == SDLK_ESCAPE || game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_SPACE)
                {
                    return 0;
                }
                break;
            case SDL_EVENT_MOUSE_MOTION:
                mx = (int)std::lround(game.gui->event.motion.x * game.render.screenWidth() / game.gui->resolutionX);
                my = (int)std::lround(game.gui->event.motion.y * game.render.screenHeight() / game.gui->resolutionY);
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (game.gui->event.button.button == SDL_BUTTON_RIGHT)
                {
                    return 0;
                }
                if (game.gui->event.button.button == SDL_BUTTON_LEFT)
                {
                    mx = (int)std::lround(game.gui->event.button.x * game.render.screenWidth() / game.gui->resolutionX);
                    my = (int)std::lround(game.gui->event.button.y * game.render.screenHeight() / game.gui->resolutionY);
                    int scene = sceneAt(mx, my);
                    auto tile = overview.mapPosition((float)mx, (float)my);
                    if (scene >= 0)
                    {
                        tile = { game.view.state.scenes[scene].MainEntranceX1, game.view.state.scenes[scene].MainEntranceY1 };
                    }
                    if (inRegion(tile.x, tile.y, 0, 0, 480, 480))
                    {
                        const auto result = game.owner.beginAction(TeleportAction{tile.x, tile.y, scene});
                        if (!result.accepted) { showSaveFailure(game, result); continue; }
                        driveGuiGameOperation(game);
                        if (game.view.state.location == 1)
                        {
                            saveGuiGameSlot(game.owner, 11);
                            walkInScene(game);
                        }
                        game.gui->event.key.key = 0;
                        game.gui->event.button.button = 0;
                        return 1;
                    }
                }
                break;
            }
        } while (SDL_PollEvent(&game.gui->event));
        int nextHover = sceneAt(mx, my);
        if (nextHover != hoverScene)
        {
            hoverScene = nextHover;
            drawOverview(hoverScene);
        }
    }
    return 0;
}

int teleportByList(GuiContext& game)
{
    if (game.view.state.sceneAmount <= 0)
    {
        return 0;
    }

    std::vector<std::string> sceneMenu;
    std::vector<int> sceneIdx;
    std::vector<std::string> sortKey;
    sceneMenu.reserve(game.view.state.sceneAmount);
    sceneIdx.reserve(game.view.state.sceneAmount);
    sortKey.reserve(game.view.state.sceneAmount);

    // 仅显示当前可进入的场景，并提取排序键（末字符）
    for (int i = 0; i < game.view.state.sceneAmount; i++)
    {
        if (!game.owner.validateAction(TeleportAction{-1, -1, i}).accepted)
        {
            continue;
        }
        sceneIdx.push_back(i);
        std::string nameStr = cp950toutf8(game.view.state.scenes[i].Name, sizeof(game.view.state.scenes[i].Name));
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
        game.render.redraw();
        game.render.drawTextWithRect("無可傳送場景", 80, 30, 172, game.render.colColor(0x21), game.render.colColor(0x23));
        waitAnyKey(game);
        return 0;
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
        std::string nameStr = cp950toutf8(game.view.state.scenes[sc].Name, sizeof(game.view.state.scenes[sc].Name));
        if (drawLength(nameStr) <= 0)
        {
            nameStr = std::format("場景{}", sc);
        }
        sceneMenu[i] = nameStr;
    }

    game.render.redraw();
    game.render.drawTextWithRect("傳送列表", 80, 30, 640, game.render.colColor(0x21), game.render.colColor(0x23));
    int maxShowRows = 16;
    if (game.gui->cellPhone == 1)
    {
        maxShowRows = 8;
    }
    int menu = commonGridMenu(game, 80, 60, 5, 128, maxShowRows, sceneMenu);
    if (menu < 0)
    {
        return 0;
    }

    int scene = sceneIdx[menu];
    const auto result = game.owner.beginAction(TeleportAction{-1, -1, scene});
    if (!result.accepted) { showSaveFailure(game, result); return 0; }
    driveGuiGameOperation(game);
    saveGuiGameSlot(game.owner, 11);
    walkInScene(game);
    return 1;
}

// StartAmi: 显示开场文字(list/start.txt)
void showIntroduction(GuiContext& game, const std::string& text)
{
    playScreenFade(game, true);
    game.render.redraw();
    std::string str = text;
    if (str.empty())
    {
        return;
    }
    int len = (int)str.size();
    str.push_back('\r');

    int x = 30, y = 80;
    game.render.drawRectangleWithoutFrame(game.gui->surfaces().screen, 0, 0, game.gui->centerX * 2, game.gui->centerY * 2, 0, 60);

    int p = 0;
    for (int i = 0; i <= len; i++)
    {
        if (str[i] == '\n')
        {
            str[i] = ' ';
        }
        if (str[i] == '\r')
        {
            std::string line = str.substr(p, i - p);
            game.render.drawShadowText(line, x, y, game.render.colColor(0xFF), game.render.colColor(0xFF));
            p = i + 1;
            y += 25;
            game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
        }
        if (str[i] == '*')
        {
            str[i] = ' ';
            y = 80;
            game.render.redraw();
            waitAnyKey(game);
            game.render.drawRectangleWithoutFrame(game.gui->surfaces().screen, 0, 50, game.gui->centerX * 2, game.gui->centerY * 2 - 100, 0, 60);
        }
    }
    waitAnyKey(game);
    playScreenFade(game, true);
}

// EnterString (from event system, moved here for accessibility)
bool enterString(GuiContext& game, std::string& str, int x, int y, int w, int h)
{
#ifdef __EMSCRIPTEN__
    return webEnterString(str);
#endif
    int drawX = x;
    int drawY = y;
    if (game.gui->cellPhone != 0)
    {
        // On phone, keep input box away from IME by pinning it near top-left.
        drawX = 8;
        drawY = 8;
    }
    SDL_Rect r = { drawX, drawY, w, h };
    SDL_StartTextInput(game.gui->window);
    SDL_SetTextInputArea(game.gui->window, &r, 0);
    int tick = 0;
    while (true)
    {
        tick++;
        game.render.redraw();
        std::string display = str;
        if ((tick / 16) % 2 == 0)
        {
            display += "_";
        }
        game.render.drawTextWithRect(display, drawX, drawY, w, game.render.colColor(0x66), game.render.colColor(0x63));
        SDL_PollEvent(&game.gui->event);
        checkBasicEvent(game);
        switch (game.gui->event.type)
        {
        case SDL_EVENT_TEXT_INPUT:
            str += game.gui->event.text.text;
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (game.gui->event.button.button == SDL_BUTTON_RIGHT)
            {
                SDL_StopTextInput(game.gui->window);
                return false;
            }
            break;
        case SDL_EVENT_KEY_UP:
            if (game.gui->event.key.key == SDLK_RETURN)
            {
                SDL_StopTextInput(game.gui->window);
                return true;
            }
            if (game.gui->event.key.key == SDLK_ESCAPE)
            {
                SDL_StopTextInput(game.gui->window);
                return false;
            }
            if (game.gui->event.key.key == SDLK_BACKSPACE)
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
        }
        SDL_Delay(16);
    }
}


} // namespace kysppc
