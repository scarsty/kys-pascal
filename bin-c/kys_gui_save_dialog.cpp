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
#include "kys_gui_startup.h"
#include "kys_gui_exploration.h"
#include "kys_gui_menu.h"
#include "kys_gui_save_dialog.h"
#include "kys_gui_settings.h"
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

int menuSystem(GuiContext& game)
{
    std::string word[4];
    word[0] = "讀取";
    word[1] = "存檔";
    word[2] = "設置";
    word[3] = "離開";
    int i = 0;
    while (i >= 0)
    {
        i = commonMenu(game, 80, 30, 46, word, i);
        switch (i)
        {
        case 0: menuLoad(game); break;
        case 1: menuSave(game); break;
        case 2: menuSettings(game); break;
        case 3: menuQuit(game); break;
        }
        if (game.view.state.location == 3)
        {
            break;
        }
        game.render.redraw();
        showMenu(game, 6);
        game.render.updateScreen(game.gui->surfaces().screen, 133, 0, game.render.screenWidth() - 133, game.render.screenHeight());
    }
    return i;
}

static std::string getFileDateStr(const std::string& filename)
{
    auto t = filefunc::getFileTime(filename);
    return t.empty() ? "-------------------" : t;
}

void showSaveFailure(GuiContext& game, const ActionResult& outcome)
{
    if (outcome.accepted) return;
    game.render.drawTextWithRect(outcome.reason, 80, 230, 560, game.render.colColor(0x64), game.render.colColor(0x66));
    waitAnyKey(game);
}

void menuLoad(GuiContext& game)
{
    const char* names[] = { "進度一", "進度二", "進度三", "進度四", "進度五",
        "進度六", "進度七", "進度八", "進度九", "進度十", "自動檔" };
    std::string menuStr[11];
    for (int i = 0; i < 11; i++)
    {
        const auto filename = guiGameSlotDisplayPath(game.view, i + 1).string();
        menuStr[i] = std::string(names[i]) + " " + getFileDateStr(filename);
    }
    int sel = commonMenu(game, 133, 30, 267, menuStr);
    if (sel >= 0)
    {
        const auto outcome = loadGuiGameSlot(game.owner, sel + 1);
        if (!outcome.accepted) { showSaveFailure(game, outcome); return; }
        game.resetPresentation();
        playGuiGameEvents(game);
        game.render.redraw();
        if (game.view.state.location == 1)
        {
            showSceneName(game, game.view.state.currentScene);
        }
        game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
    }
    showMenu(game, 6);
}

int menuLoadAtBeginning(GuiContext& game)
{
    const char* names[] = { "載入進度一", "載入進度二", "載入進度三", "載入進度四", "載入進度五",
        "載入進度六", "載入進度七", "載入進度八", "載入進度九", "載入進度十", "載入自動檔" };
    game.render.redraw();
    game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
    std::string menuStr[11];
    for (int i = 0; i < 11; i++)
    {
        const auto filename = guiGameSlotDisplayPath(game.view, i + 1).string();
        menuStr[i] = std::string(names[i]) + " " + getFileDateStr(filename);
    }
    int sel = commonMenu(game, game.gui->centerX - 150, game.gui->centerY - 100, 307, menuStr);
    if (sel >= 0)
    {
        const auto outcome = loadGuiGameSlot(game.owner, sel + 1);
        if (!outcome.accepted) { showSaveFailure(game, outcome); return -1; }
        game.resetPresentation();
        playGuiGameEvents(game);
        playScreenFade(game, true);
    }
    return sel;
}

void menuSave(GuiContext& game)
{
    const auto availability = evaluateGameSave(game.view.state);
    if (!availability.accepted)
    {
        game.render.drawTextWithRect("請先完成事件後再存檔", 133, 30, 240, game.render.colColor(0x21), game.render.colColor(0x23));
        waitAnyKey(game);
        return;
    }
    const char* names[] = { "進度一", "進度二", "進度三", "進度四", "進度五",
        "進度六", "進度七", "進度八", "進度九", "進度十" };
    std::string menuStr[10];
    for (int i = 0; i < 10; i++)
    {
        const auto filename = guiGameSlotDisplayPath(game.view, i + 1).string();
        menuStr[i] = std::string(names[i]) + " " + getFileDateStr(filename);
    }
    int sel = commonMenu(game, 133, 30, 267, menuStr);
    if (sel >= 0)
    {
        showSaveFailure(game, saveGuiGameSlot(game.owner, sel + 1));
    }
    showMenu(game, 6);
}

void menuQuit(GuiContext& game)
{
    std::string menuStr[2];
    menuStr[0] = "取消";
    menuStr[1] = "確認";
    int menu = commonMenu(game, 133, 30, 45, menuStr);
    if (menu == 1)
    {
        game.owner.beginAction(ReturnToTitleAction{});
        return;
    }
}


} // namespace kysppc
