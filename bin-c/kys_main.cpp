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
#include "kys_engine_text.h"
#include "kys_gui_platform.h"
#include "kys_gui_utils.h"
#include "kys_main.h"
#include "kys_gui_startup.h"
#include "kys_gui_exploration.h"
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
        GuiContext game(ownedGame);
        game.gui->cellPhone = phoneMode ? 1 : 0;

        readFiles(game);
        setModVersion(game);

        // 初始化 TTF
        game.gui->initializeVideo();
        game.gui->initializeFonts();
#ifndef __EMSCRIPTEN__
        game.render.initialFonts();
#endif

        // 初始化视频
        srand((unsigned)time(nullptr));
        uint32_t screenFlag = SDL_WINDOW_RESIZABLE;
#ifdef __EMSCRIPTEN__
        screenFlag |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
#endif
        game.gui->window = SDL_CreateWindow(game.gui->title.c_str(), game.gui->resolutionX, game.gui->resolutionY, screenFlag);
        if (!game.gui->window) throw std::runtime_error(SDL_GetError());
        if (game.gui->cellPhone == 1)
        {
            SDL_SetWindowFullscreen(game.gui->window, true);
            game.gui->fullscreen = 1;
        }
        else if (game.gui->fullscreen != 0)
        {
            SDL_SetWindowFullscreen(game.gui->window, true);
            game.gui->fullscreen = 1;
        }
        SDL_GetWindowSize(game.gui->window, &game.gui->resolutionX, &game.gui->resolutionY);
        kyslog(std::format("Window size: {}x{}", game.gui->resolutionX, game.gui->resolutionY).c_str());

        const char* rendererName = "direct3d";
#ifdef _WIN32
        if (game.gui->rendererDriverIndex == 1)
        {
            rendererName = "opengl";
        }
        if (game.gui->rendererDriverIndex == 2)
        {
            rendererName = "software";
        }
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "direct3d,direct3d12,direct3d11,opengl,software");
#elif defined(__EMSCRIPTEN__)
        rendererName = "opengles2";
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2,software");
#else
        rendererName = "opengles2";
        if (game.gui->rendererDriverIndex == 1)
        {
            rendererName = "opengl";
        }
        if (game.gui->rendererDriverIndex == 2)
        {
            rendererName = "software";
        }
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2,opengl,software");
#endif
        game.gui->renderer = SDL_CreateRenderer(game.gui->window, rendererName);
        if (!game.gui->renderer) throw std::runtime_error(SDL_GetError());
        game.gui->surfaces().screen = SDL_CreateSurface(game.gui->centerX * 2, game.gui->centerY * 2,
            SDL_GetPixelFormatForMasks(32, rMask, gMask, bMask, aMask));
        if (!game.gui->surfaces().screen) throw std::runtime_error(SDL_GetError());
        game.gui->screenTexture = SDL_CreateTexture(game.gui->renderer, SDL_PIXELFORMAT_ARGB8888,
            SDL_TEXTUREACCESS_STREAMING, game.gui->centerX * 2, game.gui->centerY * 2);
        if (!game.gui->screenTexture) throw std::runtime_error(SDL_GetError());
        game.render.applyRenderScale();
        game.gui->surfaces().freshScreen = SDL_CreateSurface(game.gui->centerX * 2, game.gui->centerY * 2,
            SDL_GetPixelFormatForMasks(32, rMask, gMask, bMask, aMask));
        if (!game.gui->surfaces().freshScreen) throw std::runtime_error(SDL_GetError());

        game.gui->imageWidth = (36 * 32 + game.gui->centerX) * 2;
        game.gui->imageHeight = (18 * 32 + game.gui->centerY) * 2;

        game.gui->surfaces().imgScene = SDL_CreateSurface(game.gui->imageWidth, game.gui->imageHeight,
            SDL_GetPixelFormatForMasks(32, rMask, gMask, bMask, aMask));
        if (!game.gui->surfaces().imgScene) throw std::runtime_error(SDL_GetError());
        game.gui->surfaces().imgSceneBack = SDL_CreateSurface(game.gui->imageWidth, game.gui->imageHeight,
            SDL_GetPixelFormatForMasks(32, rMask, gMask, bMask, aMask));
        if (!game.gui->surfaces().imgSceneBack) throw std::runtime_error(SDL_GetError());
        game.gui->surfaces().imgBField = SDL_CreateSurface(game.gui->imageWidth, game.gui->imageHeight,
            SDL_GetPixelFormatForMasks(32, rMask, gMask, bMask, aMask));
        if (!game.gui->surfaces().imgBField) throw std::runtime_error(SDL_GetError());
        game.gui->surfaces().imgBBuild = SDL_CreateSurface(game.gui->imageWidth, game.gui->imageHeight,
            SDL_GetPixelFormatForMasks(32, rMask, gMask, bMask, aMask));
        if (!game.gui->surfaces().imgBBuild) throw std::runtime_error(SDL_GetError());

        game.gui->blockImg.resize(game.gui->imageWidth * game.gui->imageHeight, 0);
        game.gui->blockImg2.resize(game.gui->imageWidth * game.gui->imageHeight, 0);

        game.gui->audio.setVolume(game.gui->volume, game.gui->soundVolume);
        game.gui->audio.initialize(game.view.content.appPath, game.view.content.appPathCommon);

        game.gui->watchEvents(&game);
        game.gui->mutex = SDL_CreateMutex();

        start(game);
    }
    catch (const GuiExit&) {}
}

[[noreturn]] void requestQuit() { throw GuiExit{}; }

void setModVersion(GuiContext& game)
{
    game.gui->audio.configure(200, 300, 200);
    game.gui->startMusic = 16;
    game.gui->title = "All Heros in Kam Yung's Stories - Replicated Edition";
    game.gui->openPicPosition = { -1, -1 };
    game.gui->titlePosition.x = game.gui->centerX - 320 + 275;
    game.gui->titlePosition.y = game.gui->centerY - 220 + 125;

    const auto defaults = mods::active(game.view).presentationDefaults();
    if (defaults.title) game.gui->title = *defaults.title;
    if (defaults.titleX) game.gui->titlePosition.x = *defaults.titleX;
    if (defaults.titleY) game.gui->titlePosition.y = *defaults.titleY;
    if (defaults.startMusic) game.gui->startMusic = *defaults.startMusic;
    game.gui->audio.configure(defaults.musicCount, 300, 200);
}

void readFiles(GuiContext& game)
{
    INIReaderNormal ini;
    ini.loadFile(game.view.content.appPath + "kysmod.ini");
    game.gui->battleSpeed = ini.getInt("system", "BATTLE_SPEED", 10);
    game.gui->walkSpeed = ini.getInt("system", "WALK_SPEED", 10);
    game.gui->walkSpeed2 = ini.getInt("system", "WALK_SPEED2", game.gui->walkSpeed);
    game.gui->smooth = ini.getInt("system", "SMOOTH", 1);
    game.gui->simple = ini.getInt("system", "SIMPLE", 1);
    game.gui->volume = ini.getInt("music", "VOLUME", 30);
    game.gui->soundVolume = ini.getInt("music", "VOLUMEWAV", 30);
    game.gui->sound3D = ini.getInt("music", "SOUND3D", 1);
    game.gui->worldAnimationEnabled = ini.getInt("system", "MMAPAMI", 1);
    game.gui->showSubsceneName = ini.getInt("system", "SHOW_SUBSCENE_NAME", 0);
    game.gui->showBattleHp = ini.getInt("system", "SHOW_BATTLE_HP", 1);
    game.gui->fullscreen = ini.getInt("system", "FULLSCREEN", 0);
    game.gui->chineseFontSize = ini.getInt("system", "CHINESE_FONT_SIZE", 20);
    game.gui->englishFontSize = ini.getInt("system", "ENGLISH_FONT_SIZE", 19);
    game.gui->nightEffect = ini.getInt("system", "NIGHT_EFFECT", 0);
    game.gui->expandGround = ini.getInt("system", "EXPAND_GROUND", 0);
    game.gui->wmp4Pic = ini.getInt("system", "WMP_4_PIC", 0);
    game.gui->touchWalk = ini.getInt("system", "TOUCH_WALK", 1);
    game.gui->rendererDriverIndex = ini.getInt("system", "RENDERER", 0);

    if (game.gui->cellPhone != 0)
    {
        game.gui->showVirtualKey = ini.getInt("system", "VirtualKey", 1);
        game.gui->virtualCrossX = ini.getInt("system", "VirtualCrossX", 100);
        game.gui->virtualCrossY = ini.getInt("system", "VirtualCrossY", 250);
        int w = game.gui->centerX * 2, h = game.gui->centerY * 2;
        game.gui->virtualAx = ini.getInt("system", "VirtualAX", w - 200);
        game.gui->virtualAy = ini.getInt("system", "VirtualAY", h - 100);
        game.gui->virtualBx = ini.getInt("system", "VirtualBX", w - 100);
        game.gui->virtualBy = ini.getInt("system", "VirtualBY", h - 200);

        game.gui->surfaces().virtualKeyU = SDL_LoadSurface(checkFileName(game.view, "resource/u.png").c_str());
        game.gui->surfaces().virtualKeyD = SDL_LoadSurface(checkFileName(game.view, "resource/d.png").c_str());
        game.gui->surfaces().virtualKeyL = SDL_LoadSurface(checkFileName(game.view, "resource/l.png").c_str());
        game.gui->surfaces().virtualKeyR = SDL_LoadSurface(checkFileName(game.view, "resource/r.png").c_str());
        game.gui->surfaces().virtualKeyA = SDL_LoadSurface(checkFileName(game.view, "resource/a.png").c_str());
        game.gui->surfaces().virtualKeyB = SDL_LoadSurface(checkFileName(game.view, "resource/b.png").c_str());
    }
    else
    {
        game.gui->showVirtualKey = 0;
        game.gui->touchWalk = 1;
    }

    constexpr size_t paletteByteCount = 256 * 3;
    readFileInto(std::as_writable_bytes(std::span{game.gui->aCol}.first(paletteByteCount)), game.view.content.appPath + "resource/mmap.col");
    memcpy(game.gui->aCol1, game.gui->aCol, 768);
    memcpy(game.gui->aCol2, game.gui->aCol, 768);

    game.gui->surfaces().headSurface.resize(999);
    game.gui->surfaces().itemSurface.resize(999);

    game.render.readTiles();
}

// ---- 游戏开始画面 ----

void start(GuiContext& game)
{
    game.gui->audio.playMusic(game.gui->startMusic, -1);
    game.owner.beginAction(ReturnToTitleAction{});
    game.render.redraw();
    game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());

    game.gui->beginTime = visualRandom() % 1440;
    game.gui->nowTime = game.gui->beginTime;
    game.animation.mainMapStep = 0;
    game.gui->fullscreen = 0;
    for (int i = 0; i < game.gui->cloudAmount; i++)
    {
        cloudCreate(*game.gui, i);
    }

    int x = game.gui->titlePosition.x, y = game.gui->titlePosition.y;
    int menu = 0;
    game.render.redraw();
    game.render.drawTitlePic(0, x, y);
    game.render.drawTitlePic(menu + 1, x, y + menu * 20);
    game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());

#ifdef __EMSCRIPTEN__
    EM_ASM({ Module.gameReady($0, $1); }, game.render.screenWidth(), game.render.screenHeight());
#endif
    bool selected = false;
    while (SDL_WaitEvent(&game.gui->event))
    {
        checkBasicEvent(game);
        switch (game.gui->event.type)
        {
        case SDL_EVENT_KEY_UP:
            if (game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_SPACE)
            {
                selected = true;
            }
            if (game.gui->event.key.key == SDLK_UP)
            {
                menu--;
                if (menu < 0)
                {
                    menu = 2;
                }
                game.render.redraw();
                game.render.drawTitlePic(0, x, y);
                game.render.drawTitlePic(menu + 1, x, y + menu * 20);
                game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
            }
            if (game.gui->event.key.key == SDLK_DOWN)
            {
                menu++;
                if (menu > 2)
                {
                    menu = 0;
                }
                game.render.redraw();
                game.render.drawTitlePic(0, x, y);
                game.render.drawTitlePic(menu + 1, x, y + menu * 20);
                game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (game.gui->event.button.button == SDL_BUTTON_LEFT)
            {
                int mx = (int)(game.gui->event.button.x / ((float)game.gui->resolutionX / game.render.screenWidth()));
                int my = (int)(game.gui->event.button.y / ((float)game.gui->resolutionY / game.render.screenHeight()));
                if (mx > x && mx < x + 80 && my > y && my < y + 60)
                {
                    selected = true;
                    menu = (my - y) / 20;
                }
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
        {
            int mx = (int)(game.gui->event.motion.x / ((float)game.gui->resolutionX / game.render.screenWidth()));
            int my = (int)(game.gui->event.motion.y / ((float)game.gui->resolutionY / game.render.screenHeight()));
            if (mx > x && mx < x + 80 && my > y && my < y + 60)
            {
                int menup = menu;
                menu = (my - y) / 20;
                if (menu != menup)
                {
                    game.render.redraw();
                    game.render.drawTitlePic(0, x, y);
                    game.render.drawTitlePic(menu + 1, x, y + menu * 20);
                    game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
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
                if (menuLoadAtBeginning(game) >= 0)
                {
                    if (game.view.state.location == 1)
                    {
                        walkInScene(game);
                    }
                    walk(game);
                }
                break;
            case 0:    // 新游戏
                if (startNewGame(game))
                {
                    if (game.view.state.location == 1) walkInScene(game);
                    walk(game);
                }
                break;
            }
            game.owner.beginAction(ReturnToTitleAction{});
            game.render.redraw();
            game.render.drawTitlePic(0, x, y);
            game.render.drawTitlePic(menu + 1, x, y + menu * 20);
            game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
            selected = false;
        }
    }
}

// Show explicit actions so both keyboard and touch users can finish character creation.
static bool acceptStartingStats(GuiContext& game, bool fixed)
{
    const int width = 170, height = 30, gap = 16;
    const int y = game.render.screenHeight() - height - 10;
    const int left = (game.render.screenWidth() - (fixed ? width : 2 * width + gap)) / 2;
    auto button = [&](int x, const std::string& label)
    {
        game.render.drawRectangle(game.gui->surfaces().screen, x, y, width, height, 0, game.render.colColor(0xFF), 50);
        game.render.drawShadowText(label, x + 10, y + 5, game.render.colColor(0x64), game.render.colColor(0x66));
    };
    if (!fixed)
        button(left, "重抽（空格）");
    button(fixed ? left : left + width + gap, "確定（回車）");
    game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
    while (SDL_WaitEvent(&game.gui->event))
    {
        checkBasicEvent(game);
        if (game.gui->event.type == SDL_EVENT_KEY_UP)
        {
            if (game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_KP_ENTER || game.gui->event.key.key == SDLK_ESCAPE)
                return true;
            if (!fixed && game.gui->event.key.key == SDLK_SPACE)
                return false;
        }
        else if (game.gui->event.type == SDL_EVENT_MOUSE_BUTTON_UP && game.gui->event.button.button == SDL_BUTTON_LEFT)
        {
            int x = static_cast<int>(game.gui->event.button.x * game.render.screenWidth() / game.gui->resolutionX);
            int mouseY = static_cast<int>(game.gui->event.button.y * game.render.screenHeight() / game.gui->resolutionY);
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
void driveGuiGameOperation(GuiContext& game)
{
    while (hasAutomaticWork(game.view.state) || needsGameInput(game.view.state))
    {
        const auto pending = game.owner.pendingDecision();
        if (const auto* creation = std::get_if<CharacterNameDecision>(&pending))
        {
            game.render.redraw();
            game.render.drawTextWithRect("請輸入主角之姓名", game.gui->centerX - 83, game.gui->centerY - 30, 166, game.render.colColor(0x21), game.render.colColor(0x23));
            std::string name = creation->initial;
            bool named = enterString(game, name, game.gui->centerX - 43, game.gui->centerY + 10, 86, 100);
            game.owner.beginAction(AnswerCharacterName{creation->id, name, !named});
        }
        else if (const auto* creation = std::get_if<StartingStatsDecision>(&pending))
        {
            game.render.redraw(); showStatus(game, 0);
            game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
            bool accept = acceptStartingStats(game, creation->fixedStats);
            game.owner.beginAction(AnswerStartingStats{creation->id, accept});
        }
        else { driveGuiGameStep(game); continue; }
        playGuiGameEvents(game);
    }
}


} // namespace kysppc
