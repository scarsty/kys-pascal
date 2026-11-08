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
#ifndef NOMINMAX
#define NOMINMAX
#endif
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
    saveToggleOptionToIni("system", "SEMIREAL", view.state.campaign.semiRealTime);
    saveToggleOptionToIni("system", "TOUCH_WALK", preferences.touchWalk);
    saveToggleOptionToIni("constant", "MAX_ADD_PRO", view.state.campaign.maxAddPro);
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

UiTask<void> GuiMenus::menuGrowthSettings(const SDL_Rect& parent)
{
    const int x = parent.x + parent.w + 7, y = parent.y;
    const int width = std::min(390, render.screenWidth() - x - 10);
    constexpr int rowHeight = 48;
    const int priorityY = 52 + 4 * rowHeight + 8;
    const int height = std::max(parent.h, priorityY + 122);
    const SDL_Rect panel = { x, y, width, height };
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

    };
    auto growthLayer = render.layer(draw);
    auto hit = [&](float px, float py)
    {
        int mx = int(px), my = int(py);
        for (int i = 0; i < 7; ++i)
        {
            const auto& rect = targets[i];
            if (enabled(i) && mx >= rect.x && mx < rect.x + rect.w && my >= rect.y && my < rect.y + rect.h) return i;
        }
        return -1;
    };
    render.requestFrame();
    const UiBindings controls{.leftCancels = true};
    while (auto action = co_await input.nextAction(controls))
    {
        bool activate = false, close = false;
        switch (action->kind)
        {
        case UiActionKind::Navigate:
            if (!action->dy) continue;
            do { selected = (selected + action->dy + 7) % 7; } while (!enabled(selected));
            break;
        case UiActionKind::Cancel: close = true; break;
        case UiActionKind::Confirm:
            if (!action->fromPointer()) { activate = true; break; }
            if (action->x >= parent.x && action->x < parent.x + parent.w && action->y >= parent.y && action->y < parent.y + parent.h)
            {
                // Replay the original pointer event to the parent after closing.
                input.push();
                close = true;
            }
            else
            {
                int index = hit(action->x, action->y);
                if (index < 0) continue;
                selected = index;
                activate = true;
            }
            break;
        case UiActionKind::PointerMove:
        {
            int index = hit(action->x, action->y);
            if (index < 0 || index == selected) continue;
            selected = index;
            break;
        }
        default: continue;
        }
        if (close || (activate && selected == 6)) break;
        if (activate)
        {
            if (selected < 4) owner.beginAction(ChangeGameSettingAction{GameSetting::GrowthMode, selected});
            else owner.beginAction(ChangeGameSettingAction{GameSetting::GrowthPriority, selected - 4});
            saveOptionToIni("rules", "growth_mode", growthModeName(getGrowthMode(view)));
            saveOptionToIni("rules", "growth_max_priority", growthMaxPriorityName(getGrowthMaxPriority(view)));
        }
        render.requestFrame();
    }
    input.setKey(0);
    input.setButton(0);
    growthLayer.hide();
    render.requestFrame();
    co_return;
}

UiTask<void> GuiMenus::menuSettings()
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
            owner.beginAction(ChangeGameSettingAction{GameSetting::ExperienceRate, clampSetting((int)std::lround(view.state.campaign.expRate) + delta, 1, 100)});
            saveOptionToIni("system", "EXP_RATE", std::to_string((int)std::lround(view.state.campaign.expRate)));
            return true;
        default:
            return false;
        }
    };


    auto showSettingsMenu = [&](int menu)
    {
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
            formatNumericState((int)std::lround(view.state.campaign.expRate)),
            preferences.simple ? "简體" : "繁體",
            preferences.fullscreen ? "打開" : "關閉",
            view.state.campaign.semiRealTime ? "打開" : "關閉",
            preferences.touchWalk ? "打開" : "關閉",
            preferences.showBattleHp ? "打開" : "關閉",
            hasConfigurableGrowth(view) ? growthSettingLabel() : view.state.campaign.maxAddPro ? "打開" : "關閉",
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

    };

    int i = 0;
    auto settingsLayer = render.layer([&]
        {
            showSettingsMenu(i);
        });
    render.requestFrame();
    while (auto action = co_await input.nextAction())
    {
        bool activate = false;
        switch (action->kind)
        {
        case UiActionKind::Navigate:
            if (action->dy) i = (i + action->dy + settingsMenuMax + 1) % (settingsMenuMax + 1);
            else if (!adjustNumericSetting(i, action->dx) && action->dx > 0 && i == 11 && hasConfigurableGrowth(view) && !action->repeat)
                activate = true;
            render.requestFrame();
            break;
        case UiActionKind::Cancel: i = -1; break;
        case UiActionKind::Confirm:
            if (!action->fromPointer()) { activate = true; break; }
            if (action->x <= settingsMenuX || action->x >= settingsMenuX + settingsMenuW || action->y <= settingsMenuY || action->y >= settingsMenuY + settingsMenuH) continue;
            i = std::clamp((int(action->y) - settingsMenuY - 2) / 22, 0, settingsMenuMax);
            render.requestFrame();
            if (isNumericSetting(i))
            {
                const int stateX = settingsMenuX + settingsMenuW - 60;
                if (action->x >= stateX && action->x < stateX + 10) adjustNumericSetting(i, -1);
                else if (action->x >= stateX + 40 && action->x < stateX + 50) adjustNumericSetting(i, 1);
            }
            else activate = true;
            break;
        case UiActionKind::PointerMove:
            if (action->x >= settingsMenuX && action->x < settingsMenuX + settingsMenuW && action->y > settingsMenuY && action->y < settingsMenuY + settingsMenuH)
            {
                int next = std::clamp((int(action->y) - settingsMenuY - 2) / 22, 0, settingsMenuMax);
                if (next != i) { i = next; render.requestFrame(); }
            }
            continue;
        default: continue;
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
            owner.beginAction(ChangeGameSettingAction{GameSetting::ProgressBattle, 1 - view.state.campaign.semiRealTime});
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
                co_await menuGrowthSettings(parent);
            }
            else
            {
                owner.beginAction(ChangeGameSettingAction{GameSetting::MaximumGrowth, 1 - view.state.campaign.maxAddPro});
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
            break;
        case 14:
            preferences.expandGround = 1 - preferences.expandGround;
            saveSystemToggleSettings();
            if (view.state.control.location == 1)
            {
                render.initialScene();
            }
            else if (view.state.control.location == 2)
            {
                render.initialBFieldImage();
            }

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
        render.requestFrame();

        input.setKey(0);
        input.setButton(0);
    }

    settingsLayer.hide();
    render.requestFrame();
    co_return;
}

} // namespace kysppc
