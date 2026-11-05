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
#include "kys_engine.h"
#include "kys_main.h"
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

static int signof(int x)
{
    return (x > 0) ? 1 : (x < 0) ? -1 :
                                   0;
}

static std::string settingsIniPath(GuiContext& game)
{
#ifdef __EMSCRIPTEN__
    // INIReader saves by replacing the destination, so write to the IDBFS
    // target rather than replacing the symlink at the packaged game path.
    return "/persist/kysmod.ini";
#else
    return game.content.appPath + "kysmod.ini";
#endif
}

static void saveToggleOptionToIni(GuiContext& game, const char* section, const char* key, int value)
{
    std::string filename = settingsIniPath(game);
    INIReaderNormal ini;
    if (ini.loadFile(filename) != 0)
    {
        return;
    }
    ini.setKey(section, key, std::to_string(value));
    ini.saveFile(filename);
}

static void saveOptionToIni(GuiContext& game, const char* section, const char* key, const std::string& value)
{
    std::string filename = settingsIniPath(game);
    INIReaderNormal ini;
    if (ini.loadFile(filename) != 0)
    {
        return;
    }
    ini.setKey(section, key, value);
    ini.saveFile(filename);
}

static void saveSystemToggleSettings(GuiContext& game)
{
    saveToggleOptionToIni(game, "system", "SIMPLE", game.gui->simple);
    saveToggleOptionToIni(game, "system", "FULLSCREEN", game.gui->fullscreen);
    saveToggleOptionToIni(game, "system", "SEMIREAL", game.state.semiRealTime);
    saveToggleOptionToIni(game, "system", "TOUCH_WALK", game.gui->touchWalk);
    saveToggleOptionToIni(game, "constant", "MAX_ADD_PRO", game.state.maxAddPro);
    saveToggleOptionToIni(game, "system", "SHOW_SUBSCENE_NAME", game.gui->showSubsceneName);
    saveToggleOptionToIni(game, "system", "SHOW_BATTLE_HP", game.gui->showBattleHp);
    saveToggleOptionToIni(game, "system", "WMP_4_PIC", game.gui->wmp4Pic);
    saveToggleOptionToIni(game, "system", "EXPAND_GROUND", game.gui->expandGround);
}

static std::string growthSettingLabel(GuiContext& game)
{
    switch (getGrowthMode(game))
    {
    case GrowthMode::Original: return "原版";
    case GrowthMode::FixedRandom: return "固定隨機";
    case GrowthMode::Average: return "平均";
    case GrowthMode::Maximum: return getGrowthMaxPriority(game) == GrowthMaxPriority::Stats ? "最大三維" : "最大內力";
    }
    return "";
}

static void menuGrowthSettings(GuiContext& game, const SDL_Rect& parent, const std::function<void()>& onChange)
{
    const int x = parent.x + parent.w + 7, y = parent.y;
    const int width = std::min(390, screenWidth(*game.gui) - x - 10);
    constexpr int rowHeight = 48;
    const int priorityY = 52 + 4 * rowHeight + 8;
    const int height = std::max(parent.h, priorityY + 122);
    const SDL_Rect panel = { x, y, width, height };
    SurfacePtr background(
        SDL_CreateSurface(width, height, SDL_GetPixelFormatForMasks(32, rMask, gMask, bMask, aMask)), SurfaceDeleter{&game.gui->presenter});
    if (!game.gui->surfaces().screen || !background) return;
    SDL_Rect destination = { 0, 0, width, height };
    game.gui->presenter.blit(game.gui->surfaces().screen, &panel, background.get(), &destination);
    auto restore = [&]()
    {
        SDL_Rect target = panel;
        game.gui->presenter.blit(background.get(), nullptr, game.gui->surfaces().screen, &target);
    };
    const std::string names[] = { "原版隨機", "固定隨機", "平均成長", "最大成長" };
    const std::string descriptions[] = {
        "連升共用抽籤，可讀檔重抽。",
        "逐級隨機，讀檔不會重抽。",
        "各項取平均，符合條件的能力 +1。",
        "生命與能力最高，三維、內力擇一。"
    };
    const uint32_t disabledColor = SDL_MapSurfaceRGB(game.gui->surfaces().screen, 110, 110, 110);
    const uint32_t descriptionColor = SDL_MapSurfaceRGB(game.gui->surfaces().screen, 195, 195, 185);
    const uint32_t shadowColor = SDL_MapSurfaceRGB(game.gui->surfaces().screen, 0, 0, 0);
    SDL_Rect targets[7];
    for (int i = 0; i < 4; ++i) targets[i] = { x + 8, y + 52 + i * rowHeight, width - 16, rowHeight - 2 };
    targets[4] = { x + 8, y + priorityY + 24, width - 16, 28 };
    targets[5] = { x + 8, y + priorityY + 56, width - 16, 28 };
    targets[6] = { x + 8, y + height - 31, 88, 25 };
    int selected = static_cast<int>(getGrowthMode(game));
    auto enabled = [&](int index)
    {
        return index < 4 || index == 6 || getGrowthMode(game) == GrowthMode::Maximum;
    };
    auto draw = [&]()
    {
        restore();
        drawRectangle(game, game.gui->surfaces().screen, x, y, width - 1, height - 1, 0, colColor(game, 0xFF), 75);
        drawShadowText(game, "升級成長", x + 12, y + 4, colColor(game, 0x64), colColor(game, 0x66));
        drawShadowText(game, "戰鬥隨機不變", x + 12, y + 27, descriptionColor, shadowColor);
        for (int i = 0; i < 7; ++i)
        {
            const auto& rect = targets[i];
            bool active = i < 4 ? i == static_cast<int>(getGrowthMode(game)) :
                i < 6 ? i - 4 == static_cast<int>(getGrowthMaxPriority(game)) : false;
            uint32_t frame = !enabled(i) ? disabledColor : colColor(game, i == selected ? 0x64 : 0x07);
            if (i == selected || i >= 4)
                drawRectangle(game, game.gui->surfaces().screen, rect.x, rect.y, rect.w - 1, rect.h - 1, 0, frame, 55);
            uint32_t text = !enabled(i) ? disabledColor : colColor(game, active || i == selected ? 0x64 : 0x05);
            if (i < 4)
            {
                drawShadowText(game, active ? "[x]" : "[ ]", rect.x + 4, rect.y, text, colColor(game, 0x07));
                drawShadowText(game, names[i], rect.x + 42, rect.y, text, colColor(game, 0x07));
                if (active) drawShadowText(game, "使用中", rect.x + rect.w - 64, rect.y, text, colColor(game, 0x07));
                drawShadowText(game, descriptions[i], rect.x + 4, rect.y + 21, descriptionColor, shadowColor);
            }
            else if (i < 6)
            {
                drawShadowText(game, active ? "[x]" : "[ ]", rect.x + 4, rect.y + 3, text, shadowColor);
                drawShadowText(game, i == 4 ? "三維高、內力低" : "內力高、三維低", rect.x + 42, rect.y + 3, text, shadowColor);
            }
            else drawShadowText(game, "< 返回", rect.x + 8, rect.y + 2, text, colColor(game, 0x07));
        }
        drawShadowText(game, "最大檔取捨", x + 12, y + priorityY, colColor(game, 0x05), colColor(game, 0x07));
        drawShadowText(game, "僅最大檔生效", x + width - 132, y + priorityY, descriptionColor, shadowColor);
        drawShadowText(game, "選擇即保存", x + width - 112, y + height - 29, descriptionColor, shadowColor);
        updateScreen(game, game.gui->surfaces().screen, x, y, width, height);
    };
    auto hit = [&](float px, float py)
    {
        int mx = int(px * screenWidth(*game.gui) / game.gui->resolutionX), my = int(py * screenHeight(*game.gui) / game.gui->resolutionY);
        for (int i = 0; i < 7; ++i)
        {
            const auto& rect = targets[i];
            if (enabled(i) && mx >= rect.x && mx < rect.x + rect.w && my >= rect.y && my < rect.y + rect.h) return i;
        }
        return -1;
    };
    draw();
    while (SDL_WaitEvent(&game.gui->event))
    {
        checkBasicEvent(game);
        bool activate = false, close = false;
        switch (game.gui->event.type)
        {
        case SDL_EVENT_KEY_DOWN:
            if (game.gui->event.key.key == SDLK_UP || game.gui->event.key.key == SDLK_DOWN)
            {
                int step = game.gui->event.key.key == SDLK_UP ? -1 : 1;
                do { selected = (selected + step + 7) % 7; } while (!enabled(selected));
            }
            else continue;
            break;
        case SDL_EVENT_KEY_UP:
            close = game.gui->event.key.key == SDLK_ESCAPE || game.gui->event.key.key == SDLK_LEFT;
            activate = game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_SPACE;
            if (!close && !activate) continue;
            break;
        case SDL_EVENT_MOUSE_MOTION:
        {
            int index = hit(game.gui->event.motion.x, game.gui->event.motion.y);
            if (index < 0 || index == selected) continue;
            selected = index;
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_UP:
            close = game.gui->event.button.button == SDL_BUTTON_RIGHT;
            if (game.gui->event.button.button == SDL_BUTTON_LEFT)
            {
                const int mx = int(game.gui->event.button.x * screenWidth(*game.gui) / game.gui->resolutionX);
                const int my = int(game.gui->event.button.y * screenHeight(*game.gui) / game.gui->resolutionY);
                if (mx >= parent.x && mx < parent.x + parent.w && my >= parent.y && my < parent.y + parent.h)
                {
                    // Let the settings menu handle the same click after closing its child.
                    SDL_PushEvent(&game.gui->event);
                    close = true;
                    break;
                }
                int index = hit(game.gui->event.button.x, game.gui->event.button.y);
                if (index < 0) continue;
                selected = index;
                activate = true;
            }
            break;
        default: continue;
        }
        if (close || (activate && selected == 6)) break;
        if (activate)
        {
            if (selected < 4) game.owner.beginAction(ChangeGameSettingAction{GameSetting::GrowthMode, selected});
            else game.owner.beginAction(ChangeGameSettingAction{GameSetting::GrowthPriority, selected - 4});
            saveOptionToIni(game, "rules", "growth_mode", growthModeName(getGrowthMode(game)));
            saveOptionToIni(game, "rules", "growth_max_priority", growthMaxPriorityName(getGrowthMaxPriority(game)));
            onChange();
        }
        draw();
    }
    game.gui->event.key.key = 0;
    game.gui->event.button.button = 0;
    restore();
    updateScreen(game, game.gui->surfaces().screen, x, y, width, height);
}

static void menuSettings(GuiContext& game)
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
        saveOptionToIni(game, section, key, std::to_string(value));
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
            game.gui->walkSpeed = clampSetting(game.gui->walkSpeed + delta, 0, 100);
            saveIntegerSetting("system", "WALK_SPEED", game.gui->walkSpeed);
            return true;
        case 1:
            game.gui->walkSpeed2 = clampSetting(game.gui->walkSpeed2 + delta, 0, 100);
            saveIntegerSetting("system", "WALK_SPEED2", game.gui->walkSpeed2);
            return true;
        case 2:
            game.gui->battleSpeed = clampSetting(game.gui->battleSpeed + delta, 0, 100);
            saveIntegerSetting("system", "BATTLE_SPEED", game.gui->battleSpeed);
            return true;
        case 3:
            game.gui->volume = clampSetting(game.gui->volume + delta, 0, 100);
            saveIntegerSetting("music", "VOLUME", game.gui->volume);
            applyAudioVolume(game);
            return true;
        case 4:
            game.gui->soundVolume = clampSetting(game.gui->soundVolume + delta, 0, 100);
            saveIntegerSetting("music", "VOLUMEWAV", game.gui->soundVolume);
            applyAudioVolume(game);
            return true;
        case 5:
            game.owner.beginAction(ChangeGameSettingAction{GameSetting::ExperienceRate, clampSetting((int)std::lround(game.state.expRate) + delta, 1, 100)});
            saveOptionToIni(game, "system", "EXP_RATE", std::to_string((int)std::lround(game.state.expRate)));
            return true;
        default:
            return false;
        }
    };

    SurfacePtr settingsBackgroundOwner(nullptr, SurfaceDeleter{&game.gui->presenter});
    SDL_Surface* settingsBackground = nullptr;
    if (game.gui->surfaces().screen)
    {
        settingsBackground = SDL_CreateSurface(settingsMenuW + 1, settingsMenuH,
            SDL_GetPixelFormatForMasks(32, rMask, gMask, bMask, aMask));
        settingsBackgroundOwner.reset(settingsBackground);
        if (settingsBackground)
        {
            SDL_Rect src = { settingsMenuX, settingsMenuY, settingsMenuW + 1, settingsMenuH };
            SDL_Rect dst = { 0, 0, settingsMenuW + 1, settingsMenuH };
            game.gui->presenter.blit(game.gui->surfaces().screen, &src, settingsBackground, &dst);
        }
    }

    auto restoreSettingsBackground = [&]()
    {
        if (!game.gui->surfaces().screen || !settingsBackground)
        {
            return;
        }
        SDL_Rect src = { 0, 0, settingsMenuW + 1, settingsMenuH };
        SDL_Rect dst = { settingsMenuX, settingsMenuY, settingsMenuW + 1, settingsMenuH };
        game.gui->presenter.blit(settingsBackground, &src, game.gui->surfaces().screen, &dst);
    };

    auto showSettingsMenu = [&](int menu)
    {
        restoreSettingsBackground();
        drawRectangle(game, game.gui->surfaces().screen, settingsMenuX, settingsMenuY, settingsMenuW, settingsMenuMax * 22 + 28, 0, colColor(game, 0xFF), 50);

        const std::string labels[17] = {
            "地圖延時", "場景延時", "戰鬥延時", "音樂音量", "音效音量", "經驗倍率",
            "簡繁體", "全屏", "半即時", "觸摸行走", "戰鬥顯示血條", hasConfigurableGrowth(game) ? "升級成長" : "升級屬性固定", "顯示場景名", "WMP四向圖", "擴展地面", "畫面風格", "返回"
        };
        const std::string states[16] = {
            formatNumericState(game.gui->walkSpeed),
            formatNumericState(game.gui->walkSpeed2),
            formatNumericState(game.gui->battleSpeed),
            formatNumericState(game.gui->volume),
            formatNumericState(game.gui->soundVolume),
            formatNumericState((int)std::lround(game.state.expRate)),
            game.gui->simple ? "简體" : "繁體",
            game.gui->fullscreen ? "打開" : "關閉",
            game.state.semiRealTime ? "打開" : "關閉",
            game.gui->touchWalk ? "打開" : "關閉",
            game.gui->showBattleHp ? "打開" : "關閉",
            hasConfigurableGrowth(game) ? growthSettingLabel(game) : game.state.maxAddPro ? "打開" : "關閉",
            game.gui->showSubsceneName ? "打開" : "關閉",
            game.gui->wmp4Pic ? "打開" : "關閉",
            game.gui->expandGround ? "打開" : "關閉",
            game.gui->smooth == 0 ? "銳利" : "平滑"
        };
        const int stateRight = settingsMenuX + settingsMenuW - 10;

        for (int row = 0; row <= settingsMenuMax; row++)
        {
            uint32_t col1 = (row == menu) ? colColor(game, 0x64) : colColor(game, 0x05);
            uint32_t col2 = (row == menu) ? colColor(game, 0x66) : colColor(game, 0x07);
            int y = settingsMenuY + 2 + 22 * row;
            drawShadowText(game, labels[row], settingsMenuX + 3, y, col1, col2);
            if (row < settingsMenuMax)
            {
                const bool submenu = row == 11 && hasConfigurableGrowth(game);
                int stateX = stateRight - drawLength(states[row]) * 10 - (submenu ? 16 : 0);
                drawShadowText(game, states[row], stateX, y, col1, col2);
                if (submenu) drawShadowText(game, ">", stateRight - 10, y, col1, col2);
            }
        }

        updateScreen(game, game.gui->surfaces().screen, settingsMenuX, settingsMenuY, settingsMenuW + 1, settingsMenuH);
    };

    int i = 0;
    showSettingsMenu(i);
    while (SDL_WaitEvent(&game.gui->event))
    {
        bool activate = false;
        checkBasicEvent(game);
        switch (game.gui->event.type)
        {
        case SDL_EVENT_KEY_DOWN:
            if (game.gui->event.key.key == SDLK_DOWN)
            {
                i++;
                if (i > settingsMenuMax)
                {
                    i = 0;
                }
                showSettingsMenu(i);
            }
            if (game.gui->event.key.key == SDLK_UP)
            {
                i--;
                if (i < 0)
                {
                    i = settingsMenuMax;
                }
                showSettingsMenu(i);
            }
            if (game.gui->event.key.key == SDLK_LEFT)
            {
                if (adjustNumericSetting(i, -1))
                {
                    showSettingsMenu(i);
                }
            }
            if (game.gui->event.key.key == SDLK_RIGHT)
            {
                if (adjustNumericSetting(i, 1))
                {
                    showSettingsMenu(i);
                }
                else if (i == 11 && hasConfigurableGrowth(game) && !game.gui->event.key.repeat)
                {
                    activate = true;
                }
            }
            break;
        case SDL_EVENT_KEY_UP:
            if (game.gui->event.key.key == SDLK_ESCAPE)
            {
                i = -1;
            }
            else if (game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_SPACE)
            {
                activate = true;
            }
            else
            {
                break;
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (game.gui->event.button.button == SDL_BUTTON_RIGHT)
            {
                i = -1;
                break;
            }
            if (game.gui->event.button.button == SDL_BUTTON_LEFT)
            {
                float sx = (float)game.gui->resolutionX / screenWidth(*game.gui);
                float sy = (float)game.gui->resolutionY / screenHeight(*game.gui);
                int emx = (int)(game.gui->event.button.x / sx);
                int emy = (int)(game.gui->event.button.y / sy);
                if (emx > settingsMenuX && emx < settingsMenuX + settingsMenuW && emy > settingsMenuY && emy < settingsMenuY + settingsMenuH)
                {
                    i = (emy - settingsMenuY - 2) / 22;
                    if (i < 0)
                    {
                        i = 0;
                    }
                    if (i > settingsMenuMax)
                    {
                        i = settingsMenuMax;
                    }
                    showSettingsMenu(i);
                    if (isNumericSetting(i))
                    {
                        int numericTextLength = 5;
                        int stateX = settingsMenuX + settingsMenuW - 10 - numericTextLength * 10;
                        if (emx >= stateX && emx < stateX + 10)
                        {
                            adjustNumericSetting(i, -1);
                            showSettingsMenu(i);
                            continue;
                        }
                        int rightBracketX = stateX + (numericTextLength - 1) * 10;
                        if (emx >= rightBracketX && emx < rightBracketX + 10)
                        {
                            adjustNumericSetting(i, 1);
                            showSettingsMenu(i);
                            continue;
                        }
                        break;
                    }
                    activate = true;
                }
                break;
            }
            continue;
        case SDL_EVENT_MOUSE_MOTION:
        {
            float sx = (float)game.gui->resolutionX / screenWidth(*game.gui);
            float sy = (float)game.gui->resolutionY / screenHeight(*game.gui);
            int emx = (int)(game.gui->event.motion.x / sx);
            int emy = (int)(game.gui->event.motion.y / sy);
            if (emx >= settingsMenuX && emx < settingsMenuX + settingsMenuW && emy > settingsMenuY && emy < settingsMenuY + settingsMenuH)
            {
                int next = (emy - settingsMenuY - 2) / 22;
                if (next < 0)
                {
                    next = 0;
                }
                if (next > settingsMenuMax)
                {
                    next = settingsMenuMax;
                }
                if (next != i)
                {
                    i = next;
                    showSettingsMenu(i);
                }
            }
            continue;
        }
        default:
            continue;
        }

        if (i < 0)
        {
            break;
        }

        if (!activate)
        {
            game.gui->event.key.key = 0;
            game.gui->event.button.button = 0;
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
            game.gui->simple = 1 - game.gui->simple;
            saveSystemToggleSettings(game);
            break;
        case 7:
            switchFullscreen(game);
            saveSystemToggleSettings(game);
            break;
        case 8:
            game.owner.beginAction(ChangeGameSettingAction{GameSetting::ProgressBattle, 1 - game.state.semiRealTime});
            saveSystemToggleSettings(game);
            break;
        case 9:
            game.gui->touchWalk = 1 - game.gui->touchWalk;
            saveSystemToggleSettings(game);
            break;
        case 10:
            game.gui->showBattleHp = 1 - game.gui->showBattleHp;
            saveSystemToggleSettings(game);
            break;
        case 11:
            if (hasConfigurableGrowth(game))
            {
                const SDL_Rect parent = { settingsMenuX, settingsMenuY, settingsMenuW, settingsMenuH };
                menuGrowthSettings(game, parent, [&]() { showSettingsMenu(i); });
            }
            else
            {
                game.owner.beginAction(ChangeGameSettingAction{GameSetting::MaximumGrowth, 1 - game.state.maxAddPro});
                saveSystemToggleSettings(game);
            }
            break;
        case 12:
            game.gui->showSubsceneName = 1 - game.gui->showSubsceneName;
            saveSystemToggleSettings(game);
            break;
        case 13:
            game.gui->wmp4Pic = 1 - game.gui->wmp4Pic;
            saveSystemToggleSettings(game);
            if (game.state.location == 2)
            {
                redraw(game);
            }
            break;
        case 14:
            game.gui->expandGround = 1 - game.gui->expandGround;
            saveSystemToggleSettings(game);
            if (game.state.location == 1)
            {
                initialScene(game);
            }
            else if (game.state.location == 2)
            {
                initialBFieldImage(game);
            }
            redraw(game);
            break;
        case 15:
            game.gui->smooth = game.gui->smooth == 0 ? 2 : 0;
            saveIntegerSetting("system", "SMOOTH", game.gui->smooth);
            applyRenderScale(*game.gui);
            break;
        case 16:
            i = -1;
            break;
        }

        if (i < 0)
        {
            break;
        }
        showSettingsMenu(i);

        game.gui->event.key.key = 0;
        game.gui->event.button.button = 0;
    }

    restoreSettingsBackground();
    updateScreen(game, game.gui->surfaces().screen, settingsMenuX, settingsMenuY, settingsMenuW + 1, settingsMenuH);
}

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
        initialFonts(game);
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
        applyRenderScale(*game.gui);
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

        initialMusic(game);

        game.gui->watchEvents(&game);
        game.gui->mutex = SDL_CreateMutex();

        start(game);
    }
    catch (const GuiExit&) {}
}

[[noreturn]] void requestQuit() { throw GuiExit{}; }

void setModVersion(GuiContext& game)
{
    game.gui->audio.music.resize(200);
    game.gui->audio.eSound.resize(300);
    game.gui->audio.aSound.resize(200);
    game.gui->startMusic = 16;
    game.gui->title = "All Heros in Kam Yung's Stories - Replicated Edition";
    game.gui->openPicPosition = { -1, -1 };
    game.gui->titlePosition.x = game.gui->centerX - 320 + 275;
    game.gui->titlePosition.y = game.gui->centerY - 220 + 125;

    const auto defaults = mods::active(game).presentationDefaults();
    if (defaults.title) game.gui->title = *defaults.title;
    if (defaults.titleX) game.gui->titlePosition.x = *defaults.titleX;
    if (defaults.titleY) game.gui->titlePosition.y = *defaults.titleY;
    if (defaults.startMusic) game.gui->startMusic = *defaults.startMusic;
    game.gui->audio.music.resize(defaults.musicCount);
}

void readFiles(GuiContext& game)
{
    INIReaderNormal ini;
    ini.loadFile(game.content.appPath + "kysmod.ini");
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

        game.gui->surfaces().virtualKeyU = SDL_LoadSurface(checkFileName(game, "resource/u.png").c_str());
        game.gui->surfaces().virtualKeyD = SDL_LoadSurface(checkFileName(game, "resource/d.png").c_str());
        game.gui->surfaces().virtualKeyL = SDL_LoadSurface(checkFileName(game, "resource/l.png").c_str());
        game.gui->surfaces().virtualKeyR = SDL_LoadSurface(checkFileName(game, "resource/r.png").c_str());
        game.gui->surfaces().virtualKeyA = SDL_LoadSurface(checkFileName(game, "resource/a.png").c_str());
        game.gui->surfaces().virtualKeyB = SDL_LoadSurface(checkFileName(game, "resource/b.png").c_str());
    }
    else
    {
        game.gui->showVirtualKey = 0;
        game.gui->touchWalk = 1;
    }

    readFileToBuffer((char*)game.gui->aCol, game.content.appPath + "resource/mmap.col", 768, 0);
    memcpy(game.gui->aCol1, game.gui->aCol, 768);
    memcpy(game.gui->aCol2, game.gui->aCol, 768);

    game.gui->surfaces().headSurface.resize(999);
    game.gui->surfaces().itemSurface.resize(999);

    readTiles(game);
}

// ---- 游戏开始画面 ----

void start(GuiContext& game)
{
    playMp3(game, game.gui->startMusic, -1);
    game.owner.beginAction(ReturnToTitleAction{});
    redraw(game);
    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));

    game.gui->beginTime = visualRandom() % 1440;
    game.gui->nowTime = game.gui->beginTime;
    game.mainMapStep = 0;
    game.gui->fullscreen = 0;
    for (int i = 0; i < game.gui->cloudAmount; i++)
    {
        cloudCreate(*game.gui, i);
    }

    int x = game.gui->titlePosition.x, y = game.gui->titlePosition.y;
    int menu = 0;
    redraw(game);
    drawTitlePic(game, 0, x, y);
    drawTitlePic(game, menu + 1, x, y + menu * 20);
    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));

#ifdef __EMSCRIPTEN__
    EM_ASM({ Module.gameReady($0, $1); }, screenWidth(*game.gui), screenHeight(*game.gui));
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
                redraw(game);
                drawTitlePic(game, 0, x, y);
                drawTitlePic(game, menu + 1, x, y + menu * 20);
                updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
            }
            if (game.gui->event.key.key == SDLK_DOWN)
            {
                menu++;
                if (menu > 2)
                {
                    menu = 0;
                }
                redraw(game);
                drawTitlePic(game, 0, x, y);
                drawTitlePic(game, menu + 1, x, y + menu * 20);
                updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (game.gui->event.button.button == SDL_BUTTON_LEFT)
            {
                int mx = (int)(game.gui->event.button.x / ((float)game.gui->resolutionX / screenWidth(*game.gui)));
                int my = (int)(game.gui->event.button.y / ((float)game.gui->resolutionY / screenHeight(*game.gui)));
                if (mx > x && mx < x + 80 && my > y && my < y + 60)
                {
                    selected = true;
                    menu = (my - y) / 20;
                }
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
        {
            int mx = (int)(game.gui->event.motion.x / ((float)game.gui->resolutionX / screenWidth(*game.gui)));
            int my = (int)(game.gui->event.motion.y / ((float)game.gui->resolutionY / screenHeight(*game.gui)));
            if (mx > x && mx < x + 80 && my > y && my < y + 60)
            {
                int menup = menu;
                menu = (my - y) / 20;
                if (menu != menup)
                {
                    redraw(game);
                    drawTitlePic(game, 0, x, y);
                    drawTitlePic(game, menu + 1, x, y + menu * 20);
                    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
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
                    if (game.state.location == 1)
                    {
                        walkInScene(game);
                    }
                    walk(game);
                }
                break;
            case 0:    // 新游戏
                if (startNewGame(game))
                {
                    if (game.state.location == 1) walkInScene(game);
                    walk(game);
                }
                break;
            }
            game.owner.beginAction(ReturnToTitleAction{});
            redraw(game);
            drawTitlePic(game, 0, x, y);
            drawTitlePic(game, menu + 1, x, y + menu * 20);
            updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
            selected = false;
        }
    }
}

// Show explicit actions so both keyboard and touch users can finish character creation.
static bool acceptStartingStats(GuiContext& game, bool fixed)
{
    const int width = 170, height = 30, gap = 16;
    const int y = screenHeight(*game.gui) - height - 10;
    const int left = (screenWidth(*game.gui) - (fixed ? width : 2 * width + gap)) / 2;
    auto button = [&](int x, const std::string& label)
    {
        drawRectangle(game, game.gui->surfaces().screen, x, y, width, height, 0, colColor(game, 0xFF), 50);
        drawShadowText(game, label, x + 10, y + 5, colColor(game, 0x64), colColor(game, 0x66));
    };
    if (!fixed)
        button(left, "重抽（空格）");
    button(fixed ? left : left + width + gap, "確定（回車）");
    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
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
            int x = static_cast<int>(game.gui->event.button.x * screenWidth(*game.gui) / game.gui->resolutionX);
            int mouseY = static_cast<int>(game.gui->event.button.y * screenHeight(*game.gui) / game.gui->resolutionY);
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
static void driveGuiGameOperation(GuiContext& game)
{
    while (hasAutomaticWork(game.state) || needsGameInput(game.state))
    {
        const auto pending = game.owner.pendingDecision();
        if (const auto* creation = std::get_if<CharacterNameDecision>(&pending))
        {
            redraw(game);
            drawTextWithRect(game, "請輸入主角之姓名", game.gui->centerX - 83, game.gui->centerY - 30, 166, colColor(game, 0x21), colColor(game, 0x23));
            std::string name = creation->initial;
            bool named = enterString(game, name, game.gui->centerX - 43, game.gui->centerY + 10, 86, 100);
            game.owner.beginAction(AnswerCharacterName{creation->id, name, !named});
        }
        else if (const auto* creation = std::get_if<StartingStatsDecision>(&pending))
        {
            redraw(game); showStatus(game, 0);
            updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
            bool accept = acceptStartingStats(game, creation->fixedStats);
            game.owner.beginAction(AnswerStartingStats{creation->id, accept});
        }
        else { driveGuiGameStep(game); continue; }
        playGuiGameEvents(game);
    }
}

static StepResult stepGuiGame(GuiContext& game, int direction, StepMode mode = StepMode::Keyboard)
{
    const int x = game.state.location == 0 ? game.state.worldX : game.state.sceneX;
    const int y = game.state.location == 0 ? game.state.worldY : game.state.sceneY;
    const int scene = game.state.currentScene, where = game.state.location;
    const auto outcome = game.owner.beginAction(StepAction{direction, mode});
    StepResult result{game.state.location == 0 ? (x != game.state.worldX || y != game.state.worldY) : (x != game.state.sceneX || y != game.state.sceneY),
        hasAutomaticWork(game.state) || needsGameInput(game.state), where != game.state.location || scene != game.state.currentScene, outcome};
    game.sceneIdle = false;
    if (result.outcome.accepted) driveGuiGameOperation(game);
    result.transition = result.transition || where != game.state.location || scene != game.state.currentScene;
    playGuiGameEvents(game);
    return result;
}
static InteractionReport interactGuiGame(GuiContext& game)
{
    auto result = game.owner.interact();
    if (result.outcome.accepted) driveGuiGameOperation(game);
    playGuiGameEvents(game);
    return result;
}
// ---- 等待按键 ----

int waitAnyKey(GuiContext& game)
{

    game.gui->event.key.key = 0;
    game.gui->event.button.button = 0;
    while (SDL_PollEvent(&game.gui->event) || true)
    {
        checkBasicEvent(game);
        if (game.gui->event.type == SDL_EVENT_KEY_UP || game.gui->event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            if (game.gui->event.key.key != 0 || game.gui->event.button.button != 0)
            {
                break;
            }
        }
        SDL_Delay(20);
    }
    int result = game.gui->event.key.key;
    if (game.gui->event.type == SDL_EVENT_MOUSE_BUTTON_UP)
    {
        if (game.gui->event.button.button == SDL_BUTTON_LEFT)
        {
            result = SDLK_SPACE;
            if (game.gui->cellPhone == 1)
            {
                int x, y;
                getMouseState(*game.gui, x, y);
                if (x > game.gui->centerX * 2 - 100 && y < 100)
                {
                    result = SDLK_Y;    // 右上角触摸 -> Y键（用于脚本36号事件确认）
                }
            }
        }
        if (game.gui->event.button.button == SDL_BUTTON_RIGHT)
        {
            result = SDLK_ESCAPE;
        }
    }
    game.gui->event.key.key = 0;
    game.gui->event.button.button = 0;
    return result;
}

// ---- 行走（严格按Pascal版: 连续按键+速度加速+动画+鼠标寻路） ----

void walk(GuiContext& game)
{
    if (game.state.location >= 3)
    {
        return;
    }

    uint32_t next_time = SDL_GetTicks();
    uint32_t next_time2 = SDL_GetTicks();
    uint32_t next_time3 = SDL_GetTicks();

    int walking = 0;
    int speed = 0;
    int gotoEntrance = -1;
    drawMMap(game);
    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
    game.mainMapStill = 0;
    game.mainMapStillCount = 0;

    while (true)
    {
        if (game.state.location >= 3)
        {
            break;
        }

        uint32_t now = SDL_GetTicks();

        // 每200ms换色
        if ((int)(now - next_time2) > 0)
        {
            changeCol(game);
            next_time2 = now + 200;
        }
        // 每40ms云动画
        if ((int)(now - next_time3) > 0 && game.gui->worldAnimationEnabled > 0)
        {
            for (int i = 0; i < game.gui->cloudAmount && i < (int)game.gui->cloud.size(); i++)
            {
                game.gui->cloud[i].Positionx += game.gui->cloud[i].Speedx;
                game.gui->cloud[i].Positiony += game.gui->cloud[i].Speedy;
                if (game.gui->cloud[i].Positionx > 17279 || game.gui->cloud[i].Positionx < 0 || game.gui->cloud[i].Positiony > 8639 || game.gui->cloud[i].Positiony < 0)
                {
                    cloudCreateOnSide(*game.gui, i);
                }
            }
            next_time3 = now + 40;
        }
        // 每320ms步伐动画
        if ((int)(now - next_time) > 0 && game.state.location == 0)
        {
            if (walking == 0)
            {
                game.mainMapStillCount++;
            }
            else
            {
                game.mainMapStillCount = 0;
            }
            if (game.mainMapStillCount >= 10)
            {
                game.mainMapStill = 1;
                game.mainMapStep++;
                if (game.mainMapStep > 6)
                {
                    game.mainMapStep = 1;
                }
            }
            next_time = now + 320;
        }

        // Drain input before rendering; a quick press/release still takes one step.
        bool releaseAfterStep = false;
        while (SDL_PollEvent(&game.gui->event))
        {
            checkBasicEvent(game);
            switch (game.gui->event.type)
            {
            case SDL_EVENT_KEY_DOWN:
                if (game.gui->event.key.key == SDLK_LEFT)
                {
                    game.owner.beginAction(FaceAction{2});
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (game.gui->event.key.key == SDLK_RIGHT)
                {
                    game.owner.beginAction(FaceAction{1});
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (game.gui->event.key.key == SDLK_UP)
                {
                    game.owner.beginAction(FaceAction{0});
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (game.gui->event.key.key == SDLK_DOWN)
                {
                    game.owner.beginAction(FaceAction{3});
                    walking = 1;
                    releaseAfterStep = false;
                }
                break;
            case SDL_EVENT_KEY_UP:
            {
                const bool* ks = SDL_GetKeyboardState(nullptr);
                if (walking == 1 && !ks[SDL_SCANCODE_LEFT] && !ks[SDL_SCANCODE_RIGHT] && !ks[SDL_SCANCODE_UP] && !ks[SDL_SCANCODE_DOWN])
                {
                    if (speed == 0)
                    {
                        releaseAfterStep = true;
                    }
                    else
                    {
                        walking = 0;
                        speed = 0;
                    }
                }
                if (game.gui->event.key.key == SDLK_ESCAPE)
                {
                    menuEsc(game);
                    game.navigation->currentStep = -1;
                    walking = 0;
                    speed = 0;
                }
                break;
            }
            case SDL_EVENT_MOUSE_MOTION:
                if (game.gui->showVirtualKey == 0)
                {
                    int mx2, my2;
                    getMouseState(*game.gui, mx2, my2);
                    if (mx2 < game.gui->centerX && my2 < game.gui->centerY)
                    {
                        game.owner.beginAction(FaceAction{2});
                    }
                    if (mx2 > game.gui->centerX && my2 < game.gui->centerY)
                    {
                        game.owner.beginAction(FaceAction{0});
                    }
                    if (mx2 < game.gui->centerX && my2 > game.gui->centerY)
                    {
                        game.owner.beginAction(FaceAction{3});
                    }
                    if (mx2 > game.gui->centerX && my2 > game.gui->centerY)
                    {
                        game.owner.beginAction(FaceAction{1});
                    }
                }
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (game.gui->event.button.button == SDL_BUTTON_RIGHT)
                {
                    game.gui->event.button.button = 0;
                    menuEsc(game);
                    game.navigation->currentStep = -1;
                    walking = 0;
                }
                if (game.gui->event.button.button == SDL_BUTTON_LEFT && game.gui->touchWalk)
                {
                    walking = 2;
                    int axp, ayp;
                    getMapPositionFromScreen(*game.gui, axp, ayp, game.gui->event.button.x, game.gui->event.button.y, game.state.worldX, game.state.worldY);
                    if (ayp >= 0 && ayp <= 479 && axp >= 0 && axp <= 479)
                    {
                        memset(game.navigation->pathCost, 0xFF, sizeof(game.navigation->pathCost));
                        findWay(game, game.state.worldX, game.state.worldY);
                        gotoEntrance = -1;
                        if (game.content.buildY[axp][ayp] > 0 && game.derived.entrance[axp][ayp] < 0)
                        {
                            int bx = game.content.buildX[axp][ayp];
                            int by = game.content.buildY[axp][ayp];
                            axp = bx;
                            ayp = by;
                            auto setBuildingEntrance = [&]()
                            {
                                for (int i1 = bx - 3; i1 <= bx; i1++)
                                {
                                    for (int i2 = by - 3; i2 <= by; i2++)
                                    {
                                        if (i1 >= 0 && i2 >= 0 && game.derived.entrance[i1][i2] >= 0 && game.content.buildX[i1][i2] == bx && game.content.buildY[i1][i2] == by)
                                        {
                                            axp = i1;
                                            ayp = i2;
                                            return;
                                        }
                                    }
                                }
                            };
                            setBuildingEntrance();
                        }
                        if (game.derived.entrance[axp][ayp] >= 0)
                        {
                            int minstep = 4096;
                            for (int i = 0; i < 4; i++)
                            {
                                int axp1 = axp, ayp1 = ayp;
                                switch (i)
                                {
                                case 0: axp1 = axp - 1; break;
                                case 1: ayp1 = ayp + 1; break;
                                case 2: ayp1 = ayp - 1; break;
                                case 3: axp1 = axp + 1; break;
                                }
                                if (axp1 >= 0 && axp1 < 480 && ayp1 >= 0 && ayp1 < 480)
                                {
                                    int step = game.navigation->pathCost[axp1][ayp1];
                                    if (step >= 0 && minstep > step)
                                    {
                                        gotoEntrance = i;
                                        minstep = step;
                                    }
                                }
                            }
                            if (gotoEntrance >= 0)
                            {
                                switch (gotoEntrance)
                                {
                                case 0: axp = axp - 1; break;
                                case 1: ayp = ayp + 1; break;
                                case 2: ayp = ayp - 1; break;
                                case 3: axp = axp + 1; break;
                                }
                                gotoEntrance = 3 - gotoEntrance;
                            }
                        }
                        moveman(game, game.state.worldX, game.state.worldY, axp, ayp);
                        game.navigation->currentStep = game.navigation->pathCost[axp][ayp] - 1;
                    }
                    else
                    {
                        walking = 0;
                    }
                }
                break;
            }
        }

        // 行走处理
        if (walking > 0)
        {
            game.mainMapStill = 0;
            game.mainMapStillCount = 0;
            switch (walking)
            {
            case 1:
            {
                speed++;
                if (speed == 1 || speed >= 5)
                {
                    game.mainMapStep++;
                    if (game.mainMapStep >= 7)
                    {
                        game.mainMapStep = 1;
                    }
                    stepGuiGame(game, game.state.worldFacing);
                }
                break;
            }
            case 2:
            {
                if (game.navigation->currentStep < 0)
                {
                    walking = 0;
                    if (gotoEntrance >= 0)
                    {
                        stepGuiGame(game, gotoEntrance);
                        playGuiGameEvents(game);
                    }
                }
                else
                {
                    game.mainMapStill = 0;
                    if (signof(game.navigation->pathX[game.navigation->currentStep] - game.state.worldX) < 0)
                    {
                        game.owner.beginAction(FaceAction{0});
                    }
                    else if (signof(game.navigation->pathX[game.navigation->currentStep] - game.state.worldX) > 0)
                    {
                        game.owner.beginAction(FaceAction{3});
                    }
                    else if (signof(game.navigation->pathY[game.navigation->currentStep] - game.state.worldY) > 0)
                    {
                        game.owner.beginAction(FaceAction{1});
                    }
                    else
                    {
                        game.owner.beginAction(FaceAction{2});
                    }
                    game.mainMapStep++;
                    if (game.mainMapStep >= 7)
                    {
                        game.mainMapStep = 1;
                    }
                    if (abs(game.state.worldX - game.navigation->pathX[game.navigation->currentStep]) + abs(game.state.worldY - game.navigation->pathY[game.navigation->currentStep]) != 1 || !stepGuiGame(game, game.state.worldFacing, StepMode::Path).moved)
                        walking = 0;
                    game.navigation->currentStep--;
                }
                break;
            }
            }
            redraw(game);
            updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
            if (game.state.location == 1)
            {
                walking = 0;
                game.mainMapStep = 0;
                game.mainMapStill = 0;
                game.mainMapStillCount = 0;
                speed = 0;
                if (game.gui->worldAnimationEnabled == 0)
                {
                    redraw(game);
                    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
                }
            }
        }

        // 进入场景后行走
        if (game.state.location == 1)
        {
            walkInScene(game);
        }

        if (releaseAfterStep && walking == 1)
        {
            walking = 0;
            speed = 0;
        }

        game.gui->event.key.key = 0;
        game.gui->event.button.button = 0;

        if (walking == 0)
        {
            if (game.gui->worldAnimationEnabled > 0)
            {
                redraw(game);
                int axp2, ayp2;
                getMousePosition(*game.gui, axp2, ayp2, game.state.worldX, game.state.worldY);
                TPosition pos = getPositionOnScreen(*game.gui, axp2, ayp2, game.state.worldX, game.state.worldY);
                drawMPic(game, 1, pos.x, pos.y, 0, 50, 0, 0);
                updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
            }
            SDL_Delay(40);
        }
        else
        {
            SDL_Delay(game.gui->walkSpeed);
        }
    }
}

// ---- 场景行走（严格按Pascal版: 连续按键+出口/跳转+NPC动画+鼠标寻路） ----

bool startNewGame(GuiContext& game)
{
    game.owner.beginAction(BeginNewGameAction{static_cast<uint32_t>(time(nullptr))});
    driveGuiGameOperation(game);
    return game.state.campaignStarted;
}

int walkInScene(GuiContext& game)
{
    uint32_t next_time = SDL_GetTicks();
    game.resetPresentation();
    int walking = 0;
    int amiCount = 0;
    int speed = 0;
    int localStillcount = 0;
    int gotoevent_local = -1;

    initialScene(game);
    drawScene(game);
    showSceneName(game, game.state.currentScene);

    while (true)
    {
        if (game.state.location != 1)
        {
            break;
        }
        uint32_t now = SDL_GetTicks();
        // 每200ms NPC动画+换色
        if ((int)(now - next_time) > 0)
        {
            ++game.ambientFrame;
            if (game.gui->sceneAnimationMode != 0)
            {
                initialScene(game, 1);
            }
            if (walking == 0)
            {
                localStillcount++;
            }
            else
            {
                localStillcount = 0;
            }
            if (localStillcount >= 20)
            {
                game.sceneIdle = true;
                localStillcount = 0;
            }
            next_time = now + 200;
            amiCount++;
            changeCol(game);
        }

        // Drain input before rendering; a quick press/release still takes one step.
        bool releaseAfterStep = false;
        while (SDL_PollEvent(&game.gui->event))
        {
            checkBasicEvent(game);
            switch (game.gui->event.type)
            {
            case SDL_EVENT_KEY_UP:
            {
                const bool* ks = SDL_GetKeyboardState(nullptr);
                if (walking == 1 && !ks[SDL_SCANCODE_LEFT] && !ks[SDL_SCANCODE_RIGHT] && !ks[SDL_SCANCODE_UP] && !ks[SDL_SCANCODE_DOWN])
                {
                    if (speed == 0)
                    {
                        releaseAfterStep = true;
                    }
                    else
                    {
                        walking = 0;
                        speed = 0;
                    }
                }
                if (game.gui->event.key.key == SDLK_ESCAPE)
                {
                    menuEsc(game);
                    walking = 0;
                    speed = 0;
                }
                if (game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_SPACE)
                {
                    interactGuiGame(game);
                }
                break;
            }
            case SDL_EVENT_KEY_DOWN:
                if (game.gui->event.key.key == SDLK_LEFT)
                {
                    game.owner.beginAction(FaceAction{2});
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (game.gui->event.key.key == SDLK_RIGHT)
                {
                    game.owner.beginAction(FaceAction{1});
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (game.gui->event.key.key == SDLK_UP)
                {
                    game.owner.beginAction(FaceAction{0});
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (game.gui->event.key.key == SDLK_DOWN)
                {
                    game.owner.beginAction(FaceAction{3});
                    walking = 1;
                    releaseAfterStep = false;
                }
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (game.gui->event.button.button == SDL_BUTTON_RIGHT)
                {
                    menuEsc(game);
                    game.navigation->currentStep = 0;
                    walking = 0;
                    speed = 0;
                    if (game.state.location == 0)
                    {
                        if (game.state.currentScene >= 0 && game.state.scenes[game.state.currentScene].ExitMusic >= 0)
                        {
                            stopMp3(game);
                            playMp3(game, game.state.scenes[game.state.currentScene].ExitMusic, -1);
                        }
                        redraw(game);
                        updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
                        return 0;
                    }
                }
                if (game.gui->event.button.button == SDL_BUTTON_MIDDLE)
                {
                    interactGuiGame(game);
                }
                if (game.gui->event.button.button == SDL_BUTTON_LEFT && game.gui->touchWalk)
                {
                    if (walking == 0)
                    {
                        walking = 2;
                        int axp, ayp;
                        getMapPositionFromScreen(*game.gui, axp, ayp, game.gui->event.button.x, game.gui->event.button.y, game.state.sceneX, game.state.sceneY, game.state.sceneTiles[game.state.currentScene][4][game.state.sceneX][game.state.sceneY]);
                        if (ayp >= 0 && ayp <= 63 && axp >= 0 && axp <= 63)
                        {
                            memset(game.navigation->pathCost, 0xFF, sizeof(game.navigation->pathCost));
                            findWay(game, game.state.sceneX, game.state.sceneY);
                            gotoevent_local = -1;
                            if (game.state.sceneTiles[game.state.currentScene][3][axp][ayp] >= 0)
                            {
                                if (abs(axp - game.state.sceneX) + abs(ayp - game.state.sceneY) == 1)
                                {
                                    if (axp < game.state.sceneX)
                                    {
                                        game.owner.beginAction(FaceAction{0});
                                    }
                                    if (axp > game.state.sceneX)
                                    {
                                        game.owner.beginAction(FaceAction{3});
                                    }
                                    if (ayp < game.state.sceneY)
                                    {
                                        game.owner.beginAction(FaceAction{2});
                                    }
                                    if (ayp > game.state.sceneY)
                                    {
                                        game.owner.beginAction(FaceAction{1});
                                    }
                                    if (interactGuiGame(game).interacted)
                                    {
                                        walking = 0;
                                    }
                                }
                                else
                                {
                                    if (!canWalkInScene(game, axp, ayp))
                                    {
                                        int minstep = 4096;
                                        for (int i = 0; i < 4; i++)
                                        {
                                            int axp1 = axp, ayp1 = ayp;
                                            switch (i)
                                            {
                                            case 0: axp1 = axp - 1; break;
                                            case 1: ayp1 = ayp + 1; break;
                                            case 2: ayp1 = ayp - 1; break;
                                            case 3: axp1 = axp + 1; break;
                                            }
                                            if (axp1 >= 0 && axp1 < 64 && ayp1 >= 0 && ayp1 < 64)
                                            {
                                                int step = game.navigation->pathCost[axp1][ayp1];
                                                if (step >= 0 && minstep > step)
                                                {
                                                    gotoevent_local = i;
                                                    minstep = step;
                                                }
                                            }
                                        }
                                        if (gotoevent_local >= 0)
                                        {
                                            switch (gotoevent_local)
                                            {
                                            case 0: axp = axp - 1; break;
                                            case 1: ayp = ayp + 1; break;
                                            case 2: ayp = ayp - 1; break;
                                            case 3: axp = axp + 1; break;
                                            }
                                            gotoevent_local = 3 - gotoevent_local;
                                        }
                                    }
                                }
                            }
                            moveman(game, game.state.sceneX, game.state.sceneY, axp, ayp);
                            game.navigation->currentStep = game.navigation->pathCost[axp][ayp] - 1;
                        }
                        else
                        {
                            walking = 0;
                        }
                    }
                    else
                    {
                        walking = 0;
                    }
                    game.gui->event.button.button = 0;
                }
                break;
            }
        }

        // 行走处理
        if (walking > 0)
        {
            switch (walking)
            {
            case 1:
            {
                speed++;
                localStillcount = 0;
                if (speed == 1 || speed >= 5)
                {
                    auto step = stepGuiGame(game, game.state.sceneFacing);
                    if (step.event || step.transition) walking = speed = 0;
                }
                break;
            }
            case 2:
            {
                if (game.navigation->currentStep >= 0)
                {
                    if (signof(game.navigation->pathY[game.navigation->currentStep] - game.state.sceneY) < 0)
                    {
                        game.owner.beginAction(FaceAction{2});
                    }
                    else if (signof(game.navigation->pathY[game.navigation->currentStep] - game.state.sceneY) > 0)
                    {
                        game.owner.beginAction(FaceAction{1});
                    }
                    else if (signof(game.navigation->pathX[game.navigation->currentStep] - game.state.sceneX) > 0)
                    {
                        game.owner.beginAction(FaceAction{3});
                    }
                    else
                    {
                        game.owner.beginAction(FaceAction{0});
                    }
                    if (abs(game.state.sceneX - game.navigation->pathX[game.navigation->currentStep]) + abs(game.state.sceneY - game.navigation->pathY[game.navigation->currentStep]) != 1)
                        walking = 0;
                    else
                    {
                        auto step = stepGuiGame(game, game.state.sceneFacing, StepMode::Path);
                        if (!step.moved || step.event || step.transition) walking = speed = 0;
                    }
                    game.navigation->currentStep--;
                }
                else
                {
                    walking = 0;
                    if (gotoevent_local >= 0)
                    {
                        game.owner.beginAction(FaceAction{gotoevent_local});
                        redraw(game);
                        interactGuiGame(game);
                    }
                }
                break;
            }
            }
            redraw(game);
            updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
        }

        if (releaseAfterStep && walking == 1)
        {
            walking = 0;
            speed = 0;
        }

        game.gui->event.key.key = 0;
        game.gui->event.button.button = 0;

        if ((walking | speed) == 0)
        {
            if (game.gui->sceneAnimationMode > 0)
            {
                redraw(game);
                if (walking == 0)
                {
                    int axp2, ayp2;
                    getMousePosition(*game.gui, axp2, ayp2, game.state.sceneX, game.state.sceneY, game.state.sceneTiles[game.state.currentScene][4][game.state.sceneX][game.state.sceneY]);
                    if (axp2 >= 0 && axp2 < 64 && ayp2 >= 0 && ayp2 < 64)
                    {
                        TPosition pos = getPositionOnScreen(*game.gui, axp2, ayp2, game.state.sceneX, game.state.sceneY);
                        drawMPic(game, 1, pos.x, pos.y - game.state.sceneTiles[game.state.currentScene][4][axp2][ayp2], 0, 50, 0, 0);
                    }
                }
                updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
            }
            SDL_Delay(40);
        }
        else
        {
            SDL_Delay(game.gui->walkSpeed2);
        }
    }

    return 0;
}

// 严格按Pascal版: BFS寻路
void findWay(GuiContext& game, int x1, int y1)
{
    int16_t xlist[4097], Ylist[4097];
    int16_t steplist[4097];
    int xinc[4] = { 0, 1, -1, 0 };
    int yinc[4] = { -1, 0, 0, 1 };
    int curgrid = 0, totalgrid = 1;
    xlist[0] = x1;
    Ylist[0] = y1;
    steplist[0] = 0;
    game.navigation->pathCost[x1][y1] = 0;

    while (curgrid < totalgrid)
    {
        int curX = xlist[curgrid];
        int curY = Ylist[curgrid];
        int curstep = steplist[curgrid];
        for (int i = 0; i < 4; i++)
        {
            const int nx = curX + xinc[i], ny = curY + yinc[i];
            const int size = game.state.location == 1 ? 64 : 480;
            const bool canwalk = nx >= 0 && nx < size && ny >= 0 && ny < size && game.navigation->pathCost[nx][ny] < 0 &&
                (game.state.location == 1 ? canWalkInScene(game, curX, curY, nx, ny) : worldPathTilePassable(game, nx, ny));
            if (canwalk)
            {
                int nx = curX + xinc[i], ny = curY + yinc[i];
                xlist[totalgrid] = nx;
                Ylist[totalgrid] = ny;
                steplist[totalgrid] = curstep + 1;
                game.navigation->pathCost[nx][ny] = steplist[totalgrid];
                totalgrid++;
                if (totalgrid > 4096)
                {
                    return;
                }
            }
        }
        curgrid++;
        if (game.state.location == 0 && curX - game.state.worldX > 22 && curY - game.state.worldY > 22)
        {
            break;
        }
    }
}

// 严格按Pascal版: 从目标回溯路径
void moveman(GuiContext& game, int x1, int y1, int x2, int y2)
{
    if (game.navigation->pathCost[x2][y2] > 0)
    {
        int xinc[4] = { 0, 1, -1, 0 };
        int yinc[4] = { -1, 0, 0, 1 };
        game.navigation->pathX[0] = x2;
        game.navigation->pathY[0] = y2;
        for (int a = 1; a <= game.navigation->pathCost[x2][y2]; a++)
        {
            for (int i = 0; i < 4; i++)
            {
                int tempx = game.navigation->pathX[a - 1] + xinc[i];
                int tempy = game.navigation->pathY[a - 1] + yinc[i];
                if (tempx >= 0 && tempx < 480 && tempy >= 0 && tempy < 480 && game.navigation->pathCost[tempx][tempy] == game.navigation->pathCost[game.navigation->pathX[a - 1]][game.navigation->pathY[a - 1]] - 1)
                {
                    game.navigation->pathX[a] = tempx;
                    game.navigation->pathY[a] = tempy;
                    break;
                }
            }
        }
    }
}

void showSceneName(GuiContext& game, int snum)
{
    if (snum < 0 || snum >= 201)
    {
        return;
    }
    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
    std::string name = cp950toutf8(game.state.scenes[snum].Name, sizeof(game.state.scenes[snum].Name));
    int nameLen = static_cast<int>(std::find(std::begin(game.state.scenes[snum].Name),
                                       std::end(game.state.scenes[snum].Name), '\0')
        - std::begin(game.state.scenes[snum].Name));
    drawTextWithRect(game, name, game.gui->centerX - nameLen * 5 + 7, 100, nameLen * 10 + 6, colColor(game, 5), colColor(game, 7));
    if (game.state.scenes[snum].EntranceMusic >= 0)
    {
        stopMp3(game);
        playMp3(game, game.state.scenes[snum].EntranceMusic, -1);
    }
    SDL_Delay(500);
}

// ---- 菜单系统 ----

// 严格按Pascal版: SDL_WaitEvent + 鼠标motion hover + 左右键

int commonMenu(GuiContext& game, int x, int y, int w, int max, const std::string menuString[], int count)
{
    return commonMenu(game, x, y, w, max, 0, menuString);
}

int commonMenu(GuiContext& game, int x, int y, int w, int max, int default_, const std::string menuString[], int count)
{
    return commonMenu(game, x, y, w, max, default_, menuString, nullptr);
}

int commonMenu(GuiContext& game, int x, int y, int w, int max, int default_, const std::string menuString[], GuiMenuCallback fn, int count)
{

    int menu = default_;
    if (menu < 0)
    {
        menu = 0;
    }
    if (menu > max)
    {
        menu = max;
    }

    int menuH = max * 22 + 29;

    auto showCommonMenu = [&]()
    {
        loadFreshScreen(game, x, y, w + 1, menuH);
        drawRectangle(game, game.gui->surfaces().screen, x, y, w, max * 22 + 28, 0, colColor(game, 0xFF), 50);
        for (int i = 0; i <= max; i++)
        {
            uint32_t col1 = (i == menu) ? colColor(game, 0x64) : colColor(game, 0x05);
            uint32_t col2 = (i == menu) ? colColor(game, 0x66) : colColor(game, 0x07);
            drawShadowText(game, menuString[i], x + 3, y + 2 + 22 * i, col1, col2);
        }
    };

    recordFreshScreen(game, x, y, w + 1, menuH);
    showCommonMenu();
    updateScreen(game, game.gui->surfaces().screen, x, y, w + 1, menuH);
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
                updateScreen(game, game.gui->surfaces().screen, x, y, w + 1, menuH);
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
                updateScreen(game, game.gui->surfaces().screen, x, y, w + 1, menuH);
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
            float sx = (float)game.gui->resolutionX / screenWidth(*game.gui);
            float sy = (float)game.gui->resolutionY / screenHeight(*game.gui);
            int emx = (int)(game.gui->event.motion.x / sx);
            int emy = (int)(game.gui->event.motion.y / sy);
            if (emx >= x && emx < x + w && emy > y && emy < y + menuH)
            {
                int menup = menu;
                menu = (emy - y - 2) / 22;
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
                    updateScreen(game, game.gui->surfaces().screen, x, y, w + 1, menuH);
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
int commonMenu2(GuiContext& game, int x, int y, int w, const std::string menuString[])
{

    int menu = 0;

    auto showCommonMenu2 = [&]()
    {
        loadFreshScreen(game, x, y, w + 1, 29);
        drawRectangle(game, game.gui->surfaces().screen, x, y, w, 28, 0, colColor(game, 0xFF), 50);
        for (int i = 0; i <= 1; i++)
        {
            uint32_t col1 = (i == menu) ? colColor(game, 0x64) : colColor(game, 0x05);
            uint32_t col2 = (i == menu) ? colColor(game, 0x66) : colColor(game, 0x07);
            drawShadowText(game, menuString[i], x + 3 + i * 50, y + 2, col1, col2);
        }
    };

    recordFreshScreen(game, x, y, w + 1, 29);
    showCommonMenu2();
    updateScreen(game, game.gui->surfaces().screen, x, y, w + 1, 29);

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
                updateScreen(game, game.gui->surfaces().screen, x, y, w + 1, 29);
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
                float sx = (float)game.gui->resolutionX / screenWidth(*game.gui);
                float sy = (float)game.gui->resolutionY / screenHeight(*game.gui);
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
            float sx = (float)game.gui->resolutionX / screenWidth(*game.gui);
            float sy = (float)game.gui->resolutionY / screenHeight(*game.gui);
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
                    updateScreen(game, game.gui->surfaces().screen, x, y, w + 1, 29);
                }
            }
            break;
        }
        }
    }
    return finishCommonMenu2(-1);
}

// 卷动选单 - 严格按Pascal版
int commonScrollMenu(GuiContext& game, int x, int y, int w, int max, int maxshow, const std::string menuString[])
{

    int menu = 0, menutop = 0;
    if (max + 1 < maxshow)
    {
        maxshow = max + 1;
    }

    auto showCommonScrollMenu = [&]()
    {
        loadFreshScreen(game, x, y, w + 1, maxshow * 22 + 29);
        drawRectangle(game, game.gui->surfaces().screen, x, y, w, maxshow * 22 + 6, 0, colColor(game, 0xFF), 50);
        for (int i = menutop; i <= menutop + maxshow - 1 && i <= max; i++)
        {
            uint32_t col1 = (i == menu) ? colColor(game, 0x64) : colColor(game, 0x05);
            uint32_t col2 = (i == menu) ? colColor(game, 0x66) : colColor(game, 0x07);
            drawShadowText(game, menuString[i], x + 3, y + 3 + 22 * (i - menutop), col1, col2);
        }
    };

    recordFreshScreen(game, x, y, w + 1, max * 22 + 29);
    showCommonScrollMenu();
    updateScreen(game, game.gui->surfaces().screen, x, y, w + 1, maxshow * 22 + 29);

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
                updateScreen(game, game.gui->surfaces().screen, x, y, w + 1, maxshow * 22 + 29);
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
                updateScreen(game, game.gui->surfaces().screen, x, y, w + 1, maxshow * 22 + 29);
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
                updateScreen(game, game.gui->surfaces().screen, x, y, w + 1, maxshow * 22 + 29);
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
                updateScreen(game, game.gui->surfaces().screen, x, y, w + 1, maxshow * 22 + 29);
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
                float sx = (float)game.gui->resolutionX / screenWidth(*game.gui);
                float sy = (float)game.gui->resolutionY / screenHeight(*game.gui);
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
                updateScreen(game, game.gui->surfaces().screen, x, y, w + 1, maxshow * 22 + 29);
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
                updateScreen(game, game.gui->surfaces().screen, x, y, w + 1, maxshow * 22 + 29);
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
        {
            float sx = (float)game.gui->resolutionX / screenWidth(*game.gui);
            float sy = (float)game.gui->resolutionY / screenHeight(*game.gui);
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
                    updateScreen(game, game.gui->surfaces().screen, x, y, w + 1, maxshow * 22 + 29);
                }
            }
            break;
        }
        }
    }
    return finishCommonScrollMenu(-1);
}

int commonGridMenu(GuiContext& game, int x, int y, int cols, int cellW, int maxShowRows, int maxItem, const std::string menuString[], const bool* disabled)
{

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
        loadFreshScreen(game, x, y, areaW, areaH);
        drawRectangle(game, game.gui->surfaces().screen, x, y, cols * cellW, maxShowRows * 22 + 6, 0, colColor(game, 255), 50);
        for (int r = 0; r < maxShowRows; r++)
        {
            for (int c = 0; c < cols; c++)
            {
                int idx = (topRow + r) * cols + c;
                if (idx > maxItem)
                {
                    continue;
                }
                if (disabled && disabled[idx])
                {
                    drawShadowText(game, menuString[idx], x + 3 + c * cellW, y + 3 + 22 * r, col_gray1, col_gray2);
                }
                else if (idx == menu)
                {
                    drawShadowText(game, menuString[idx], x + 3 + c * cellW, y + 3 + 22 * r, colColor(game, 0x64), colColor(game, 0x66));
                }
                else
                {
                    drawShadowText(game, menuString[idx], x + 3 + c * cellW, y + 3 + 22 * r, colColor(game, 0x5), colColor(game, 0x7));
                }
            }
        }
    };

    recordFreshScreen(game, x, y, areaW, areaH);
    showGrid();
    updateScreen(game, game.gui->surfaces().screen, x, y, areaW, areaH);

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
                updateScreen(game, game.gui->surfaces().screen, x, y, areaW, areaH);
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
                if (disabled && disabled[menu])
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
                    if (disabled && disabled[menu])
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
                updateScreen(game, game.gui->surfaces().screen, x, y, areaW, areaH);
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
                updateScreen(game, game.gui->surfaces().screen, x, y, areaW, areaH);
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
                    updateScreen(game, game.gui->surfaces().screen, x, y, areaW, areaH);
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
        if (game.state.teamList[i] >= 0)
        {
            menuString[i] = cp950toutf8(game.state.roles[game.state.teamList[i]].Name, sizeof(game.state.roles[game.state.teamList[i]].Name));
            if (!str.empty())
            {
                char buf[32];
                snprintf(buf, sizeof(buf), str.c_str(), game.state.roles[game.state.teamList[i]].Data[list1], game.state.roles[game.state.teamList[i]].Data[list2], list3 >= 0 ? (int)game.state.roles[game.state.teamList[i]].Data[list3] : 0);
                // Pascal 在 CP950 编码下做 format('%-8s%4s', [Name, engstr])，
                // 中文字符在 CP950 中每个占 2 字节，此处需一致
                char nameBuf[11];
                memcpy(nameBuf, game.state.roles[game.state.teamList[i]].Name, 10);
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
    return commonMenu(game, x, y, w2, amount - 1, menuString);
}

// 严格按Pascal版: 7项菜单(含传送), 循环选择
void menuEsc(GuiContext& game)
{
    std::string menuStr[7];
    menuStr[0] = "醫療";
    menuStr[1] = "解毒";
    menuStr[2] = "物品";
    menuStr[3] = "狀態";
    menuStr[4] = mods::active(game).partyMenuLabel();
    menuStr[5] = "傳送";
    menuStr[6] = "系統";

    int i = 0;
    while (i >= 0)
    {
        i = commonMenu(game, 27, 30, 46, 6, i, menuStr);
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
            if (game.state.location == 0)
            {
                std::string transportMenu[] = { "地圖", "列表" };
                int i2 = commonMenu(game, 80, 30, 45, 1, transportMenu);
                int i1 = 0;
                if (i2 == 0)
                {
                    i1 = teleport(game);
                }
                else if (i2 == 1)
                {
                    i1 = teleportByList(game);
                }
                redraw(game);
                updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
                if (i1 != 0)
                {
                    i = -1;
                    continue;
                }
            }
            else
            {
                drawTextWithRect(game, "子場景不可傳送!", 80, 30, 172, colColor(game, 0x21), colColor(game, 0x23));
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
            if (int statusEvent = mods::active(game).statusMenuEvent(); statusEvent >= 0)
            {
                game.owner.beginAction(InvokeScriptAction{statusEvent});
                while (hasAutomaticWork(game.state) || needsGameInput(game.state)) driveGuiGameStep(game);
                redraw(game);
                updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
            }
            else
            {
                menuStatus(game);
            }
            break;
        }
        }
        redraw(game);
        updateScreen(game, game.gui->surfaces().screen, 80, 0, screenWidth(*game.gui) - 80, screenHeight(*game.gui));
        if (game.state.location == 3)
        {
            break;
        }
    }
    redraw(game);
    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
}

void showMenu(GuiContext& game, int menu)
{
    std::string word[7];
    word[0] = "醫療";
    word[1] = "解毒";
    word[2] = "物品";
    word[3] = "狀態";
    word[4] = mods::active(game).partyMenuLabel();
    word[5] = "傳送";
    word[6] = "系統";
    int max = 6;
    redraw(game);
    drawRectangle(game, game.gui->surfaces().screen, 27, 30, 46, max * 22 + 28, 0, colColor(game, 255), 50);
    for (int i = 0; i <= max; i++)
    {
        if (i == menu)
        {
            drawShadowText(game, word[i], 30, 32 + 22 * i, colColor(game, 0x64), colColor(game, 0x66));
        }
        else
        {
            drawShadowText(game, word[i], 30, 32 + 22 * i, colColor(game, 0x5), colColor(game, 0x7));
        }
    }
    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
}

int selectGuiItem(GuiContext& game)
{
    auto& sortById = game.gui->sortInventoryById;
    int col = 14, row = 5;
    int x = 0, y = 0, atlu = 0;
    int w = col * 42 + 8;

    std::string menuString[7];
    int max_menu, xm, ym;

    switch (game.state.location)
    {
    case 0:
    case 1:
        max_menu = 6;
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
        max_menu = 1;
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
        menu = commonMenu(game, xm, ym, 87, max_menu, menu, menuString);

        int itemType = -1;
        switch (game.state.location)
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
            redraw(game);
            continue;
        }

        if (menu >= 0 && menu < 6)
        {
            redraw(game);
            recordFreshScreen(game, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
            auto itemSlots = inventorySlots(game.state, itemType);
            if (sortById)
                std::stable_sort(itemSlots.begin(), itemSlots.end(), [&](int first, int second) {
                    return game.state.inventory[first].Number < game.state.inventory[second].Number;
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
                loadFreshScreen(game, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
                drawRectangle(game, game.gui->surfaces().screen, 110, 30, w2, 25, 0, colColor(game, 255), 50);
                drawRectangle(game, game.gui->surfaces().screen, 110, 60, w2, 25, 0, colColor(game, 255), 50);
                drawRectangle(game, game.gui->surfaces().screen, 110, 90, w2, 218, 0, colColor(game, 255), 50);
                drawRectangle(game, game.gui->surfaces().screen, 110, 313, w2, 25, 0, colColor(game, 255), 50);

                for (int i12 = 0; i12 < row; i12++)
                {
                    for (int i22 = 0; i22 < col; i22++)
                    {
                        int idx = i12 * col + i22 + atlu;
                        if (idx >= 0 && inventorySlotAt(idx) >= 0 && inventorySlotAt(idx) < game.content.maxItemAmount)
                        {
                            int num = game.state.inventory[inventorySlotAt(idx)].Number;
                            if (num >= 0)
                            {
                                if (i12 == y && i22 == x)
                                {
                                    drawIPic(game, num, i22 * 42 + 115, i12 * 42 + 95, 0, 0, 0, 0);
                                }
                                else
                                {
                                    drawIPic(game, num, i22 * 42 + 115, i12 * 42 + 95, 0, 25, 0, 15);
                                }
                            }
                        }
                    }
                }

                int listnum2 = inventorySlotAt(y * col + x + atlu);
                int item2 = -1;
                if (listnum2 >= 0 && listnum2 < game.content.maxItemAmount)
                {
                    item2 = game.state.inventory[listnum2].Number;
                }

                if (listnum2 >= 0 && listnum2 < game.content.maxItemAmount && game.state.inventory[listnum2].Amount > 0)
                {
                    auto buf = std::format("{:5d}", game.state.inventory[listnum2].Amount);
                    drawEngShadowText(game, buf, 110 + w2 - 80, 32, colColor(game, 0x64), colColor(game, 0x66));

                    std::string itemName = cp950toutf8(game.state.items[item2].Name, sizeof(game.state.items[item2].Name));
                    drawShadowText(game, itemName, 110 + w2 / 2 - (int)drawLength(itemName) * 5, 32, colColor(game, 0x21), colColor(game, 0x23));

                    std::string intro = cp950toutf8(game.state.items[item2].Introduction, sizeof(game.state.items[item2].Introduction));
                    drawShadowText(game, intro, 110 + w2 / 2 - (int)drawLength(intro) * 5, 62, colColor(game, 0x5), colColor(game, 0x7));

                    std::string typeNames[] = { "劇情物品", "神兵寶甲", "武功秘笈", "靈丹妙藥", "傷人暗器" };
                    if (game.state.items[item2].ItemType >= 0 && game.state.items[item2].ItemType <= 4)
                    {
                        drawShadowText(game, typeNames[game.state.items[item2].ItemType], 117, 315, colColor(game, 0x21), colColor(game, 0x23));
                    }

                    if (game.state.items[item2].User >= 0)
                    {
                        drawShadowText(game, "使用人：", 207, 315, colColor(game, 0x21), colColor(game, 0x23));
                        std::string userName = cp950toutf8(game.state.roles[game.state.items[item2].User].Name, sizeof(game.state.roles[game.state.items[item2].User].Name));
                        drawShadowText(game, userName, 297, 315, colColor(game, 0x64), colColor(game, 0x66));
                    }
                    if (item2 == game.content.compassId)
                    {
                        drawShadowText(game, "你的位置：", 207, 315, colColor(game, 0x21), colColor(game, 0x23));
                        buf = std::format("{:3d}, {:3d}", game.state.worldY, game.state.worldX);
                        drawEngShadowText(game, buf, 317, 315, colColor(game, 0x64), colColor(game, 0x66));
                    }
                }

                // 显示物品属性
                if (item2 >= 0 && game.state.items[item2].ItemType > 0)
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
                        if ((game.state.items[item2].*ItemEffects[i3].item) != 0 && i3 != 4)
                        {
                            p22[i3] = 1;
                            len22++;
                        }
                    }
                    if (game.state.items[item2].ChangeMPType == 2)
                    {
                        p22[4] = 1;
                        len22++;
                    }

                    for (int i3 = 0; i3 <= 12; i3++)
                    {
                        if (game.state.items[item2].Data[69 + i3] != 0 && i3 != 0)
                        {
                            p32[i3] = 1;
                            len32++;
                        }
                    }
                    if ((game.state.items[item2].NeedMPType == 0 || game.state.items[item2].NeedMPType == 1) && game.state.items[item2].ItemType != 3)
                    {
                        p32[0] = 1;
                        len32++;
                    }

                    int rows22 = (len22 + 5) / 6;
                    int rows32 = (len32 + 5) / 6;
                    bool hasOnlyPracRole = (game.state.items[item2].OnlyPracRole >= 0 && game.state.items[item2].OnlyPracRole < 2032);
                    int extraRows = hasOnlyPracRole ? 1 : 0;

                    if (len22 + len32 + extraRows > 0)
                    {
                        drawRectangle(game, game.gui->surfaces().screen, 110, 344, w2, 20 * (rows22 + rows32 + extraRows) + 5, 0, colColor(game, 255), 50);
                    }

                    int i12 = 0;
                    for (int i3 = 0; i3 <= 22; i3++)
                    {
                        if (p22[i3] == 1)
                        {
                            std::string buf2;
                            if (i3 == 4)
                            {
                                switch (game.state.items[item2].ChangeMPType)
                                {
                                case 0: buf2 = "    陰"; break;
                                case 1: buf2 = "    陽"; break;
                                case 2: buf2 = "  調和"; break;
                                }
                            }
                            else
                            {
                                buf2 = std::format("{:6d}", (game.state.items[item2].*ItemEffects[i3].item));
                            }
                            uint32_t c1, c2;
                            if (i3 == 0 || i3 == 5)
                            {
                                c1 = colColor(game, 0x10);
                                c2 = colColor(game, 0x13);
                            }
                            else
                            {
                                c1 = colColor(game, 0x64);
                                c2 = colColor(game, 0x66);
                            }
                            drawShadowText(game, words22[i3], 117 + (i12 % 6) * 95, i12 / 6 * 20 + 346, colColor(game, 0x5), colColor(game, 0x7));
                            drawShadowText(game, buf2, 137 + (i12 % 6) * 95, i12 / 6 * 20 + 346, c1, c2);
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
                                switch (game.state.items[item2].NeedMPType)
                                {
                                case 0: buf2 = "    陰"; break;
                                case 1: buf2 = "    陽"; break;
                                case 2: buf2 = "  調和"; break;
                                }
                            }
                            else
                            {
                                buf2 = std::format("{:6d}", game.state.items[item2].Data[69 + i3]);
                            }
                            uint32_t c1, c2;
                            if (i3 == 1)
                            {
                                c1 = colColor(game, 0x10);
                                c2 = colColor(game, 0x13);
                            }
                            else
                            {
                                c1 = colColor(game, 0x64);
                                c2 = colColor(game, 0x66);
                            }
                            drawShadowText(game, words32[i3], 117 + (i12 % 6) * 95, (rows22 + i12 / 6) * 20 + 346, colColor(game, 0x50), colColor(game, 0x4E));
                            drawShadowText(game, buf2, 137 + (i12 % 6) * 95, (rows22 + i12 / 6) * 20 + 346, c1, c2);
                            i12++;
                        }
                    }

                    if (hasOnlyPracRole)
                    {
                        std::string roleName = cp950toutf8(game.state.roles[game.state.items[item2].OnlyPracRole].Name, sizeof(game.state.roles[game.state.items[item2].OnlyPracRole].Name));
                        int onlyRoleY = (rows22 + rows32) * 20 + 346;
                        drawShadowText(game, "僅限修煉", 117, onlyRoleY, colColor(game, 0x50), colColor(game, 0x4E));
                        drawShadowText(game, roleName, 207, onlyRoleY, colColor(game, 0x64), colColor(game, 0x66));
                    }

                    // 如果可修炼出武功，显示武功名、10级威力、攻击范围
                    if (game.state.items[item2].Magic > 0 && game.state.items[item2].Magic < 999)
                    {
                        int mnum = game.state.items[item2].Magic;
                        std::string magicName = cp950toutf8(game.state.magics[mnum].Name, sizeof(game.state.magics[mnum].Name));
                        int atk10 = game.state.magics[mnum].Attack[9];
                        int areaType = game.state.magics[mnum].AttAreaType;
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
                        drawRectangle(game, game.gui->surfaces().screen, 110, magicY, w2, 25, 0, colColor(game, 255), 50);
                        drawShadowText(game, "修炼", 117, magicY + 3, colColor(game, 0x50), colColor(game, 0x4E));
                        drawShadowText(game, magicName, 157, magicY + 3, colColor(game, 0x21), colColor(game, 0x23));
                        drawShadowText(game, "威力", 317, magicY + 3, colColor(game, 0x5), colColor(game, 0x7));
                        drawShadowText(game, std::format("{}", atk10), 357, magicY + 3, colColor(game, 0x64), colColor(game, 0x66));
                        drawShadowText(game, "經驗", 397, magicY + 3, colColor(game, 0x5), colColor(game, 0x7));
                        drawShadowText(game, std::format("{}", game.state.items[item2].NeedExp), 437, magicY + 3, colColor(game, 0x64), colColor(game, 0x66));
                        drawShadowText(game, "範圍", 477, magicY + 3, colColor(game, 0x5), colColor(game, 0x7));
                        drawShadowText(game, areaStr, 517, magicY + 3, colColor(game, 0x64), colColor(game, 0x66));
                    }
                }

                drawItemFrame(game, x, y);
            };

            showMenuItem();
            updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));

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
                            updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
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
                            updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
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
                            updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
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
                            updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
                        }
                        if (game.gui->event.key.key == SDLK_RIGHT)
                        {
                            x++;
                            if (x >= col)
                            {
                                x = 0;
                            }
                            showMenuItem();
                            updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
                        }
                        if (game.gui->event.key.key == SDLK_LEFT)
                        {
                            x--;
                            if (x < 0)
                            {
                                x = col - 1;
                            }
                            showMenuItem();
                            updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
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
                                return game.state.inventory[inventorySlotAt(sel_idx)].Number;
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
                            int mx = (int)(game.gui->event.button.x / ((float)game.gui->resolutionX / screenWidth(*game.gui)));
                            int my = (int)(game.gui->event.button.y / ((float)game.gui->resolutionY / screenHeight(*game.gui)));
                            if (mx >= 110 && mx < 110 + w && my > 90 && my < 308)
                            {
                                int sel_idx = y * col + x + atlu;
                                if (inventorySlotAt(sel_idx) >= 0)
                                {
                                    return game.state.inventory[inventorySlotAt(sel_idx)].Number;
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
                            updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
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
                            updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
                        }
                        break;
                    case SDL_EVENT_MOUSE_MOTION:
                    {
                        // 手机触屏防误触: TouchWalk关闭时(防误触模式)鼠标移动无效
                        if (game.gui->cellPhone != 0 && !game.gui->touchWalk) { break; }
                        int mx = (int)(game.gui->event.motion.x / ((float)game.gui->resolutionX / screenWidth(*game.gui)));
                        int my = (int)(game.gui->event.motion.y / ((float)game.gui->resolutionY / screenHeight(*game.gui)));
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
                                updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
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
        redraw(game);
        if (game.state.location == 2)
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
        putPixel(game, game.gui->surfaces().screen, x * d + 6 + i + xp, y * d + 36 + yp, c);
        putPixel(game, game.gui->surfaces().screen, x * d + 6 + 39 - i + xp, y * d + 36 + 39 + yp, c);
        putPixel(game, game.gui->surfaces().screen, x * d + 6 + xp, y * d + 36 + i + yp, c);
        putPixel(game, game.gui->surfaces().screen, x * d + 6 + 39 + xp, y * d + 36 + 39 - i + yp, c);
    }
}

void menuLeave(GuiContext& game)
{
    std::string str = mods::active(game).partySelectionPrompt();
    drawTextWithRect(game, str, 80, 30, 132, colColor(game, 0x21), colColor(game, 0x23));
    int menu = selectOneTeamMember(game, 80, 65, "%3d", 15, 0);
    if (menu >= 0)
    {
        const auto result = game.owner.dismiss(game.state.teamList[menu]);
        if (result.outcome.accepted) driveGuiGameOperation(game);
        playGuiGameEvents(game);
    }
    redraw(game);
    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
}

void menuStatus(GuiContext& game)
{
    redraw(game);
    recordFreshScreen(game, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));

    if (game.state.location == 2)
    {
        const GuiBattleAim request{0, game.state.battleCursorX, game.state.battleCursorY, 32, 0, 0,
            buildBattleSelection(game.state, 0, BattleSelectionMode::Occupied, 32)};
        const auto aim = selectGuiBattleAim(game, request);
        if (aim.accepted)
        {
            const int actor = game.state.battleField[2][aim.x][aim.y];
            if (actor >= 0 && actor < game.state.battleRoleCount)
            {
                showStatus(game, game.state.battleRoles[actor].rnum);
                updateAllScreen(game);
                waitAnyKey(game);
            }
        }
    }
    else
    {
        std::string str = "查看隊員狀態";
        drawTextWithRect(game, str, 10, 30, 132, colColor(game, 0x21), colColor(game, 0x23));
        std::string menuStr[6];
        int amount = 0;
        for (int i = 0; i < 6; i++)
        {
            if (game.state.teamList[i] >= 0)
            {
                menuStr[i] = cp950toutf8(game.state.roles[game.state.teamList[i]].Name, sizeof(game.state.roles[game.state.teamList[i]].Name));
                amount++;
            }
        }
        commonMenu(game, 10, 65, 85, amount - 1, 0, menuStr, showStatusByTeam);
    }
    redraw(game);
    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
}

void showStatusByTeam(GuiContext& game, int tnum)
{
    if (tnum < 0 || tnum >= 6)
    {
        return;
    }
    if (game.state.teamList[tnum] >= 0)
    {
        showStatus(game, game.state.teamList[tnum]);
    }
}

void showStatus(GuiContext& game, int rnum)
{
    showStatus(game, rnum, 97, 65);
}

void showStatus(GuiContext& game, int rnum, int x, int y)
{
    showStatus(game, rnum, game.state.roles[rnum], x, y);
}

void showStatus(GuiContext& game, int rnum, const TRole& role, int x, int y)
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

    mods::active(game).customizeStatusLabels(strs);

    if (game.state.location <= 2)
    {
        loadFreshScreen(game, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
    }

    drawRectangle(game, game.gui->surfaces().screen, x, y, 545, 315, 0, colColor(game, 255), 50);

    drawHeadPic(game, role.HeadNum, x + 60, y + 80);
    std::string recordName = cp950toutf8(role.Name, sizeof(role.Name));
    drawShadowText(game, recordName, x + 88 - drawLength(recordName) * 5, y + 85, colColor(game, 0x66), colColor(game, 0x63));

    for (int i = 0; i <= 5; i++)
    {
        drawShadowText(game, strs[i], x + 10, y + 110 + 21 * i, colColor(game, 0x21), colColor(game, 0x23));
    }
    for (int i = 6; i <= 16; i++)
    {
        drawShadowText(game, strs[i], x + 170, y + 5 + 21 * (i - 6), colColor(game, 0x64), colColor(game, 0x66));
    }
    drawShadowText(game, strs[19], x + 335, y + 5, colColor(game, 0x21), colColor(game, 0x23));

    int addatk = 0, adddef = 0, addspeed = 0;
    if (role.Equip[0] >= 0)
    {
        addatk += game.state.items[role.Equip[0]].AddAttack;
        adddef += game.state.items[role.Equip[0]].AddDefence;
        addspeed += game.state.items[role.Equip[0]].AddSpeed;
    }
    if (role.Equip[1] >= 0)
    {
        addatk += game.state.items[role.Equip[1]].AddAttack;
        adddef += game.state.items[role.Equip[1]].AddDefence;
        addspeed += game.state.items[role.Equip[1]].AddSpeed;
    }

    std::string buf;
    // 右列属性值
    buf = std::format("{:4d}", role.Attack + addatk);
    drawEngShadowText(game, buf, x + 260, y + 5 + 21 * 0, colColor(game, 0x5), colColor(game, 0x7));
    buf = std::format("{:4d}", role.Defence + adddef);
    drawEngShadowText(game, buf, x + 260, y + 5 + 21 * 1, colColor(game, 0x5), colColor(game, 0x7));
    buf = std::format("{:4d}", role.Speed + addspeed);
    drawEngShadowText(game, buf, x + 260, y + 5 + 21 * 2, colColor(game, 0x5), colColor(game, 0x7));
    // 医疗~暗器
    int16_t TRole::*pdata[] = { &TRole::Attack, &TRole::Defence, &TRole::Speed, &TRole::Medicine, &TRole::UsePoi, &TRole::MedPoi, &TRole::Fist, &TRole::Sword, &TRole::Knife, &TRole::Unusual, &TRole::HidWeapon };
    for (int i = 0; i < 11; i++)
    {
        if (i < 3)
        {
            continue;    // 攻防轻功已画
        }
        buf = std::format("{:4d}", role.*pdata[i]);
        drawEngShadowText(game, buf, x + 260, y + 5 + 21 * i, colColor(game, 0x5), colColor(game, 0x7));
    }

    // 左列属性值
    buf = std::format("{:4d}", role.Level);
    drawEngShadowText(game, buf, x + 90, y + 110, colColor(game, 0x5), colColor(game, 0x7));

    // 生命 - 受伤程度影响CurrentHP颜色
    uint32_t color1, color2;
    if (role.Hurt >= 67)
    {
        color1 = colColor(game, 0x14);
        color2 = colColor(game, 0x16);
    }
    else if (role.Hurt >= 34)
    {
        color1 = colColor(game, 0xE);
        color2 = colColor(game, 0x10);
    }
    else
    {
        color1 = colColor(game, 0x7);
        color2 = colColor(game, 0x5);
    }
    buf = std::format("{:4d}", role.CurrentHP);
    drawEngShadowText(game, buf, x + 60, y + 131, color1, color2);
    drawEngShadowText(game, "/", x + 100, y + 131, colColor(game, 0x64), colColor(game, 0x66));
    // MaxHP - 中毒程度影响颜色
    if (role.Poison >= 67)
    {
        color1 = colColor(game, 0x35);
        color2 = colColor(game, 0x37);
    }
    else if (role.Poison >= 34)
    {
        color1 = colColor(game, 0x30);
        color2 = colColor(game, 0x32);
    }
    else
    {
        color1 = colColor(game, 0x21);
        color2 = colColor(game, 0x23);
    }
    buf = std::format("{:4d}", role.MaxHP);
    drawEngShadowText(game, buf, x + 110, y + 131, color1, color2);

    // 内力 - 依据内力性质使用颜色
    if (role.MPType == 0)
    {
        color1 = colColor(game, 0x50);
        color2 = colColor(game, 0x4E);
    }
    else if (role.MPType == 1)
    {
        color1 = colColor(game, 0x5);
        color2 = colColor(game, 0x7);
    }
    else
    {
        color1 = colColor(game, 0x64);
        color2 = colColor(game, 0x66);
    }
    buf = std::format("{:4d}/{:4d}", role.CurrentMP, role.MaxMP);
    drawEngShadowText(game, buf, x + 60, y + 152, color1, color2);

    // 体力/上限
    buf = std::format("{:4d}/{:4d}", role.PhyPower, game.content.maxPhysicalPower);
    drawEngShadowText(game, buf, x + 60, y + 173, colColor(game, 0x5), colColor(game, 0x7));

    // 经验
    buf = std::format("{:5d}", (uint16_t)role.Exp);
    drawEngShadowText(game, buf, x + 100, y + 194, colColor(game, 0x5), colColor(game, 0x7));
    // 升级所需经验
    if (nextLevelExperience(game, role) >= 0)
    {
        buf = std::format("{:5d}", nextLevelExperience(game, role));
    }
    else
    {
        buf = "    -";
    }
    drawEngShadowText(game, buf, x + 100, y + 215, colColor(game, 0x5), colColor(game, 0x7));

    // 武功列表
    for (int i = 0; i < 10; i++)
    {
        if (role.Magic[i] > 0 && role.Magic[i] < 999)
        {
            int mnum = role.Magic[i];
            int levelIdx = role.MagLevel[i] / 100;    // 0-based index
            std::string mname = cp950toutf8(game.state.magics[mnum].Name, sizeof(game.state.magics[mnum].Name));
            drawShadowText(game, mname, x + 335, y + 26 + 21 * i, colColor(game, 0x5), colColor(game, 0x7));
            buf = std::format("{:2d}", levelIdx + 1);
            drawEngShadowText(game, buf, x + 462, y + 26 + 21 * i, colColor(game, 0x64), colColor(game, 0x66));
            int curPower = game.state.magics[mnum].Attack[levelIdx];
            buf = std::format("{:4d}", curPower);
            drawEngShadowText(game, buf, x + 482, y + 26 + 21 * i, colColor(game, 0x5), colColor(game, 0x7));
            int areaType = game.state.magics[mnum].AttAreaType;
            const char* areaStr = (areaType == 0) ? "點" : (areaType == 1) ? "線" :
                (areaType == 2)                                            ? "十" :
                (areaType == 3)                                            ? "面" :
                                                                             "?";
            drawShadowText(game, areaStr, x + 522, y + 26 + 21 * i, colColor(game, 0x50), colColor(game, 0x4E));
        }
    }

    // 装备物品 / 修炼物品
    drawShadowText(game, strs[17], x + 170, y + 240, colColor(game, 0x21), colColor(game, 0x23));
    drawShadowText(game, strs[18], x + 335, y + 240, colColor(game, 0x21), colColor(game, 0x23));
    if (role.Equip[0] >= 0)
    {
        drawBig5ShadowText(game, game.state.items[role.Equip[0]].Name, x + 180, y + 261, colColor(game, 0x5), colColor(game, 0x7));
    }
    if (role.Equip[1] >= 0)
    {
        drawBig5ShadowText(game, game.state.items[role.Equip[1]].Name, x + 180, y + 282, colColor(game, 0x5), colColor(game, 0x7));
    }

    // 修炼秘笈
    if (role.PracticeBook >= 0)
    {
        int mlevel = 1;
        int magicnum = game.state.items[role.PracticeBook].Magic;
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
        int needexp = mlevel * game.state.items[role.PracticeBook].NeedExp * (7 - role.Aptitude / 15);
        drawBig5ShadowText(game, game.state.items[role.PracticeBook].Name, x + 345, y + 261, colColor(game, 0x5), colColor(game, 0x7));
        if (mlevel == 10)
        {
            buf = std::format("{:5d}/=", (uint16_t)role.ExpForBook);
        }
        else
        {
            buf = std::format("{:5d}/{:5d}", (uint16_t)role.ExpForBook, needexp);
        }
        drawEngShadowText(game, buf, x + 352, y + 282, colColor(game, 0x64), colColor(game, 0x66));
    }

    // 隐藏属性右侧小框
    {
        int hx = x + 550;
        int hy = y;
        drawRectangle(game, game.gui->surfaces().screen, hx, hy, 140, 292, 0, colColor(game, 255), 50);
        drawShadowText(game, "隱藏屬性", hx + 5, hy + 5, colColor(game, 0x21), colColor(game, 0x23));

        struct
        {
            const char* label;
            int val;
            uint32_t c1;
            uint32_t c2;
        } hiddenAttrs[] = {
            { "序號", rnum, colColor(game, 0x64), colColor(game, 0x66) },
            { "受傷", role.Hurt, colColor(game, 0x10), colColor(game, 0x13) },
            { "中毒", role.Poison, colColor(game, 0x35), colColor(game, 0x37) },
            { "抗毒", role.DefPoi, colColor(game, 0x5), colColor(game, 0x7) },
            { "攻擊帶毒", role.AttPoi, colColor(game, 0x35), colColor(game, 0x37) },
            { "資質", role.Aptitude, colColor(game, 0x64), colColor(game, 0x66) },
            { "學識", role.Knowledge, colColor(game, 0x64), colColor(game, 0x66) },
            { "體質", role.IncLife, colColor(game, 0x64), colColor(game, 0x66) },
            { "左右互博", role.AttTwice, colColor(game, 0x64), colColor(game, 0x66) },
            { "道德", role.Ethics, colColor(game, 0x21), colColor(game, 0x23) },
            { "聲望", role.Repute, colColor(game, 0x21), colColor(game, 0x23) },
        };

        constexpr int hiddenAttrCount = sizeof(hiddenAttrs) / sizeof(hiddenAttrs[0]);
        for (int i = 0; i < hiddenAttrCount; i++)
        {
            drawShadowText(game, hiddenAttrs[i].label, hx + 5, hy + 30 + 21 * i, colColor(game, 0x64), colColor(game, 0x66));
            buf = std::format("{:4d}", hiddenAttrs[i].val);
            drawEngShadowText(game, buf, hx + 80, hy + 30 + 21 * i, hiddenAttrs[i].c1, hiddenAttrs[i].c2);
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
        drawShadowText(game, "性別", hx + 5, hy + 30 + 21 * sexRow, colColor(game, 0x64), colColor(game, 0x66));
        buf = sexText;
        drawShadowText(game, buf, hx + 120 - drawLength(buf) * 10, hy + 30 + 21 * sexRow, colColor(game, 0x64), colColor(game, 0x66));
    }

    updateScreen(game, game.gui->surfaces().screen, x, y, 695, 316);
}

void showSimpleStatus(GuiContext& game, int rnum, int x, int y)
{
    showSimpleStatus(game, game.state.roles[rnum], x, y);
}

void showSimpleStatus(GuiContext& game, const TRole& role, int x, int y)
{

    // 匹配Pascal版简易状态显示
    std::string strs[4] = { "等級", "生命", "內力", "體力" };

    drawRectangle(game, game.gui->surfaces().screen, x, y, 145, 173, 0, colColor(game, 255), 50);
    drawHeadPic(game, role.HeadNum, x + 50, y + 63);
    std::string recordName = cp950toutf8(role.Name, sizeof(role.Name));
    drawShadowText(game, recordName, x + 80 - drawLength(recordName) * 5, y + 65, colColor(game, 0x64), colColor(game, 0x66));
    for (int i = 0; i <= 3; i++)
    {
        drawShadowText(game, strs[i], x + 3, y + 86 + 21 * i, colColor(game, 0x21), colColor(game, 0x23));
    }

    std::string buf;
    buf = std::format("{:9d}", role.Level);
    drawEngShadowText(game, buf, x + 50, y + 86, colColor(game, 0x5), colColor(game, 0x7));

    // HP颜色: 轻伤黄, 重伤红, 正常白
    uint32_t c1, c2;
    if (role.Hurt >= 67)
    {
        c1 = colColor(game, 0x14);
        c2 = colColor(game, 0x16);
    }
    else if (role.Hurt >= 34)
    {
        c1 = colColor(game, 0xE);
        c2 = colColor(game, 0x10);
    }
    else
    {
        c1 = colColor(game, 0x5);
        c2 = colColor(game, 0x7);
    }
    buf = std::format("{:4d}", role.CurrentHP);
    drawEngShadowText(game, buf, x + 50, y + 107, c1, c2);
    drawEngShadowText(game, "/", x + 90, y + 107, colColor(game, 0x64), colColor(game, 0x66));
    // MaxHP颜色: 中毒绿, 重毒暗绿, 正常暗
    if (role.Poison >= 67)
    {
        c1 = colColor(game, 0x35);
        c2 = colColor(game, 0x37);
    }
    else if (role.Poison >= 34)
    {
        c1 = colColor(game, 0x30);
        c2 = colColor(game, 0x32);
    }
    else
    {
        c1 = colColor(game, 0x21);
        c2 = colColor(game, 0x23);
    }
    buf = std::format("{:4d}", role.MaxHP);
    drawEngShadowText(game, buf, x + 100, y + 107, c1, c2);

    // MP颜色: 内力属性
    if (role.MPType == 0)
    {
        c1 = colColor(game, 0x50);
        c2 = colColor(game, 0x4E);
    }
    else if (role.MPType == 1)
    {
        c1 = colColor(game, 0x5);
        c2 = colColor(game, 0x7);
    }
    else
    {
        c1 = colColor(game, 0x64);
        c2 = colColor(game, 0x66);
    }
    buf = std::format("{:4d}/{:4d}", role.CurrentMP, role.MaxMP);
    drawEngShadowText(game, buf, x + 50, y + 128, c1, c2);

    buf = std::format("{:9d}", role.PhyPower);
    drawEngShadowText(game, buf, x + 50, y + 149, colColor(game, 0x5), colColor(game, 0x7));
}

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
        i = commonMenu(game, 80, 30, 46, 3, i, word);
        switch (i)
        {
        case 0: menuLoad(game); break;
        case 1: menuSave(game); break;
        case 2: menuSettings(game); break;
        case 3: menuQuit(game); break;
        }
        if (game.state.location == 3)
        {
            break;
        }
        redraw(game);
        showMenu(game, 6);
        updateScreen(game, game.gui->surfaces().screen, 133, 0, screenWidth(*game.gui) - 133, screenHeight(*game.gui));
    }
    return i;
}

static std::string getFileDateStr(const std::string& filename)
{
    auto t = filefunc::getFileTime(filename);
    return t.empty() ? "-------------------" : t;
}

static void showSaveFailure(GuiContext& game, const ActionResult& outcome)
{
    if (outcome.accepted) return;
    drawTextWithRect(game, outcome.reason, 80, 230, 560, colColor(game, 0x64), colColor(game, 0x66));
    waitAnyKey(game);
}

void menuLoad(GuiContext& game)
{
    const char* names[] = { "進度一", "進度二", "進度三", "進度四", "進度五",
        "進度六", "進度七", "進度八", "進度九", "進度十", "自動檔" };
    std::string menuStr[11];
    for (int i = 0; i < 11; i++)
    {
        const auto filename = guiGameSlotDisplayPath(game, i + 1).string();
        menuStr[i] = std::string(names[i]) + " " + getFileDateStr(filename);
    }
    int sel = commonMenu(game, 133, 30, 267, 10, menuStr);
    if (sel >= 0)
    {
        const auto outcome = loadGuiGameSlot(game.owner, sel + 1);
        if (!outcome.accepted) { showSaveFailure(game, outcome); return; }
        game.resetPresentation();
        playGuiGameEvents(game);
        redraw(game);
        if (game.state.location == 1)
        {
            showSceneName(game, game.state.currentScene);
        }
        updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
    }
    showMenu(game, 6);
}

int menuLoadAtBeginning(GuiContext& game)
{
    const char* names[] = { "載入進度一", "載入進度二", "載入進度三", "載入進度四", "載入進度五",
        "載入進度六", "載入進度七", "載入進度八", "載入進度九", "載入進度十", "載入自動檔" };
    redraw(game);
    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
    std::string menuStr[11];
    for (int i = 0; i < 11; i++)
    {
        const auto filename = guiGameSlotDisplayPath(game, i + 1).string();
        menuStr[i] = std::string(names[i]) + " " + getFileDateStr(filename);
    }
    int sel = commonMenu(game, game.gui->centerX - 150, game.gui->centerY - 100, 307, 10, menuStr);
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
    const auto availability = evaluateGameSave(game.state);
    if (!availability.accepted)
    {
        drawTextWithRect(game, "請先完成事件後再存檔", 133, 30, 240, colColor(game, 0x21), colColor(game, 0x23));
        waitAnyKey(game);
        return;
    }
    const char* names[] = { "進度一", "進度二", "進度三", "進度四", "進度五",
        "進度六", "進度七", "進度八", "進度九", "進度十" };
    std::string menuStr[10];
    for (int i = 0; i < 10; i++)
    {
        const auto filename = guiGameSlotDisplayPath(game, i + 1).string();
        menuStr[i] = std::string(names[i]) + " " + getFileDateStr(filename);
    }
    int sel = commonMenu(game, 133, 30, 267, 9, menuStr);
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
    int menu = commonMenu(game, 133, 30, 45, 1, menuStr);
    if (menu == 1)
    {
        game.owner.beginAction(ReturnToTitleAction{});
        return;
    }
}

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
    redraw(game);
    drawRectangleWithoutFrame(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui), 0xFF000000, 50);
    WorldMapOverview overview(screenWidth(*game.gui), screenHeight(*game.gui));
    overview.draw(game);
    recordFreshScreen(game, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));

    auto sceneAt = [&](int x, int y)
    {
        int scene = -1;
        int nearest = 19;
        for (int i = 0; i < game.state.sceneAmount; i++)
        {
            int sx = game.state.scenes[i].MainEntranceX1;
            int sy = game.state.scenes[i].MainEntranceY1;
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
        loadFreshScreen(game, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
        for (int i = 0; i < game.state.sceneAmount; i++)
        {
            int sx = game.state.scenes[i].MainEntranceX1;
            int sy = game.state.scenes[i].MainEntranceY1;
            if (sx > 0 && sx < 480 && sy > 0 && sy < 480)
            {
                auto point = overview.screenPosition(sx, sy);
                drawRectangleWithoutFrame(game, game.gui->surfaces().screen, point.x - 2, point.y - 2, 5, 5, 0xFFFFFFFF, 50);
            }
        }
        auto player = overview.screenPosition(game.state.worldX, game.state.worldY);
        drawRectangleWithoutFrame(game, game.gui->surfaces().screen, player.x - 2, player.y - 2, 5, 5, 0xFFFF0000, 50);
        if (hoverScene >= 0)
        {
            auto point = overview.screenPosition(game.state.scenes[hoverScene].MainEntranceX1, game.state.scenes[hoverScene].MainEntranceY1);
            drawRectangleWithoutFrame(game, game.gui->surfaces().screen, point.x - 2, point.y - 2, 5, 5, 0xFFFFFFFF, 50);
            std::string name = cp950toutf8(game.state.scenes[hoverScene].Name, sizeof(game.state.scenes[hoverScene].Name));
            int width = drawLength(name) * 10 + 7;
            int x = std::clamp(point.x + 7, 0, std::max(0, screenWidth(*game.gui) - width - 1));
            int y = std::clamp(point.y - 5, 0, std::max(0, screenHeight(*game.gui) - 29));
            drawTextWithRectNoUpdate(game, name, x, y, width, colColor(game, 5), colColor(game, 7));
        }
        updateAllScreen(game);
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
                mx = (int)std::lround(game.gui->event.motion.x * screenWidth(*game.gui) / game.gui->resolutionX);
                my = (int)std::lround(game.gui->event.motion.y * screenHeight(*game.gui) / game.gui->resolutionY);
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (game.gui->event.button.button == SDL_BUTTON_RIGHT)
                {
                    return 0;
                }
                if (game.gui->event.button.button == SDL_BUTTON_LEFT)
                {
                    mx = (int)std::lround(game.gui->event.button.x * screenWidth(*game.gui) / game.gui->resolutionX);
                    my = (int)std::lround(game.gui->event.button.y * screenHeight(*game.gui) / game.gui->resolutionY);
                    int scene = sceneAt(mx, my);
                    auto tile = overview.mapPosition((float)mx, (float)my);
                    if (scene >= 0)
                    {
                        tile = { game.state.scenes[scene].MainEntranceX1, game.state.scenes[scene].MainEntranceY1 };
                    }
                    if (inRegion(tile.x, tile.y, 0, 0, 480, 480))
                    {
                        const auto result = game.owner.beginAction(TeleportAction{tile.x, tile.y, scene});
                        if (!result.accepted) { showSaveFailure(game, result); continue; }
                        driveGuiGameOperation(game);
                        if (game.state.location == 1)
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
    if (game.state.sceneAmount <= 0)
    {
        return 0;
    }

    std::vector<std::string> sceneMenu;
    std::vector<int> sceneIdx;
    std::vector<std::string> sortKey;
    sceneMenu.reserve(game.state.sceneAmount);
    sceneIdx.reserve(game.state.sceneAmount);
    sortKey.reserve(game.state.sceneAmount);

    // 仅显示当前可进入的场景，并提取排序键（末字符）
    for (int i = 0; i < game.state.sceneAmount; i++)
    {
        if (!game.owner.validateAction(TeleportAction{-1, -1, i}).accepted)
        {
            continue;
        }
        sceneIdx.push_back(i);
        std::string nameStr = cp950toutf8(game.state.scenes[i].Name, sizeof(game.state.scenes[i].Name));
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
        redraw(game);
        drawTextWithRect(game, "無可傳送場景", 80, 30, 172, colColor(game, 0x21), colColor(game, 0x23));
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
        std::string nameStr = cp950toutf8(game.state.scenes[sc].Name, sizeof(game.state.scenes[sc].Name));
        if (drawLength(nameStr) <= 0)
        {
            nameStr = std::format("場景{}", sc);
        }
        sceneMenu[i] = nameStr;
    }

    redraw(game);
    drawTextWithRect(game, "傳送列表", 80, 30, 640, colColor(game, 0x21), colColor(game, 0x23));
    int maxShowRows = 16;
    if (game.gui->cellPhone == 1)
    {
        maxShowRows = 8;
    }
    int menu = commonGridMenu(game, 80, 60, 5, 128, maxShowRows, (int)sceneIdx.size() - 1, sceneMenu.data());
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
    redraw(game);
    std::string str = text;
    if (str.empty())
    {
        return;
    }
    int len = (int)str.size();
    str.push_back('\r');

    int x = 30, y = 80;
    drawRectangleWithoutFrame(game, game.gui->surfaces().screen, 0, 0, game.gui->centerX * 2, game.gui->centerY * 2, 0, 60);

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
            drawShadowText(game, line, x, y, colColor(game, 0xFF), colColor(game, 0xFF));
            p = i + 1;
            y += 25;
            updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
        }
        if (str[i] == '*')
        {
            str[i] = ' ';
            y = 80;
            redraw(game);
            waitAnyKey(game);
            drawRectangleWithoutFrame(game, game.gui->surfaces().screen, 0, 50, game.gui->centerX * 2, game.gui->centerY * 2 - 100, 0, 60);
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
        redraw(game);
        std::string display = str;
        if ((tick / 16) % 2 == 0)
        {
            display += "_";
        }
        drawTextWithRect(game, display, drawX, drawY, w, colColor(game, 0x66), colColor(game, 0x63));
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
