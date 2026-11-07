#include "kys_gui_context.h"
#include "kys_frontend.h"
// kys_engine.cpp - 基础引擎实现
// 对应 kys_engine.pas

#include "PotConv.h"
#include "SimpleCC.h"
#include "filefunc.h"
#include "kys_draw.h"
#include "kys_text.h"
#include "kys_content_io.h"
#include "kys_audio.h"
#include "kys_engine_draw.h"
#include "kys_gui_platform.h"
#include "kys_gui_utils.h"
#include "kys_main.h"
#include "kys_gui_menu.h"
#include "kys_presenter.h"

#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>
#include <SDL3_ttf/SDL_ttf.h>
#ifdef __EMSCRIPTEN__
#include "kys_web.h"
#include <SDL3_image/SDL_image.h>
#include <emscripten.h>
#endif

#include <algorithm>
#include <cmath>
#include <numbers>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <format>
#include <map>
#include <string>
#include <vector>

namespace kysppc
{

// ---- 屏幕管理 ----

void GuiRenderer::applyRenderScale()
{
    auto& gui = *this->gui;
    if (gui.screenTexture)
    {
        SDL_SetTextureScaleMode(gui.screenTexture, gui.smooth == 0 ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
    }
}

void GuiRenderer::updateScreen(SDL_Surface* scr1, int x, int y, int w, int h)
{
    auto& game = *this;

    if (!game.gui->renderer || !scr1)
    {
        return;
    }

    SDL_Rect dest = { x, y, w, h };
    if (w <= 0)
    {
        dest.w = game.gui->centerX * 2;
    }
    if (h <= 0)
    {
        dest.h = game.gui->centerY * 2;
    }

    if (scr1 == game.gui->surfaces().screen)
    {
#ifdef __EMSCRIPTEN__
        game.gui->audio.poll();
#endif
        void* p = (void*)((uintptr_t)game.gui->surfaces().screen->pixels + y * game.gui->surfaces().screen->pitch + x * 4);
        SDL_UpdateTexture(game.gui->screenTexture, &dest, p, game.gui->surfaces().screen->pitch);
        if (!game.gui->presenter.present(game.gui->renderer))
        {
            SDL_RenderTexture(game.gui->renderer, game.gui->screenTexture, nullptr, nullptr);
        }
        SDL_RenderPresent(game.gui->renderer);
#ifdef __EMSCRIPTEN__
        EM_ASM({ Module.gamePresented(); });
#endif
    }
}

void GuiRenderer::updateAllScreen()
{
    auto& game = *this;

    if (game.gui->surfaces().screen)
    {
        updateScreen(game.gui->surfaces().screen, 0, 0, game.gui->centerX * 2, game.gui->centerY * 2);
    }
}

void GuiRenderer::transBlackScreen()
{
    auto& game = *this;

    drawRectangleWithoutFrame(game.gui->surfaces().screen, 0, 0, game.gui->centerX * 2, game.gui->centerY * 2, 0, 50);
}

void GuiRenderer::resizeWindow(int w, int h)
{
    auto& gui = *this->gui;
    gui.resolutionX = w;
    gui.resolutionY = h;
}

void GuiRenderer::switchFullscreen()
{
    auto& game = *this;
    if (!game.gui->window)
    {
        return;
    }
    bool targetFullscreen = (game.gui->fullscreen == 0);
    SDL_SetWindowFullscreen(game.gui->window, targetFullscreen);

    uint64_t flags = SDL_GetWindowFlags(game.gui->window);
    game.gui->fullscreen = (flags & SDL_WINDOW_FULLSCREEN) ? 1 : 0;
    SDL_GetWindowSize(game.gui->window, &game.gui->resolutionX, &game.gui->resolutionY);
    updateAllScreen();
}

void getMouseState(GuiResources& gui, int& x, int& y)
{
    float fx, fy;
    SDL_GetMouseState(&fx, &fy);
    x = (int)(fx * (gui.surfaces().screen ? gui.surfaces().screen->w : gui.centerX * 2) / gui.resolutionX + 0.5f);
    y = (int)(fy * (gui.surfaces().screen ? gui.surfaces().screen->h : gui.centerY * 2) / gui.resolutionY + 0.5f);
}

void getMousePosition(GuiResources& gui, int& x, int& y, int x0, int y0, int yp)
{
    float px, py;
    SDL_GetMouseState(&px, &py);
    getMapPositionFromScreen(gui, x, y, px, py, x0, y0, yp);
}

void getMapPositionFromScreen(GuiResources& gui, int& x, int& y, float px, float py, int x0, int y0, int yp)
{
    int x1 = (int)(px * (gui.surfaces().screen ? gui.surfaces().screen->w : gui.centerX * 2) / gui.resolutionX + 0.5f);
    int y1 = (int)(py * (gui.surfaces().screen ? gui.surfaces().screen->h : gui.centerY * 2) / gui.resolutionY + 0.5f);
    x = (-x1 + gui.centerX + 2 * (y1 + yp) - 2 * gui.centerY + 18) / 36 + x0;
    y = (x1 - gui.centerX + 2 * (y1 + yp) - 2 * gui.centerY + 18) / 36 + y0;
}

bool mouseInRegion(GuiResources& gui, int x, int y, int w, int h)
{
    int mx, my;
    getMouseState(gui, mx, my);
    return mx >= x && mx < x + w && my >= y && my < y + h;
}

bool mouseInRegion(GuiResources& gui, int x, int y, int w, int h, int& x1, int& y1)
{
    getMouseState(gui, x1, y1);
    return x1 >= x && x1 < x + w && y1 >= y && y1 < y + h;
}

void cleanKeyValue(GuiResources& gui)
{
    gui.event.key.key = 0;
    gui.event.button.button = 0;
}

// ---- 事件处理 ----

bool inReturn(GuiResources& gui, int x, int y)
{
    return inRegion(x, y, gui.virtualAx, gui.virtualAy, 100, 100);
}

bool inEscape(GuiResources& gui, int x, int y)
{
    return inRegion(x, y, gui.virtualBx, gui.virtualBy, 100, 100);
}

uint32_t inVirtualKey(GuiResources& gui, int x, int y, uint32_t& key)
{
    int crossX = gui.virtualCrossX;
    int crossY = gui.virtualCrossY;
    int keySize = gui.virtualKeySize;

    uint32_t result = 0;

    // Tab区域1: 右下角 200x200（与Pascal版一致）
    if (inRegion(x, y, gui.centerX * 2 - 200, gui.centerY * 2 - 200, 200, 200))
    {
        result = SDLK_TAB;
    }
    // Tab区域2: 十字键左侧+下方大区域
    if (inRegion(x, y, 0, crossY, keySize * 2 + crossX, gui.centerY * 2 - crossY))
    {
        result = SDLK_TAB;
    }
    // Up button
    if (inRegion(x, y, crossX, crossY, keySize, keySize))
    {
        result = SDLK_UP;
    }
    // Left button
    if (inRegion(x, y, crossX - keySize, crossY + keySize, keySize, keySize))
    {
        result = SDLK_LEFT;
    }
    // Down button
    if (inRegion(x, y, crossX, crossY + keySize * 2, keySize, keySize))
    {
        result = SDLK_DOWN;
    }
    // Right button
    if (inRegion(x, y, crossX + keySize, crossY + keySize, keySize, keySize))
    {
        result = SDLK_RIGHT;
    }

    key = result;
    return result;
}

bool eventFilter(void* p, SDL_Event* e)
{
    auto& game = *static_cast<GuiContext*>(p);
    switch (e->type)
    {
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        return false;
    case SDL_EVENT_FINGER_MOTION:
        if (game.gui->cellPhone == 0)
        {
            return false;
        }
        return true;
    case SDL_EVENT_DID_ENTER_FOREGROUND:
        game.gui->audio.playMusic(game.gui->audio.currentMusic(), -1, 0);
        return true;
    case SDL_EVENT_DID_ENTER_BACKGROUND:
        game.gui->audio.stopMusic();
        return true;
    }
    return true;
}

uint32_t checkBasicEvent(GuiContext& game)
{

    // 刷掉无用事件
    SDL_FlushEvent(SDL_EVENT_MOUSE_WHEEL);
    SDL_FlushEvent(SDL_EVENT_JOYSTICK_AXIS_MOTION);
    SDL_FlushEvent(SDL_EVENT_FINGER_MOTION);
    if (game.gui->cellPhone == 1)
    {
        SDL_FlushEvent(SDL_EVENT_MOUSE_MOTION);
    }

    /*
    if (CellPhone == 1 && ShowVirtualKey != 0)
    {
        int mx, my;
        SDL_GetMouseState2(mx, my);
        inVirtualKey(*game.gui, mx, my, VirtualKeyValue);
    }
    else
    {
        VirtualKeyValue = 0;
    }*/

    // 检测ESC键抬起，设置全局标志（防止自动战斗动画消耗事件后被后续事件覆盖）
    if (game.gui->event.type == SDL_EVENT_KEY_UP && game.gui->event.key.key == SDLK_ESCAPE)
    {
        game.gui->battleAutoEscapePressed = true;
    }

    uint32_t result = game.gui->event.type;
    switch (game.gui->event.type)
    {
    case SDL_EVENT_JOYSTICK_BUTTON_UP:
        game.gui->event.type = SDL_EVENT_KEY_UP;
        if (game.gui->event.jbutton.button == game.gui->joyEscape)
        {
            game.gui->event.key.key = SDLK_ESCAPE;
        }
        else if (game.gui->event.jbutton.button == game.gui->joyReturn)
        {
            game.gui->event.key.key = SDLK_RETURN;
        }
        else if (game.gui->event.jbutton.button == game.gui->joyUp)
        {
            game.gui->event.key.key = SDLK_UP;
        }
        else if (game.gui->event.jbutton.button == game.gui->joyDown)
        {
            game.gui->event.key.key = SDLK_DOWN;
        }
        else if (game.gui->event.jbutton.button == game.gui->joyLeft)
        {
            game.gui->event.key.key = SDLK_LEFT;
        }
        else if (game.gui->event.jbutton.button == game.gui->joyRight)
        {
            game.gui->event.key.key = SDLK_RIGHT;
        }
        break;
    case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
        game.gui->event.type = SDL_EVENT_KEY_DOWN;
        if (game.gui->event.jbutton.button == game.gui->joyUp)
        {
            game.gui->event.key.key = SDLK_UP;
        }
        else if (game.gui->event.jbutton.button == game.gui->joyDown)
        {
            game.gui->event.key.key = SDLK_DOWN;
        }
        else if (game.gui->event.jbutton.button == game.gui->joyLeft)
        {
            game.gui->event.key.key = SDLK_LEFT;
        }
        else if (game.gui->event.jbutton.button == game.gui->joyRight)
        {
            game.gui->event.key.key = SDLK_RIGHT;
        }
        break;
    case SDL_EVENT_QUIT:
        quitConfirm(game);
        break;
    case SDL_EVENT_WINDOW_RESIZED:
        game.render.resizeWindow(game.gui->event.window.data1, game.gui->event.window.data2);
        game.render.updateAllScreen();
        break;
    case SDL_EVENT_DID_ENTER_FOREGROUND:
        game.gui->audio.playMusic(game.gui->audio.currentMusic(), -1, 0);
        break;
    case SDL_EVENT_DID_ENTER_BACKGROUND:
        game.gui->audio.stopMusic(0);
        break;
    case SDL_EVENT_FINGER_MOTION:
        /*if (CellPhone == 1)
        {
            if (event.tfinger.fingerID == 1)
            {
                uint32_t msCount = SDL_GetTicks() - FingerTick;
                uint32_t msWait = 50;
                if (BattleSelecting)
                {
                    msWait = 100;
                }
                if (msCount > 500)
                {
                    FingerCount = 1;
                }
                if ((FingerCount <= 2 && msCount > 200) || (FingerCount > 2 && msCount > msWait))
                {
                    FingerCount++;
                    FingerTick = SDL_GetTicks();
                    event.type = SDL_EVENT_KEY_DOWN;
                    event.key.key = AngleToDirection(event.tfinger.dy, event.tfinger.dx);
                }
            }
        }*/
        break;
    case SDL_EVENT_MOUSE_MOTION:
        /*if (CellPhone == 1)
        {
            FingerCount = 0;
            int mx, my;
            SDL_GetMouseState2(mx, my);
            if (inEscape(*game.gui, mx, my))
            {
                event.type = 0;
            }
            if (inReturn(*game.gui, mx, my))
            {
                event.type = 0;
            }
            inVirtualKey(*game.gui, mx, my, VirtualKeyValue);
        }*/
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        /*if (CellPhone == 1 && ShowVirtualKey != 0)
        {
            int mx, my;
            SDL_GetMouseState2(mx, my);
            inVirtualKey(*game.gui, mx, my, VirtualKeyValue);
            if (VirtualKeyValue != 0)
            {
                event.type = SDL_EVENT_KEY_DOWN;
                event.key.key = VirtualKeyValue;
            }
        }*/
        break;    // 必须break，避免fallthrough到KEY_UP/MOUSE_BUTTON_UP
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        /*if (CellPhone == 1 && event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT)
        {
            int mx, my;
            SDL_GetMouseState2(mx, my);
            inVirtualKey(*game.gui, mx, my, VirtualKeyValue);
            if (inEscape(*game.gui, mx, my))
            {
                event.button.button = SDL_BUTTON_RIGHT;
                event.key.key = SDLK_ESCAPE;
                BattleAutoEscapePressed = true;
                kyslog("Change to escape");
            }
            else if (inReturn(*game.gui, mx, my))
            {
                event.type = SDL_EVENT_KEY_UP;
                event.key.key = SDLK_RETURN;
                kyslog("Change to return");
            }
            else if (ShowVirtualKey != 0 && VirtualKeyValue != 0)
            {
                event.type = SDL_EVENT_KEY_UP;
                event.key.key = VirtualKeyValue;
            }
            else if (Where == 2 && BattleSelecting)
            {
                event.button.button = 0;
            }
            if (FingerCount >= 1)
            {
                event.button.button = 0;
            }
        }*/
        if (game.gui->event.key.key == SDLK_KP_ENTER)
        {
            game.gui->event.key.key = SDLK_RETURN;
        }
        break;
    }
    return result;
}

void quitConfirm(GuiContext& game)
{
    if (game.gui->exitGame == 0 || game.gui->askingQuit)
    {
        requestQuit();
        return;
    }
    if (game.gui->askingQuit)
    {
        return;
    }
    game.gui->askingQuit = true;
    SurfacePtr quitBackground(SDL_CreateSurface(game.gui->surfaces().screen->w, game.gui->surfaces().screen->h, game.gui->surfaces().screen->format), SurfaceDeleter{&game.gui->presenter});
    auto* tempscr = quitBackground.get();
    game.gui->presenter.blit(game.gui->surfaces().screen, nullptr, tempscr, nullptr);
    game.gui->presenter.blit(tempscr, nullptr, game.gui->surfaces().screen, nullptr);
    game.render.drawRectangleWithoutFrame(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight(), 0, 50);
    game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
    std::string menuStr[2] = { "取消", "確認" };
    if (commonMenu(game, game.gui->centerX * 2 - 50, 2, 45, menuStr) == 1)
    {
        requestQuit();
    }
    game.render.redraw();
    game.gui->presenter.blit(tempscr, nullptr, game.gui->surfaces().screen, nullptr);
    game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());

    game.gui->askingQuit = false;
}

int angleToDirection(GuiResources& gui, double y, double x)
{
    // 与Pascal版一致: arctan2(-y, x)，方向区域各占PI/2
    double angle = atan2(-y, x);
    const double angleregion = std::numbers::pi / 4;
    int result = 0;
    if (fabs(angle + std::numbers::pi / 8) < angleregion)
    {
        result = SDLK_RIGHT;
    }
    if (fabs(angle - std::numbers::pi * 3 / 8) < angleregion)
    {
        result = SDLK_UP;
    }
    if (fabs(angle - std::numbers::pi * 7 / 8) < angleregion || angle < -std::numbers::pi * 7 / 8)
    {
        result = SDLK_LEFT;
    }
    if (fabs(angle + std::numbers::pi * 5 / 8) < angleregion)
    {
        result = SDLK_DOWN;
    }
    if (gui.screenRotate == 1)
    {
        if (result == SDLK_UP)
        {
            result = SDLK_LEFT;
        }
        else if (result == SDLK_DOWN)
        {
            result = SDLK_RIGHT;
        }
        else if (result == SDLK_LEFT)
        {
            result = SDLK_DOWN;
        }
        else if (result == SDLK_RIGHT)
        {
            result = SDLK_UP;
        }
    }
    return result;
}


} // namespace kysppc
