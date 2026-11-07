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
#include "kys_audio.h"
#include "kys_engine_draw.h"
#include "kys_gui_utils.h"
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
    saveToggleOptionToIni("system", "SEMIREAL", view.state.semiRealTime);
    saveToggleOptionToIni("system", "TOUCH_WALK", preferences.touchWalk);
    saveToggleOptionToIni("constant", "MAX_ADD_PRO", view.state.maxAddPro);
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

void GuiMenus::menuGrowthSettings(const SDL_Rect& parent, const std::function<void()>& onChange)
{
    const int x = parent.x + parent.w + 7, y = parent.y;
    const int width = std::min(390, render.screenWidth() - x - 10);
    constexpr int rowHeight = 48;
    const int priorityY = 52 + 4 * rowHeight + 8;
    const int height = std::max(parent.h, priorityY + 122);
    const SDL_Rect panel = { x, y, width, height };
    SurfacePtr background(
        SDL_CreateSurface(width, height, SDL_GetPixelFormatForMasks(32, rMask, gMask, bMask, aMask)), render.surfaceDeleter());
    if (!render.surfaces().screen || !background) return;
    SDL_Rect destination = { 0, 0, width, height };
    render.blit(render.surfaces().screen, &panel, background.get(), &destination);
    auto restore = [&]()
    {
        SDL_Rect target = panel;
        render.blit(background.get(), nullptr, render.surfaces().screen, &target);
    };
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
        restore();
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
        render.updateScreen(render.surfaces().screen, x, y, width, height);
    };
    auto hit = [&](float px, float py)
    {
        int mx = int(px * render.screenWidth() / preferences.resolutionX), my = int(py * render.screenHeight() / preferences.resolutionY);
        for (int i = 0; i < 7; ++i)
        {
            const auto& rect = targets[i];
            if (enabled(i) && mx >= rect.x && mx < rect.x + rect.w && my >= rect.y && my < rect.y + rect.h) return i;
        }
        return -1;
    };
    draw();
    while (input.wait())
    {
        input.checkBasicEvent();
        bool activate = false, close = false;
        switch (input.event().type)
        {
        case SDL_EVENT_KEY_DOWN:
            if (input.event().key.key == SDLK_UP || input.event().key.key == SDLK_DOWN)
            {
                int step = input.event().key.key == SDLK_UP ? -1 : 1;
                do { selected = (selected + step + 7) % 7; } while (!enabled(selected));
            }
            else continue;
            break;
        case SDL_EVENT_KEY_UP:
            close = input.event().key.key == SDLK_ESCAPE || input.event().key.key == SDLK_LEFT;
            activate = input.event().key.key == SDLK_RETURN || input.event().key.key == SDLK_SPACE;
            if (!close && !activate) continue;
            break;
        case SDL_EVENT_MOUSE_MOTION:
        {
            int index = hit(input.event().motion.x, input.event().motion.y);
            if (index < 0 || index == selected) continue;
            selected = index;
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_UP:
            close = input.event().button.button == SDL_BUTTON_RIGHT;
            if (input.event().button.button == SDL_BUTTON_LEFT)
            {
                const int mx = int(input.event().button.x * render.screenWidth() / preferences.resolutionX);
                const int my = int(input.event().button.y * render.screenHeight() / preferences.resolutionY);
                if (mx >= parent.x && mx < parent.x + parent.w && my >= parent.y && my < parent.y + parent.h)
                {
                    // Let the settings menu handle the same click after closing its child.
                    input.push();
                    close = true;
                    break;
                }
                int index = hit(input.event().button.x, input.event().button.y);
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
            if (selected < 4) owner.beginAction(ChangeGameSettingAction{GameSetting::GrowthMode, selected});
            else owner.beginAction(ChangeGameSettingAction{GameSetting::GrowthPriority, selected - 4});
            saveOptionToIni("rules", "growth_mode", growthModeName(getGrowthMode(view)));
            saveOptionToIni("rules", "growth_max_priority", growthMaxPriorityName(getGrowthMaxPriority(view)));
            onChange();
        }
        draw();
    }
    input.setKey(0);
    input.setButton(0);
    restore();
    render.updateScreen(render.surfaces().screen, x, y, width, height);
}

void GuiMenus::menuSettings()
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
            owner.beginAction(ChangeGameSettingAction{GameSetting::ExperienceRate, clampSetting((int)std::lround(view.state.expRate) + delta, 1, 100)});
            saveOptionToIni("system", "EXP_RATE", std::to_string((int)std::lround(view.state.expRate)));
            return true;
        default:
            return false;
        }
    };

    SurfacePtr settingsBackgroundOwner(nullptr, render.surfaceDeleter());
    SDL_Surface* settingsBackground = nullptr;
    if (render.surfaces().screen)
    {
        settingsBackground = SDL_CreateSurface(settingsMenuW + 1, settingsMenuH,
            SDL_GetPixelFormatForMasks(32, rMask, gMask, bMask, aMask));
        settingsBackgroundOwner.reset(settingsBackground);
        if (settingsBackground)
        {
            SDL_Rect src = { settingsMenuX, settingsMenuY, settingsMenuW + 1, settingsMenuH };
            SDL_Rect dst = { 0, 0, settingsMenuW + 1, settingsMenuH };
            render.blit(render.surfaces().screen, &src, settingsBackground, &dst);
        }
    }

    auto restoreSettingsBackground = [&]()
    {
        if (!render.surfaces().screen || !settingsBackground)
        {
            return;
        }
        SDL_Rect src = { 0, 0, settingsMenuW + 1, settingsMenuH };
        SDL_Rect dst = { settingsMenuX, settingsMenuY, settingsMenuW + 1, settingsMenuH };
        render.blit(settingsBackground, &src, render.surfaces().screen, &dst);
    };

    auto showSettingsMenu = [&](int menu)
    {
        restoreSettingsBackground();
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
            formatNumericState((int)std::lround(view.state.expRate)),
            preferences.simple ? "简體" : "繁體",
            preferences.fullscreen ? "打開" : "關閉",
            view.state.semiRealTime ? "打開" : "關閉",
            preferences.touchWalk ? "打開" : "關閉",
            preferences.showBattleHp ? "打開" : "關閉",
            hasConfigurableGrowth(view) ? growthSettingLabel() : view.state.maxAddPro ? "打開" : "關閉",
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

        render.updateScreen(render.surfaces().screen, settingsMenuX, settingsMenuY, settingsMenuW + 1, settingsMenuH);
    };

    int i = 0;
    showSettingsMenu(i);
    while (input.wait())
    {
        bool activate = false;
        input.checkBasicEvent();
        switch (input.event().type)
        {
        case SDL_EVENT_KEY_DOWN:
            if (input.event().key.key == SDLK_DOWN)
            {
                i++;
                if (i > settingsMenuMax)
                {
                    i = 0;
                }
                showSettingsMenu(i);
            }
            if (input.event().key.key == SDLK_UP)
            {
                i--;
                if (i < 0)
                {
                    i = settingsMenuMax;
                }
                showSettingsMenu(i);
            }
            if (input.event().key.key == SDLK_LEFT)
            {
                if (adjustNumericSetting(i, -1))
                {
                    showSettingsMenu(i);
                }
            }
            if (input.event().key.key == SDLK_RIGHT)
            {
                if (adjustNumericSetting(i, 1))
                {
                    showSettingsMenu(i);
                }
                else if (i == 11 && hasConfigurableGrowth(view) && !input.event().key.repeat)
                {
                    activate = true;
                }
            }
            break;
        case SDL_EVENT_KEY_UP:
            if (input.event().key.key == SDLK_ESCAPE)
            {
                i = -1;
            }
            else if (input.event().key.key == SDLK_RETURN || input.event().key.key == SDLK_SPACE)
            {
                activate = true;
            }
            else
            {
                break;
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (input.event().button.button == SDL_BUTTON_RIGHT)
            {
                i = -1;
                break;
            }
            if (input.event().button.button == SDL_BUTTON_LEFT)
            {
                float sx = (float)preferences.resolutionX / render.screenWidth();
                float sy = (float)preferences.resolutionY / render.screenHeight();
                int emx = (int)(input.event().button.x / sx);
                int emy = (int)(input.event().button.y / sy);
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
            float sx = (float)preferences.resolutionX / render.screenWidth();
            float sy = (float)preferences.resolutionY / render.screenHeight();
            int emx = (int)(input.event().motion.x / sx);
            int emy = (int)(input.event().motion.y / sy);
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
            owner.beginAction(ChangeGameSettingAction{GameSetting::ProgressBattle, 1 - view.state.semiRealTime});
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
                menuGrowthSettings(parent, [&]() { showSettingsMenu(i); });
            }
            else
            {
                owner.beginAction(ChangeGameSettingAction{GameSetting::MaximumGrowth, 1 - view.state.maxAddPro});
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
            if (view.state.location == 2)
            {
                render.redraw();
            }
            break;
        case 14:
            preferences.expandGround = 1 - preferences.expandGround;
            saveSystemToggleSettings();
            if (view.state.location == 1)
            {
                render.initialScene();
            }
            else if (view.state.location == 2)
            {
                render.initialBFieldImage();
            }
            render.redraw();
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
        showSettingsMenu(i);

        input.setKey(0);
        input.setButton(0);
    }

    restoreSettingsBackground();
    render.updateScreen(render.surfaces().screen, settingsMenuX, settingsMenuY, settingsMenuW + 1, settingsMenuH);
}

} // namespace kysppc
