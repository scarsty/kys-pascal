#include "kys_gui_resources.h"
#include "kys_battle_gui.h"
#include "kys_queries.h"
#include "kys_gui_context.h"
#include "kys_content_io.h"
#include "kys_frontend.h"
#include "kys_presenter.h"
// kys_main.cpp - 游戏主流程实现
// 对应 kys_main.pas

#include "INIReader.h"
#include "filefunc.h"
#include "kys_draw.h"
#include "kys_audio.h"
#include "kys_assets.h"
#include "kys_engine_draw.h"
#include "kys_gui_utils.h"
#include "kys_main.h"
#include "kys_gui_exploration.h"
#include "kys_gui_travel.h"
#include "kys_rules.h"
#include "mods/mod.h"
#include "rules/growth_state.h"

#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>
#include <SDL3_ttf/SDL_ttf.h>
#ifdef __EMSCRIPTEN__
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

// ---- 实现 ----

void run(bool phoneMode)
{
    try
    {
        std::string appPath;
#ifdef _WIN32
        SetConsoleOutputCP(65001);
        appPath = "";
#elif defined(__ANDROID__)
        appPath = "/sdcard/kys-pascal/";
        if (!filefunc::fileExist(appPath + "kysmod.ini") && !filefunc::fileExist(appPath + "games.ini"))
        {
            const char* extPath = SDL_GetAndroidExternalStoragePath();
            if (extPath && extPath[0] != '\0')
            {
                appPath = std::string(extPath) + "/";
            }
        }

        SDL_Log("[kys] AppPath=%s", appPath.c_str());
        SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
        phoneMode = true;
#else
        appPath = "";
#endif

        //CellPhone = 1;    //仅调试使用

        if (filefunc::fileExist(appPath + "games.ini"))
        {
            INIReaderNormal ini;
            ini.loadFile(appPath + "games.ini");
            int current = ini.getInt("games", "current", 0);
            std::string str = ini.getString("games", std::to_string(current), "yuan:kys-pascal");
            current = str.find("kys");
            str = str.substr(current, 20);
            appPath = appPath + str + '/';
        }

        SDL_Log("[kys] New AppPath=%s", appPath.c_str());

        Game ownedGame(appPath.empty() ? "." : appPath, appPath + "../kys-pascal/");
        GuiSession game(ownedGame);
        game.run(phoneMode);
    }
    catch (const GuiExit&) {}
}

void GuiSession::run(bool phoneMode)
{
    initialize(phoneMode);
    runFlow(start());
}

void GuiSession::initialize(bool phoneMode)
{
    preferences.cellPhone = phoneMode ? 1 : 0;

    menus.readFiles();
    menus.setModVersion();

    // 初始化 TTF
    render.initializeWindow();

    audio.setVolume(preferences.volume, preferences.soundVolume);
    audio.initialize(view.content.appPath, view.content.appPathCommon);

    input.watchEvents();
}

[[noreturn]] void requestQuit() { throw GuiExit{}; }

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

// ---- 游戏开始画面 ----

UiTask<void> GuiSession::start()
{
    audio.playMusic(preferences.startMusic, -1);
    owner.beginAction(ReturnToTitleAction{});

    render.requestFrame();

    preferences.beginTime = visualRandom() % 1440;
    preferences.nowTime = preferences.beginTime;
    animation.mainMapStep = 0;
    preferences.fullscreen = 0;
    for (int i = 0; i < preferences.cloudAmount; i++)
    {
        render.cloudCreate(i);
    }

    int x = preferences.titlePosition.x, y = preferences.titlePosition.y;
    int menu = 0;
    auto paintTitle = [&]
    {
        if (view.state.control.location == 3)
        {
            render.drawTitlePic(0, x, y);
            render.drawTitlePic(menu + 1, x, y + menu * 20);
        }
    };
    auto titleLayer = render.layer(paintTitle);

    render.requestFrame();

#ifdef __EMSCRIPTEN__
    EM_ASM({ Module.gameReady($0, $1); }, render.screenWidth(), render.screenHeight());
#endif
    bool selected = false;
    const UiBindings controls{.navigation = UiNavigation::Release};
    while (auto action = co_await input.nextAction(controls))
    {
        switch (action->kind)
        {
        case UiActionKind::Navigate:
            menu = (menu + action->dy + 3) % 3;
            render.requestFrame();
            break;
        case UiActionKind::Confirm:
            if (!action->fromPointer()) selected = true;
            else if (action->x > x && action->x < x + 80 && action->y > y && action->y < y + 60)
            {
                selected = true;
                menu = (int(action->y) - y) / 20;
            }
            break;
        case UiActionKind::PointerMove:
            if (action->x > x && action->x < x + 80 && action->y > y && action->y < y + 60)
            {
                int hovered = (int(action->y) - y) / 20;
                if (hovered != menu) { menu = hovered; render.requestFrame(); }
            }
            break;
        default: break;
        }
        if (selected)
        {
            switch (menu)
            {
            case 2: co_return;
            case 1:
                if (co_await menus.menuLoadAtBeginning() >= 0)
                {
                    titleLayer.hide();
                    if (view.state.control.location == 1) co_await exploration.walkInScene();
                    co_await exploration.walk();
                }
                break;
            case 0:
                titleLayer.hide();
                if (co_await startNewGame())
                {
                    if (view.state.control.location == 1) co_await exploration.walkInScene();
                    co_await exploration.walk();
                }
                break;
            }
            owner.beginAction(ReturnToTitleAction{});
            titleLayer.show(paintTitle);
            render.requestFrame();
            selected = false;
        }
    }
    co_return;
}

// Show explicit actions so both keyboard and touch users can finish character creation.
UiTask<bool> GuiSession::acceptStartingStats(bool fixed)
{
    const int width = 170, height = 30, gap = 16;
    const int y = render.screenHeight() - height - 10;
    const int left = (render.screenWidth() - (fixed ? width : 2 * width + gap)) / 2;
    auto hit = [&](float px, float py)
    {
        if (py < y || py >= y + height) return -1;
        if (px >= left && px < left + width) return fixed ? 1 : 0;
        if (!fixed && px >= left + width + gap && px < left + 2 * width + gap) return 1;
        return -1;
    };
    int mouseX, mouseY;
    input.getMouseState(mouseX, mouseY);
    int hovered = hit(mouseX, mouseY);
    auto button = [&](int x, int index, const std::string& label)
    {
        const bool active = hovered == index;
        render.drawRectangle(render.surfaces().screen, x, y, width, height, 0,
            render.colColor(active ? 0x64 : 0xFF), 50);
        render.drawShadowText(label, x + 10, y + 5,
            render.colColor(active ? 0x64 : 0x05), render.colColor(active ? 0x66 : 0x07));
    };
    auto buttonLayer = render.layer([&]
        {
            if (!fixed)
                button(left, 0, "重抽（空格）");
            button(fixed ? left : left + width + gap, 1, "確定（回車）");
        });
    render.requestFrame();
    const UiBindings controls{.space = UiActionKind::Reroll, .secondary = UiActionKind::None};
    while (auto action = co_await input.nextAction(controls))
    {
        switch (action->kind)
        {
        case UiActionKind::Cancel: co_return true;
        case UiActionKind::Reroll:
            if (!fixed) co_return false;
            break;
        case UiActionKind::Confirm:
            if (!action->fromPointer()) co_return true;
            if (int index = hit(action->x, action->y); index >= 0) co_return index == 1;
            break;
        case UiActionKind::PointerMove:
        {
            int index = hit(action->x, action->y);
            if (index != hovered)
            {
                hovered = index;
                render.requestFrame();
            }
            break;
        }
        default: break;
        }
    }
    co_return true;
}

// The GUI collects local input, submits complete commands and plays returned output.
// Character generation and scene entry progress only through owned stages.
UiTask<void> GuiSession::driveGuiGameOperation()
{
    while (hasAutomaticWork(view.state) || needsGameInput(view.state))
    {
        const auto pending = owner.pendingDecision();
        if (const auto* creation = std::get_if<CharacterNameDecision>(&pending))
        {
            auto titleLayer = render.layer([&]
                {
                    render.drawTextWithRectNoUpdate("請輸入主角之姓名", preferences.centerX - 83, preferences.centerY - 30, 166, render.colColor(0x21), render.colColor(0x23));
                });
            render.requestFrame();
            std::string name = creation->initial;
            bool named = co_await menus.enterString(name, preferences.centerX - 43, preferences.centerY + 10, 86, 100);
            owner.beginAction(AnswerCharacterName{creation->id, name, !named});
        }
        else if (const auto* creation = std::get_if<StartingStatsDecision>(&pending))
        {
            auto statusLayer = render.layer([&]
                {
                    menus.showStatus(0);
                });
            render.requestFrame();
            bool accept = co_await acceptStartingStats(creation->fixedStats);
            owner.beginAction(AnswerStartingStats{creation->id, accept});
        }
        else { co_await driveGuiGameStep(); continue; }
        co_await playGuiGameEvents();
    }
    co_return;
}

} // namespace kysppc
