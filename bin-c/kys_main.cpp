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
    preferences.cellPhone = phoneMode ? 1 : 0;

    menus.readFiles();
    menus.setModVersion();

    // 初始化 TTF
    render.initializeWindow();

    audio.setVolume(preferences.volume, preferences.soundVolume);
    audio.initialize(view.content.appPath, view.content.appPathCommon);

    input.watchEvents();

    start();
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

void GuiSession::start()
{
    audio.playMusic(preferences.startMusic, -1);
    owner.beginAction(ReturnToTitleAction{});
    render.redraw();
    render.updateScreen(render.surfaces().screen, 0, 0, render.screenWidth(), render.screenHeight());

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
    render.redraw();
    render.drawTitlePic(0, x, y);
    render.drawTitlePic(menu + 1, x, y + menu * 20);
    render.updateScreen(render.surfaces().screen, 0, 0, render.screenWidth(), render.screenHeight());

#ifdef __EMSCRIPTEN__
    EM_ASM({ Module.gameReady($0, $1); }, render.screenWidth(), render.screenHeight());
#endif
    bool selected = false;
    while (input.wait())
    {
        input.checkBasicEvent();
        switch (input.event().type)
        {
        case SDL_EVENT_KEY_UP:
            if (input.event().key.key == SDLK_RETURN || input.event().key.key == SDLK_SPACE)
            {
                selected = true;
            }
            if (input.event().key.key == SDLK_UP)
            {
                menu--;
                if (menu < 0)
                {
                    menu = 2;
                }
                render.redraw();
                render.drawTitlePic(0, x, y);
                render.drawTitlePic(menu + 1, x, y + menu * 20);
                render.updateScreen(render.surfaces().screen, 0, 0, render.screenWidth(), render.screenHeight());
            }
            if (input.event().key.key == SDLK_DOWN)
            {
                menu++;
                if (menu > 2)
                {
                    menu = 0;
                }
                render.redraw();
                render.drawTitlePic(0, x, y);
                render.drawTitlePic(menu + 1, x, y + menu * 20);
                render.updateScreen(render.surfaces().screen, 0, 0, render.screenWidth(), render.screenHeight());
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (input.event().button.button == SDL_BUTTON_LEFT)
            {
                int mx = (int)(input.event().button.x / ((float)preferences.resolutionX / render.screenWidth()));
                int my = (int)(input.event().button.y / ((float)preferences.resolutionY / render.screenHeight()));
                if (mx > x && mx < x + 80 && my > y && my < y + 60)
                {
                    selected = true;
                    menu = (my - y) / 20;
                }
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
        {
            int mx = (int)(input.event().motion.x / ((float)preferences.resolutionX / render.screenWidth()));
            int my = (int)(input.event().motion.y / ((float)preferences.resolutionY / render.screenHeight()));
            if (mx > x && mx < x + 80 && my > y && my < y + 60)
            {
                int menup = menu;
                menu = (my - y) / 20;
                if (menu != menup)
                {
                    render.redraw();
                    render.drawTitlePic(0, x, y);
                    render.drawTitlePic(menu + 1, x, y + menu * 20);
                    render.updateScreen(render.surfaces().screen, 0, 0, render.screenWidth(), render.screenHeight());
                }
            }
            break;
        }
        }
        if (selected)
        {
            switch (menu)
            {
            case 2: return;    // 退出
            case 1:            // 读档
                if (menus.menuLoadAtBeginning() >= 0)
                {
                    if (view.state.location == 1)
                    {
                        exploration.walkInScene();
                    }
                    exploration.walk();
                }
                break;
            case 0:    // 新游戏
                if (startNewGame())
                {
                    if (view.state.location == 1) exploration.walkInScene();
                    exploration.walk();
                }
                break;
            }
            owner.beginAction(ReturnToTitleAction{});
            render.redraw();
            render.drawTitlePic(0, x, y);
            render.drawTitlePic(menu + 1, x, y + menu * 20);
            render.updateScreen(render.surfaces().screen, 0, 0, render.screenWidth(), render.screenHeight());
            selected = false;
        }
    }
}

// Show explicit actions so both keyboard and touch users can finish character creation.
bool GuiSession::acceptStartingStats(bool fixed)
{
    const int width = 170, height = 30, gap = 16;
    const int y = render.screenHeight() - height - 10;
    const int left = (render.screenWidth() - (fixed ? width : 2 * width + gap)) / 2;
    auto button = [&](int x, const std::string& label)
    {
        render.drawRectangle(render.surfaces().screen, x, y, width, height, 0, render.colColor(0xFF), 50);
        render.drawShadowText(label, x + 10, y + 5, render.colColor(0x64), render.colColor(0x66));
    };
    if (!fixed)
        button(left, "重抽（空格）");
    button(fixed ? left : left + width + gap, "確定（回車）");
    render.updateScreen(render.surfaces().screen, 0, 0, render.screenWidth(), render.screenHeight());
    while (input.wait())
    {
        input.checkBasicEvent();
        if (input.event().type == SDL_EVENT_KEY_UP)
        {
            if (input.event().key.key == SDLK_RETURN || input.event().key.key == SDLK_KP_ENTER || input.event().key.key == SDLK_ESCAPE)
                return true;
            if (!fixed && input.event().key.key == SDLK_SPACE)
                return false;
        }
        else if (input.event().type == SDL_EVENT_MOUSE_BUTTON_UP && input.event().button.button == SDL_BUTTON_LEFT)
        {
            int x = static_cast<int>(input.event().button.x * render.screenWidth() / preferences.resolutionX);
            int mouseY = static_cast<int>(input.event().button.y * render.screenHeight() / preferences.resolutionY);
            if (mouseY >= y && mouseY < y + height)
            {
                if (x >= left && x < left + width)
                    return fixed;
                if (!fixed && x >= left + width + gap && x < left + 2 * width + gap)
                    return true;
            }
        }
    }
    return true;
}

// The GUI collects local input, submits complete commands and plays returned output.
// Character generation and scene entry progress only through owned stages.
void GuiSession::driveGuiGameOperation()
{
    while (hasAutomaticWork(view.state) || needsGameInput(view.state))
    {
        const auto pending = owner.pendingDecision();
        if (const auto* creation = std::get_if<CharacterNameDecision>(&pending))
        {
            render.redraw();
            render.drawTextWithRect("請輸入主角之姓名", preferences.centerX - 83, preferences.centerY - 30, 166, render.colColor(0x21), render.colColor(0x23));
            std::string name = creation->initial;
            bool named = menus.enterString(name, preferences.centerX - 43, preferences.centerY + 10, 86, 100);
            owner.beginAction(AnswerCharacterName{creation->id, name, !named});
        }
        else if (const auto* creation = std::get_if<StartingStatsDecision>(&pending))
        {
            render.redraw(); menus.showStatus(0);
            render.updateScreen(render.surfaces().screen, 0, 0, render.screenWidth(), render.screenHeight());
            bool accept = acceptStartingStats(creation->fixedStats);
            owner.beginAction(AnswerStartingStats{creation->id, accept});
        }
        else { driveGuiGameStep(); continue; }
        playGuiGameEvents();
    }
}

} // namespace kysppc
