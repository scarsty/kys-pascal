#include "kys_queries.h"
#include "kys_runtime.h"
#include "kys_character.h"
#include "kys_script.h"
#include "kys_native_save.h"
#include "kys_content_io.h"
#include "kys_frontend.h"
#include "kys_presenter.h"
// kys_main.cpp - 游戏主流程实现
// 对应 kys_main.pas

#include "INIReader.h"
#include "filefunc.h"
#include "kys_battle.h"
#include "kys_draw.h"
#include "kys_engine.h"
#include "kys_event.h"
#include "kys_main.h"
#include "kys_rules.h"
#include "mods/mod.h"
#include "rules/growth_state.h"
#include "kys_type.h"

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

static int signof(int x)
{
    return (x > 0) ? 1 : (x < 0) ? -1 :
                                   0;
}

static std::string SettingsIniPath(GameRuntime& game)
{
#ifdef __EMSCRIPTEN__
    // INIReader saves by replacing the destination, so write to the IDBFS
    // target rather than replacing the symlink at the packaged game path.
    return "/persist/kysmod.ini";
#else
    return game.content.AppPath + "kysmod.ini";
#endif
}

static void SaveToggleOptionToIni(GameRuntime& game, const char* section, const char* key, int value)
{
    std::string filename = SettingsIniPath(game);
    INIReaderNormal ini;
    if (ini.loadFile(filename) != 0)
    {
        return;
    }
    ini.setKey(section, key, std::to_string(value));
    ini.saveFile(filename);
}

static void SaveOptionToIni(GameRuntime& game, const char* section, const char* key, const std::string& value)
{
    std::string filename = SettingsIniPath(game);
    INIReaderNormal ini;
    if (ini.loadFile(filename) != 0)
    {
        return;
    }
    ini.setKey(section, key, value);
    ini.saveFile(filename);
}

static void SaveSystemToggleSettings(GameRuntime& game)
{
    SaveToggleOptionToIni(game, "system", "SIMPLE", SIMPLE);
    SaveToggleOptionToIni(game, "system", "FULLSCREEN", FULLSCREEN);
    SaveToggleOptionToIni(game, "system", "SEMIREAL", game.state.SEMIREAL);
    SaveToggleOptionToIni(game, "system", "TOUCH_WALK", TouchWalk);
    SaveToggleOptionToIni(game, "constant", "MAX_ADD_PRO", game.content.MAX_ADD_PRO);
    SaveToggleOptionToIni(game, "system", "SHOW_SUBSCENE_NAME", SHOW_SUBSCENE_NAME);
    SaveToggleOptionToIni(game, "system", "SHOW_BATTLE_HP", SHOW_BATTLE_HP);
    SaveToggleOptionToIni(game, "system", "WMP_4_PIC", WMP_4_PIC);
    SaveToggleOptionToIni(game, "system", "EXPAND_GROUND", EXPAND_GROUND);
}

static std::string GrowthSettingLabel(GameRuntime& game)
{
    switch (GetGrowthMode(game))
    {
    case GrowthMode::Original: return "原版";
    case GrowthMode::FixedRandom: return "固定隨機";
    case GrowthMode::Average: return "平均";
    case GrowthMode::Maximum: return GetGrowthMaxPriority(game) == GrowthMaxPriority::Stats ? "最大三維" : "最大內力";
    }
    return "";
}

static void MenuGrowthSettings(GameRuntime& game, const SDL_Rect& parent, const std::function<void()>& onChange)
{
    const int x = parent.x + parent.w + 7, y = parent.y;
    const int width = std::min(390, ScreenWidth() - x - 10);
    constexpr int rowHeight = 48;
    const int priorityY = 52 + 4 * rowHeight + 8;
    const int height = std::max(parent.h, priorityY + 122);
    const SDL_Rect panel = { x, y, width, height };
    std::unique_ptr<SDL_Surface, decltype(&Presentation::destroy)> background(
        SDL_CreateSurface(width, height, SDL_GetPixelFormatForMasks(32, RMask, GMask, BMask, AMask)), Presentation::destroy);
    if (!screen || !background) return;
    SDL_Rect destination = { 0, 0, width, height };
    Presentation::blit(screen, &panel, background.get(), &destination);
    auto restore = [&]()
    {
        SDL_Rect target = panel;
        Presentation::blit(background.get(), nullptr, screen, &target);
    };
    const std::string names[] = { "原版隨機", "固定隨機", "平均成長", "最大成長" };
    const std::string descriptions[] = {
        "連升共用抽籤，可讀檔重抽。",
        "逐級隨機，讀檔不會重抽。",
        "各項取平均，符合條件的能力 +1。",
        "生命與能力最高，三維、內力擇一。"
    };
    const uint32_t disabledColor = SDL_MapSurfaceRGB(screen, 110, 110, 110);
    const uint32_t descriptionColor = SDL_MapSurfaceRGB(screen, 195, 195, 185);
    const uint32_t shadowColor = SDL_MapSurfaceRGB(screen, 0, 0, 0);
    SDL_Rect targets[7];
    for (int i = 0; i < 4; ++i) targets[i] = { x + 8, y + 52 + i * rowHeight, width - 16, rowHeight - 2 };
    targets[4] = { x + 8, y + priorityY + 24, width - 16, 28 };
    targets[5] = { x + 8, y + priorityY + 56, width - 16, 28 };
    targets[6] = { x + 8, y + height - 31, 88, 25 };
    int selected = static_cast<int>(GetGrowthMode(game));
    auto enabled = [&](int index)
    {
        return index < 4 || index == 6 || GetGrowthMode(game) == GrowthMode::Maximum;
    };
    auto draw = [&]()
    {
        restore();
        DrawRectangle(game, screen, x, y, width - 1, height - 1, 0, ColColor(game, 0xFF), 75);
        DrawShadowText(game, "升級成長", x + 12, y + 4, ColColor(game, 0x64), ColColor(game, 0x66));
        DrawShadowText(game, "戰鬥隨機不變", x + 12, y + 27, descriptionColor, shadowColor);
        for (int i = 0; i < 7; ++i)
        {
            const auto& rect = targets[i];
            bool active = i < 4 ? i == static_cast<int>(GetGrowthMode(game)) :
                i < 6 ? i - 4 == static_cast<int>(GetGrowthMaxPriority(game)) : false;
            uint32_t frame = !enabled(i) ? disabledColor : ColColor(game, i == selected ? 0x64 : 0x07);
            if (i == selected || i >= 4)
                DrawRectangle(game, screen, rect.x, rect.y, rect.w - 1, rect.h - 1, 0, frame, 55);
            uint32_t text = !enabled(i) ? disabledColor : ColColor(game, active || i == selected ? 0x64 : 0x05);
            if (i < 4)
            {
                DrawShadowText(game, active ? "[x]" : "[ ]", rect.x + 4, rect.y, text, ColColor(game, 0x07));
                DrawShadowText(game, names[i], rect.x + 42, rect.y, text, ColColor(game, 0x07));
                if (active) DrawShadowText(game, "使用中", rect.x + rect.w - 64, rect.y, text, ColColor(game, 0x07));
                DrawShadowText(game, descriptions[i], rect.x + 4, rect.y + 21, descriptionColor, shadowColor);
            }
            else if (i < 6)
            {
                DrawShadowText(game, active ? "[x]" : "[ ]", rect.x + 4, rect.y + 3, text, shadowColor);
                DrawShadowText(game, i == 4 ? "三維高、內力低" : "內力高、三維低", rect.x + 42, rect.y + 3, text, shadowColor);
            }
            else DrawShadowText(game, "< 返回", rect.x + 8, rect.y + 2, text, ColColor(game, 0x07));
        }
        DrawShadowText(game, "最大檔取捨", x + 12, y + priorityY, ColColor(game, 0x05), ColColor(game, 0x07));
        DrawShadowText(game, "僅最大檔生效", x + width - 132, y + priorityY, descriptionColor, shadowColor);
        DrawShadowText(game, "選擇即保存", x + width - 112, y + height - 29, descriptionColor, shadowColor);
        UpdateScreen(game, screen, x, y, width, height);
    };
    auto hit = [&](float px, float py)
    {
        int mx = int(px * ScreenWidth() / RESOLUTIONX), my = int(py * ScreenHeight() / RESOLUTIONY);
        for (int i = 0; i < 7; ++i)
        {
            const auto& rect = targets[i];
            if (enabled(i) && mx >= rect.x && mx < rect.x + rect.w && my >= rect.y && my < rect.y + rect.h) return i;
        }
        return -1;
    };
    draw();
    while (SDL_WaitEvent(&event))
    {
        CheckBasicEvent(game);
        bool activate = false, close = false;
        switch (event.type)
        {
        case SDL_EVENT_KEY_DOWN:
            if (event.key.key == SDLK_UP || event.key.key == SDLK_DOWN)
            {
                int step = event.key.key == SDLK_UP ? -1 : 1;
                do { selected = (selected + step + 7) % 7; } while (!enabled(selected));
            }
            else continue;
            break;
        case SDL_EVENT_KEY_UP:
            close = event.key.key == SDLK_ESCAPE || event.key.key == SDLK_LEFT;
            activate = event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE;
            if (!close && !activate) continue;
            break;
        case SDL_EVENT_MOUSE_MOTION:
        {
            int index = hit(event.motion.x, event.motion.y);
            if (index < 0 || index == selected) continue;
            selected = index;
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_UP:
            close = event.button.button == SDL_BUTTON_RIGHT;
            if (event.button.button == SDL_BUTTON_LEFT)
            {
                const int mx = int(event.button.x * ScreenWidth() / RESOLUTIONX);
                const int my = int(event.button.y * ScreenHeight() / RESOLUTIONY);
                if (mx >= parent.x && mx < parent.x + parent.w && my >= parent.y && my < parent.y + parent.h)
                {
                    // Let the settings menu handle the same click after closing its child.
                    SDL_PushEvent(&event);
                    close = true;
                    break;
                }
                int index = hit(event.button.x, event.button.y);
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
            if (selected < 4) SetGrowthMode(game, static_cast<GrowthMode>(selected));
            else SetGrowthMaxPriority(game, static_cast<GrowthMaxPriority>(selected - 4));
            SaveOptionToIni(game, "rules", "growth_mode", GrowthModeName(GetGrowthMode(game)));
            SaveOptionToIni(game, "rules", "growth_max_priority", GrowthMaxPriorityName(GetGrowthMaxPriority(game)));
            onChange();
        }
        draw();
    }
    event.key.key = 0;
    event.button.button = 0;
    restore();
    UpdateScreen(game, screen, x, y, width, height);
}

static void MenuSettings(GameRuntime& game)
{
    constexpr int settingsMenuX = 133;
    constexpr int settingsMenuY = 30;
    constexpr int settingsMenuW = 260;
    constexpr int settingsMenuMax = 16;
    constexpr int settingsMenuH = settingsMenuMax * 22 + 29;

    auto ClampSetting = [](int value, int minValue, int maxValue)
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

    auto SaveIntegerSetting = [&](const char* section, const char* key, int value)
    {
        SaveOptionToIni(game, section, key, std::to_string(value));
    };

    auto IsNumericSetting = [](int menu)
    {
        return menu >= 0 && menu <= 5;
    };

    auto FormatNumericState = [](int value)
    {
        return std::format("<{:3}>", value);
    };

    auto AdjustNumericSetting = [&](int menu, int delta)
    {
        switch (menu)
        {
        case 0:
            WALK_SPEED = ClampSetting(WALK_SPEED + delta, 0, 100);
            SaveIntegerSetting("system", "WALK_SPEED", WALK_SPEED);
            return true;
        case 1:
            WALK_SPEED2 = ClampSetting(WALK_SPEED2 + delta, 0, 100);
            SaveIntegerSetting("system", "WALK_SPEED2", WALK_SPEED2);
            return true;
        case 2:
            BATTLE_SPEED = ClampSetting(BATTLE_SPEED + delta, 0, 100);
            SaveIntegerSetting("system", "BATTLE_SPEED", BATTLE_SPEED);
            return true;
        case 3:
            VOLUME = ClampSetting(VOLUME + delta, 0, 100);
            SaveIntegerSetting("music", "VOLUME", VOLUME);
            ApplyAudioVolume(game);
            return true;
        case 4:
            VOLUMEWAV = ClampSetting(VOLUMEWAV + delta, 0, 100);
            SaveIntegerSetting("music", "VOLUMEWAV", VOLUMEWAV);
            ApplyAudioVolume(game);
            return true;
        case 5:
            game.state.EXP_RATE = ClampSetting((int)std::lround(game.state.EXP_RATE) + delta, 1, 100);
            SaveOptionToIni(game, "system", "EXP_RATE", std::to_string((int)std::lround(game.state.EXP_RATE)));
            return true;
        default:
            return false;
        }
    };

    SDL_Surface* settingsBackground = nullptr;
    if (screen)
    {
        settingsBackground = SDL_CreateSurface(settingsMenuW + 1, settingsMenuH,
            SDL_GetPixelFormatForMasks(32, RMask, GMask, BMask, AMask));
        if (settingsBackground)
        {
            SDL_Rect src = { settingsMenuX, settingsMenuY, settingsMenuW + 1, settingsMenuH };
            SDL_Rect dst = { 0, 0, settingsMenuW + 1, settingsMenuH };
            Presentation::blit(screen, &src, settingsBackground, &dst);
        }
    }

    auto RestoreSettingsBackground = [&]()
    {
        if (!screen || !settingsBackground)
        {
            return;
        }
        SDL_Rect src = { 0, 0, settingsMenuW + 1, settingsMenuH };
        SDL_Rect dst = { settingsMenuX, settingsMenuY, settingsMenuW + 1, settingsMenuH };
        Presentation::blit(settingsBackground, &src, screen, &dst);
    };

    auto ShowSettingsMenu = [&](int menu)
    {
        RestoreSettingsBackground();
        DrawRectangle(game, screen, settingsMenuX, settingsMenuY, settingsMenuW, settingsMenuMax * 22 + 28, 0, ColColor(game, 0xFF), 50);

        const std::string labels[17] = {
            "地圖延時", "場景延時", "戰鬥延時", "音樂音量", "音效音量", "經驗倍率",
            "簡繁體", "全屏", "半即時", "觸摸行走", "戰鬥顯示血條", HasConfigurableGrowth(game) ? "升級成長" : "升級屬性固定", "顯示場景名", "WMP四向圖", "擴展地面", "畫面風格", "返回"
        };
        const std::string states[16] = {
            FormatNumericState(WALK_SPEED),
            FormatNumericState(WALK_SPEED2),
            FormatNumericState(BATTLE_SPEED),
            FormatNumericState(VOLUME),
            FormatNumericState(VOLUMEWAV),
            FormatNumericState((int)std::lround(game.state.EXP_RATE)),
            SIMPLE ? "简體" : "繁體",
            FULLSCREEN ? "打開" : "關閉",
            game.state.SEMIREAL ? "打開" : "關閉",
            TouchWalk ? "打開" : "關閉",
            SHOW_BATTLE_HP ? "打開" : "關閉",
            HasConfigurableGrowth(game) ? GrowthSettingLabel(game) : game.content.MAX_ADD_PRO ? "打開" : "關閉",
            SHOW_SUBSCENE_NAME ? "打開" : "關閉",
            WMP_4_PIC ? "打開" : "關閉",
            EXPAND_GROUND ? "打開" : "關閉",
            SMOOTH == 0 ? "銳利" : "平滑"
        };
        const int stateRight = settingsMenuX + settingsMenuW - 10;

        for (int row = 0; row <= settingsMenuMax; row++)
        {
            uint32_t col1 = (row == menu) ? ColColor(game, 0x64) : ColColor(game, 0x05);
            uint32_t col2 = (row == menu) ? ColColor(game, 0x66) : ColColor(game, 0x07);
            int y = settingsMenuY + 2 + 22 * row;
            DrawShadowText(game, labels[row], settingsMenuX + 3, y, col1, col2);
            if (row < settingsMenuMax)
            {
                const bool submenu = row == 11 && HasConfigurableGrowth(game);
                int stateX = stateRight - DrawLength(states[row]) * 10 - (submenu ? 16 : 0);
                DrawShadowText(game, states[row], stateX, y, col1, col2);
                if (submenu) DrawShadowText(game, ">", stateRight - 10, y, col1, col2);
            }
        }

        UpdateScreen(game, screen, settingsMenuX, settingsMenuY, settingsMenuW + 1, settingsMenuH);
    };

    int i = 0;
    ShowSettingsMenu(i);
    while (SDL_WaitEvent(&event))
    {
        bool activate = false;
        CheckBasicEvent(game);
        switch (event.type)
        {
        case SDL_EVENT_KEY_DOWN:
            if (event.key.key == SDLK_DOWN)
            {
                i++;
                if (i > settingsMenuMax)
                {
                    i = 0;
                }
                ShowSettingsMenu(i);
            }
            if (event.key.key == SDLK_UP)
            {
                i--;
                if (i < 0)
                {
                    i = settingsMenuMax;
                }
                ShowSettingsMenu(i);
            }
            if (event.key.key == SDLK_LEFT)
            {
                if (AdjustNumericSetting(i, -1))
                {
                    ShowSettingsMenu(i);
                }
            }
            if (event.key.key == SDLK_RIGHT)
            {
                if (AdjustNumericSetting(i, 1))
                {
                    ShowSettingsMenu(i);
                }
                else if (i == 11 && HasConfigurableGrowth(game) && !event.key.repeat)
                {
                    activate = true;
                }
            }
            break;
        case SDL_EVENT_KEY_UP:
            if (event.key.key == SDLK_ESCAPE)
            {
                i = -1;
            }
            else if (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)
            {
                activate = true;
            }
            else
            {
                break;
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event.button.button == SDL_BUTTON_RIGHT)
            {
                i = -1;
                break;
            }
            if (event.button.button == SDL_BUTTON_LEFT)
            {
                float sx = (float)RESOLUTIONX / ScreenWidth();
                float sy = (float)RESOLUTIONY / ScreenHeight();
                int emx = (int)(event.button.x / sx);
                int emy = (int)(event.button.y / sy);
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
                    ShowSettingsMenu(i);
                    if (IsNumericSetting(i))
                    {
                        int numericTextLength = 5;
                        int stateX = settingsMenuX + settingsMenuW - 10 - numericTextLength * 10;
                        if (emx >= stateX && emx < stateX + 10)
                        {
                            AdjustNumericSetting(i, -1);
                            ShowSettingsMenu(i);
                            continue;
                        }
                        int rightBracketX = stateX + (numericTextLength - 1) * 10;
                        if (emx >= rightBracketX && emx < rightBracketX + 10)
                        {
                            AdjustNumericSetting(i, 1);
                            ShowSettingsMenu(i);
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
            float sx = (float)RESOLUTIONX / ScreenWidth();
            float sy = (float)RESOLUTIONY / ScreenHeight();
            int emx = (int)(event.motion.x / sx);
            int emy = (int)(event.motion.y / sy);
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
                    ShowSettingsMenu(i);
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
            event.key.key = 0;
            event.button.button = 0;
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
            SIMPLE = 1 - SIMPLE;
            SaveSystemToggleSettings(game);
            break;
        case 7:
            SwitchFullscreen(game);
            SaveSystemToggleSettings(game);
            break;
        case 8:
            game.state.SEMIREAL = 1 - game.state.SEMIREAL;
            SaveSystemToggleSettings(game);
            break;
        case 9:
            TouchWalk = 1 - TouchWalk;
            SaveSystemToggleSettings(game);
            break;
        case 10:
            SHOW_BATTLE_HP = 1 - SHOW_BATTLE_HP;
            SaveSystemToggleSettings(game);
            break;
        case 11:
            if (HasConfigurableGrowth(game))
            {
                const SDL_Rect parent = { settingsMenuX, settingsMenuY, settingsMenuW, settingsMenuH };
                MenuGrowthSettings(game, parent, [&]() { ShowSettingsMenu(i); });
            }
            else
            {
                game.content.MAX_ADD_PRO = 1 - game.content.MAX_ADD_PRO;
                SaveSystemToggleSettings(game);
            }
            break;
        case 12:
            SHOW_SUBSCENE_NAME = 1 - SHOW_SUBSCENE_NAME;
            SaveSystemToggleSettings(game);
            break;
        case 13:
            WMP_4_PIC = 1 - WMP_4_PIC;
            SaveSystemToggleSettings(game);
            if (game.state.Where == 2)
            {
                Redraw(game);
            }
            break;
        case 14:
            EXPAND_GROUND = 1 - EXPAND_GROUND;
            SaveSystemToggleSettings(game);
            if (game.state.Where == 1)
            {
                InitialScene(game);
            }
            else if (game.state.Where == 2)
            {
                InitialBFieldImage(game);
            }
            Redraw(game);
            break;
        case 15:
            SMOOTH = SMOOTH == 0 ? 2 : 0;
            SaveIntegerSetting("system", "SMOOTH", SMOOTH);
            ApplyRenderScale();
            break;
        case 16:
            i = -1;
            break;
        }

        if (i < 0)
        {
            break;
        }
        ShowSettingsMenu(i);

        event.key.key = 0;
        event.button.button = 0;
    }

    RestoreSettingsBackground();
    if (settingsBackground)
    {
        Presentation::destroy(settingsBackground);
    }
    UpdateScreen(game, screen, settingsMenuX, settingsMenuY, settingsMenuW + 1, settingsMenuH);
}

// ---- 实现 ----

void Run()
{
    Game ownedGame;
    auto& game = GameAccess::runtime(ownedGame);
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    game.content.AppPath = "";
#elif defined(__ANDROID__)
    game.content.AppPath = "/sdcard/kys-pascal/";
    if (!filefunc::fileExist(game.content.AppPath + "kysmod.ini") && !filefunc::fileExist(game.content.AppPath + "games.ini"))
    {
        const char* extPath = SDL_GetAndroidExternalStoragePath();
        if (extPath && extPath[0] != '\0')
        {
            game.content.AppPath = std::string(extPath) + "/";
        }
    }
    game.content.AppPathCommon = game.content.AppPath;
    SDL_Log("[kys] AppPath=%s", game.content.AppPath.c_str());
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    CellPhone = 1;
#else
    game.content.AppPath = "";
#endif

    //CellPhone = 1;    //仅调试使用

    if (filefunc::fileExist(game.content.AppPath + "games.ini"))
    {
        INIReaderNormal ini;
        ini.loadFile(game.content.AppPath + "games.ini");
        int current = ini.getInt("games", "current", 0);
        std::string str = ini.getString("games", std::to_string(current), "yuan:kys-pascal");
        current = str.find("kys");
        str = str.substr(current, 20);
        game.content.AppPath = game.content.AppPath + str + '/';
    }

    game.content.AppPathCommon = game.content.AppPath + "../kys-pascal/";

    SDL_Log("[kys] New AppPath=%s", game.content.AppPath.c_str());

    ReadFiles(game);
    SetMODVersion(game);

    // 初始化 TTF
    TTF_Init();
#ifndef __EMSCRIPTEN__
    InitialFonts(game);
#endif

    MIX_Init();

    // 初始化视频
    SeedGameRandom(game, static_cast<uint32_t>(time(nullptr)));
    srand((unsigned)time(nullptr));
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        SDL_Quit();
        return;
    }

    uint32_t screenFlag = SDL_WINDOW_RESIZABLE;
#ifdef __EMSCRIPTEN__
    screenFlag |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
#endif
    window = SDL_CreateWindow(TitleString.c_str(), RESOLUTIONX, RESOLUTIONY, screenFlag);
    if (CellPhone == 1)
    {
        SDL_SetWindowFullscreen(window, true);
        FULLSCREEN = 1;
    }
    else if (FULLSCREEN != 0)
    {
        SDL_SetWindowFullscreen(window, true);
        FULLSCREEN = 1;
    }
    SDL_GetWindowSize(window, &RESOLUTIONX, &RESOLUTIONY);
    kyslog(std::format("Window size: {}x{}", RESOLUTIONX, RESOLUTIONY).c_str());

    const char* render_str = "direct3d";
#ifdef _WIN32
    if (RENDERER == 1)
    {
        render_str = "opengl";
    }
    if (RENDERER == 2)
    {
        render_str = "software";
    }
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "direct3d,direct3d12,direct3d11,opengl,software");
#elif defined(__EMSCRIPTEN__)
    render_str = "opengles2";
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2,software");
#else
    render_str = "opengles2";
    if (RENDERER == 1)
    {
        render_str = "opengl";
    }
    if (RENDERER == 2)
    {
        render_str = "software";
    }
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2,opengl,software");
#endif
    render = SDL_CreateRenderer(window, render_str);
    screen = SDL_CreateSurface(CENTER_X * 2, CENTER_Y * 2,
        SDL_GetPixelFormatForMasks(32, RMask, GMask, BMask, AMask));
    screenTex = SDL_CreateTexture(render, SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING, CENTER_X * 2, CENTER_Y * 2);
    ApplyRenderScale();
    freshscreen = SDL_CreateSurface(CENTER_X * 2, CENTER_Y * 2,
        SDL_GetPixelFormatForMasks(32, RMask, GMask, BMask, AMask));

    ImageWidth = (36 * 32 + CENTER_X) * 2;
    ImageHeight = (18 * 32 + CENTER_Y) * 2;

    ImgScene = SDL_CreateSurface(ImageWidth, ImageHeight,
        SDL_GetPixelFormatForMasks(32, RMask, GMask, BMask, AMask));
    ImgSceneBack = SDL_CreateSurface(ImageWidth, ImageHeight,
        SDL_GetPixelFormatForMasks(32, RMask, GMask, BMask, AMask));
    ImgBField = SDL_CreateSurface(ImageWidth, ImageHeight,
        SDL_GetPixelFormatForMasks(32, RMask, GMask, BMask, AMask));
    ImgBBuild = SDL_CreateSurface(ImageWidth, ImageHeight,
        SDL_GetPixelFormatForMasks(32, RMask, GMask, BMask, AMask));

    BlockImg.resize(ImageWidth * ImageHeight, 0);
    BlockImg2.resize(ImageWidth * ImageHeight, 0);

    InitialMusic(game);

    SDL_AddEventWatch((SDL_EventFilter)EventFilter, &game);
    mutex = SDL_CreateMutex();
#ifndef __EMSCRIPTEN__
    SDL_AddTimer(200, UpdateSceneAmi, &game);
#endif

    Start(game);
    Quit();
}

void Quit()
{
    for (auto& p : fonts)
    {
        Presentation::destroy(p.second);
    }
    fonts.clear();
    FreeAllSurface();
    if (ChineseFont)
    {
        TTF_CloseFont(ChineseFont);
    }
    if (EnglishFont)
    {
        TTF_CloseFont(EnglishFont);
    }
    TTF_Quit();
    if (mutex)
    {
        SDL_DestroyMutex(mutex);
    }
    SDL_Quit();
    MIX_Quit();
    exit(0);
}

void SetMODVersion(GameRuntime& game)
{
    Music.resize(200, nullptr);
    ESound.resize(300, nullptr);
    ASound.resize(200, nullptr);
    StartMusic = 16;
    TitleString = "All Heros in Kam Yung's Stories - Replicated Edition";
    OpenPicPosition = { -1, -1 };
    TitlePosition.x = CENTER_X - 320 + 275;
    TitlePosition.y = CENTER_Y - 220 + 125;

    mods::Active(game).applyPresentationDefaults(game);
}

void ReadFiles(GameRuntime& game)
{
    ReadGameplayContent(game);
    INIReaderNormal ini;
    ini.loadFile(game.content.AppPath + "kysmod.ini");
    BATTLE_SPEED = ini.getInt("system", "BATTLE_SPEED", 10);
    WALK_SPEED = ini.getInt("system", "WALK_SPEED", 10);
    WALK_SPEED2 = ini.getInt("system", "WALK_SPEED2", WALK_SPEED);
    SMOOTH = ini.getInt("system", "SMOOTH", 1);
    SIMPLE = ini.getInt("system", "SIMPLE", 1);
    VOLUME = ini.getInt("music", "VOLUME", 30);
    VOLUMEWAV = ini.getInt("music", "VOLUMEWAV", 30);
    SOUND3D = ini.getInt("music", "SOUND3D", 1);
    MMAPAMI = ini.getInt("system", "MMAPAMI", 1);
    SHOW_SUBSCENE_NAME = ini.getInt("system", "SHOW_SUBSCENE_NAME", 0);
    SHOW_BATTLE_HP = ini.getInt("system", "SHOW_BATTLE_HP", 1);
    FULLSCREEN = ini.getInt("system", "FULLSCREEN", 0);
    CHINESE_FONT_SIZE = ini.getInt("system", "CHINESE_FONT_SIZE", 20);
    ENGLISH_FONT_SIZE = ini.getInt("system", "ENGLISH_FONT_SIZE", 19);
    NIGHT_EFFECT = ini.getInt("system", "NIGHT_EFFECT", 0);
    EXPAND_GROUND = ini.getInt("system", "EXPAND_GROUND", 0);
    WMP_4_PIC = ini.getInt("system", "WMP_4_PIC", 0);
    TouchWalk = ini.getInt("system", "TOUCH_WALK", 1);
    RENDERER = ini.getInt("system", "RENDERER", 0);

    if (CellPhone != 0)
    {
        ShowVirtualKey = ini.getInt("system", "VirtualKey", 1);
        VirtualCrossX = ini.getInt("system", "VirtualCrossX", 100);
        VirtualCrossY = ini.getInt("system", "VirtualCrossY", 250);
        int w = CENTER_X * 2, h = CENTER_Y * 2;
        VirtualAX = ini.getInt("system", "VirtualAX", w - 200);
        VirtualAY = ini.getInt("system", "VirtualAY", h - 100);
        VirtualBX = ini.getInt("system", "VirtualBX", w - 100);
        VirtualBY = ini.getInt("system", "VirtualBY", h - 200);

        VirtualKeyU = SDL_LoadSurface(checkFileName(game, "resource/u.png").c_str());
        VirtualKeyD = SDL_LoadSurface(checkFileName(game, "resource/d.png").c_str());
        VirtualKeyL = SDL_LoadSurface(checkFileName(game, "resource/l.png").c_str());
        VirtualKeyR = SDL_LoadSurface(checkFileName(game, "resource/r.png").c_str());
        VirtualKeyA = SDL_LoadSurface(checkFileName(game, "resource/a.png").c_str());
        VirtualKeyB = SDL_LoadSurface(checkFileName(game, "resource/b.png").c_str());
    }
    else
    {
        ShowVirtualKey = 0;
        TouchWalk = 1;
    }

    ReadFileToBuffer((char*)ACol, game.content.AppPath + "resource/mmap.col", 768, 0);
    memcpy(ACol1, ACol, 768);
    memcpy(ACol2, ACol, 768);

    HeadSurface.resize(999, nullptr);
    ItemSurface.resize(999, nullptr);

    ReadTiles(game);
}

// ---- 游戏开始画面 ----

void Start(GameRuntime& game)
{
    PlayMP3(game, StartMusic, -1);
    game.state.Where = 3;
    Redraw(game);
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());

    BeginTime = VisualRandom() % 1440;
    NowTime = BeginTime;
    for (int i = 0; i < 480; i++)
    {
        for (int j = 0; j < 480; j++)
        {
            game.content.Entrance[i][j] = -1;
        }
    }

    game.state.MainMapStep = 0;
    FULLSCREEN = 0;
    for (int i = 0; i < CLOUD_AMOUNT; i++)
    {
        CloudCreate(i);
    }

    int x = TitlePosition.x, y = TitlePosition.y;
    int menu = 0;
    Redraw(game);
    DrawTitlePic(game, 0, x, y);
    DrawTitlePic(game, menu + 1, x, y + menu * 20);
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());

#ifdef __EMSCRIPTEN__
    EM_ASM({ Module.gameReady($0, $1); }, ScreenWidth(), ScreenHeight());
#endif
    bool selected = false;
    while (SDL_WaitEvent(&event))
    {
        CheckBasicEvent(game);
        switch (event.type)
        {
        case SDL_EVENT_KEY_UP:
            if (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)
            {
                selected = true;
            }
            if (event.key.key == SDLK_UP)
            {
                menu--;
                if (menu < 0)
                {
                    menu = 2;
                }
                Redraw(game);
                DrawTitlePic(game, 0, x, y);
                DrawTitlePic(game, menu + 1, x, y + menu * 20);
                UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            }
            if (event.key.key == SDLK_DOWN)
            {
                menu++;
                if (menu > 2)
                {
                    menu = 0;
                }
                Redraw(game);
                DrawTitlePic(game, 0, x, y);
                DrawTitlePic(game, menu + 1, x, y + menu * 20);
                UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event.button.button == SDL_BUTTON_LEFT)
            {
                int mx = (int)(event.button.x / ((float)RESOLUTIONX / ScreenWidth()));
                int my = (int)(event.button.y / ((float)RESOLUTIONY / ScreenHeight()));
                if (mx > x && mx < x + 80 && my > y && my < y + 60)
                {
                    selected = true;
                    menu = (my - y) / 20;
                }
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
        {
            int mx = (int)(event.motion.x / ((float)RESOLUTIONX / ScreenWidth()));
            int my = (int)(event.motion.y / ((float)RESOLUTIONY / ScreenHeight()));
            if (mx > x && mx < x + 80 && my > y && my < y + 60)
            {
                int menup = menu;
                menu = (my - y) / 20;
                if (menu != menup)
                {
                    Redraw(game);
                    DrawTitlePic(game, 0, x, y);
                    DrawTitlePic(game, menu + 1, x, y + menu * 20);
                    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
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
                if (MenuLoadAtBeginning(game) >= 0)
                {
                    game.state.CurEvent = -1;
                    if (game.state.Where == 1)
                    {
                        BeginScene(game);
                        WalkInScene(game);
                    }
                    Walk(game);
                }
                break;
            case 0:    // 新游戏
                if (StartNewGame(game))
                {
                    if (game.state.Where == 1) WalkInScene(game);
                    Walk(game);
                }
                break;
            }
            Redraw(game);
            DrawTitlePic(game, 0, x, y);
            DrawTitlePic(game, menu + 1, x, y + menu * 20);
            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            selected = false;
        }
    }
}

// Show explicit actions so both keyboard and touch users can finish character creation.
static bool AcceptStartingStats(GameRuntime& game, bool fixed)
{
    if (game.frontend)
        return game.frontend->choose("Accept starting stats", fixed ? std::vector<std::string>{ "Accept" } : std::vector<std::string>{ "Reroll", "Accept" }, false) == (fixed ? 0 : 1);
    const int width = 170, height = 30, gap = 16;
    const int y = ScreenHeight() - height - 10;
    const int left = (ScreenWidth() - (fixed ? width : 2 * width + gap)) / 2;
    auto button = [&](int x, const std::string& label)
    {
        DrawRectangle(game, screen, x, y, width, height, 0, ColColor(game, 0xFF), 50);
        DrawShadowText(game, label, x + 10, y + 5, ColColor(game, 0x64), ColColor(game, 0x66));
    };
    if (!fixed)
        button(left, "重抽（空格）");
    button(fixed ? left : left + width + gap, "確定（回車）");
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    while (SDL_WaitEvent(&event))
    {
        CheckBasicEvent(game);
        if (event.type == SDL_EVENT_KEY_UP)
        {
            if (event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER || event.key.key == SDLK_ESCAPE)
                return true;
            if (!fixed && event.key.key == SDLK_SPACE)
                return false;
        }
        else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT)
        {
            int x = static_cast<int>(event.button.x * ScreenWidth() / RESOLUTIONX);
            int mouseY = static_cast<int>(event.button.y * ScreenHeight() / RESOLUTIONY);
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

// Local input and playback driver during the remaining frontend cutover.
// Character generation and scene entry progress only through owned stages.
static void DriveGuiGameOperation(GameRuntime& game)
{
    while (HasAutomaticWork(game.state) || NeedsGameInput(game.state))
    {
        if (auto& creation = game.state.characterCreation;
            creation && creation->stage == CharacterCreationStage::Name)
        {
            Redraw(game);
            DrawTextWithRect(game, "請輸入主角之姓名", CENTER_X - 83, CENTER_Y - 30, 166, ColColor(game, 0x21), ColColor(game, 0x23));
            std::string name = creation->name;
            bool named = EnterString(game, name, CENTER_X - 43, CENTER_Y + 10, 86, 100);
            SubmitCharacterName(game, {creation->decision, name, !named});
        }
        else if (creation && creation->stage == CharacterCreationStage::Stats)
        {
            Redraw(game); ShowStatus(game, 0);
            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            bool accept = AcceptStartingStats(game, creation->fixedStats);
            SubmitStartingStats(game, {creation->decision, accept});
        }
        else if (!AnswerLegacyScriptInput(game)) AdvanceGameOperation(game);
        PlayLegacyGameEvents(game);
    }
}

// ---- 存读档 ----
// 严格按照Pascal版: 使用save/ranger.idx获取偏移, save/r<num>.grp单文件格式

// ---- 等待按键 ----

int WaitAnyKey(GameRuntime& game)
{
    if (HasLegacyFrontend(game))
    {
        return SDLK_RETURN;
    }
    event.key.key = 0;
    event.button.button = 0;
    while (SDL_PollEvent(&event) || true)
    {
        CheckBasicEvent(game);
        if (event.type == SDL_EVENT_KEY_UP || event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            if (event.key.key != 0 || event.button.button != 0)
            {
                break;
            }
        }
        SDL_Delay(20);
    }
    int result = event.key.key;
    if (event.type == SDL_EVENT_MOUSE_BUTTON_UP)
    {
        if (event.button.button == SDL_BUTTON_LEFT)
        {
            result = SDLK_SPACE;
            if (CellPhone == 1)
            {
                int x, y;
                SDL_GetMouseState2(x, y);
                if (x > CENTER_X * 2 - 100 && y < 100)
                {
                    result = SDLK_Y;    // 右上角触摸 -> Y键（用于脚本36号事件确认）
                }
            }
        }
        if (event.button.button == SDL_BUTTON_RIGHT)
        {
            result = SDLK_ESCAPE;
        }
    }
    event.key.key = 0;
    event.button.button = 0;
    return result;
}

// ---- 行走（严格按Pascal版: 连续按键+速度加速+动画+鼠标寻路） ----

void Walk(GameRuntime& game)
{
    if (game.state.Where >= 3)
    {
        return;
    }

    uint32_t next_time = SDL_GetTicks();
    uint32_t next_time2 = SDL_GetTicks();
    uint32_t next_time3 = SDL_GetTicks();

    game.state.Where = 0;
    int walking = 0;
    int Speed = 0;
    int gotoEntrance = -1;
    DrawMMap(game);
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    game.state.MainMapStill = 0;
    game.state.MainMapStillcount = 0;

    while (true)
    {
        if (game.state.Where >= 3)
        {
            break;
        }

        uint32_t now = SDL_GetTicks();

        // 每200ms换色
        if ((int)(now - next_time2) > 0)
        {
            ChangeCol(game);
            next_time2 = now + 200;
        }
        // 每40ms云动画
        if ((int)(now - next_time3) > 0 && MMAPAMI > 0)
        {
            for (int i = 0; i < CLOUD_AMOUNT && i < (int)Cloud.size(); i++)
            {
                Cloud[i].Positionx += Cloud[i].Speedx;
                Cloud[i].Positiony += Cloud[i].Speedy;
                if (Cloud[i].Positionx > 17279 || Cloud[i].Positionx < 0 || Cloud[i].Positiony > 8639 || Cloud[i].Positiony < 0)
                {
                    CloudCreateOnSide(i);
                }
            }
            next_time3 = now + 40;
        }
        // 每320ms步伐动画
        if ((int)(now - next_time) > 0 && game.state.Where == 0)
        {
            if (walking == 0)
            {
                game.state.MainMapStillcount++;
            }
            else
            {
                game.state.MainMapStillcount = 0;
            }
            if (game.state.MainMapStillcount >= 10)
            {
                game.state.MainMapStill = 1;
                game.state.MainMapStep++;
                if (game.state.MainMapStep > 6)
                {
                    game.state.MainMapStep = 1;
                }
            }
            next_time = now + 320;
        }

        // Drain input before rendering; a quick press/release still takes one step.
        bool releaseAfterStep = false;
        while (SDL_PollEvent(&event))
        {
            CheckBasicEvent(game);
            switch (event.type)
            {
            case SDL_EVENT_KEY_DOWN:
                if (event.key.key == SDLK_LEFT)
                {
                    game.state.MFace = 2;
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (event.key.key == SDLK_RIGHT)
                {
                    game.state.MFace = 1;
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (event.key.key == SDLK_UP)
                {
                    game.state.MFace = 0;
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (event.key.key == SDLK_DOWN)
                {
                    game.state.MFace = 3;
                    walking = 1;
                    releaseAfterStep = false;
                }
                break;
            case SDL_EVENT_KEY_UP:
            {
                const bool* ks = SDL_GetKeyboardState(nullptr);
                if (walking == 1 && !ks[SDL_SCANCODE_LEFT] && !ks[SDL_SCANCODE_RIGHT] && !ks[SDL_SCANCODE_UP] && !ks[SDL_SCANCODE_DOWN])
                {
                    if (Speed == 0)
                    {
                        releaseAfterStep = true;
                    }
                    else
                    {
                        walking = 0;
                        Speed = 0;
                    }
                }
                if (event.key.key == SDLK_ESCAPE)
                {
                    MenuEsc(game);
                    game.nowstep = -1;
                    walking = 0;
                    Speed = 0;
                }
                break;
            }
            case SDL_EVENT_MOUSE_MOTION:
                if (ShowVirtualKey == 0)
                {
                    int mx2, my2;
                    SDL_GetMouseState2(mx2, my2);
                    if (mx2 < CENTER_X && my2 < CENTER_Y)
                    {
                        game.state.MFace = 2;
                    }
                    if (mx2 > CENTER_X && my2 < CENTER_Y)
                    {
                        game.state.MFace = 0;
                    }
                    if (mx2 < CENTER_X && my2 > CENTER_Y)
                    {
                        game.state.MFace = 3;
                    }
                    if (mx2 > CENTER_X && my2 > CENTER_Y)
                    {
                        game.state.MFace = 1;
                    }
                }
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (event.button.button == SDL_BUTTON_RIGHT)
                {
                    event.button.button = 0;
                    MenuEsc(game);
                    game.nowstep = -1;
                    walking = 0;
                }
                if (event.button.button == SDL_BUTTON_LEFT && TouchWalk)
                {
                    walking = 2;
                    int axp, ayp;
                    GetMapPositionFromScreen(axp, ayp, event.button.x, event.button.y, game.state.Mx, game.state.My);
                    if (ayp >= 0 && ayp <= 479 && axp >= 0 && axp <= 479)
                    {
                        memset(game.PathCost, 0xFF, sizeof(game.PathCost));
                        FindWay(game, game.state.Mx, game.state.My);
                        gotoEntrance = -1;
                        if (game.content.BuildY[axp][ayp] > 0 && game.content.Entrance[axp][ayp] < 0)
                        {
                            int bx = game.content.BuildX[axp][ayp];
                            int by = game.content.BuildY[axp][ayp];
                            axp = bx;
                            ayp = by;
                            auto SetBuildingEntrance = [&]()
                            {
                                for (int i1 = bx - 3; i1 <= bx; i1++)
                                {
                                    for (int i2 = by - 3; i2 <= by; i2++)
                                    {
                                        if (i1 >= 0 && i2 >= 0 && game.content.Entrance[i1][i2] >= 0 && game.content.BuildX[i1][i2] == bx && game.content.BuildY[i1][i2] == by)
                                        {
                                            axp = i1;
                                            ayp = i2;
                                            return;
                                        }
                                    }
                                }
                            };
                            SetBuildingEntrance();
                        }
                        if (game.content.Entrance[axp][ayp] >= 0)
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
                                    int step = game.PathCost[axp1][ayp1];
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
                        Moveman(game, game.state.Mx, game.state.My, axp, ayp);
                        game.nowstep = game.PathCost[axp][ayp] - 1;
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
            game.state.MainMapStill = 0;
            game.state.MainMapStillcount = 0;
            switch (walking)
            {
            case 1:
            {
                Speed++;
                if (Speed == 1 || Speed >= 5)
                {
                    game.state.MainMapStep++;
                    if (game.state.MainMapStep >= 7)
                    {
                        game.state.MainMapStep = 1;
                    }
                    ExecuteStep(game, game.state.MFace);
                }
                break;
            }
            case 2:
            {
                if (game.nowstep < 0)
                {
                    walking = 0;
                    if (gotoEntrance >= 0)
                    {
                        ExecuteFacing(game, gotoEntrance);
                        CheckEntrance(game);
                    }
                }
                else
                {
                    game.state.MainMapStill = 0;
                    if (signof(game.linex[game.nowstep] - game.state.Mx) < 0)
                    {
                        game.state.MFace = 0;
                    }
                    else if (signof(game.linex[game.nowstep] - game.state.Mx) > 0)
                    {
                        game.state.MFace = 3;
                    }
                    else if (signof(game.liney[game.nowstep] - game.state.My) > 0)
                    {
                        game.state.MFace = 1;
                    }
                    else
                    {
                        game.state.MFace = 2;
                    }
                    game.state.MainMapStep++;
                    if (game.state.MainMapStep >= 7)
                    {
                        game.state.MainMapStep = 1;
                    }
                    if (abs(game.state.Mx - game.linex[game.nowstep]) + abs(game.state.My - game.liney[game.nowstep]) != 1 || !ExecuteStep(game, game.state.MFace, StepMode::Path).moved)
                        walking = 0;
                    game.nowstep--;
                }
                break;
            }
            }
            Redraw(game);
            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            if (game.state.Where == 1)
            {
                walking = 0;
                game.state.MainMapStep = 0;
                game.state.MainMapStill = 0;
                game.state.MainMapStillcount = 0;
                Speed = 0;
                if (MMAPAMI == 0)
                {
                    Redraw(game);
                    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                }
            }
        }

        // 进入场景后行走
        if (game.state.Where == 1)
        {
            WalkInScene(game);
        }

        if (releaseAfterStep && walking == 1)
        {
            walking = 0;
            Speed = 0;
        }

        event.key.key = 0;
        event.button.button = 0;

        if (walking == 0)
        {
            if (MMAPAMI > 0)
            {
                Redraw(game);
                int axp2, ayp2;
                GetMousePosition(axp2, ayp2, game.state.Mx, game.state.My);
                TPosition pos = GetPositionOnScreen(axp2, ayp2, game.state.Mx, game.state.My);
                DrawMPic(game, 1, pos.x, pos.y, 0, 50, 0, 0);
                UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            }
            SDL_Delay(40);
        }
        else
        {
            SDL_Delay(WALK_SPEED);
        }
    }
}

bool CanWalk(GameRuntime& game, int x, int y)
{
    const auto evaluation = EvaluateWorldStep(game, x, y);
    game.state.InShip = evaluation.inShip;
    return evaluation.passable;
}

bool CheckEntrance(GameRuntime& game)
{
    int x = game.state.Mx, y = game.state.My;
    switch (game.state.MFace)
    {
    case 0: x = x - 1; break;
    case 1: y = y + 1; break;
    case 2: y = y - 1; break;
    case 3: x = x + 1; break;
    }
    if (x < 0 || x >= 480 || y < 0 || y >= 480)
    {
        return false;
    }
    if (game.content.Entrance[x][y] >= 0)
    {
        int snum = game.content.Entrance[x][y];
        if (!CheckCanEnter(game, snum))
        {
            return false;
        }
        instruct_14(game);
        game.state.CurScene = game.content.Entrance[x][y];
        game.state.SFace = game.state.MFace;
        game.state.MFace = 3 - game.state.MFace;
        game.state.SStep = 0;
        game.state.Sx = game.state.Rscene[game.state.CurScene].EntranceX;
        game.state.Sy = game.state.Rscene[game.state.CurScene].EntranceY;
        game.state.SceneJumpGuardX = game.state.SceneJumpGuardY = -1;
        BeginScene(game);
        return true;
    }
    return false;
}



uint32_t UpdateSceneAmi(void* param, SDL_TimerID timerid, uint32_t interval)
{
    auto& game = *static_cast<GameRuntime*>(param);
    if (game.state.Where == 1 && game.state.CurEvent < 0 && !LoadingScene && game.state.NeedRefreshScene != 0)
    {
        InitialScene(game, 2);
    }
    return interval;
}

// ---- 场景行走（严格按Pascal版: 连续按键+出口/跳转+NPC动画+鼠标寻路） ----

void RebuildWorldEntrances(GameRuntime& game)
{
    for (int i = 0; i < 480; i++)
    {
        for (int j = 0; j < 480; j++)
        {
            game.content.Entrance[i][j] = -1;
        }
    }

    for (int i = 0; i < game.state.SceneAmount; i++)
    {
        if (game.state.Rscene[i].MainEntranceX1 >= 0 && game.state.Rscene[i].MainEntranceX1 < 480 && game.state.Rscene[i].MainEntranceY1 >= 0 && game.state.Rscene[i].MainEntranceY1 < 480)
        {
            game.content.Entrance[game.state.Rscene[i].MainEntranceX1][game.state.Rscene[i].MainEntranceY1] = i;
        }
        if (game.state.Rscene[i].MainEntranceX2 >= 0 && game.state.Rscene[i].MainEntranceX2 < 480 && game.state.Rscene[i].MainEntranceY2 >= 0 && game.state.Rscene[i].MainEntranceY2 < 480)
        {
            game.content.Entrance[game.state.Rscene[i].MainEntranceX2][game.state.Rscene[i].MainEntranceY2] = i;
        }
    }

}

bool StartNewGame(GameRuntime& game)
{
    BeginCharacterCreation(game, game.state.GameRandomState);
    DriveGuiGameOperation(game);
    return game.state.campaignStarted;
}

void BeginScene(GameRuntime& game, bool opening)
{
    BeginSceneEntry(game, opening);
    DriveGuiGameOperation(game);
}

bool ResolveSceneTransition(GameRuntime& game)
{
    if (game.state.Where != 1) return false;
    const auto& scene = game.state.Rscene[game.state.CurScene];
    for (int i = 0; i < 3; ++i)
    {
        if (game.state.Sx == scene.ExitX[i] && game.state.Sy == scene.ExitY[i])
        {
            instruct_14(game);
            game.state.Where = 0;
            if (scene.ExitMusic > 0) PlayMP3(game, scene.ExitMusic, -1);
            return true;
        }
    }
    if (game.state.Sx != game.state.SceneJumpGuardX || game.state.Sy != game.state.SceneJumpGuardY)
        game.state.SceneJumpGuardX = game.state.SceneJumpGuardY = -1;
    if (game.state.SceneJumpGuardX >= 0 || game.state.Sx != scene.JumpX1 || game.state.Sy != scene.JumpY1 || scene.JumpScene < 0)
        return false;
    if (scene.JumpScene >= game.state.SceneAmount) throw std::runtime_error("Invalid jump scene");
    instruct_14(game);
    bool worldEntrance = scene.MainEntranceX1 != 0;
    game.state.CurScene = scene.JumpScene;
    const auto& to = game.state.Rscene[game.state.CurScene];
    game.state.Sx = worldEntrance ? to.EntranceX : to.JumpX2;
    game.state.Sy = worldEntrance ? to.EntranceY : to.JumpY2;
    game.state.SceneJumpGuardX = game.state.Sx;
    game.state.SceneJumpGuardY = game.state.Sy;
    BeginScene(game);
    return true;
}

ActionResult ExecuteFacing(GameRuntime& game, int direction)
{
    if ((game.state.Where != 0 && game.state.Where != 1) || direction < 0 || direction >= 4)
        return RejectAction("Facing requires world/scene and direction 0..3");
    if (game.state.Where == 0) game.state.MFace = direction;
    else game.state.SFace = direction;
    return {};
}

bool WorldTilePassable(const GameRuntime& game, int x, int y)
{
    return EvaluateWorldStep(game, x, y).passable;
}

StepResult ExecuteStep(GameRuntime& game, int direction, StepMode mode)
{
    auto facing = ExecuteFacing(game, direction);
    if (!facing.accepted) return {false, false, false, facing};
    constexpr int dx[] = { -1, 0, 0, 1 }, dy[] = { 0, 1, -1, 0 };
    StepResult result;
    if (game.state.Where == 0)
    {
        int x = game.state.Mx + dx[direction], y = game.state.My + dy[direction];
        result.moved = CanWalk(game, x, y);
        if (result.moved) { game.state.Mx = x; game.state.My = y; }
        result.transition = CheckEntrance(game);
        if (result.transition) result.outcome.status = ActionStatus::Interrupted;
        else if (!result.moved) result.outcome.status = ActionStatus::Blocked;
        return result;
    }
    if (++game.state.SStep >= 7) game.state.SStep = 1;
    int x = game.state.Sx + dx[direction], y = game.state.Sy + dy[direction];
    result.moved = mode == StepMode::Path ? CanWalkInScene(game, game.state.Sx, game.state.Sy, x, y) : CanWalkInScene(game, x, y);
    if (result.moved) { game.state.Sx = x; game.state.Sy = y; }
    game.state.Cx = game.state.Sx;
    game.state.Cy = game.state.Sy;
    if (game.state.CurEvent < 0) game.state.SceneRolePic = game.content.BEGIN_WALKPIC + game.state.SFace * 7 + game.state.SStep;
    int event = game.state.SData[game.state.CurScene][3][game.state.Sx][game.state.Sy];
    result.event = event >= 0 && game.state.DData[game.state.CurScene][event][4] > 0;
    CheckEvent3(game);
    result.transition = ResolveSceneTransition(game);
    if (result.event || result.transition) result.outcome.status = ActionStatus::Interrupted;
    else if (!result.moved) result.outcome.status = ActionStatus::Blocked;
    return result;
}

InteractionReport ExecuteInteraction(GameRuntime& game, int item)
{
    InteractionReport result;
    result.item = item;
    if (game.state.Where != 1)
    {
        result.outcome = RejectAction("Interaction requires a scene");
        return result;
    }
    if (item >= 0)
    {
        result.outcome = EvaluateItemUse(game, item);
        if (!result.outcome.accepted) return result;
    }
    if (game.state.CurEvent < 0) game.state.SceneRolePic = game.content.BEGIN_WALKPIC + game.state.SFace * 7 + game.state.SStep;
    if (item >= 0)
    {
        result.outcome = UseItem(game, item);
        result.interacted = result.outcome.accepted && result.outcome.status == ActionStatus::Completed;
    }
    else result.interacted = CheckEvent1(game);
    if (!result.interacted && result.outcome.status == ActionStatus::Completed)
        result.outcome = {true, ActionStatus::NoEffect, "Facing tile has no talk trigger"};
    if (ResolveSceneTransition(game)) result.outcome.status = ActionStatus::Interrupted;
    return result;
}

int WalkInScene(GameRuntime& game)
{
    uint32_t next_time = SDL_GetTicks();
    game.state.Where = 1;
    int walking = 0;
    game.state.CurEvent = -1;
    int AmiCount = 0;
    int Speed = 0;
    int localStillcount = 0;
    int gotoevent_local = -1;

    InitialScene(game);
    DrawScene(game);
    ShowSceneName(game, game.state.CurScene);

    while (true)
    {
        if (game.state.Where != 1)
        {
            break;
        }
        if (game.state.Sx > 63)
        {
            game.state.Sx = 63;
        }
        if (game.state.Sy > 63)
        {
            game.state.Sy = 63;
        }
        if (game.state.Sx < 0)
        {
            game.state.Sx = 0;
        }
        if (game.state.Sy < 0)
        {
            game.state.Sy = 0;
        }

        uint32_t now = SDL_GetTicks();
        // 每200ms NPC动画+换色
        if ((int)(now - next_time) > 0)
        {
            for (int i = 0; i < 200; i++)
            {
                if (game.state.DData[game.state.CurScene][i][7] < game.state.DData[game.state.CurScene][i][6])
                {
                    game.state.DData[game.state.CurScene][i][5] += 2;
                    if (game.state.DData[game.state.CurScene][i][5] > game.state.DData[game.state.CurScene][i][6])
                    {
                        game.state.DData[game.state.CurScene][i][5] = game.state.DData[game.state.CurScene][i][7];
                    }
                }
            }
#ifdef __EMSCRIPTEN__
            // Browser timer callbacks must not render or suspend a second Asyncify stack.
            if (SCENEAMI != 0)
#else
            if (SCENEAMI == 1)
#endif
            {
                InitialScene(game, 1);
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
                game.state.SStep = 0;
                localStillcount = 0;
            }
            next_time = now + 200;
            AmiCount++;
            ChangeCol(game);
        }

        if (ResolveSceneTransition(game))
        {
            walking = Speed = 0;
            if (game.state.Where != 1) break;
        }

        // Drain input before rendering; a quick press/release still takes one step.
        bool releaseAfterStep = false;
        while (SDL_PollEvent(&event))
        {
            CheckBasicEvent(game);
            switch (event.type)
            {
            case SDL_EVENT_KEY_UP:
            {
                const bool* ks = SDL_GetKeyboardState(nullptr);
                if (walking == 1 && !ks[SDL_SCANCODE_LEFT] && !ks[SDL_SCANCODE_RIGHT] && !ks[SDL_SCANCODE_UP] && !ks[SDL_SCANCODE_DOWN])
                {
                    if (Speed == 0)
                    {
                        releaseAfterStep = true;
                    }
                    else
                    {
                        walking = 0;
                        Speed = 0;
                    }
                }
                if (event.key.key == SDLK_ESCAPE)
                {
                    MenuEsc(game);
                    walking = 0;
                    Speed = 0;
                }
                if (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)
                {
                    ExecuteInteraction(game);
                }
                break;
            }
            case SDL_EVENT_KEY_DOWN:
                if (event.key.key == SDLK_LEFT)
                {
                    game.state.SFace = 2;
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (event.key.key == SDLK_RIGHT)
                {
                    game.state.SFace = 1;
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (event.key.key == SDLK_UP)
                {
                    game.state.SFace = 0;
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (event.key.key == SDLK_DOWN)
                {
                    game.state.SFace = 3;
                    walking = 1;
                    releaseAfterStep = false;
                }
                break;
            case SDL_EVENT_MOUSE_MOTION:
                if (ShowVirtualKey == 0)
                {
                    int mx2, my2;
                    SDL_GetMouseState2(mx2, my2);
                    if (mx2 < CENTER_X && my2 < CENTER_Y)
                    {
                        game.state.MFace = 2;
                    }
                    if (mx2 > CENTER_X && my2 < CENTER_Y)
                    {
                        game.state.MFace = 0;
                    }
                    if (mx2 < CENTER_X && my2 > CENTER_Y)
                    {
                        game.state.MFace = 3;
                    }
                    if (mx2 > CENTER_X && my2 > CENTER_Y)
                    {
                        game.state.MFace = 1;
                    }
                }
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (event.button.button == SDL_BUTTON_RIGHT)
                {
                    MenuEsc(game);
                    game.nowstep = 0;
                    walking = 0;
                    Speed = 0;
                    if (game.state.Where == 0)
                    {
                        if (game.state.CurScene >= 0 && game.state.Rscene[game.state.CurScene].ExitMusic >= 0)
                        {
                            StopMP3(game);
                            PlayMP3(game, game.state.Rscene[game.state.CurScene].ExitMusic, -1);
                        }
                        Redraw(game);
                        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                        return 0;
                    }
                }
                if (event.button.button == SDL_BUTTON_MIDDLE)
                {
                    ExecuteInteraction(game);
                }
                if (event.button.button == SDL_BUTTON_LEFT && TouchWalk)
                {
                    if (walking == 0)
                    {
                        walking = 2;
                        int axp, ayp;
                        GetMapPositionFromScreen(axp, ayp, event.button.x, event.button.y, game.state.Sx, game.state.Sy, game.state.SData[game.state.CurScene][4][game.state.Sx][game.state.Sy]);
                        if (ayp >= 0 && ayp <= 63 && axp >= 0 && axp <= 63)
                        {
                            memset(game.PathCost, 0xFF, sizeof(game.PathCost));
                            FindWay(game, game.state.Sx, game.state.Sy);
                            gotoevent_local = -1;
                            if (game.state.SData[game.state.CurScene][3][axp][ayp] >= 0)
                            {
                                if (abs(axp - game.state.Sx) + abs(ayp - game.state.Sy) == 1)
                                {
                                    if (axp < game.state.Sx)
                                    {
                                        game.state.SFace = 0;
                                    }
                                    if (axp > game.state.Sx)
                                    {
                                        game.state.SFace = 3;
                                    }
                                    if (ayp < game.state.Sy)
                                    {
                                        game.state.SFace = 2;
                                    }
                                    if (ayp > game.state.Sy)
                                    {
                                        game.state.SFace = 1;
                                    }
                                    if (ExecuteInteraction(game).interacted)
                                    {
                                        walking = 0;
                                    }
                                }
                                else
                                {
                                    if (!CanWalkInScene(game, axp, ayp))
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
                                                int step = game.PathCost[axp1][ayp1];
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
                            Moveman(game, game.state.Sx, game.state.Sy, axp, ayp);
                            game.nowstep = game.PathCost[axp][ayp] - 1;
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
                    event.button.button = 0;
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
                Speed++;
                localStillcount = 0;
                if (Speed == 1 || Speed >= 5)
                {
                    auto step = ExecuteStep(game, game.state.SFace);
                    if (step.event || step.transition) walking = Speed = 0;
                }
                break;
            }
            case 2:
            {
                if (game.nowstep >= 0)
                {
                    if (signof(game.liney[game.nowstep] - game.state.Sy) < 0)
                    {
                        game.state.SFace = 2;
                    }
                    else if (signof(game.liney[game.nowstep] - game.state.Sy) > 0)
                    {
                        game.state.SFace = 1;
                    }
                    else if (signof(game.linex[game.nowstep] - game.state.Sx) > 0)
                    {
                        game.state.SFace = 3;
                    }
                    else
                    {
                        game.state.SFace = 0;
                    }
                    if (abs(game.state.Sx - game.linex[game.nowstep]) + abs(game.state.Sy - game.liney[game.nowstep]) != 1)
                        walking = 0;
                    else
                    {
                        auto step = ExecuteStep(game, game.state.SFace, StepMode::Path);
                        if (!step.moved || step.event || step.transition) walking = Speed = 0;
                    }
                    game.nowstep--;
                }
                else
                {
                    walking = 0;
                    if (gotoevent_local >= 0)
                    {
                        game.state.SFace = gotoevent_local;
                        Redraw(game);
                        ExecuteInteraction(game);
                    }
                }
                break;
            }
            }
            Redraw(game);
            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
        }

        if (releaseAfterStep && walking == 1)
        {
            walking = 0;
            Speed = 0;
        }

        event.key.key = 0;
        event.button.button = 0;

        if ((walking | Speed) == 0)
        {
            if (SCENEAMI > 0)
            {
                Redraw(game);
                if (walking == 0)
                {
                    int axp2, ayp2;
                    GetMousePosition(axp2, ayp2, game.state.Sx, game.state.Sy, game.state.SData[game.state.CurScene][4][game.state.Sx][game.state.Sy]);
                    if (axp2 >= 0 && axp2 < 64 && ayp2 >= 0 && ayp2 < 64)
                    {
                        TPosition pos = GetPositionOnScreen(axp2, ayp2, game.state.Sx, game.state.Sy);
                        DrawMPic(game, 1, pos.x, pos.y - game.state.SData[game.state.CurScene][4][axp2][ayp2], 0, 50, 0, 0);
                    }
                }
                UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            }
            SDL_Delay(40);
        }
        else
        {
            SDL_Delay(WALK_SPEED2);
        }
    }

    return 0;
}

// 严格按Pascal版: 只检查SData[1]==0, 加NPC阻挡和地面类型检查






// 严格按Pascal版: 面向方向 0=x-1, 1=y+1, 2=y-1, 3=x+1
bool CheckEvent1(GameRuntime& game)
{
    int x = game.state.Sx, y = game.state.Sy;
    switch (game.state.SFace)
    {
    case 0: x = x - 1; break;
    case 1: y = y + 1; break;
    case 2: y = y - 1; break;
    case 3: x = x + 1; break;
    }
    if (x < 0 || x >= 64 || y < 0 || y >= 64)
    {
        return false;
    }
    if (game.state.SData[game.state.CurScene][3][x][y] >= 0)
    {
        game.state.CurEvent = game.state.SData[game.state.CurScene][3][x][y];
        if (game.state.DData[game.state.CurScene][game.state.CurEvent][2] >= 0)
        {
            game.state.Cx = game.state.Sx;
            game.state.Cy = game.state.Sy;
            CallEvent(game, game.state.DData[game.state.CurScene][game.state.SData[game.state.CurScene][3][x][y]][2]);
            game.state.CurEvent = -1;
            return true;
        }
    }
    game.state.CurEvent = -1;
    return false;
}

// 严格按Pascal版: 使用DData索引4作为自动触发
void CheckEvent3(GameRuntime& game)
{
    int enumIdx = game.state.SData[game.state.CurScene][3][game.state.Sx][game.state.Sy];
    if (enumIdx >= 0 && game.state.DData[game.state.CurScene][enumIdx][4] > 0)
    {
        game.state.CurEvent = enumIdx;
        game.state.Cx = game.state.Sx;
        game.state.Cy = game.state.Sy;
        CallEvent(game, game.state.DData[game.state.CurScene][enumIdx][4]);
        game.state.CurEvent = -1;
    }
}

// 严格按Pascal版: BFS寻路
void FindWay(GameRuntime& game, int x1, int y1)
{
    int16_t Xlist[4097], Ylist[4097];
    int16_t steplist[4097];
    int Xinc[4] = { 0, 1, -1, 0 };
    int Yinc[4] = { -1, 0, 0, 1 };
    int curgrid = 0, totalgrid = 1;
    Xlist[0] = x1;
    Ylist[0] = y1;
    steplist[0] = 0;
    game.PathCost[x1][y1] = 0;

    while (curgrid < totalgrid)
    {
        int curX = Xlist[curgrid];
        int curY = Ylist[curgrid];
        int curstep = steplist[curgrid];
        int Bgrid[4] = { };

        if (game.state.Where == 1)
        {
            for (int i = 0; i < 4; i++)
            {
                int nextX = curX + Xinc[i];
                int nextY = curY + Yinc[i];
                if (nextX < 0 || nextX > 63 || nextY < 0 || nextY > 63)
                {
                    Bgrid[i] = 3;
                }
                else if (game.PathCost[nextX][nextY] >= 0)
                {
                    Bgrid[i] = 2;
                }
                else if (!CanWalkInScene(game, curX, curY, nextX, nextY))
                {
                    Bgrid[i] = 1;
                }
                else
                {
                    Bgrid[i] = 0;
                }
            }
        }
        else
        {
            for (int i = 0; i < 4; i++)
            {
                int nextX = curX + Xinc[i];
                int nextY = curY + Yinc[i];
                if (nextX < 0 || nextX > 479 || nextY < 0 || nextY > 479)
                {
                    Bgrid[i] = 3;
                }
                else if (game.content.Entrance[nextX][nextY] >= 0)
                {
                    Bgrid[i] = 6;
                }
                else if (game.PathCost[nextX][nextY] >= 0)
                {
                    Bgrid[i] = 2;
                }
                else if (game.content.BuildX[nextX][nextY] > 0)
                {
                    Bgrid[i] = 1;
                }
                else if (game.content.Surface[nextX][nextY] >= 1692 && game.content.Surface[nextX][nextY] <= 1700)
                {
                    Bgrid[i] = 1;
                }
                else if (game.content.Earth[nextX][nextY] == 838 || (game.content.Earth[nextX][nextY] >= 612 && game.content.Earth[nextX][nextY] <= 670))
                {
                    Bgrid[i] = 1;
                }
                else if ((game.content.Earth[nextX][nextY] >= 358 && game.content.Earth[nextX][nextY] <= 362) || (game.content.Earth[nextX][nextY] >= 506 && game.content.Earth[nextX][nextY] <= 670) || (game.content.Earth[nextX][nextY] >= 1016 && game.content.Earth[nextX][nextY] <= 1022))
                {
                    if (nextX == game.state.ShipY && nextY == game.state.ShipX)
                    {
                        Bgrid[i] = 4;
                    }
                    else if ((game.content.Surface[nextX][nextY] / 2 >= 863 && game.content.Surface[nextX][nextY] / 2 <= 872) || (game.content.Surface[nextX][nextY] / 2 >= 852 && game.content.Surface[nextX][nextY] / 2 <= 854) || (game.content.Surface[nextX][nextY] / 2 >= 858 && game.content.Surface[nextX][nextY] / 2 <= 860))
                    {
                        Bgrid[i] = 0;
                    }
                    else
                    {
                        Bgrid[i] = 5;
                    }
                }
                else
                {
                    Bgrid[i] = 0;
                }
            }
        }

        for (int i = 0; i < 4; i++)
        {
            bool canwalk = mods::Active(game).worldPathTilePassable(Bgrid[i], game.state.InShip == 1);
            if (canwalk)
            {
                int nx = curX + Xinc[i], ny = curY + Yinc[i];
                Xlist[totalgrid] = nx;
                Ylist[totalgrid] = ny;
                steplist[totalgrid] = curstep + 1;
                game.PathCost[nx][ny] = steplist[totalgrid];
                totalgrid++;
                if (totalgrid > 4096)
                {
                    return;
                }
            }
        }
        curgrid++;
        if (game.state.Where == 0 && curX - game.state.Mx > 22 && curY - game.state.My > 22)
        {
            break;
        }
    }
}

// 严格按Pascal版: 从目标回溯路径
void Moveman(GameRuntime& game, int x1, int y1, int x2, int y2)
{
    if (game.PathCost[x2][y2] > 0)
    {
        int Xinc[4] = { 0, 1, -1, 0 };
        int Yinc[4] = { -1, 0, 0, 1 };
        game.linex[0] = x2;
        game.liney[0] = y2;
        for (int a = 1; a <= game.PathCost[x2][y2]; a++)
        {
            for (int i = 0; i < 4; i++)
            {
                int tempx = game.linex[a - 1] + Xinc[i];
                int tempy = game.liney[a - 1] + Yinc[i];
                if (tempx >= 0 && tempy >= 0 && game.PathCost[tempx][tempy] == game.PathCost[game.linex[a - 1]][game.liney[a - 1]] - 1)
                {
                    game.linex[a] = tempx;
                    game.liney[a] = tempy;
                    break;
                }
            }
        }
    }
}

void ShowSceneName(GameRuntime& game, int snum)
{
    if (snum < 0 || snum >= 201)
    {
        return;
    }
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    std::string name = cp950toutf8(game.state.Rscene[snum].Name, sizeof(game.state.Rscene[snum].Name));
    int nameLen = static_cast<int>(std::find(std::begin(game.state.Rscene[snum].Name),
                                       std::end(game.state.Rscene[snum].Name), '\0')
        - std::begin(game.state.Rscene[snum].Name));
    DrawTextWithRect(game, name, CENTER_X - nameLen * 5 + 7, 100, nameLen * 10 + 6, ColColor(game, 5), ColColor(game, 7));
    if (game.state.Rscene[snum].EntranceMusic >= 0)
    {
        StopMP3(game);
        PlayMP3(game, game.state.Rscene[snum].EntranceMusic, -1);
    }
    SDL_Delay(500);
}

// ---- 菜单系统 ----

// 严格按Pascal版: SDL_WaitEvent + 鼠标motion hover + 左右键

int CommonMenu(GameRuntime& game, int x, int y, int w, int max, const std::string menuString[], int count)
{
    return CommonMenu(game, x, y, w, max, 0, menuString);
}

int CommonMenu(GameRuntime& game, int x, int y, int w, int max, int default_, const std::string menuString[], int count)
{
    return CommonMenu(game, x, y, w, max, default_, menuString, nullptr);
}

int CommonMenu(GameRuntime& game, int x, int y, int w, int max, int default_, const std::string menuString[], TPInt1 fn, int count)
{
    if (HasLegacyFrontend(game))
    {
        return game.frontend->choose("menu", { menuString, menuString + max + 1 });
    }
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

    auto ShowCommonMenu = [&]()
    {
        LoadFreshScreen(game, x, y, w + 1, menuH);
        DrawRectangle(game, screen, x, y, w, max * 22 + 28, 0, ColColor(game, 0xFF), 50);
        for (int i = 0; i <= max; i++)
        {
            uint32_t col1 = (i == menu) ? ColColor(game, 0x64) : ColColor(game, 0x05);
            uint32_t col2 = (i == menu) ? ColColor(game, 0x66) : ColColor(game, 0x07);
            DrawShadowText(game, menuString[i], x + 3, y + 2 + 22 * i, col1, col2);
        }
    };

    RecordFreshScreen(game, x, y, w + 1, menuH);
    ShowCommonMenu();
    UpdateScreen(game, screen, x, y, w + 1, menuH);
    if (fn)
    {
        fn(game, menu);
    }

    auto FinishCommonMenu = [&](int result)
    {
        event.key.key = 0;
        event.button.button = 0;
        return result;
    };

    while (SDL_WaitEvent(&event))
    {
        CheckBasicEvent(game);
        switch (event.type)
        {
        case SDL_EVENT_KEY_DOWN:
            if (event.key.key == SDLK_DOWN)
            {
                menu++;
                if (menu > max)
                {
                    menu = 0;
                }
                ShowCommonMenu();
                UpdateScreen(game, screen, x, y, w + 1, menuH);
                if (fn)
                {
                    fn(game, menu);
                }
            }
            if (event.key.key == SDLK_UP)
            {
                menu--;
                if (menu < 0)
                {
                    menu = max;
                }
                ShowCommonMenu();
                UpdateScreen(game, screen, x, y, w + 1, menuH);
                if (fn)
                {
                    fn(game, menu);
                }
            }
            break;
        case SDL_EVENT_KEY_UP:
            if (event.key.key == SDLK_ESCAPE)
            {
                return FinishCommonMenu(-1);
            }
            if (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)
            {
                return FinishCommonMenu(menu);
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event.button.button == SDL_BUTTON_LEFT)
            {
                return FinishCommonMenu(menu);
            }
            if (event.button.button == SDL_BUTTON_RIGHT)
            {
                return FinishCommonMenu(-1);
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
        {
            float sx = (float)RESOLUTIONX / ScreenWidth();
            float sy = (float)RESOLUTIONY / ScreenHeight();
            int emx = (int)(event.motion.x / sx);
            int emy = (int)(event.motion.y / sy);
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
                    ShowCommonMenu();
                    UpdateScreen(game, screen, x, y, w + 1, menuH);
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
    return FinishCommonMenu(-1);
}

// 仅有两个选项的横排选单 - 严格按Pascal版
int CommonMenu2(GameRuntime& game, int x, int y, int w, const std::string menuString[])
{
    if (HasLegacyFrontend(game))
    {
        return game.frontend->choose(menuString[2], { menuString[0], menuString[1] });
    }
    int menu = 0;

    auto ShowCommonMenu2 = [&]()
    {
        LoadFreshScreen(game, x, y, w + 1, 29);
        DrawRectangle(game, screen, x, y, w, 28, 0, ColColor(game, 0xFF), 50);
        for (int i = 0; i <= 1; i++)
        {
            uint32_t col1 = (i == menu) ? ColColor(game, 0x64) : ColColor(game, 0x05);
            uint32_t col2 = (i == menu) ? ColColor(game, 0x66) : ColColor(game, 0x07);
            DrawShadowText(game, menuString[i], x + 3 + i * 50, y + 2, col1, col2);
        }
    };

    RecordFreshScreen(game, x, y, w + 1, 29);
    ShowCommonMenu2();
    UpdateScreen(game, screen, x, y, w + 1, 29);

    auto FinishCommonMenu2 = [&](int result)
    {
        event.key.key = 0;
        event.button.button = 0;
        return result;
    };

    while (SDL_WaitEvent(&event))
    {
        CheckBasicEvent(game);
        switch (event.type)
        {
        case SDL_EVENT_KEY_DOWN:
            if (event.key.key == SDLK_LEFT || event.key.key == SDLK_RIGHT)
            {
                menu = 1 - menu;
                ShowCommonMenu2();
                UpdateScreen(game, screen, x, y, w + 1, 29);
            }
            break;
        case SDL_EVENT_KEY_UP:
            if (event.key.key == SDLK_ESCAPE)
            {
                return FinishCommonMenu2(-1);
            }
            if (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)
            {
                return FinishCommonMenu2(menu);
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event.button.button == SDL_BUTTON_RIGHT)
            {
                return FinishCommonMenu2(-1);
            }
            if (event.button.button == SDL_BUTTON_LEFT)
            {
                float sx = (float)RESOLUTIONX / ScreenWidth();
                float sy = (float)RESOLUTIONY / ScreenHeight();
                int emx = (int)(event.button.x / sx);
                int emy = (int)(event.button.y / sy);
                if (emx >= x && emx < x + w && emy > y && emy < y + 29)
                {
                    return FinishCommonMenu2(menu);
                }
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
        {
            float sx = (float)RESOLUTIONX / ScreenWidth();
            float sy = (float)RESOLUTIONY / ScreenHeight();
            int emx = (int)(event.motion.x / sx);
            int emy = (int)(event.motion.y / sy);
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
                    ShowCommonMenu2();
                    UpdateScreen(game, screen, x, y, w + 1, 29);
                }
            }
            break;
        }
        }
    }
    return FinishCommonMenu2(-1);
}

// 卷动选单 - 严格按Pascal版
int CommonScrollMenu(GameRuntime& game, int x, int y, int w, int max, int maxshow, const std::string menuString[])
{
    if (HasLegacyFrontend(game))
    {
        return game.frontend->choose("menu", { menuString, menuString + max + 1 });
    }
    int menu = 0, menutop = 0;
    if (max + 1 < maxshow)
    {
        maxshow = max + 1;
    }

    auto ShowCommonScrollMenu = [&]()
    {
        LoadFreshScreen(game, x, y, w + 1, maxshow * 22 + 29);
        DrawRectangle(game, screen, x, y, w, maxshow * 22 + 6, 0, ColColor(game, 0xFF), 50);
        for (int i = menutop; i <= menutop + maxshow - 1 && i <= max; i++)
        {
            uint32_t col1 = (i == menu) ? ColColor(game, 0x64) : ColColor(game, 0x05);
            uint32_t col2 = (i == menu) ? ColColor(game, 0x66) : ColColor(game, 0x07);
            DrawShadowText(game, menuString[i], x + 3, y + 3 + 22 * (i - menutop), col1, col2);
        }
    };

    RecordFreshScreen(game, x, y, w + 1, max * 22 + 29);
    ShowCommonScrollMenu();
    UpdateScreen(game, screen, x, y, w + 1, maxshow * 22 + 29);

    auto FinishCommonScrollMenu = [&](int result)
    {
        event.key.key = 0;
        event.button.button = 0;
        return result;
    };

    while (SDL_WaitEvent(&event))
    {
        CheckBasicEvent(game);
        switch (event.type)
        {
        case SDL_EVENT_KEY_DOWN:
            if (event.key.key == SDLK_DOWN)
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
                ShowCommonScrollMenu();
                UpdateScreen(game, screen, x, y, w + 1, maxshow * 22 + 29);
            }
            if (event.key.key == SDLK_UP)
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
                ShowCommonScrollMenu();
                UpdateScreen(game, screen, x, y, w + 1, maxshow * 22 + 29);
            }
            if (event.key.key == SDLK_PAGEDOWN)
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
                ShowCommonScrollMenu();
                UpdateScreen(game, screen, x, y, w + 1, maxshow * 22 + 29);
            }
            if (event.key.key == SDLK_PAGEUP)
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
                ShowCommonScrollMenu();
                UpdateScreen(game, screen, x, y, w + 1, maxshow * 22 + 29);
            }
            break;
        case SDL_EVENT_KEY_UP:
            if (event.key.key == SDLK_ESCAPE)
            {
                return FinishCommonScrollMenu(-1);
            }
            if (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)
            {
                return FinishCommonScrollMenu(menu);
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event.button.button == SDL_BUTTON_RIGHT)
            {
                return FinishCommonScrollMenu(-1);
            }
            if (event.button.button == SDL_BUTTON_LEFT)
            {
                float sx = (float)RESOLUTIONX / ScreenWidth();
                float sy = (float)RESOLUTIONY / ScreenHeight();
                int emx = (int)(event.button.x / sx);
                int emy = (int)(event.button.y / sy);
                if (emx >= x && emx < x + w && emy > y && emy < y + max * 22 + 29)
                {
                    return FinishCommonScrollMenu(menu);
                }
            }
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            if (event.wheel.y < 0)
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
                ShowCommonScrollMenu();
                UpdateScreen(game, screen, x, y, w + 1, maxshow * 22 + 29);
            }
            if (event.wheel.y > 0)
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
                ShowCommonScrollMenu();
                UpdateScreen(game, screen, x, y, w + 1, maxshow * 22 + 29);
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
        {
            float sx = (float)RESOLUTIONX / ScreenWidth();
            float sy = (float)RESOLUTIONY / ScreenHeight();
            int emx = (int)(event.motion.x / sx);
            int emy = (int)(event.motion.y / sy);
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
                    ShowCommonScrollMenu();
                    UpdateScreen(game, screen, x, y, w + 1, maxshow * 22 + 29);
                }
            }
            break;
        }
        }
    }
    return FinishCommonScrollMenu(-1);
}

int CommonGridMenu(GameRuntime& game, int x, int y, int cols, int cellW, int maxShowRows, int maxItem, const std::string menuString[], const bool* disabled)
{
    if (HasLegacyFrontend(game))
    {
        std::vector<std::string> options(menuString, menuString + maxItem + 1);
        int selected;
        do { selected = game.frontend->choose("menu", options); } while (selected >= 0 && disabled && disabled[selected]);
        return selected;
    }
    if (maxItem < 0)
    {
        return -1;
    }
    int menu = 0, topRow = 0;
    int totalRows = (maxItem + cols) / cols;
    int areaW = cols * cellW + 1;
    int areaH = maxShowRows * 22 + 7;

    auto ShowGrid = [&]()
    {
        uint32_t col_gray1 = SDL_MapRGB(SDL_GetPixelFormatDetails(screen->format), SDL_GetSurfacePalette(screen), 120, 120, 120);
        uint32_t col_gray2 = SDL_MapRGB(SDL_GetPixelFormatDetails(screen->format), SDL_GetSurfacePalette(screen), 60, 60, 60);
        LoadFreshScreen(game, x, y, areaW, areaH);
        DrawRectangle(game, screen, x, y, cols * cellW, maxShowRows * 22 + 6, 0, ColColor(game, 255), 50);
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
                    DrawShadowText(game, menuString[idx], x + 3 + c * cellW, y + 3 + 22 * r, col_gray1, col_gray2);
                }
                else if (idx == menu)
                {
                    DrawShadowText(game, menuString[idx], x + 3 + c * cellW, y + 3 + 22 * r, ColColor(game, 0x64), ColColor(game, 0x66));
                }
                else
                {
                    DrawShadowText(game, menuString[idx], x + 3 + c * cellW, y + 3 + 22 * r, ColColor(game, 0x5), ColColor(game, 0x7));
                }
            }
        }
    };

    RecordFreshScreen(game, x, y, areaW, areaH);
    ShowGrid();
    UpdateScreen(game, screen, x, y, areaW, areaH);

    while (SDL_WaitEvent(&event))
    {
        CheckBasicEvent(game);
        switch (event.type)
        {
        case SDL_EVENT_KEY_DOWN:
        {
            int prev = menu;
            if (event.key.key == SDLK_RIGHT && menu < maxItem)
            {
                menu++;
            }
            if (event.key.key == SDLK_LEFT && menu > 0)
            {
                menu--;
            }
            if (event.key.key == SDLK_DOWN)
            {
                menu = std::min(maxItem, menu + cols);
            }
            if (event.key.key == SDLK_UP)
            {
                menu = std::max(0, menu - cols);
            }
            if (event.key.key == SDLK_PAGEDOWN)
            {
                menu = std::min(maxItem, menu + cols * maxShowRows);
                topRow += maxShowRows;
                if (topRow > std::max(0, totalRows - maxShowRows))
                {
                    topRow = std::max(0, totalRows - maxShowRows);
                }
            }
            if (event.key.key == SDLK_PAGEUP)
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
                ShowGrid();
                UpdateScreen(game, screen, x, y, areaW, areaH);
            }
            break;
        }
        case SDL_EVENT_KEY_UP:
            if (event.key.key == SDLK_ESCAPE)
            {
                event.key.key = 0;
                event.button.button = 0;
                return -1;
            }
            if (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)
            {
                if (disabled && disabled[menu])
                {
                    break;
                }
                event.key.key = 0;
                event.button.button = 0;
                return menu;
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event.button.button == SDL_BUTTON_RIGHT)
            {
                event.key.key = 0;
                event.button.button = 0;
                return -1;
            }
            if (CellPhone != 1 && event.button.button == SDL_BUTTON_LEFT)
            {
                int mx2, my2;
                SDL_GetMouseState2(mx2, my2);
                if (mx2 >= x && mx2 < x + cols * cellW && my2 >= y && my2 < y + areaH)
                {
                    if (disabled && disabled[menu])
                    {
                        break;
                    }
                    event.key.key = 0;
                    event.button.button = 0;
                    return menu;
                }
            }
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            if (event.wheel.y < 0 && topRow + maxShowRows < totalRows)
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
                ShowGrid();
                UpdateScreen(game, screen, x, y, areaW, areaH);
            }
            if (event.wheel.y > 0 && topRow > 0)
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
                ShowGrid();
                UpdateScreen(game, screen, x, y, areaW, areaH);
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
        {
            if (CellPhone == 1) { break; }
            int mx2, my2;
            SDL_GetMouseState2(mx2, my2);
            if (mx2 >= x && mx2 < x + cols * cellW && my2 >= y + 3 && my2 < y + areaH)
            {
                int hc = (mx2 - x) / cellW;
                int hr = (my2 - y - 3) / 22;
                int hit = (topRow + hr) * cols + hc;
                if (hit >= 0 && hit <= maxItem && hit != menu)
                {
                    menu = hit;
                    ShowGrid();
                    UpdateScreen(game, screen, x, y, areaW, areaH);
                }
            }
            break;
        }
        }
    }
    event.key.key = 0;
    event.button.button = 0;
    return -1;
}

// 严格按Pascal版: 返回team INDEX (0-5), 不是role编号
int SelectOneTeamMember(GameRuntime& game, int x, int y, const std::string& str, int list1, int list2, int list3)
{
    std::string menuString[6];
    int Amount = 0;
    for (int i = 0; i < 6; i++)
    {
        if (game.state.TeamList[i] >= 0)
        {
            menuString[i] = cp950toutf8(game.state.Rrole[game.state.TeamList[i]].Name, sizeof(game.state.Rrole[game.state.TeamList[i]].Name));
            if (!str.empty())
            {
                char buf[32];
                snprintf(buf, sizeof(buf), str.c_str(), game.state.Rrole[game.state.TeamList[i]].Data[list1], game.state.Rrole[game.state.TeamList[i]].Data[list2], list3 >= 0 ? (int)game.state.Rrole[game.state.TeamList[i]].Data[list3] : 0);
                // Pascal 在 CP950 编码下做 format('%-8s%4s', [Name, engstr])，
                // 中文字符在 CP950 中每个占 2 字节，此处需一致
                char nameBuf[11];
                memcpy(nameBuf, game.state.Rrole[game.state.TeamList[i]].Name, 10);
                nameBuf[10] = '\0';
                char buf2[64];
                snprintf(buf2, sizeof(buf2), "%-8s%4s", nameBuf, buf);
                menuString[i] = cp950toutf8(buf2);
            }
            Amount++;
        }
    }
    if (Amount == 0)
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
    return CommonMenu(game, x, y, w2, Amount - 1, menuString);
}

// 严格按Pascal版: 7项菜单(含传送), 循环选择
void MenuEsc(GameRuntime& game)
{
    game.state.NeedRefreshScene = 0;
    std::string menuStr[7];
    menuStr[0] = "醫療";
    menuStr[1] = "解毒";
    menuStr[2] = "物品";
    menuStr[3] = "狀態";
    menuStr[4] = mods::Active(game).partyMenuLabel();
    menuStr[5] = "傳送";
    menuStr[6] = "系統";

    int i = 0;
    while (i >= 0)
    {
        i = CommonMenu(game, 27, 30, 46, 6, i, menuStr);
        switch (i)
        {
        case 0: UsePartySkill(game, PartySkill::Medicine); break;
        case 1: UsePartySkill(game, PartySkill::Detox); break;
        case 2: MenuItem(game); break;
        case 5:
        {
            if (game.state.Where == 0)
            {
                std::string transportMenu[] = { "地圖", "列表" };
                int i2 = CommonMenu(game, 80, 30, 45, 1, transportMenu);
                int i1 = 0;
                if (i2 == 0)
                {
                    i1 = teleport(game);
                }
                else if (i2 == 1)
                {
                    i1 = TeleportByList(game);
                }
                Redraw(game);
                UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                if (i1 != 0)
                {
                    i = -1;
                    continue;
                }
            }
            else
            {
                DrawTextWithRect(game, "子場景不可傳送!", 80, 30, 172, ColColor(game, 0x21), ColColor(game, 0x23));
                WaitAnyKey(game);
            }
            break;
        }
        case 6:
        {
            int i1 = MenuSystem(game);
            if (i1 >= 2)
            {
                i = -1;
                continue;
            }
            break;
        }
        case 4: MenuLeave(game); break;
        case 3:
        {
            if (int statusEvent = mods::Active(game).statusMenuEvent(); statusEvent >= 0)
            {
                CallEvent(game, statusEvent);
                Redraw(game);
                UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            }
            else
            {
                MenuStatus(game);
            }
            break;
        }
        }
        Redraw(game);
        UpdateScreen(game, screen, 80, 0, ScreenWidth() - 80, ScreenHeight());
        if (game.state.Where == 3)
        {
            break;
        }
    }
    Redraw(game);
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    game.state.NeedRefreshScene = 1;
}

void ShowMenu(GameRuntime& game, int menu)
{
    std::string word[7];
    word[0] = "醫療";
    word[1] = "解毒";
    word[2] = "物品";
    word[3] = "狀態";
    word[4] = mods::Active(game).partyMenuLabel();
    word[5] = "傳送";
    word[6] = "系統";
    int max = 6;
    Redraw(game);
    DrawRectangle(game, screen, 27, 30, 46, max * 22 + 28, 0, ColColor(game, 255), 50);
    for (int i = 0; i <= max; i++)
    {
        if (i == menu)
        {
            DrawShadowText(game, word[i], 30, 32 + 22 * i, ColColor(game, 0x64), ColColor(game, 0x66));
        }
        else
        {
            DrawShadowText(game, word[i], 30, 32 + 22 * i, ColColor(game, 0x5), ColColor(game, 0x7));
        }
    }
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
}

ActionResult MenuMedcine(GameRuntime& game)
{
    std::string str = "隊員醫療能力";
    DrawTextWithRect(game, str, 80, 30, 132, ColColor(game, 0x21), ColColor(game, 0x23));
    int menu = SelectOneTeamMember(game, 80, 65, "%4d", 46, 0);
    if (menu >= 0)
    {
        int role1 = game.state.TeamList[menu];
        str = "生命/受傷";
        DrawTextWithRect(game, str, 230, 30, -1, ColColor(game, 0x21), ColColor(game, 0x23));
        int menu2 = SelectOneTeamMember(game, 230, 65, "%4d/%4d %3d", 17, 18, 19);
        if (menu2 >= 0)
        {
            int role2 = game.state.TeamList[menu2];
            return {true, EffectMedcine(game, role1, role2) > 0 ? ActionStatus::Completed : ActionStatus::NoEffect, {}};
        }
    }
    return {true, ActionStatus::Canceled, {}};
}

ActionResult MenuMedPoison(GameRuntime& game)
{
    std::string str = "隊員解毒能力";
    DrawTextWithRect(game, str, 80, 30, 132, ColColor(game, 0x21), ColColor(game, 0x23));
    int menu = SelectOneTeamMember(game, 80, 65, "%4d", 48, 0);
    if (menu >= 0)
    {
        int role1 = game.state.TeamList[menu];
        str = "隊員中毒程度";
        DrawTextWithRect(game, str, 230, 30, 132, ColColor(game, 0x21), ColColor(game, 0x23));
        int menu2 = SelectOneTeamMember(game, 230, 65, "%4d", 20, 0);
        if (menu2 >= 0)
        {
            int role2 = game.state.TeamList[menu2];
            return {true, EffectMedPoison(game, role1, role2) > 0 ? ActionStatus::Completed : ActionStatus::NoEffect, {}};
        }
    }
    return {true, ActionStatus::Canceled, {}};
}

bool MenuItem(GameRuntime& game)
{
    int col = 14, row = 5;
    int x = 0, y = 0, atlu = 0;
    int w = col * 42 + 8;

    std::string menuString[7];
    int max_menu, xm, ym;

    switch (game.state.Where)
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
        return false;
    }

    int menu = 0;
    while (menu >= 0)
    {
        menu = CommonMenu(game, xm, ym, 87, max_menu, menu, menuString);

        int itemType = -1;
        switch (game.state.Where)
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
            return false;
        }

        if (menu == 6)
        {
            ReArrangeItem(game, 1);
            Redraw(game);
            continue;
        }

        if (menu >= 0 && menu < 6)
        {
            Redraw(game);
            RecordFreshScreen(game, 0, 0, ScreenWidth(), ScreenHeight());
            int iamount = ReadItemList(game, itemType);
            atlu = 0;
            x = 0;
            y = 0;

            // Lambda for ShowMenuItem
            auto ShowMenuItem = [&]()
            {
                int w2 = col * 42 + 8;
                LoadFreshScreen(game, 0, 0, ScreenWidth(), ScreenHeight());
                DrawRectangle(game, screen, 110, 30, w2, 25, 0, ColColor(game, 255), 50);
                DrawRectangle(game, screen, 110, 60, w2, 25, 0, ColColor(game, 255), 50);
                DrawRectangle(game, screen, 110, 90, w2, 218, 0, ColColor(game, 255), 50);
                DrawRectangle(game, screen, 110, 313, w2, 25, 0, ColColor(game, 255), 50);

                for (int i12 = 0; i12 < row; i12++)
                {
                    for (int i22 = 0; i22 < col; i22++)
                    {
                        int idx = i12 * col + i22 + atlu;
                        if (idx >= 0 && ItemList[idx] >= 0 && ItemList[idx] < game.content.MAX_ITEM_AMOUNT)
                        {
                            int num = game.state.RItemList[ItemList[idx]].Number;
                            if (num >= 0)
                            {
                                if (i12 == y && i22 == x)
                                {
                                    DrawIPic(game, num, i22 * 42 + 115, i12 * 42 + 95, 0, 0, 0, 0);
                                }
                                else
                                {
                                    DrawIPic(game, num, i22 * 42 + 115, i12 * 42 + 95, 0, 25, 0, 15);
                                }
                            }
                        }
                    }
                }

                int listnum2 = ItemList[y * col + x + atlu];
                int item2 = -1;
                if (listnum2 >= 0 && listnum2 < game.content.MAX_ITEM_AMOUNT)
                {
                    item2 = game.state.RItemList[listnum2].Number;
                }

                if (listnum2 >= 0 && listnum2 < game.content.MAX_ITEM_AMOUNT && game.state.RItemList[listnum2].Amount > 0)
                {
                    auto buf = std::format("{:5d}", game.state.RItemList[listnum2].Amount);
                    DrawEngShadowText(game, buf, 110 + w2 - 80, 32, ColColor(game, 0x64), ColColor(game, 0x66));

                    std::string itemName = cp950toutf8(game.state.Ritem[item2].Name, sizeof(game.state.Ritem[item2].Name));
                    DrawShadowText(game, itemName, 110 + w2 / 2 - (int)DrawLength(itemName) * 5, 32, ColColor(game, 0x21), ColColor(game, 0x23));

                    std::string intro = cp950toutf8(game.state.Ritem[item2].Introduction, sizeof(game.state.Ritem[item2].Introduction));
                    DrawShadowText(game, intro, 110 + w2 / 2 - (int)DrawLength(intro) * 5, 62, ColColor(game, 0x5), ColColor(game, 0x7));

                    std::string typeNames[] = { "劇情物品", "神兵寶甲", "武功秘笈", "靈丹妙藥", "傷人暗器" };
                    if (game.state.Ritem[item2].ItemType >= 0 && game.state.Ritem[item2].ItemType <= 4)
                    {
                        DrawShadowText(game, typeNames[game.state.Ritem[item2].ItemType], 117, 315, ColColor(game, 0x21), ColColor(game, 0x23));
                    }

                    if (game.state.Ritem[item2].User >= 0)
                    {
                        DrawShadowText(game, "使用人：", 207, 315, ColColor(game, 0x21), ColColor(game, 0x23));
                        std::string userName = cp950toutf8(game.state.Rrole[game.state.Ritem[item2].User].Name, sizeof(game.state.Rrole[game.state.Ritem[item2].User].Name));
                        DrawShadowText(game, userName, 297, 315, ColColor(game, 0x64), ColColor(game, 0x66));
                    }
                    if (item2 == game.content.COMPASS_ID)
                    {
                        DrawShadowText(game, "你的位置：", 207, 315, ColColor(game, 0x21), ColColor(game, 0x23));
                        buf = std::format("{:3d}, {:3d}", game.state.My, game.state.Mx);
                        DrawEngShadowText(game, buf, 317, 315, ColColor(game, 0x64), ColColor(game, 0x66));
                    }
                }

                // 显示物品属性
                if (item2 >= 0 && game.state.Ritem[item2].ItemType > 0)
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
                        if (game.state.Ritem[item2].Data[45 + i3] != 0 && i3 != 4)
                        {
                            p22[i3] = 1;
                            len22++;
                        }
                    }
                    if (game.state.Ritem[item2].ChangeMPType == 2)
                    {
                        p22[4] = 1;
                        len22++;
                    }

                    for (int i3 = 0; i3 <= 12; i3++)
                    {
                        if (game.state.Ritem[item2].Data[69 + i3] != 0 && i3 != 0)
                        {
                            p32[i3] = 1;
                            len32++;
                        }
                    }
                    if ((game.state.Ritem[item2].NeedMPType == 0 || game.state.Ritem[item2].NeedMPType == 1) && game.state.Ritem[item2].ItemType != 3)
                    {
                        p32[0] = 1;
                        len32++;
                    }

                    int rows22 = (len22 + 5) / 6;
                    int rows32 = (len32 + 5) / 6;
                    bool hasOnlyPracRole = (game.state.Ritem[item2].OnlyPracRole >= 0 && game.state.Ritem[item2].OnlyPracRole < 2032);
                    int extraRows = hasOnlyPracRole ? 1 : 0;

                    if (len22 + len32 + extraRows > 0)
                    {
                        DrawRectangle(game, screen, 110, 344, w2, 20 * (rows22 + rows32 + extraRows) + 5, 0, ColColor(game, 255), 50);
                    }

                    int i12 = 0;
                    for (int i3 = 0; i3 <= 22; i3++)
                    {
                        if (p22[i3] == 1)
                        {
                            std::string buf2;
                            if (i3 == 4)
                            {
                                switch (game.state.Ritem[item2].ChangeMPType)
                                {
                                case 0: buf2 = "    陰"; break;
                                case 1: buf2 = "    陽"; break;
                                case 2: buf2 = "  調和"; break;
                                }
                            }
                            else
                            {
                                buf2 = std::format("{:6d}", game.state.Ritem[item2].Data[45 + i3]);
                            }
                            uint32_t c1, c2;
                            if (i3 == 0 || i3 == 5)
                            {
                                c1 = ColColor(game, 0x10);
                                c2 = ColColor(game, 0x13);
                            }
                            else
                            {
                                c1 = ColColor(game, 0x64);
                                c2 = ColColor(game, 0x66);
                            }
                            DrawShadowText(game, words22[i3], 117 + (i12 % 6) * 95, i12 / 6 * 20 + 346, ColColor(game, 0x5), ColColor(game, 0x7));
                            DrawShadowText(game, buf2, 137 + (i12 % 6) * 95, i12 / 6 * 20 + 346, c1, c2);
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
                                switch (game.state.Ritem[item2].NeedMPType)
                                {
                                case 0: buf2 = "    陰"; break;
                                case 1: buf2 = "    陽"; break;
                                case 2: buf2 = "  調和"; break;
                                }
                            }
                            else
                            {
                                buf2 = std::format("{:6d}", game.state.Ritem[item2].Data[69 + i3]);
                            }
                            uint32_t c1, c2;
                            if (i3 == 1)
                            {
                                c1 = ColColor(game, 0x10);
                                c2 = ColColor(game, 0x13);
                            }
                            else
                            {
                                c1 = ColColor(game, 0x64);
                                c2 = ColColor(game, 0x66);
                            }
                            DrawShadowText(game, words32[i3], 117 + (i12 % 6) * 95, (rows22 + i12 / 6) * 20 + 346, ColColor(game, 0x50), ColColor(game, 0x4E));
                            DrawShadowText(game, buf2, 137 + (i12 % 6) * 95, (rows22 + i12 / 6) * 20 + 346, c1, c2);
                            i12++;
                        }
                    }

                    if (hasOnlyPracRole)
                    {
                        std::string roleName = cp950toutf8(game.state.Rrole[game.state.Ritem[item2].OnlyPracRole].Name, sizeof(game.state.Rrole[game.state.Ritem[item2].OnlyPracRole].Name));
                        int onlyRoleY = (rows22 + rows32) * 20 + 346;
                        DrawShadowText(game, "僅限修煉", 117, onlyRoleY, ColColor(game, 0x50), ColColor(game, 0x4E));
                        DrawShadowText(game, roleName, 207, onlyRoleY, ColColor(game, 0x64), ColColor(game, 0x66));
                    }

                    // 如果可修炼出武功，显示武功名、10级威力、攻击范围
                    if (game.state.Ritem[item2].Magic > 0 && game.state.Ritem[item2].Magic < 999)
                    {
                        int mnum = game.state.Ritem[item2].Magic;
                        std::string magicName = cp950toutf8(game.state.Rmagic[mnum].Name, sizeof(game.state.Rmagic[mnum].Name));
                        int atk10 = game.state.Rmagic[mnum].Attack[9];
                        int areaType = game.state.Rmagic[mnum].AttAreaType;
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
                        DrawRectangle(game, screen, 110, magicY, w2, 25, 0, ColColor(game, 255), 50);
                        DrawShadowText(game, "修炼", 117, magicY + 3, ColColor(game, 0x50), ColColor(game, 0x4E));
                        DrawShadowText(game, magicName, 157, magicY + 3, ColColor(game, 0x21), ColColor(game, 0x23));
                        DrawShadowText(game, "威力", 317, magicY + 3, ColColor(game, 0x5), ColColor(game, 0x7));
                        DrawShadowText(game, std::format("{}", atk10), 357, magicY + 3, ColColor(game, 0x64), ColColor(game, 0x66));
                        DrawShadowText(game, "經驗", 397, magicY + 3, ColColor(game, 0x5), ColColor(game, 0x7));
                        DrawShadowText(game, std::format("{}", game.state.Ritem[item2].NeedExp), 437, magicY + 3, ColColor(game, 0x64), ColColor(game, 0x66));
                        DrawShadowText(game, "範圍", 477, magicY + 3, ColColor(game, 0x5), ColColor(game, 0x7));
                        DrawShadowText(game, areaStr, 517, magicY + 3, ColColor(game, 0x64), ColColor(game, 0x66));
                    }
                }

                DrawItemFrame(game, x, y);
            };

            ShowMenuItem();
            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());

            auto RunItemMenu = [&]()
            {
                while (SDL_WaitEvent(&event))
                {
                    CheckBasicEvent(game);
                    switch (event.type)
                    {
                    case SDL_EVENT_KEY_DOWN:
                        if (event.key.key == SDLK_DOWN)
                        {
                            y++;
                            if (y < 0)
                            {
                                y = 0;
                            }
                            if (y >= row)
                            {
                                if (ItemList[atlu + col * row] >= 0)
                                {
                                    atlu += col;
                                }
                                y = row - 1;
                            }
                            ShowMenuItem();
                            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                        }
                        if (event.key.key == SDLK_UP)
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
                            ShowMenuItem();
                            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                        }
                        if (event.key.key == SDLK_PAGEDOWN)
                        {
                            atlu += col * row;
                            if (y < 0)
                            {
                                y = 0;
                            }
                            if (ItemList[atlu + col * row] < 0 && iamount > col * row)
                            {
                                y = y - (iamount - atlu) / col - 1 + row;
                                atlu = (iamount / col - row + 1) * col;
                                if (y >= row)
                                {
                                    y = row - 1;
                                }
                            }
                            ShowMenuItem();
                            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                        }
                        if (event.key.key == SDLK_PAGEUP)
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
                            ShowMenuItem();
                            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                        }
                        if (event.key.key == SDLK_RIGHT)
                        {
                            x++;
                            if (x >= col)
                            {
                                x = 0;
                            }
                            ShowMenuItem();
                            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                        }
                        if (event.key.key == SDLK_LEFT)
                        {
                            x--;
                            if (x < 0)
                            {
                                x = col - 1;
                            }
                            ShowMenuItem();
                            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                        }
                        break;
                    case SDL_EVENT_KEY_UP:
                        if (event.key.key == SDLK_ESCAPE)
                        {
                            return;
                        }
                        if (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)
                        {
                            int sel_idx = y * col + x + atlu;
                            if (ItemList[sel_idx] >= 0)
                            {
                                game.state.CurItem = game.state.RItemList[ItemList[sel_idx]].Number;
                                if (game.state.Where != 2 && game.state.CurItem >= 0)
                                {
                                    UseItem(game, game.state.CurItem);
                                }
                            }
                            return;
                        }
                        break;
                    case SDL_EVENT_MOUSE_BUTTON_UP:
                        if (event.button.button == SDL_BUTTON_RIGHT)
                        {
                            return;
                        }
                        if (event.button.button == SDL_BUTTON_LEFT)
                        {
                            // 手机触屏防误触: TouchWalk关闭时(防误触模式)鼠标点击无效，仅虚拟按键可操作
                            if (CellPhone != 0 && !TouchWalk) { break; }
                            int mx = (int)(event.button.x / ((float)RESOLUTIONX / ScreenWidth()));
                            int my = (int)(event.button.y / ((float)RESOLUTIONY / ScreenHeight()));
                            if (mx >= 110 && mx < 110 + w && my > 90 && my < 308)
                            {
                                int sel_idx = y * col + x + atlu;
                                if (ItemList[sel_idx] >= 0)
                                {
                                    game.state.CurItem = game.state.RItemList[ItemList[sel_idx]].Number;
                                    if (game.state.Where != 2 && game.state.CurItem >= 0)
                                    {
                                        UseItem(game, game.state.CurItem);
                                    }
                                }
                                return;
                            }
                        }
                        break;
                    case SDL_EVENT_MOUSE_WHEEL:
                        // 手机触屏防误触: TouchWalk关闭时(防误触模式)滚轮（手指滑动）无效
                        if (CellPhone != 0 && !TouchWalk) { break; }
                        if (event.wheel.y < 0)
                        {
                            y++;
                            if (y >= row)
                            {
                                if (ItemList[atlu + col * row] >= 0)
                                {
                                    atlu += col;
                                }
                                y = row - 1;
                            }
                            ShowMenuItem();
                            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                        }
                        if (event.wheel.y > 0)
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
                            ShowMenuItem();
                            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                        }
                        break;
                    case SDL_EVENT_MOUSE_MOTION:
                    {
                        // 手机触屏防误触: TouchWalk关闭时(防误触模式)鼠标移动无效
                        if (CellPhone != 0 && !TouchWalk) { break; }
                        int mx = (int)(event.motion.x / ((float)RESOLUTIONX / ScreenWidth()));
                        int my = (int)(event.motion.y / ((float)RESOLUTIONY / ScreenHeight()));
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
                                ShowMenuItem();
                                UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                            }
                        }
                        break;
                    }
                    }
                }
            };

            RunItemMenu();
        }
        Redraw(game);
        if (game.state.Where == 2)
        {
            break;
        }
        ShowMenu(game, 2);
    }
    return true;
}

int ReadItemList(GameRuntime& game, int itemType)
{
    std::fill(std::begin(ItemList), std::end(ItemList), -1);
    auto choices = InventorySlots(game.state, itemType);
    const auto count = std::min(choices.size(), std::size(ItemList) - 1);
    std::copy_n(choices.begin(), count, ItemList);
    return static_cast<int>(count);
}

void DrawItemFrame(GameRuntime& game, int x, int y)
{
    int xp = 110, yp = 60, d = 42;
    for (int i = 0; i < 40; i++)
    {
        uint8_t t = 250 - i * 3;
        uint32_t c = SDL_MapSurfaceRGB(screen, t, t, t);
        PutPixel(game, screen, x * d + 6 + i + xp, y * d + 36 + yp, c);
        PutPixel(game, screen, x * d + 6 + 39 - i + xp, y * d + 36 + 39 + yp, c);
        PutPixel(game, screen, x * d + 6 + xp, y * d + 36 + i + yp, c);
        PutPixel(game, screen, x * d + 6 + 39 + xp, y * d + 36 + 39 - i + yp, c);
    }
}

static bool ConfirmItemRequirements(GameRuntime& game, int rnum, int inum)
{
    bool result = CanEquip(game, rnum, inum);
    // 自宫确认
    if ((inum == 78 || inum == 93) && result && game.state.Rrole[rnum].Sexual != 2)
    {
        Redraw(game);
        std::string ms[] = { "取消", "繼續" };
        DrawTextWithRect(game, "是否自宮？", 80, 30, 105, ColColor(game, 7), ColColor(game, 5));
        if (CommonMenu(game, 80, 65, 45, 1, ms) == 1)
        {
            game.state.Rrole[rnum].Sexual = 2;
        }
        else
        {
            result = false;
        }
    }
    return result;
}

ActionResult UseItem(GameRuntime& game, int inum)
{
    auto eligibility = EvaluateItemUse(game, inum);
    if (!eligibility.accepted) return eligibility;
    game.state.CurItem = inum;
    Redraw(game);
    switch (game.state.Ritem[inum].ItemType)
    {
    case 0:
    {    // 剧情物品
        if (game.state.Ritem[inum].Unknown7 > 0)
        {
            CallEvent(game, game.state.Ritem[inum].Unknown7);
        }
        else if (game.state.Where == 1)
        {
            int x = game.state.Sx, y = game.state.Sy;
            switch (game.state.SFace)
            {
            case 0: x--; break;
            case 1: y++; break;
            case 2: y--; break;
            case 3: x++; break;
            }
            if (x < 0 || x >= 64 || y < 0 || y >= 64)
            {
                break;
            }
            if (game.state.SData[game.state.CurScene][3][x][y] >= 0)
            {
                game.state.CurEvent = game.state.SData[game.state.CurScene][3][x][y];
                if (game.state.DData[game.state.CurScene][game.state.CurEvent][3] >= 0)
                {
                    game.state.Cx = game.state.Sx;
                    game.state.Cy = game.state.Sy;
                    CallEvent(game, game.state.DData[game.state.CurScene][game.state.CurEvent][3]);
                }
            }
            game.state.CurEvent = -1;
        }
        break;
    }
    case 1:
    {    // 装备
        int menu = 1;
        if (game.state.Ritem[inum].User >= 0)
        {
            Redraw(game);
            std::string ms[] = { "取消", "繼續" };
            std::string str = "此物品正有人裝備，是否繼續？";
            DrawTextWithRect(game, str, 80, 30, 285, ColColor(game, 5), ColColor(game, 7));
            menu = CommonMenu(game, 80, 65, 45, 1, ms);
        }
        if (menu != 1) return {true, ActionStatus::Canceled, {}};
        if (menu == 1)
        {
            Redraw(game);
            std::string str1 = cp950toutf8(game.state.Ritem[inum].Name, sizeof(game.state.Ritem[inum].Name));
            DrawTextWithRect(game, "誰要裝備", 80, 30, (int)str1.size() * 11 + 80, ColColor(game, 0x21), ColColor(game, 0x23));
            DrawShadowText(game, str1, 160, 32, ColColor(game, 0x64), ColColor(game, 0x66));
            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            int sel = SelectOneTeamMember(game, 80, 65, "", 0, 0);
            if (sel < 0) return {true, ActionStatus::Canceled, {}};
            if (sel >= 0)
            {
                int rnum = game.state.TeamList[sel];
                int p = game.state.Ritem[inum].EquipType;
                if (p < 0 || p > 1)
                {
                    p = 0;
                }
                if (ConfirmItemRequirements(game, rnum, inum))
                {
                    if (game.state.Ritem[inum].User >= 0)
                    {
                        game.state.Rrole[game.state.Ritem[inum].User].Equip[p] = -1;
                    }
                    if (game.state.Rrole[rnum].Equip[p] >= 0)
                    {
                        game.state.Ritem[game.state.Rrole[rnum].Equip[p]].User = -1;
                    }
                    game.state.Rrole[rnum].Equip[p] = inum;
                    game.state.Ritem[inum].User = rnum;
                }
                else
                {
                    DrawTextWithRect(game, "此人不適合裝備此物品", 80, 230, 205, ColColor(game, 0x64), ColColor(game, 0x66));
                    WaitAnyKey(game);
                    Redraw(game);
                    return RejectAction("Role does not meet item requirements");
                }
            }
        }
        break;
    }
    case 2:
    {    // 秘笈
        int menu = 1;
        if (game.state.Ritem[inum].User >= 0)
        {
            Redraw(game);
            std::string ms[] = { "取消", "繼續" };
            DrawTextWithRect(game, "此秘笈正有人修煉，是否繼續？", 80, 30, 285, ColColor(game, 5), ColColor(game, 7));
            menu = CommonMenu(game, 80, 65, 45, 1, ms);
        }
        if (menu != 1) return {true, ActionStatus::Canceled, {}};
        if (menu == 1)
        {
            Redraw(game);
            std::string str1 = cp950toutf8(game.state.Ritem[inum].Name, sizeof(game.state.Ritem[inum].Name));
            DrawTextWithRect(game, "誰要修煉", 80, 30, (int)str1.size() * 11 + 80, ColColor(game, 0x21), ColColor(game, 0x23));
            DrawShadowText(game, str1, 160, 32, ColColor(game, 0x64), ColColor(game, 0x66));
            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            int sel = SelectOneTeamMember(game, 80, 65, "", 0, 0);
            if (sel < 0) return {true, ActionStatus::Canceled, {}};
            if (sel >= 0)
            {
                int rnum = game.state.TeamList[sel];
                if (ConfirmItemRequirements(game, rnum, inum))
                {
                    if (game.state.Ritem[inum].User >= 0)
                    {
                        game.state.Rrole[game.state.Ritem[inum].User].PracticeBook = -1;
                    }
                    if (game.state.Rrole[rnum].PracticeBook >= 0)
                    {
                        game.state.Ritem[game.state.Rrole[rnum].PracticeBook].User = -1;
                    }
                    game.state.Rrole[rnum].PracticeBook = inum;
                    game.state.Ritem[inum].User = rnum;
                }
                else
                {
                    DrawTextWithRect(game, "此人不適合修煉此秘笈", 80, 230, 205, ColColor(game, 0x64), ColColor(game, 0x66));
                    WaitAnyKey(game);
                    Redraw(game);
                    return RejectAction("Role does not meet item requirements");
                }
            }
        }
        break;
    }
    case 3:
    {    // 药品
        int sel = -1;
        if (game.state.Where != 2)
        {
            std::string str1 = cp950toutf8(game.state.Ritem[inum].Name, sizeof(game.state.Ritem[inum].Name));
            DrawTextWithRect(game, "誰要服用", 80, 30, (int)str1.size() * 11 + 80, ColColor(game, 0x21), ColColor(game, 0x23));
            DrawShadowText(game, str1, 160, 32, ColColor(game, 0x64), ColColor(game, 0x66));
            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            sel = SelectOneTeamMember(game, 80, 65, "", 0, 0);
        }
        if (sel < 0) return {true, ActionStatus::Canceled, {}};
        if (sel >= 0)
        {
            Redraw(game);
            int rnum2 = game.state.TeamList[sel];
            EatOneItem(game, rnum2, inum);
            instruct_32(game, inum, -1);
            WaitAnyKey(game);
        }
        break;
    }
    case 4: return {true, ActionStatus::NoEffect, "Hidden weapons require battle"};    // 暗器
    }
    return {};
}



void MenuLeave(GameRuntime& game)
{
    std::string str = mods::Active(game).partySelectionPrompt();
    DrawTextWithRect(game, str, 80, 30, 132, ColColor(game, 0x21), ColColor(game, 0x23));
    int menu = SelectOneTeamMember(game, 80, 65, "%3d", 15, 0);
    if (menu >= 0)
    {
        DismissPartyMember(game, game.state.TeamList[menu]);
    }
    Redraw(game);
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
}

void MenuStatus(GameRuntime& game)
{
    Redraw(game);
    RecordFreshScreen(game, 0, 0, ScreenWidth(), ScreenHeight());
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());

    if (game.state.Where == 2)
    {
        CalCanSelect(game, 0, 0, 32);
        for (int i = 0; i < 64; i++)
        {
            for (int j = 0; j < 64; j++)
            {
                if (game.state.BField[2][i][j] >= 0)
                {
                    game.state.BField[3][i][j] = 0;
                }
            }
        }
        if (SelectAim(game, 0, 32, 0, 0))
        {
            if (game.state.BField[2][game.state.Ax][game.state.Ay] >= 0 && game.state.BField[2][game.state.Ax][game.state.Ay] < game.state.BRoleAmount)
            {
                ShowStatus(game, game.state.Brole[game.state.BField[2][game.state.Ax][game.state.Ay]].rnum);
                UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                WaitAnyKey(game);
            }
        }
    }
    else
    {
        std::string str = "查看隊員狀態";
        DrawTextWithRect(game, str, 10, 30, 132, ColColor(game, 0x21), ColColor(game, 0x23));
        std::string menuStr[6];
        int Amount = 0;
        for (int i = 0; i < 6; i++)
        {
            if (game.state.TeamList[i] >= 0)
            {
                menuStr[i] = cp950toutf8(game.state.Rrole[game.state.TeamList[i]].Name, sizeof(game.state.Rrole[game.state.TeamList[i]].Name));
                Amount++;
            }
        }
        CommonMenu(game, 10, 65, 85, Amount - 1, 0, menuStr, ShowStatusByTeam);
    }
    Redraw(game);
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
}

void ShowStatusByTeam(GameRuntime& game, int tnum)
{
    if (tnum < 0 || tnum >= 6)
    {
        return;
    }
    if (game.state.TeamList[tnum] >= 0)
    {
        ShowStatus(game, game.state.TeamList[tnum]);
    }
}

void ShowStatus(GameRuntime& game, int rnum)
{
    ShowStatus(game, rnum, 97, 65);
}

void ShowStatus(GameRuntime& game, int rnum, int x, int y)
{
    if (HasLegacyFrontend(game))
    {
        return;
    }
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

    mods::Active(game).customizeStatusLabels(strs);

    if (game.state.Where <= 2)
    {
        LoadFreshScreen(game, 0, 0, ScreenWidth(), ScreenHeight());
    }

    DrawRectangle(game, screen, x, y, 545, 315, 0, ColColor(game, 255), 50);

    DrawHeadPic(game, game.state.Rrole[rnum].HeadNum, x + 60, y + 80);
    std::string Name = cp950toutf8(game.state.Rrole[rnum].Name, sizeof(game.state.Rrole[rnum].Name));
    DrawShadowText(game, Name, x + 88 - DrawLength(Name) * 5, y + 85, ColColor(game, 0x66), ColColor(game, 0x63));

    for (int i = 0; i <= 5; i++)
    {
        DrawShadowText(game, strs[i], x + 10, y + 110 + 21 * i, ColColor(game, 0x21), ColColor(game, 0x23));
    }
    for (int i = 6; i <= 16; i++)
    {
        DrawShadowText(game, strs[i], x + 170, y + 5 + 21 * (i - 6), ColColor(game, 0x64), ColColor(game, 0x66));
    }
    DrawShadowText(game, strs[19], x + 335, y + 5, ColColor(game, 0x21), ColColor(game, 0x23));

    int addatk = 0, adddef = 0, addspeed = 0;
    if (game.state.Rrole[rnum].Equip[0] >= 0)
    {
        addatk += game.state.Ritem[game.state.Rrole[rnum].Equip[0]].AddAttack;
        adddef += game.state.Ritem[game.state.Rrole[rnum].Equip[0]].AddDefence;
        addspeed += game.state.Ritem[game.state.Rrole[rnum].Equip[0]].AddSpeed;
    }
    if (game.state.Rrole[rnum].Equip[1] >= 0)
    {
        addatk += game.state.Ritem[game.state.Rrole[rnum].Equip[1]].AddAttack;
        adddef += game.state.Ritem[game.state.Rrole[rnum].Equip[1]].AddDefence;
        addspeed += game.state.Ritem[game.state.Rrole[rnum].Equip[1]].AddSpeed;
    }

    std::string buf;
    // 右列属性值
    buf = std::format("{:4d}", game.state.Rrole[rnum].Attack + addatk);
    DrawEngShadowText(game, buf, x + 260, y + 5 + 21 * 0, ColColor(game, 0x5), ColColor(game, 0x7));
    buf = std::format("{:4d}", game.state.Rrole[rnum].Defence + adddef);
    DrawEngShadowText(game, buf, x + 260, y + 5 + 21 * 1, ColColor(game, 0x5), ColColor(game, 0x7));
    buf = std::format("{:4d}", game.state.Rrole[rnum].Speed + addspeed);
    DrawEngShadowText(game, buf, x + 260, y + 5 + 21 * 2, ColColor(game, 0x5), ColColor(game, 0x7));
    // 医疗~暗器
    int pdata[] = { 43, 45, 44, 46, 47, 48, 50, 51, 52, 53, 54 };
    for (int i = 0; i < 11; i++)
    {
        if (i < 3)
        {
            continue;    // 攻防轻功已画
        }
        buf = std::format("{:4d}", game.state.Rrole[rnum].Data[pdata[i]]);
        DrawEngShadowText(game, buf, x + 260, y + 5 + 21 * i, ColColor(game, 0x5), ColColor(game, 0x7));
    }

    // 左列属性值
    buf = std::format("{:4d}", game.state.Rrole[rnum].Level);
    DrawEngShadowText(game, buf, x + 90, y + 110, ColColor(game, 0x5), ColColor(game, 0x7));

    // 生命 - 受伤程度影响CurrentHP颜色
    uint32_t color1, color2;
    if (game.state.Rrole[rnum].Hurt >= 67)
    {
        color1 = ColColor(game, 0x14);
        color2 = ColColor(game, 0x16);
    }
    else if (game.state.Rrole[rnum].Hurt >= 34)
    {
        color1 = ColColor(game, 0xE);
        color2 = ColColor(game, 0x10);
    }
    else
    {
        color1 = ColColor(game, 0x7);
        color2 = ColColor(game, 0x5);
    }
    buf = std::format("{:4d}", game.state.Rrole[rnum].CurrentHP);
    DrawEngShadowText(game, buf, x + 60, y + 131, color1, color2);
    DrawEngShadowText(game, "/", x + 100, y + 131, ColColor(game, 0x64), ColColor(game, 0x66));
    // MaxHP - 中毒程度影响颜色
    if (game.state.Rrole[rnum].Poison >= 67)
    {
        color1 = ColColor(game, 0x35);
        color2 = ColColor(game, 0x37);
    }
    else if (game.state.Rrole[rnum].Poison >= 34)
    {
        color1 = ColColor(game, 0x30);
        color2 = ColColor(game, 0x32);
    }
    else
    {
        color1 = ColColor(game, 0x21);
        color2 = ColColor(game, 0x23);
    }
    buf = std::format("{:4d}", game.state.Rrole[rnum].MaxHP);
    DrawEngShadowText(game, buf, x + 110, y + 131, color1, color2);

    // 内力 - 依据内力性质使用颜色
    if (game.state.Rrole[rnum].MPType == 0)
    {
        color1 = ColColor(game, 0x50);
        color2 = ColColor(game, 0x4E);
    }
    else if (game.state.Rrole[rnum].MPType == 1)
    {
        color1 = ColColor(game, 0x5);
        color2 = ColColor(game, 0x7);
    }
    else
    {
        color1 = ColColor(game, 0x64);
        color2 = ColColor(game, 0x66);
    }
    buf = std::format("{:4d}/{:4d}", game.state.Rrole[rnum].CurrentMP, game.state.Rrole[rnum].MaxMP);
    DrawEngShadowText(game, buf, x + 60, y + 152, color1, color2);

    // 体力/上限
    buf = std::format("{:4d}/{:4d}", game.state.Rrole[rnum].PhyPower, game.content.MAX_PHYSICAL_POWER);
    DrawEngShadowText(game, buf, x + 60, y + 173, ColColor(game, 0x5), ColColor(game, 0x7));

    // 经验
    buf = std::format("{:5d}", (uint16_t)game.state.Rrole[rnum].Exp);
    DrawEngShadowText(game, buf, x + 100, y + 194, ColColor(game, 0x5), ColColor(game, 0x7));
    // 升级所需经验
    if (NextLevelExperience(game, game.state.Rrole[rnum]) >= 0)
    {
        buf = std::format("{:5d}", NextLevelExperience(game, game.state.Rrole[rnum]));
    }
    else
    {
        buf = "    -";
    }
    DrawEngShadowText(game, buf, x + 100, y + 215, ColColor(game, 0x5), ColColor(game, 0x7));

    // 武功列表
    for (int i = 0; i < 10; i++)
    {
        if (game.state.Rrole[rnum].Magic[i] > 0 && game.state.Rrole[rnum].Magic[i] < 999)
        {
            int mnum = game.state.Rrole[rnum].Magic[i];
            int levelIdx = game.state.Rrole[rnum].MagLevel[i] / 100;    // 0-based index
            std::string mname = cp950toutf8(game.state.Rmagic[mnum].Name, sizeof(game.state.Rmagic[mnum].Name));
            DrawShadowText(game, mname, x + 335, y + 26 + 21 * i, ColColor(game, 0x5), ColColor(game, 0x7));
            buf = std::format("{:2d}", levelIdx + 1);
            DrawEngShadowText(game, buf, x + 462, y + 26 + 21 * i, ColColor(game, 0x64), ColColor(game, 0x66));
            int curPower = game.state.Rmagic[mnum].Attack[levelIdx];
            buf = std::format("{:4d}", curPower);
            DrawEngShadowText(game, buf, x + 482, y + 26 + 21 * i, ColColor(game, 0x5), ColColor(game, 0x7));
            int areaType = game.state.Rmagic[mnum].AttAreaType;
            const char* areaStr = (areaType == 0) ? "點" : (areaType == 1) ? "線" :
                (areaType == 2)                                            ? "十" :
                (areaType == 3)                                            ? "面" :
                                                                             "?";
            DrawShadowText(game, areaStr, x + 522, y + 26 + 21 * i, ColColor(game, 0x50), ColColor(game, 0x4E));
        }
    }

    // 装备物品 / 修炼物品
    DrawShadowText(game, strs[17], x + 170, y + 240, ColColor(game, 0x21), ColColor(game, 0x23));
    DrawShadowText(game, strs[18], x + 335, y + 240, ColColor(game, 0x21), ColColor(game, 0x23));
    if (game.state.Rrole[rnum].Equip[0] >= 0)
    {
        DrawBig5ShadowText(game, game.state.Ritem[game.state.Rrole[rnum].Equip[0]].Name, x + 180, y + 261, ColColor(game, 0x5), ColColor(game, 0x7));
    }
    if (game.state.Rrole[rnum].Equip[1] >= 0)
    {
        DrawBig5ShadowText(game, game.state.Ritem[game.state.Rrole[rnum].Equip[1]].Name, x + 180, y + 282, ColColor(game, 0x5), ColColor(game, 0x7));
    }

    // 修炼秘笈
    if (game.state.Rrole[rnum].PracticeBook >= 0)
    {
        int mlevel = 1;
        int magicnum = game.state.Ritem[game.state.Rrole[rnum].PracticeBook].Magic;
        if (magicnum > 0)
        {
            for (int i = 0; i < 10; i++)
            {
                if (game.state.Rrole[rnum].Magic[i] == magicnum)
                {
                    mlevel = game.state.Rrole[rnum].MagLevel[i] / 100 + 1;
                    break;
                }
            }
        }
        int needexp = mlevel * game.state.Ritem[game.state.Rrole[rnum].PracticeBook].NeedExp * (7 - game.state.Rrole[rnum].Aptitude / 15);
        DrawBig5ShadowText(game, game.state.Ritem[game.state.Rrole[rnum].PracticeBook].Name, x + 345, y + 261, ColColor(game, 0x5), ColColor(game, 0x7));
        if (mlevel == 10)
        {
            buf = std::format("{:5d}/=", (uint16_t)game.state.Rrole[rnum].ExpForBook);
        }
        else
        {
            buf = std::format("{:5d}/{:5d}", (uint16_t)game.state.Rrole[rnum].ExpForBook, needexp);
        }
        DrawEngShadowText(game, buf, x + 352, y + 282, ColColor(game, 0x64), ColColor(game, 0x66));
    }

    // 隐藏属性右侧小框
    {
        int hx = x + 550;
        int hy = y;
        DrawRectangle(game, screen, hx, hy, 140, 292, 0, ColColor(game, 255), 50);
        DrawShadowText(game, "隱藏屬性", hx + 5, hy + 5, ColColor(game, 0x21), ColColor(game, 0x23));

        struct
        {
            const char* label;
            int val;
            uint32_t c1;
            uint32_t c2;
        } hiddenAttrs[] = {
            { "序號", rnum, ColColor(game, 0x64), ColColor(game, 0x66) },
            { "受傷", game.state.Rrole[rnum].Hurt, ColColor(game, 0x10), ColColor(game, 0x13) },
            { "中毒", game.state.Rrole[rnum].Poison, ColColor(game, 0x35), ColColor(game, 0x37) },
            { "抗毒", game.state.Rrole[rnum].DefPoi, ColColor(game, 0x5), ColColor(game, 0x7) },
            { "攻擊帶毒", game.state.Rrole[rnum].AttPoi, ColColor(game, 0x35), ColColor(game, 0x37) },
            { "資質", game.state.Rrole[rnum].Aptitude, ColColor(game, 0x64), ColColor(game, 0x66) },
            { "學識", game.state.Rrole[rnum].Knowledge, ColColor(game, 0x64), ColColor(game, 0x66) },
            { "體質", game.state.Rrole[rnum].IncLife, ColColor(game, 0x64), ColColor(game, 0x66) },
            { "左右互博", game.state.Rrole[rnum].AttTwice, ColColor(game, 0x64), ColColor(game, 0x66) },
            { "道德", game.state.Rrole[rnum].Ethics, ColColor(game, 0x21), ColColor(game, 0x23) },
            { "聲望", game.state.Rrole[rnum].Repute, ColColor(game, 0x21), ColColor(game, 0x23) },
        };

        constexpr int hiddenAttrCount = sizeof(hiddenAttrs) / sizeof(hiddenAttrs[0]);
        for (int i = 0; i < hiddenAttrCount; i++)
        {
            DrawShadowText(game, hiddenAttrs[i].label, hx + 5, hy + 30 + 21 * i, ColColor(game, 0x64), ColColor(game, 0x66));
            buf = std::format("{:4d}", hiddenAttrs[i].val);
            DrawEngShadowText(game, buf, hx + 80, hy + 30 + 21 * i, hiddenAttrs[i].c1, hiddenAttrs[i].c2);
        }

        const char* sexText = "男";
        if (game.state.Rrole[rnum].Sexual == 1)
        {
            sexText = "女";
        }
        else if (game.state.Rrole[rnum].Sexual == 2)
        {
            sexText = "太監";
        }
        int sexRow = hiddenAttrCount;
        DrawShadowText(game, "性別", hx + 5, hy + 30 + 21 * sexRow, ColColor(game, 0x64), ColColor(game, 0x66));
        buf = sexText;
        DrawShadowText(game, buf, hx + 120 - DrawLength(buf) * 10, hy + 30 + 21 * sexRow, ColColor(game, 0x64), ColColor(game, 0x66));
    }

    UpdateScreen(game, screen, x, y, 695, 316);
}

void ShowSimpleStatus(GameRuntime& game, int rnum, int x, int y)
{
    if (HasLegacyFrontend(game))
    {
        return;
    }
    // 匹配Pascal版简易状态显示
    std::string strs[4] = { "等級", "生命", "內力", "體力" };

    DrawRectangle(game, screen, x, y, 145, 173, 0, ColColor(game, 255), 50);
    DrawHeadPic(game, game.state.Rrole[rnum].HeadNum, x + 50, y + 63);
    std::string Name = cp950toutf8(game.state.Rrole[rnum].Name, sizeof(game.state.Rrole[rnum].Name));
    DrawShadowText(game, Name, x + 80 - DrawLength(Name) * 5, y + 65, ColColor(game, 0x64), ColColor(game, 0x66));
    for (int i = 0; i <= 3; i++)
    {
        DrawShadowText(game, strs[i], x + 3, y + 86 + 21 * i, ColColor(game, 0x21), ColColor(game, 0x23));
    }

    std::string buf;
    buf = std::format("{:9d}", game.state.Rrole[rnum].Level);
    DrawEngShadowText(game, buf, x + 50, y + 86, ColColor(game, 0x5), ColColor(game, 0x7));

    // HP颜色: 轻伤黄, 重伤红, 正常白
    uint32_t c1, c2;
    if (game.state.Rrole[rnum].Hurt >= 67)
    {
        c1 = ColColor(game, 0x14);
        c2 = ColColor(game, 0x16);
    }
    else if (game.state.Rrole[rnum].Hurt >= 34)
    {
        c1 = ColColor(game, 0xE);
        c2 = ColColor(game, 0x10);
    }
    else
    {
        c1 = ColColor(game, 0x5);
        c2 = ColColor(game, 0x7);
    }
    buf = std::format("{:4d}", game.state.Rrole[rnum].CurrentHP);
    DrawEngShadowText(game, buf, x + 50, y + 107, c1, c2);
    DrawEngShadowText(game, "/", x + 90, y + 107, ColColor(game, 0x64), ColColor(game, 0x66));
    // MaxHP颜色: 中毒绿, 重毒暗绿, 正常暗
    if (game.state.Rrole[rnum].Poison >= 67)
    {
        c1 = ColColor(game, 0x35);
        c2 = ColColor(game, 0x37);
    }
    else if (game.state.Rrole[rnum].Poison >= 34)
    {
        c1 = ColColor(game, 0x30);
        c2 = ColColor(game, 0x32);
    }
    else
    {
        c1 = ColColor(game, 0x21);
        c2 = ColColor(game, 0x23);
    }
    buf = std::format("{:4d}", game.state.Rrole[rnum].MaxHP);
    DrawEngShadowText(game, buf, x + 100, y + 107, c1, c2);

    // MP颜色: 内力属性
    if (game.state.Rrole[rnum].MPType == 0)
    {
        c1 = ColColor(game, 0x50);
        c2 = ColColor(game, 0x4E);
    }
    else if (game.state.Rrole[rnum].MPType == 1)
    {
        c1 = ColColor(game, 0x5);
        c2 = ColColor(game, 0x7);
    }
    else
    {
        c1 = ColColor(game, 0x64);
        c2 = ColColor(game, 0x66);
    }
    buf = std::format("{:4d}/{:4d}", game.state.Rrole[rnum].CurrentMP, game.state.Rrole[rnum].MaxMP);
    DrawEngShadowText(game, buf, x + 50, y + 128, c1, c2);

    buf = std::format("{:9d}", game.state.Rrole[rnum].PhyPower);
    DrawEngShadowText(game, buf, x + 50, y + 149, ColColor(game, 0x5), ColColor(game, 0x7));
}

int MenuSystem(GameRuntime& game)
{
    std::string word[4];
    word[0] = "讀取";
    word[1] = "存檔";
    word[2] = "設置";
    word[3] = "離開";
    int i = 0;
    while (i >= 0)
    {
        i = CommonMenu(game, 80, 30, 46, 3, i, word);
        switch (i)
        {
        case 0: MenuLoad(game); break;
        case 1: MenuSave(game); break;
        case 2: MenuSettings(game); break;
        case 3: MenuQuit(game); break;
        }
        if (game.state.Where == 3)
        {
            break;
        }
        Redraw(game);
        ShowMenu(game, 6);
        UpdateScreen(game, screen, 133, 0, ScreenWidth() - 133, ScreenHeight());
    }
    return i;
}

static std::string GetFileDateStr(const std::string& filename)
{
    auto t = filefunc::getFileTime(filename);
    return t.empty() ? "-------------------" : t;
}

void MenuLoad(GameRuntime& game)
{
    const char* names[] = { "進度一", "進度二", "進度三", "進度四", "進度五",
        "進度六", "進度七", "進度八", "進度九", "進度十", "自動檔" };
    int nowwhere = game.state.Where;
    std::string menuStr[11];
    for (int i = 0; i < 11; i++)
    {
        std::string filename = game.content.AppPath + "save/r" + std::to_string(i + 1) + ".grp";
        menuStr[i] = std::string(names[i]) + " " + GetFileDateStr(filename);
    }
    int sel = CommonMenu(game, 133, 30, 267, 10, menuStr);
    if (sel >= 0)
    {
        LoadR(game, sel + 1);
        if (game.state.Where == 1)
        {
            InitialScene(game);
        }
        Redraw(game);
        if (nowwhere == 1)
        {
            ShowSceneName(game, game.state.CurScene);
        }
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    }
    ShowMenu(game, 6);
}

int MenuLoadAtBeginning(GameRuntime& game)
{
    const char* names[] = { "載入進度一", "載入進度二", "載入進度三", "載入進度四", "載入進度五",
        "載入進度六", "載入進度七", "載入進度八", "載入進度九", "載入進度十", "載入自動檔" };
    Redraw(game);
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    std::string menuStr[11];
    for (int i = 0; i < 11; i++)
    {
        std::string filename = game.content.AppPath + "save/r" + std::to_string(i + 1) + ".grp";
        menuStr[i] = std::string(names[i]) + " " + GetFileDateStr(filename);
    }
    int sel = CommonMenu(game, CENTER_X - 150, CENTER_Y - 100, 307, 10, menuStr);
    if (sel >= 0)
    {
        LoadR(game, sel + 1);
        instruct_14(game);
    }
    return sel;
}

void MenuSave(GameRuntime& game)
{
    const char* names[] = { "進度一", "進度二", "進度三", "進度四", "進度五",
        "進度六", "進度七", "進度八", "進度九", "進度十" };
    std::string menuStr[10];
    for (int i = 0; i < 10; i++)
    {
        std::string filename = game.content.AppPath + "save/r" + std::to_string(i + 1) + ".grp";
        menuStr[i] = std::string(names[i]) + " " + GetFileDateStr(filename);
    }
    int sel = CommonMenu(game, 133, 30, 267, 9, menuStr);
    if (sel >= 0)
    {
        SaveR(game, sel + 1);
    }
    ShowMenu(game, 6);
}

void MenuQuit(GameRuntime& game)
{
    std::string menuStr[2];
    menuStr[0] = "取消";
    menuStr[1] = "確認";
    int menu = CommonMenu(game, 133, 30, 45, 1, menuStr);
    if (menu == 1)
    {
        game.state.Where = 3;
        return;
    }
}

// ---- 使用物品效果 ----

int EffectMedcine(GameRuntime& game, int role1, int role2)
{
    int injury = game.state.Rrole[role2].Hurt;
    int addlife = BattleRules(game).heal(game, game.state.Rrole[role1], game.state.Rrole[role2]);
    int minushurt = injury - game.state.Rrole[role2].Hurt;

    if (game.state.Where != 2)
    {
        Redraw(game);
        DrawRectangle(game, screen, 115, 98, 155, 76, 0, ColColor(game, 255), 30);
        DrawBig5ShadowText(game, game.state.Rrole[role2].Name, 120, 100, ColColor(game, 0x21), ColColor(game, 0x23));
        DrawShadowText(game, "增加生命", 120, 125, ColColor(game, 0x05), ColColor(game, 0x07));
        auto buf = std::format("{:4d}", addlife);
        DrawEngShadowText(game, buf, 220, 125, ColColor(game, 0x64), ColColor(game, 0x66));
        DrawShadowText(game, "減少受傷", 120, 150, ColColor(game, 0x05), ColColor(game, 0x07));
        buf = std::format("{:4d}", minushurt);
        DrawEngShadowText(game, buf, 220, 150, ColColor(game, 0x64), ColColor(game, 0x66));
        ShowSimpleStatus(game, role2, 350, 50);
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
        WaitAnyKey(game);
        Redraw(game);
    }
    return addlife;
}

int EffectMedPoison(GameRuntime& game, int role1, int role2)
{
    int minuspoi = BattleRules(game).detox(game, game.state.Rrole[role1], game.state.Rrole[role2]);

    if (game.state.Where != 2)
    {
        Redraw(game);
        DrawRectangle(game, screen, 115, 98, 155, 51, 0, ColColor(game, 255), 30);
        DrawShadowText(game, "減少中毒", 120, 125, ColColor(game, 0x05), ColColor(game, 0x07));
        DrawBig5ShadowText(game, game.state.Rrole[role2].Name, 120, 100, ColColor(game, 0x21), ColColor(game, 0x23));
        auto buf = std::format("{:4d}", minuspoi);
        DrawEngShadowText(game, buf, 220, 125, ColColor(game, 0x64), ColColor(game, 0x66));
        ShowSimpleStatus(game, role2, 350, 50);
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
        WaitAnyKey(game);
        Redraw(game);
    }
    return minuspoi;
}

int EatOneItem(GameRuntime& game, int rnum, int inum, int times, int display)
{
    if (HasLegacyFrontend(game))
    {
        display = 0;
    }
    if (inum < 0 || inum >= 725)
    {
        return 0;
    }

    // 24个属性的角色Data索引映射 (与Pascal一致)
    const auto& rolelist = ItemEffectRoleFields;
    int addvalue[24] = { };
    for (int i = 0; i <= 22; i++)
    {
        if (i != 4 && i != 21)
        {
            addvalue[i] = game.state.Ritem[inum].Data[45 + i] * times;
        }
        else
        {
            addvalue[i] = game.state.Ritem[inum].Data[45 + i];
        }
    }
    // 减少受伤
    addvalue[23] = -(addvalue[0] / game.content.LIFE_HURT);
    if (-addvalue[23] > game.state.Rrole[rnum].Data[19])
    {
        addvalue[23] = -game.state.Rrole[rnum].Data[19];
    }

    // 增加生命、内力最大值的上限处理
    if (addvalue[1] + game.state.Rrole[rnum].Data[18] > game.content.MAX_HP)
    {
        addvalue[1] = game.content.MAX_HP - game.state.Rrole[rnum].Data[18];
    }
    if (addvalue[6] + game.state.Rrole[rnum].Data[42] > game.content.MAX_MP)
    {
        addvalue[6] = game.content.MAX_MP - game.state.Rrole[rnum].Data[42];
    }
    if (addvalue[1] + game.state.Rrole[rnum].Data[18] < 0)
    {
        addvalue[1] = -game.state.Rrole[rnum].Data[18];
    }
    if (addvalue[6] + game.state.Rrole[rnum].Data[42] < 0)
    {
        addvalue[6] = -game.state.Rrole[rnum].Data[42];
    }

    // 属性上限检查 (索引7-22)
    for (int i = 7; i <= 22; i++)
    {
        if (addvalue[i] != 0)
        {
            int idx = rolelist[i] - 43;    // MaxProList以43为偏移
            if (idx >= 0 && idx < 16)
            {
                if (addvalue[i] + game.state.Rrole[rnum].Data[rolelist[i]] > game.content.MaxProList[idx])
                {
                    addvalue[i] = game.content.MaxProList[idx] - game.state.Rrole[rnum].Data[rolelist[i]];
                }
            }
            if (addvalue[i] + game.state.Rrole[rnum].Data[rolelist[i]] < 0)
            {
                addvalue[i] = -game.state.Rrole[rnum].Data[rolelist[i]];
            }
        }
    }
    // 生命不能超过最大值
    if (addvalue[0] + game.state.Rrole[rnum].Data[17] > addvalue[1] + game.state.Rrole[rnum].Data[18])
    {
        addvalue[0] = addvalue[1] + game.state.Rrole[rnum].Data[18] - game.state.Rrole[rnum].Data[17];
    }
    // 中毒不能小于0
    if (addvalue[2] + game.state.Rrole[rnum].Data[20] < 0)
    {
        addvalue[2] = -game.state.Rrole[rnum].Data[20];
    }
    // 体力不能超过上限
    if (addvalue[3] + game.state.Rrole[rnum].Data[21] > game.content.MAX_PHYSICAL_POWER)
    {
        addvalue[3] = game.content.MAX_PHYSICAL_POWER - game.state.Rrole[rnum].Data[21];
    }
    // 内力不能超过最大值
    if (addvalue[5] + game.state.Rrole[rnum].Data[41] > addvalue[6] + game.state.Rrole[rnum].Data[42])
    {
        addvalue[5] = addvalue[6] + game.state.Rrole[rnum].Data[42] - game.state.Rrole[rnum].Data[41];
    }

    // 统计有效属性个数
    int p = 0;
    for (int i = 0; i <= 23; i++)
    {
        if (i != 4 && i != 21 && addvalue[i] != 0)
        {
            p++;
        }
    }
    // 内力属性
    if (addvalue[4] == 2 && game.state.Rrole[rnum].Data[40] != 2)
    {
        p++;
    }
    // 左右互搏
    if (addvalue[21] == 1 && game.state.Rrole[rnum].Data[58] != 1)
    {
        p++;
    }

    // 计算实际使用次数 (修炼物品)
    int Result;
    if (game.state.Ritem[inum].ItemType == 2 && game.state.Ritem[inum].Magic <= 0)
    {
        Result = 0;
        for (int i = 0; i <= 22; i++)
        {
            if (game.state.Ritem[inum].Data[45 + i] != 0 && i != 4 && i != 21)
            {
                int v = (addvalue[i] == 0) ? 0 : (int)ceil(fabs((double)addvalue[i] / game.state.Ritem[inum].Data[45 + i]));
                if (v > Result)
                {
                    Result = v;
                }
            }
        }
        Result = std::min(times, Result);
        if (p == 0)
        {
            Result = 0;
        }
    }
    else
    {
        Result = times;
    }

    std::array<bool, 24> changed{};
    for (int i = 0; i <= 23; ++i)
    {
        auto& value = game.state.Rrole[rnum].Data[rolelist[i]];
        if (i == 4 || i == 21)
        {
            int target = i == 4 ? 2 : 1;
            changed[i] = addvalue[i] == target && value != target;
            if (changed[i]) value = target;
        }
        else
        {
            changed[i] = addvalue[i] != 0;
            value += addvalue[i];
        }
    }

    if (display != 0)
    {
        // 属性名称
        std::string word[24] = {
            "增加生命",
            "增加生命最大值",
            "中毒程度",
            "增加體力",
            "內力門路陰陽合一",
            "增加內力",
            "增加內力最大值",
            "增加攻擊力",
            "增加輕功",
            "增加防禦力",
            "增加醫療能力",
            "增加用毒能力",
            "增加解毒能力",
            "增加抗毒能力",
            "增加拳掌能力",
            "增加御劍能力",
            "增加耍刀能力",
            "增加特殊兵器",
            "增加暗器技巧",
            "增加武學常識",
            "增加品德指數",
            "習得左右互搏",
            "增加攻擊帶毒",
            "受傷程度"
        };

        // 显示"服用"或"練成N次"
        std::string itemName = cp950toutf8(game.state.Ritem[inum].Name, sizeof(game.state.Ritem[inum].Name));
        int nameW = 100 + DrawLength(itemName) * 10;
        DrawRectangle(game, screen, 100, 70, nameW, 25, 0, ColColor(game, 255), 50);
        std::string headerStr;
        if (game.state.Ritem[inum].ItemType == 2)
        {
            headerStr = std::format("練成{}次", Result);
        }
        else
        {
            headerStr = "服用";
        }
        DrawShadowText(game, headerStr, 103, 72, ColColor(game, 0x21), ColColor(game, 0x23));
        DrawBig5ShadowText(game, game.state.Ritem[inum].Name, 193, 72, ColColor(game, 0x64), ColColor(game, 0x66));

        // 绘制属性面板
        int l, twoline, x2;
        if (p < 11)
        {
            l = p;
            twoline = 0;
            DrawRectangle(game, screen, 100, 100, 200, 22 * l + 25, 0, ColColor(game, 0xFF), 50);
        }
        else
        {
            l = p / 2 + p % 2;
            twoline = 1;
            DrawRectangle(game, screen, 20, 100, 400, 22 * l + 25, 0, ColColor(game, 0xFF), 50);
        }
        if (twoline == 0)
        {
            x2 = 83;
        }
        else
        {
            x2 = 3;
        }
        DrawBig5ShadowText(game, (const char*)&game.state.Rrole[rnum].Data[4], x2 + 20, 102, ColColor(game, 0x21), ColColor(game, 0x23));
        if (p == 0)
        {
            DrawShadowText(game, "未增加屬性", 183, 102, ColColor(game, 5), ColColor(game, 7));
        }

        // 显示已应用的属性变化
        p = 0;
        for (int i = 0; i <= 23; i++)
        {
            int xoff, yoff;
            if (twoline == 0)
            {
                xoff = 0;
                yoff = 0;
            }
            else
            {
                if (p < l)
                {
                    xoff = -80;
                    yoff = 0;
                }
                else
                {
                    xoff = 120;
                    yoff = -l * 22;
                }
            }
            if (i != 4 && i != 21 && addvalue[i] != 0)
            {
                DrawShadowText(game, word[i], 103 + xoff, 124 + yoff + p * 22, ColColor(game, 5), ColColor(game, 7));
                auto vbuf = std::format("{:4d}", addvalue[i]);
                DrawEngShadowText(game, vbuf, 243 + xoff, 124 + yoff + p * 22, ColColor(game, 0x64), ColColor(game, 0x66));
                p++;
            }
            // 内力性质特殊处理
            if (i == 4 && addvalue[i] == 2)
            {
                if (changed[i])
                {
                    DrawShadowText(game, word[i], 103 + xoff, 124 + yoff + p * 22, ColColor(game, 5), ColColor(game, 7));
                    p++;
                }
            }
            // 左右互搏特殊处理
            if (i == 21 && addvalue[i] == 1)
            {
                if (changed[i])
                {
                    DrawShadowText(game, word[i], 103 + xoff, 124 + yoff + p * 22, ColColor(game, 5), ColColor(game, 7));
                    p++;
                }
            }
        }

        int sx = 350;
        if (twoline == 1)
        {
            sx = 440;
        }
        ShowSimpleStatus(game, rnum, sx, 50);
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    }
    return Result;
}

// ---- 事件调用 ----

// ---- 云 ----

// 严格按Pascal版: CloudCreateOnSide先初始化所有字段, CloudCreate再覆盖Positionx
void CloudCreateOnSide(int num)
{
    if (num < 0 || num >= CLOUD_AMOUNT)
    {
        return;
    }
    if ((int)Cloud.size() <= num)
    {
        Cloud.resize(num + 1);
    }
    Cloud[num].Picnum = VisualRandom() % std::max(1, CPicAmount);
    Cloud[num].Shadow = 0;
    Cloud[num].Alpha = 10 + VisualRandom() % 50;
    Cloud[num].mixColor = (uint32_t)(VisualRandom() % 256) + ((uint32_t)(VisualRandom() % 256) << 8)
        + ((uint32_t)(VisualRandom() % 256) << 16) + ((uint32_t)(VisualRandom() % 256) << 24);
    Cloud[num].mixAlpha = 10 + VisualRandom() % 50;
    Cloud[num].Positionx = 0;
    Cloud[num].Positiony = VisualRandom() % 8640;
    Cloud[num].Speedx = 1 + VisualRandom() % 3;
    Cloud[num].Speedy = 0;
}

void CloudCreate(int num)
{
    CloudCreateOnSide(num);
    if (num >= 0 && num < (int)Cloud.size())
    {
        Cloud[num].Positionx = VisualRandom() % 17280;
    }
}

bool IsCave(int snum)
{
    return false;
}

int teleport(GameRuntime& game)
{
    Redraw(game);
    DrawRectangleWithoutFrame(game, screen, 0, 0, ScreenWidth(), ScreenHeight(), 0xFF000000, 50);
    WorldMapOverview overview(ScreenWidth(), ScreenHeight());
    overview.draw(game);
    RecordFreshScreen(game, 0, 0, ScreenWidth(), ScreenHeight());

    auto SceneAt = [&](int x, int y)
    {
        int scene = -1;
        int nearest = 19;
        for (int i = 0; i < game.state.SceneAmount; i++)
        {
            int sx = game.state.Rscene[i].MainEntranceX1;
            int sy = game.state.Rscene[i].MainEntranceY1;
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

    auto DrawOverview = [&](int hoverScene)
    {
        LoadFreshScreen(game, 0, 0, ScreenWidth(), ScreenHeight());
        for (int i = 0; i < game.state.SceneAmount; i++)
        {
            int sx = game.state.Rscene[i].MainEntranceX1;
            int sy = game.state.Rscene[i].MainEntranceY1;
            if (sx > 0 && sx < 480 && sy > 0 && sy < 480)
            {
                auto point = overview.screenPosition(sx, sy);
                DrawRectangleWithoutFrame(game, screen, point.x - 2, point.y - 2, 5, 5, 0xFFFFFFFF, 50);
            }
        }
        auto player = overview.screenPosition(game.state.Mx, game.state.My);
        DrawRectangleWithoutFrame(game, screen, player.x - 2, player.y - 2, 5, 5, 0xFFFF0000, 50);
        if (hoverScene >= 0)
        {
            auto point = overview.screenPosition(game.state.Rscene[hoverScene].MainEntranceX1, game.state.Rscene[hoverScene].MainEntranceY1);
            DrawRectangleWithoutFrame(game, screen, point.x - 2, point.y - 2, 5, 5, 0xFFFFFFFF, 50);
            std::string name = cp950toutf8(game.state.Rscene[hoverScene].Name, sizeof(game.state.Rscene[hoverScene].Name));
            int width = DrawLength(name) * 10 + 7;
            int x = std::clamp(point.x + 7, 0, std::max(0, ScreenWidth() - width - 1));
            int y = std::clamp(point.y - 5, 0, std::max(0, ScreenHeight() - 29));
            DrawTextWithRectNoUpdate(game, name, x, y, width, ColColor(game, 5), ColColor(game, 7));
        }
        UpdateAllScreen(game);
    };

    int mx, my;
    SDL_GetMouseState2(mx, my);
    int hoverScene = SceneAt(mx, my);
    DrawOverview(hoverScene);
    while (SDL_WaitEvent(&event))
    {
        // Drain queued motion before redrawing. Clicks use their own coordinates,
        // so neither a previous hover nor a later pointer move changes the target.
        do
        {
            CheckBasicEvent(game);
            switch (event.type)
            {
            case SDL_EVENT_KEY_UP:
                if (event.key.key == SDLK_ESCAPE || event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)
                {
                    return 0;
                }
                break;
            case SDL_EVENT_MOUSE_MOTION:
                mx = (int)std::lround(event.motion.x * ScreenWidth() / RESOLUTIONX);
                my = (int)std::lround(event.motion.y * ScreenHeight() / RESOLUTIONY);
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (event.button.button == SDL_BUTTON_RIGHT)
                {
                    return 0;
                }
                if (event.button.button == SDL_BUTTON_LEFT)
                {
                    mx = (int)std::lround(event.button.x * ScreenWidth() / RESOLUTIONX);
                    my = (int)std::lround(event.button.y * ScreenHeight() / RESOLUTIONY);
                    int scene = SceneAt(mx, my);
                    auto tile = overview.mapPosition((float)mx, (float)my);
                    if (scene >= 0)
                    {
                        tile = { game.state.Rscene[scene].MainEntranceX1, game.state.Rscene[scene].MainEntranceY1 };
                    }
                    if (InRegion(tile.x, tile.y, 0, 0, 480, 480))
                    {
                        game.state.Mx = tile.x;
                        game.state.My = tile.y;
                        if (scene >= 0 && CheckCanEnter(game, scene))
                        {
                            instruct_14(game);
                            game.state.CurScene = scene;
                            game.state.SStep = 0;
                            game.state.Sx = game.state.Rscene[game.state.CurScene].EntranceX;
                            game.state.Sy = game.state.Rscene[game.state.CurScene].EntranceY;
                            BeginScene(game);
                            SaveR(game, 11);
                            WalkInScene(game);
                        }
                        event.key.key = 0;
                        event.button.button = 0;
                        return 1;
                    }
                }
                break;
            }
        } while (SDL_PollEvent(&event));
        int nextHover = SceneAt(mx, my);
        if (nextHover != hoverScene)
        {
            hoverScene = nextHover;
            DrawOverview(hoverScene);
        }
    }
    return 0;
}

int TeleportByList(GameRuntime& game)
{
    if (game.state.SceneAmount <= 0)
    {
        return 0;
    }

    std::vector<std::string> sceneMenu;
    std::vector<int> sceneIdx;
    std::vector<std::string> sortKey;
    sceneMenu.reserve(game.state.SceneAmount);
    sceneIdx.reserve(game.state.SceneAmount);
    sortKey.reserve(game.state.SceneAmount);

    // 仅显示当前可进入的场景，并提取排序键（末字符）
    for (int i = 0; i < game.state.SceneAmount; i++)
    {
        if (!CheckCanEnter(game, i))
        {
            continue;
        }
        sceneIdx.push_back(i);
        std::string nameStr = cp950toutf8(game.state.Rscene[i].Name, sizeof(game.state.Rscene[i].Name));
        if (DrawLength(nameStr) <= 0)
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
        Redraw(game);
        DrawTextWithRect(game, "無可傳送場景", 80, 30, 172, ColColor(game, 0x21), ColColor(game, 0x23));
        WaitAnyKey(game);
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
        std::string nameStr = cp950toutf8(game.state.Rscene[sc].Name, sizeof(game.state.Rscene[sc].Name));
        if (DrawLength(nameStr) <= 0)
        {
            nameStr = std::format("場景{}", sc);
        }
        sceneMenu[i] = nameStr;
    }

    Redraw(game);
    DrawTextWithRect(game, "傳送列表", 80, 30, 640, ColColor(game, 0x21), ColColor(game, 0x23));
    int max_show_rows = 16;
    if (CellPhone == 1)
    {
        max_show_rows = 8;
    }
    int menu = CommonGridMenu(game, 80, 60, 5, 128, max_show_rows, (int)sceneIdx.size() - 1, sceneMenu.data());
    if (menu < 0)
    {
        return 0;
    }

    int scene = sceneIdx[menu];
    // 已由CommonGridMenu禁止选中未开放场景，此处直接进入
    instruct_14(game);
    game.state.CurScene = scene;
    game.state.SStep = 0;
    game.state.Sx = game.state.Rscene[game.state.CurScene].EntranceX;
    game.state.Sy = game.state.Rscene[game.state.CurScene].EntranceY;
    if (game.state.Rscene[scene].MainEntranceX1 > 0 && game.state.Rscene[scene].MainEntranceY1 > 0)
    {
        game.state.Mx = game.state.Rscene[scene].MainEntranceX1;
        game.state.My = game.state.Rscene[scene].MainEntranceY1;
    }
    BeginScene(game);
    SaveR(game, 11);
    WalkInScene(game);
    return 1;
}

// StartAmi: 显示开场文字(list/start.txt)
void ShowIntroduction(GameRuntime& game, const std::string& text)
{
    instruct_14(game);
    Redraw(game);
    std::string str = text;
    if (str.empty())
    {
        return;
    }
    int len = (int)str.size();
    str.push_back('\r');

    int x = 30, y = 80;
    DrawRectangleWithoutFrame(game, screen, 0, 0, CENTER_X * 2, CENTER_Y * 2, 0, 60);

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
            DrawShadowText(game, line, x, y, ColColor(game, 0xFF), ColColor(game, 0xFF));
            p = i + 1;
            y += 25;
            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
        }
        if (str[i] == '*')
        {
            str[i] = ' ';
            y = 80;
            Redraw(game);
            WaitAnyKey(game);
            DrawRectangleWithoutFrame(game, screen, 0, 50, CENTER_X * 2, CENTER_Y * 2 - 100, 0, 60);
        }
    }
    WaitAnyKey(game);
    instruct_14(game);
}

// EnterString (from event system, moved here for accessibility)
bool EnterString(GameRuntime& game, std::string& str, int x, int y, int w, int h)
{
    if (game.frontend) return game.frontend->inputText(str);
#ifdef __EMSCRIPTEN__
    return WebEnterString(str);
#endif
    int drawX = x;
    int drawY = y;
    if (CellPhone != 0)
    {
        // On phone, keep input box away from IME by pinning it near top-left.
        drawX = 8;
        drawY = 8;
    }
    SDL_Rect r = { drawX, drawY, w, h };
    SDL_StartTextInput(window);
    SDL_SetTextInputArea(window, &r, 0);
    int tick = 0;
    while (true)
    {
        tick++;
        Redraw(game);
        std::string display = str;
        if ((tick / 16) % 2 == 0)
        {
            display += "_";
        }
        DrawTextWithRect(game, display, drawX, drawY, w, ColColor(game, 0x66), ColColor(game, 0x63));
        SDL_PollEvent(&event);
        CheckBasicEvent(game);
        switch (event.type)
        {
        case SDL_EVENT_TEXT_INPUT:
            str += event.text.text;
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event.button.button == SDL_BUTTON_RIGHT)
            {
                SDL_StopTextInput(window);
                return false;
            }
            break;
        case SDL_EVENT_KEY_UP:
            if (event.key.key == SDLK_RETURN)
            {
                SDL_StopTextInput(window);
                return true;
            }
            if (event.key.key == SDLK_ESCAPE)
            {
                SDL_StopTextInput(window);
                return false;
            }
            if (event.key.key == SDLK_BACKSPACE)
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

// instruct_32 定义在 kys_event.cpp 中
