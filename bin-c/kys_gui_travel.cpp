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
#include "kys_gui_exploration.h"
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

// ---- 使用物品效果 ----

// ---- 事件调用 ----

// ---- 云 ----

// 严格按Pascal版: CloudCreateOnSide先初始化所有字段, CloudCreate再覆盖Positionx

bool isCave(int snum)
{
    return false;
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

// StartAmi: 显示开场文字(list/start.txt)
UiTask<void> GuiSession::playIntroduction(std::string str)
{
    co_await fade(true);

    if (str.empty())
    {
        co_return;
    }
    int len = (int)str.size();
    str.push_back('\r');

    int x = 30, y = 80;
    std::vector<std::string> visible;
    auto introductionLayer = render.layer([&]
        {
            render.drawRectangleWithoutFrame(render.surfaces().screen, 0, 0, render.screenWidth(), render.screenHeight(), 0, 60);
            for (size_t row = 0; row < visible.size(); ++row)
            {
                render.drawShadowText(visible[row], x, 80 + int(row) * 25, render.colColor(255), render.colColor(255));
            }
        });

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
            visible.push_back(line);
            p = i + 1;
            y += 25;
            render.requestFrame();
        }
        if (str[i] == '*')
        {
            str[i] = ' ';
            y = 80;
            co_await menus.key();
            visible.clear();
        }
    }
    co_await menus.key();
    co_await fade(true);
    introductionLayer.hide();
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

} // namespace kysppc
