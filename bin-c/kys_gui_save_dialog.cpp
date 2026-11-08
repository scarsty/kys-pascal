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
#include "kys_gui_exploration.h"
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

} // namespace kysppc
